/*
    cs3-runtime-sdl
    Copyright (C) 2026 Francois Blanchette

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <vector>

#include "../../src/animzdata.h"
#include "../../src/animator.h"
#include "../../src/assetman.h"
#include "../../src/attr.h"
#include "../../src/boss.h"
#include "../../src/bossdata.h"
#include "../../src/game.h"
#include "../../src/gamestats.h"
#include "../../src/gamesfx.h"
#include "../../src/logger.h"
#include "../../src/map.h"
#include "../../src/sprtypes.h"
#include "../../src/tilesdata.h"
#include "../../src/tilesdefs.h"
#include "../../src/valstore.h"
#include "t_game_ai.h"

// Phases 1-4 of docs/plans/archive/game_ai-test-plan.md: monster/boss AI driven
// through CGame::manageMonsters()/manageBosses()/manageSpawns(). Run LAST in
// tmain: it mutates the CGame singleton (monsters/bosses/player/map).

namespace
{
    constexpr int MAP_SIZE = 12;
    constexpr uint32_t TICKS_ALL = 840; // lcm(1..8): every speeds[] slot passes
    constexpr uint32_t TICKS_NONE = 841; // 29^2: only speeds[0..1] pass

    // mirrors the anonymous enum in game.cpp; the fuse scenario fails if it drifts
    constexpr int BARREL_TTL = 20;

    // mirrors the ID_BOMB_CAP default in valstore.cpp; the cap-denial
    // scenario fails if it drifts (same pattern as BARREL_TTL)
    constexpr int BOMB_CAP = 9;

    // mirrors the ID_BOMB_FUSE_TICKS / ID_BOMB_THROW_RANGE defaults in
    // valstore.cpp; the throw/fuse/blast scenarios fail if they drift
    constexpr int BOMB_FUSE = 66;
    constexpr int BOMB_RANGE = 4;

    // mirrors BOMB_FLIGHT_TICKS_PER_TILE in game_ai.cpp (GamePrivate); the
    // throw/chain scenarios fail if it drifts (same pattern as BARREL_TTL)
    constexpr int BOMB_FLIGHT = 3;

    // mirrors GamePrivate::RESPAWN_DELAY in game_ai.cpp; 840 also passes the
    // (ticks & RESPAWN_SLICE) spawn gate
    constexpr int RESPAWN_DELAY = 30;

    // mirrors PATROL_RADIUS/PATROL_LEG_TICKS in game_ai.cpp; the patrol
    // scenarios below fail if the constants drift (same pattern as BARREL_TTL)
    constexpr int PATROL_RADIUS = 6;
    constexpr int PATROL_LEG_TICKS = 10;

    // mirrors EGG_WAKE_TELL_TICKS in game_ai.cpp; the egg wake scenario
    // fails if it drifts (same pattern as BARREL_TTL)
    constexpr int EGG_WAKE_TELL_TICKS = 6;

    CGame *g_game = nullptr;

    uint16_t tileOf(const uint8_t type, const uint8_t minSpeed = 0, const uint16_t aiMustBeClear = 0)
    {
        for (int i = 0; i < TILES_TOTAL_COUNT; ++i)
        {
            const TileDef &def = getTileDef(i);
            if (def.type == type && def.speed >= minSpeed && !(def.ai & aiMustBeClear))
                return static_cast<uint16_t>(i);
        }
        LOGE("no tile with type 0x%.2x speed>=%u", type, minSpeed);
        return TILES_BLANK; // type mismatch below will fail the test
    }

    // fresh blank map, empty actor lists, player parked out of harm's way
    void resetWorld()
    {
        g_game = CGame::getGame();
        CMap &map = CGame::getMap();
        map.clear();
        map.resize(MAP_SIZE, MAP_SIZE, TILES_BLANK, true);
        g_game->getMonsters().clear();
        g_game->getMonsters().reserve(16); // keep CActor& refs stable across spawn()
        g_game->getBosses().clear();
        // mirror the level-reset tear-down (loadLevel clears m_bossCharge
        // too): chargeRecFor only grows, so a stale running record would
        // leak into the next scenario's boss at the same list index
        g_game->bossCharge().clear();
        g_game->getFx().clear();
        g_game->resetStats();
        // drain transient telegraph/glow pendings (CGame only clears them on
        // full level reset; muzzle-tell entries would leak across scenarios)
        for (int i = 0; i < 128 && !g_game->pendingFx().empty(); ++i)
            g_game->tickFx();
        g_game->player().move(MAP_SIZE - 1, MAP_SIZE - 1);
        // the real loadLevel stamps TYPE_PLAYER on the player (game.cpp);
        // the default-constructed harness player is TYPE_BACKGROUND, which
        // canMove only admits on background cells -- mirror reality so
        // pickup/door entry exercises the player gates (bomb plan Phase 1)
        g_game->player().setType(TYPE_PLAYER);
        g_game->rebuildMonsterGrid(); // flush stale entries of cleared actors
    }

    // plant `tile` in the map under a matching actor; keeps grid/map/vector in sync
    CActor &spawn(const uint16_t tile, const uint8_t type, const int x, const int y, const JoyAim aim)
    {
        if (tile != TILES_BLANK && getTileDef(tile).type != type)
            LOGE("tile 0x%.2x type 0x%.2x; expecting 0x%.2x", tile, getTileDef(tile).type, type);
        auto &monsters = g_game->getMonsters();
        monsters.emplace_back(CActor(Pos{static_cast<int16_t>(x), static_cast<int16_t>(y)}, type, aim));
        monsters.back().setTileID(tile); // identity travels with the actor (P0)
        g_game->rebuildMonsterGrid();
        return monsters.back();
    }

    bool expectPos(const char *what, const CActor &actor, const int x, const int y)
    {
        if (actor.pos() != Pos{static_cast<int16_t>(x), static_cast<int16_t>(y)})
        {
            LOGE("%s: actor at (%d,%d); expecting (%d,%d)",
                 what, actor.x(), actor.y(), x, y);
            return false;
        }
        return true;
    }

    bool testIdleAttr()
    {
        resetWorld();
        const uint16_t tile = tileOf(TYPE_MONSTER);
        CActor &monster = spawn(tile, TYPE_MONSTER, 5, 5, AIM_UP);
        CMap &map = CGame::getMap();
        map.setAttr(5, 5, ATTR_IDLE_MIN + 1); // wake up when player within 2

        g_game->manageMonsters(TICKS_ALL); // player still 8 tiles away
        if (!expectPos("idle: stays put", monster, 5, 5))
            return false;
        if (map.getAttr(5, 5) != ATTR_IDLE_MIN + 1)
        {
            LOGE("idle: attr cleared while player far away");
            return false;
        }

        g_game->player().move(5, 7); // distance 2: wakes, but idles this tick
        g_game->manageMonsters(TICKS_ALL);
        if (map.getAttr(5, 5) != 0)
        {
            LOGE("idle: attr not cleared with player in range");
            return false;
        }
        if (!expectPos("idle: idle tick stays put", monster, 5, 5))
            return false;

        g_game->manageMonsters(TICKS_ALL); // awake: wanders
        if (monster.pos() == Pos{5, 5})
        {
            LOGE("idle: monster never woke up");
            return false;
        }
        return true;
    }

    bool testEggWakeTell()
    {
        // Egg wake signal (maintainer ruling 2026-12-24): the existing
        // YELLOW Stellar-Blade tell on the egg tile at the wake edge, 1/4 s,
        // once per egg. Monsters get no tell (the aggro tell is unruled).
        resetWorld();
        spawn(tileOf(TYPE_EGG), TYPE_EGG, 5, 5, AIM_UP);
        CMap &map = CGame::getMap();
        map.setAttr(5, 5, ATTR_IDLE_MIN + 1); // wake up when player within 2

        // far: player parked at the far corner -- no attr loss, no tell
        g_game->manageMonsters(TICKS_ALL);
        if (map.getAttr(5, 5) != ATTR_IDLE_MIN + 1)
        {
            LOGE("egg wake: attr cleared while player far away");
            return false;
        }
        if (!g_game->pendingFx().empty())
        {
            LOGE("egg wake: tell fired while player far away");
            return false;
        }

        // wake: player crosses the radius -- exactly one YELLOW tell on the
        // egg tile (the growl/puff land on the same tick)
        g_game->player().move(5, 7);
        g_game->manageMonsters(TICKS_ALL);
        if (map.getAttr(5, 5) != 0)
        {
            LOGE("egg wake: attr not cleared with player in range");
            return false;
        }
        if (g_game->pendingFx().size() != 1)
        {
            LOGE("egg wake: %zu pending entries on the wake tick, want 1",
                 g_game->pendingFx().size());
            return false;
        }
        const CGame::pendingFx_t &tell = g_game->pendingFx()[0];
        if (tell.glowColor != TELEGRAPH_YELLOW || tell.tileX != 5 || tell.tileY != 5 ||
            tell.ticks != EGG_WAKE_TELL_TICKS)
        {
            LOGE("egg wake: tell color %d tile (%d,%d) ticks %d; want YELLOW (5,5) %d",
                 static_cast<int>(tell.glowColor), tell.tileX, tell.tileY, tell.ticks,
                 EGG_WAKE_TELL_TICKS);
            return false;
        }

        // no repeat: attr consumed, the wake edge cannot re-enter (one call
        // advances one crack frame of eight, so the egg is still an egg)
        g_game->manageMonsters(TICKS_ALL);
        if (g_game->pendingFx().size() != 1)
        {
            LOGE("egg wake: %zu pending entries after the repeat tick, want 1",
                 g_game->pendingFx().size());
            return false;
        }

        // egg-only control: a monster wake at the same radius carries no tell
        resetWorld();
        spawn(tileOf(TYPE_MONSTER), TYPE_MONSTER, 5, 5, AIM_UP);
        map.setAttr(5, 5, ATTR_IDLE_MIN + 1);
        g_game->player().move(5, 7);
        g_game->manageMonsters(TICKS_ALL);
        if (!g_game->pendingFx().empty())
        {
            LOGE("egg wake control: monster wake scheduled a tell");
            return false;
        }
        return true;
    }

    bool testSpeedGating()
    {
        resetWorld();
        const uint16_t tile = tileOf(TYPE_MONSTER, 2, AI_STICKY);
        CActor &monster = spawn(tile, TYPE_MONSTER, 5, 5, AIM_UP);

        g_game->manageMonsters(TICKS_NONE); // speeds[def.speed] is false
        if (!expectPos("speed gate: frozen tick", monster, 5, 5))
            return false;

        g_game->manageMonsters(TICKS_ALL);
        if (monster.pos() == Pos{5, 5})
        {
            LOGE("speed gate: monster stuck on an active tick");
            return false;
        }
        return true;
    }

    bool testMonsterContact()
    {
        resetWorld();
        const uint16_t tile = tileOf(TYPE_MONSTER, 2, AI_STICKY);
        CActor &monster = spawn(tile, TYPE_MONSTER, 5, 5, AIM_RIGHT);
        g_game->player().move(6, 5); // player right next to it (P0: position, not stamp)

        g_game->manageMonsters(TICKS_ALL); // damage + contact path, cannot enter player tile
        if (g_game->getMonsters().size() != 1)
        {
            LOGE("contact: monster count %zu; expecting 1", g_game->getMonsters().size());
            return false;
        }
        if (monster.pos() == Pos{6, 5})
        {
            LOGE("contact: monster entered the player tile");
            return false;
        }
        return true;
    }

    bool testDrone()
    {
        resetWorld();
        const uint16_t tile = tileOf(TYPE_DRONE);
        CActor &drone = spawn(tile, TYPE_DRONE, 5, 5, AIM_RIGHT);

        g_game->manageMonsters(TICKS_ALL); // straight ahead is open
        if (!expectPos("drone: advances", drone, 6, 5))
            return false;

        CGame::getMap().set(7, 5, TILES_STOP);
        g_game->manageMonsters(TICKS_ALL); // blocked: flips aim, stays
        if (!expectPos("drone: blocked stays", drone, 6, 5) || drone.getAim() != AIM_LEFT)
        {
            LOGE("drone: aim %d at (%d,%d); expecting AIM_LEFT at (6,5)",
                 drone.getAim(), drone.x(), drone.y());
            return false;
        }

        g_game->manageMonsters(TICKS_ALL); // retreats the other way
        return expectPos("drone: reverses", drone, 5, 5);
    }

    bool testCrusher()
    {
        resetWorld();
        // vertical crusher: internal speed = (0xd0 & 3) + SPEED_VERYFAST = 2
        CActor &crusher = spawn(TILES_BLANK, ATTR_CRUSHERV_MIN, 5, 5, AIM_UP);

        g_game->manageMonsters(TICKS_NONE); // odd tick: speeds[2] false
        if (!expectPos("crusher: frozen tick", crusher, 5, 5))
            return false;

        g_game->manageMonsters(TICKS_ALL);
        if (!expectPos("crusher: advances", crusher, 5, 4))
            return false;

        CGame::getMap().set(5, 3, TILES_STOP);
        g_game->manageMonsters(TICKS_ALL); // blocked: flips to AIM_DOWN
        if (!expectPos("crusher: blocked stays", crusher, 5, 4) || crusher.getAim() != AIM_DOWN)
        {
            LOGE("crusher: aim %d at (%d,%d); expecting AIM_DOWN at (5,4)",
                 crusher.getAim(), crusher.x(), crusher.y());
            return false;
        }

        g_game->manageMonsters(TICKS_ALL);
        return expectPos("crusher: reverses", crusher, 5, 5);
    }

    bool testIceCube()
    {
        // falls one tile per active tick
        resetWorld();
        const uint16_t iceTile = tileOf(TYPE_ICECUBE);
        CActor &ice = spawn(iceTile, TYPE_ICECUBE, 5, 5, AIM_DOWN);
        g_game->manageMonsters(TICKS_ALL);
        if (!expectPos("icecube: falls", ice, 5, 6))
            return false;

        // pushes a boulder ahead of it (isPushable + pushChain)
        resetWorld();
        CActor &ice2 = spawn(iceTile, TYPE_ICECUBE, 5, 5, AIM_DOWN);
        const uint16_t boulderTile = tileOf(TYPE_BOULDER);
        CActor &boulder = spawn(boulderTile, TYPE_BOULDER, 5, 6, AIM_NONE);
        g_game->manageMonsters(TICKS_ALL);
        if (!expectPos("icecube: pushes icecube", ice2, 5, 6) ||
            !expectPos("icecube: pushes boulder", boulder, 5, 7))
            return false;

        // push chain blocked by an unpushable monster: everything stops
        resetWorld();
        CActor &ice3 = spawn(iceTile, TYPE_ICECUBE, 5, 5, AIM_DOWN);
        CActor &boulder3 = spawn(boulderTile, TYPE_BOULDER, 5, 6, AIM_NONE);
        spawn(tileOf(TYPE_MONSTER, 2, AI_STICKY), TYPE_MONSTER, 5, 7, AIM_UP);
        g_game->manageMonsters(TICKS_ALL);
        if (!expectPos("icecube: blocked stays", ice3, 5, 5) ||
            !expectPos("icecube: blocked boulder stays", boulder3, 5, 6) ||
            ice3.getAim() != AIM_NONE)
        {
            LOGE("icecube: blocked push at (%d,%d) aim %d", ice3.x(), ice3.y(), ice3.getAim());
            return false;
        }

        // bottom edge: aim cleared, no move
        resetWorld();
        CActor &ice4 = spawn(iceTile, TYPE_ICECUBE, 5, MAP_SIZE - 1, AIM_DOWN);
        g_game->manageMonsters(TICKS_ALL);
        if (!expectPos("icecube: edge stays", ice4, 5, MAP_SIZE - 1) || ice4.getAim() != AIM_NONE)
        {
            LOGE("icecube: edge aim %d", ice4.getAim());
            return false;
        }

        // isPushable table predicate
        if (!CGame::isPushable(TYPE_BOULDER) || !CGame::isPushable(TYPE_ICECUBE) ||
            CGame::isPushable(TYPE_MONSTER) || CGame::isPushable(TYPE_PLAYER))
        {
            LOGE("isPushable: wrong table result");
            return false;
        }
        return true;
    }

    // ---------------- Phase 2: interactions ----------------

    bool testMonsterV3()
    {
        resetWorld();
        const uint16_t tile = tileOf(TYPE_MONSTERV3);
        const TileDef &def = getTileDef(tile);
        if (!def.bullet || !def.rate || !def.range || !def.path)
        {
            LOGE("monsterV3: tile 0x%.2x lacks bullet/rate/range/path fields", tile);
            return false;
        }
        CActor &v3 = spawn(tile, TYPE_MONSTERV3, 5, 5, AIM_DOWN);
        g_game->player().move(5, 8); // distance 3 < range
        // wall straight ahead: the A* stair keeps the dragon off the player's
        // column so the rate-tick bullet has a free target cell (a bullet
        // facing the player detonates in the same pass)
        CGame::getMap().set(5, 7, TILES_STOP);

        g_game->manageMonsters(16); // in range: startPath (follows one step)
        if (g_game->getMonsters().size() != 1 || v3.path() == nullptr ||
            v3.pos() == Pos{5, 5})
        {
            LOGE("monsterV3: startPath did not engage at (%d,%d)", v3.x(), v3.y());
            return false;
        }

        g_game->manageMonsters(24); // active tick, 24 % rate != 0: follow only, no fire
        if (g_game->getMonsters().size() != 1)
        {
            LOGE("monsterV3: fired on a non-rate tick");
            return false;
        }

        g_game->manageMonsters(32); // active and 32 % rate == 0: spawnBullet ahead
        if (g_game->getMonsters().size() != 2)
        {
            LOGE("monsterV3: no bullet spawned on the rate tick (count %zu)",
                 g_game->getMonsters().size());
            return false;
        }
        if (g_game->getMonster(0).type() != TYPE_MONSTERV3)
        {
            LOGE("monsterV3: shooter missing after firing");
            return false;
        }

        // The search must reach the player's cell as a goal (the player is
        // position identity now, P0) instead of returning an empty path
        // (dragon stuck firing).
        resetWorld();
        CActor &v3b = spawn(tile, TYPE_MONSTERV3, 5, 5, AIM_DOWN);
        g_game->player().move(5, 8); // distance 3 < range
        g_game->manageMonsters(16); // in range: startPath follows one step
        if (!expectPos("monsterV3: paths toward the player cell", v3b, 5, 6))
            return false;
        g_game->manageMonsters(24); // (5,7), adjacent from here on
        g_game->manageMonsters(32);
        g_game->manageMonsters(40);
        // must halt adjacent: never step onto the player's cell
        if (!expectPos("monsterV3: halts before player cell", v3b, 5, 7) ||
            g_game->playerConst().pos() != Pos{5, 8})
        {
            LOGE("monsterV3: overran player cell from (%d,%d)", v3b.x(), v3b.y());
            return false;
        }
        // chokepoint: shadowActorMove itself refuses the player's cell
        // (also covers the out-of-range wander route, findNextDir target)
        if (g_game->shadowActorMove(v3b, AIM_DOWN) ||
            !expectPos("monsterV3: shadowActorMove refuses player cell", v3b, 5, 7) ||
            g_game->playerConst().pos() != Pos{5, 8})
        {
            LOGE("monsterV3: shadowActorMove entered the player cell");
            return false;
        }
        return true;
    }

    bool testGhost()
    {
        // Ghost gate (TYPE_GHOST): the ghost may enter the solid cell, a
        // MONSTERV3 with the AI_GHOST flag but not the type may not.
        resetWorld();
        CActor &ghost = spawn(TILES_GHOST, TYPE_GHOST, 5, 5, AIM_DOWN);
        CGame::getMap().set(5, 6, TILES_STOP);
        if (!ghost.canMove(AIM_DOWN))
        {
            LOGE("ghost: refuses entry into solid cell");
            return false;
        }

        resetWorld();
        const uint16_t plainV3 = tileOf(TYPE_MONSTERV3, 0, AI_GHOST);
        CActor &dragon = spawn(plainV3, TYPE_MONSTERV3, 5, 5, AIM_DOWN);
        CGame::getMap().set(5, 6, TILES_STOP);
        if (dragon.canMove(AIM_DOWN))
        {
            LOGE("ghost: MONSTERV3 with only the AI_GHOST flag entered solid cell");
            return false;
        }

        // water and deadly stay refused for the ghost
        resetWorld();
        CActor &ghost2 = spawn(TILES_GHOST, TYPE_GHOST, 5, 5, AIM_DOWN);
        CGame::getMap().set(5, 6, tileOf(TYPE_SWAMP));
        if (ghost2.canMove(AIM_DOWN))
        {
            LOGE("ghost: crosses water");
            return false;
        }

        // never steps onto a monster-occupied cell (occupancy is the actor
        // grid, P0)
        resetWorld();
        CActor &ghost3 = spawn(TILES_GHOST, TYPE_GHOST, 5, 5, AIM_DOWN);
        spawn(TILES_ZOMBIE, TYPE_MONSTERV3, 5, 6, AIM_UP);
        if (ghost3.canMove(AIM_DOWN))
        {
            LOGE("ghost: steps onto monster-occupied tile");
            return false;
        }

        // never steps onto an attr-stamped cell (its tile would be
        // overwritten by the logic owning the attr)
        resetWorld();
        CActor &ghost4 = spawn(TILES_GHOST, TYPE_GHOST, 5, 5, AIM_DOWN);
        CGame::getMap().setAttr(5, 6, ATTR_IDLE_MIN + 1);
        if (ghost4.canMove(AIM_DOWN))
        {
            LOGE("ghost: steps onto attr-stamped cell");
            return false;
        }

        // end-to-end: A* path leads the ghost straight through a
        // 1-tile-thick wall toward the player (TICKS_ALL passes speed 6)
        resetWorld();
        CActor &ghost5 = spawn(TILES_GHOST, TYPE_GHOST, 5, 5, AIM_DOWN);
        CGame::getMap().set(5, 6, TILES_STOP);
        g_game->player().move(5, 7); // distance 2 < range 7
        g_game->manageMonsters(TICKS_ALL);
        if (!expectPos("ghost: paths through wall", ghost5, 5, 6) ||
            CGame::getMap().at(5, 6) != TILES_STOP)
        {
            LOGE("ghost: did not phase into wall cell from (5,5) (tile 0x%.2x)",
                 CGame::getMap().at(5, 6));
            return false;
        }
        return true;
    }

    // docs/bugs/player-cell-occupancy-2026-12-05.md: the P0 identity
    // detach retired the TYPE_PLAYER stamp that kept hostile actors off
    // the player's cell. Pin both directions of the rule per type.
    bool testPlayerCellOccupancy()
    {
        struct Fixture
        {
            uint8_t type;
            uint16_t tile;
        };
        const Fixture fixtures[] = {
            {TYPE_MONSTER, tileOf(TYPE_MONSTER)},
            {TYPE_MONSTERV3, tileOf(TYPE_MONSTERV3)},
            {TYPE_DRONE, tileOf(TYPE_DRONE)},
            {TYPE_VAMPLANT, tileOf(TYPE_VAMPLANT)},
            {TYPE_GHOST, TILES_GHOST},
        };
        for (const auto &fx : fixtures)
        {
            // actor -> player: canMove refuses the player's cell for every
            // type except the goal-reachability pair (MONSTERV3/GHOST keep
            // it so the A* goal stays reachable; followPath/shadowActorMove
            // refuse the actual step).
            resetWorld();
            CActor &actor = spawn(fx.tile, fx.type, 5, 5, AIM_DOWN);
            g_game->player().move(5, 6);
            const bool goalType = fx.type == TYPE_MONSTERV3 || fx.type == TYPE_GHOST;
            if (actor.canMove(AIM_DOWN) != goalType)
            {
                LOGE("player-cell: type 0x%.2x canMove=%d; expecting %d",
                     fx.type, actor.canMove(AIM_DOWN), goalType);
                return false;
            }
            // commit chokepoint: shadowActorMove refuses the player's cell
            // for every type (crushers covered by the exception case below)
            if (g_game->shadowActorMove(actor, AIM_DOWN) || actor.pos() != Pos{5, 5})
            {
                LOGE("player-cell: type 0x%.2x shadowActorMove entered the player cell",
                     fx.type);
                return false;
            }
            // player -> actor: the grid occupancy refusal blocks the player
            resetWorld();
            spawn(fx.tile, fx.type, 6, 5, AIM_LEFT);
            g_game->player().move(5, 5);
            if (g_game->player().canMove(AIM_RIGHT) || g_game->move(AIM_RIGHT) ||
                g_game->playerConst().pos() != Pos{5, 5})
            {
                LOGE("player-cell: type 0x%.2x the player entered the occupied cell",
                     fx.type);
                return false;
            }
        }

        // handler semantics: a drone facing the player is blocked like a
        // wall and reverses (pre-P0 behavior), instead of stepping onto it
        resetWorld();
        CActor &drone = spawn(tileOf(TYPE_DRONE), TYPE_DRONE, 5, 5, AIM_RIGHT);
        g_game->player().move(6, 5);
        g_game->manageMonsters(TICKS_ALL); // blocked: flips aim, stays
        if (drone.pos() != Pos{5, 5} || drone.getAim() != AIM_LEFT)
        {
            LOGE("player-cell: drone at (%d,%d) aim %d; expecting (5,5) AIM_LEFT",
                 drone.x(), drone.y(), drone.getAim());
            return false;
        }
        g_game->manageMonsters(TICKS_ALL); // retreats the other way
        if (!expectPos("player-cell: drone reverses away from player", drone, 4, 5))
            return false;

        // designed exception: a crusher may still step onto the player
        resetWorld();
        CActor &crusher = spawn(TILES_BLANK, ATTR_CRUSHERV_MIN, 5, 5, AIM_UP);
        g_game->player().move(5, 4);
        g_game->manageMonsters(TICKS_ALL); // AUTOKILL + crush onto the cell
        return expectPos("player-cell: crusher keeps crushing", crusher, 5, 4);
    }

    // ---------------- AI_PATROL (docs/plans/ai-patrol-plan.md) ----------------

    // boxed fixture: walls on all four sides of (3,3). No patrol leg can
    // ever step and the wall-hug tail is boxed in too; the player sits at
    // (11,11), Euclidean-int distance 11 >= range 7 for both fixtures.
    void buildBoxedWorld()
    {
        resetWorld();
        CMap &map = CGame::getMap();
        const uint16_t wall = tileOf(TYPE_WALLS);
        map.set(3, 2, wall);
        map.set(3, 4, wall);
        map.set(2, 3, wall);
        map.set(4, 3, wall);
    }

    // the boxed fixture must park every monster on its spawn cell (all
    // four neighbours unwalkable: no patrol leg and no hug can ever step)
    const std::vector<std::pair<int, int>> &boxedGolden()
    {
        static const std::vector<std::pair<int, int>> golden(16, {3, 3});
        return golden;
    }

    // wall-hug fixture for the unflagged comparator: a wall moat on
    // column x=7 plus the wall pair (5,4)/(6,4) keep the walker inside
    // x <= 6, y >= 5. Every cell of that region sits at truncated-
    // Euclidean distance >= 7 from the player parked at (11, 0), so the
    // chase branch (AI_ASTAR bit, range 7) never hijacks the hug.
    void buildCorridorWorld()
    {
        resetWorld();
        CMap &map = CGame::getMap();
        const uint16_t wall = tileOf(TYPE_WALLS);
        map.set(5, 4, wall);
        map.set(6, 4, wall);
        for (int y = 0; y < MAP_SIZE; ++y)
            map.set(7, y, wall);
        g_game->player().move(11, 0);
    }

    // 16-entry hard-coded golden for the bbdragon walker in the corridor
    // fixture, recorded from the pre-change code (plan §5.1: the table IS
    // the pre-change behaviour, never produced by the new code).
    const std::vector<std::pair<int, int>> &corridorGolden()
    {
        // recorded from the pre-change code (supplement is inert for an
        // unflagged tile): a live 4-cycle wall-hug, not a pinned walker
        static const std::vector<std::pair<int, int>> golden = {
            {5, 7}, {4, 7}, {4, 8}, {5, 8}, {5, 7}, {4, 7}, {4, 8}, {5, 8}, {5, 7}, {4, 7}, {4, 8}, {5, 8}, {5, 7}, {4, 7}, {4, 8}, {5, 8}};
        return golden;
    }

    // drive `calls` active ticks (12*i passes the speed-4 bbdragon and
    // speed-6 zombie/ghost gates alike); record the position after each
    std::vector<std::pair<int, int>> recordWalk(CActor &actor, const int calls)
    {
        std::vector<std::pair<int, int>> seq;
        for (int i = 1; i <= calls; ++i)
        {
            g_game->manageMonsters(12 * i);
            seq.emplace_back(actor.x(), actor.y());
        }
        return seq;
    }

    bool logSeq(const char *what, const std::vector<std::pair<int, int>> &seq)
    {
        LOGE("%s: ", what);
        for (const auto &p : seq)
            LOGE("(%d,%d)", p.first, p.second);
        return false;
    }

    // §5.1 golden: unflagged MONSTERV3 on the corridor wall-hug fixture.
    // Hard-coded from the pre-change code; the supplement must not move
    // unflagged monsters. Fails loudly if the walker ever enters chase
    // range (that would mean the hug, not the fixture, broke the invariant).
    bool testPatrolFlaglessGolden()
    {
        buildCorridorWorld();
        const uint16_t tile = tileOf(TYPE_MONSTERV3, 0, AI_PATROL);
        if (getTileDef(tile).ai & AI_PATROL)
        {
            LOGE("patrol golden: tile 0x%.2x carries AI_PATROL", tile);
            return false;
        }
        CActor &monster = spawn(tile, TYPE_MONSTERV3, 5, 8, AIM_RIGHT);
        std::vector<std::pair<int, int>> seq;
        for (int i = 1; i <= 16; ++i)
        {
            g_game->manageMonsters(12 * i);
            if (monster.distance(g_game->player()) < 7)
            {
                LOGE("patrol golden: walker entered chase range at (%d,%d)",
                     monster.x(), monster.y());
                return false;
            }
            seq.emplace_back(monster.x(), monster.y());
        }
        if (seq != corridorGolden())
            return logSeq("patrol golden: unflagged monster drifted", seq);
        return true;
    }

    // §5.2 supplement-not-replace: on the boxed fixture every patrol leg
    // provably fails on its first step, so the AI_PATROL monster must
    // trace the flag-off sequence exactly (leg failure mutates nothing
    // observable; the wall-hug tail still runs as the fallback).
    bool testPatrolLegFailFallsBack()
    {
        buildBoxedWorld();
        CActor &zombie = spawn(TILES_ZOMBIE, TYPE_MONSTERV3, 3, 3, AIM_UP);
        const std::vector<std::pair<int, int>> seq = recordWalk(zombie, 16);
        if (seq != boxedGolden())
            return logSeq("patrol fallback: boxed AI_PATROL monster drifted", seq);
        return true;
    }

    // §5.3 patrol engages: open field, origin center; the patrol leg (not
    // the hug) drives movement, bounds hold, sequence differs from an
    // unflagged walker
    bool testPatrolEngages()
    {
        resetWorld();
        CActor &zombie = spawn(TILES_ZOMBIE, TYPE_MONSTERV3, 5, 5, AIM_UP);
        const std::vector<std::pair<int, int>> seq =
            recordWalk(zombie, 4 * PATROL_LEG_TICKS);

        std::vector<std::pair<int, int>> distinct;
        for (const auto &p : seq)
        {
            if (std::max(std::abs(p.first - 5), std::abs(p.second - 5)) > PATROL_RADIUS + 2)
            {
                LOGE("patrol engages: (%d,%d) beyond radius %d from origin",
                     p.first, p.second, PATROL_RADIUS + 2);
                return false;
            }
            if (std::find(distinct.begin(), distinct.end(), p) == distinct.end())
                distinct.push_back(p);
        }
        if (distinct.size() <= 3)
        {
            LOGE("patrol engages: only %zu distinct positions", distinct.size());
            return false;
        }

        resetWorld();
        CActor &ghost = spawn(TILES_GHOST, TYPE_GHOST, 5, 5, AIM_UP);
        if (getTileDef(TILES_GHOST).ai & AI_PATROL)
        {
            LOGE("patrol engages: TILES_GHOST unexpectedly carries AI_PATROL");
            return false;
        }
        const std::vector<std::pair<int, int>> hug =
            recordWalk(ghost, 4 * PATROL_LEG_TICKS);
        if (seq == hug)
            return logSeq("patrol engages: patrol sequence equals the wall-hug", seq);
        return true;
    }

    // §5.4 edge origin / bounds safety: origin (0,0) boxed in a corner,
    // posts clamp; 300 active ticks: no crash, always in bounds, the
    // player's stamped tile is never entered
    bool testPatrolEdgeOrigin()
    {
        resetWorld();
        CMap &map = CGame::getMap();
        const uint16_t wall = tileOf(TYPE_WALLS);
        map.set(1, 0, wall);
        map.set(0, 1, wall);
        map.set(1, 1, wall);
        g_game->player().move(11, 11); // player far corner (P0: position)
        CActor &zombie = spawn(TILES_ZOMBIE, TYPE_MONSTERV3, 0, 0, AIM_RIGHT);
        for (int i = 1; i <= 300; ++i)
        {
            g_game->manageMonsters(12 * i);
            if (zombie.x() < 0 || zombie.x() >= MAP_SIZE ||
                zombie.y() < 0 || zombie.y() >= MAP_SIZE)
            {
                LOGE("patrol edge: monster left the map at (%d,%d)",
                     zombie.x(), zombie.y());
                return false;
            }
            if (zombie.pos() == Pos{11, 11})
            {
                LOGE("patrol edge: monster entered the player cell");
                return false;
            }
        }
        if (g_game->playerConst().pos() != Pos{11, 11})
        {
            LOGE("patrol edge: player displaced");
            return false;
        }
        return true;
    }

    // §5.5 determinism: pure function of tick + origin, no RNG to seed
    bool testPatrolDeterminism()
    {
        resetWorld();
        CActor &zombie = spawn(TILES_ZOMBIE, TYPE_MONSTERV3, 5, 5, AIM_UP);
        const std::vector<std::pair<int, int>> first = recordWalk(zombie, 24);

        resetWorld();
        CActor &zombie2 = spawn(TILES_ZOMBIE, TYPE_MONSTERV3, 5, 5, AIM_UP);
        const std::vector<std::pair<int, int>> second = recordWalk(zombie2, 24);

        if (first != second)
            return logSeq("patrol determinism: sequences differ", second);
        return true;
    }

    // P0 identity invariant: identity lives in the actor (tileID constant
    // from spawn) and the map cell under a live actor stays plain ground.
    bool testIdentityFollowsStamp()
    {
        resetWorld();
        spawn(TILES_ZOMBIE, TYPE_MONSTERV3, 5, 5, AIM_UP);
        for (int i = 0; i < 12; ++i)
            g_game->manageMonsters(TICKS_ALL);
        for (const auto &m : g_game->getMonsters())
        {
            if (m.tileID() != TILES_ZOMBIE ||
                CGame::getMap().at(m.x(), m.y()) != TILES_BLANK)
            {
                LOGE("identity: type 0x%.2x tileID 0x%.2x ground 0x%.2x at (%d,%d)",
                     m.type(), m.tileID(), CGame::getMap().at(m.x(), m.y()), m.x(), m.y());
                return false;
            }
        }
        return !g_game->getMonsters().empty();
    }

    bool testVamPlant()
    {
        // propagates into adjacent swamp tile
        resetWorld();
        const uint16_t plantTile = tileOf(TYPE_VAMPLANT);
        spawn(plantTile, TYPE_VAMPLANT, 5, 5, AIM_DOWN);
        CGame::getMap().set(5, 4, tileOf(TYPE_SWAMP)); // g_dirs scans AIM_UP first
        g_game->manageMonsters(TICKS_ALL);
        if (g_game->getMonsters().size() != 2 ||
            CGame::getMap().at(5, 4) != TILES_BLANK) // ground cleared for the plant (P0)
        {
            LOGE("vamplant: swamp not seeded (count %zu ground 0x%.2x)",
                 g_game->getMonsters().size(), CGame::getMap().at(5, 4));
            return false;
        }
        const int j = g_game->findMonsterAt(5, 4);
        if (j == CGame::INVALID || g_game->getMonster(j).type() != TYPE_VAMPLANT ||
            g_game->getMonster(j).tileID() != TILES_VAMPLANT)
        {
            LOGE("vamplant: seeded plant missing from grid");
            return false;
        }

        // converts an adjacent monster into a plant
        resetWorld();
        spawn(plantTile, TYPE_VAMPLANT, 5, 5, AIM_DOWN);
        CActor &monster = spawn(tileOf(TYPE_MONSTER, 2, AI_STICKY), TYPE_MONSTER, 5, 6, AIM_UP);
        g_game->manageMonsters(TICKS_ALL);
        if (monster.type() != TYPE_VAMPLANT || monster.tileID() != TILES_VAMPLANT)
        {
            LOGE("vamplant: monster not converted (type 0x%.2x tile 0x%.2x)",
                 monster.type(), monster.tileID());
            return false;
        }
        return true;
    }

    bool testEggHatch()
    {
        resetWorld();
        const uint16_t eggTile = tileOf(TYPE_EGG);
        const uint16_t hatchTile = getTileDef(eggTile).bullet;
        if (!hatchTile)
        {
            LOGE("egg: tile 0x%.2x has no hatchling tile", eggTile);
            return false;
        }
        CActor &egg = spawn(eggTile, TYPE_EGG, 5, 5, AIM_UP);

        for (int i = 0; i < ANIMZ_EGG_HATCH_LEN - 1; ++i)
            g_game->manageMonsters(TICKS_ALL);
        if (egg.type() != TYPE_EGG)
        {
            LOGE("egg: hatched before frame %d", ANIMZ_EGG_HATCH_LEN);
            return false;
        }

        g_game->manageMonsters(TICKS_ALL); // final frame: hatch
        if (g_game->getMonsters().size() != 1 ||
            egg.type() != getTileDef(hatchTile).type ||
            CGame::getMap().at(5, 5) != TILES_EGG_CRACKED || // shell becomes ground (P0)
            egg.tileID() != hatchTile || // identity follows the hatchling (P0)
            egg.getPU() != TILES_EGG_CRACKED)
        {
            LOGE("egg: hatch did not swap actor/map (0x%.2x / 0x%.2x)",
                 egg.type(), CGame::getMap().at(5, 5));
            return false;
        }
        return true;
    }

    bool testBullet()
    {
        // advances on open ground
        resetWorld();
        const uint16_t ballTile = tileOf(TYPE_FIREBALL);
        CActor &ball = spawn(ballTile, TYPE_FIREBALL, 5, 5, AIM_RIGHT);
        g_game->manageMonsters(TICKS_ALL);
        if (!expectPos("bullet: advances", ball, 6, 5))
            return false;

        // dies in front of a monster tile; the monster itself survives
        // (blastRadius, not bullets, is what deletes mob monsters)
        resetWorld();
        spawn(ballTile, TYPE_FIREBALL, 5, 5, AIM_RIGHT);
        spawn(tileOf(TYPE_MONSTER, 2, AI_STICKY), TYPE_MONSTER, 6, 5, AIM_UP);
        g_game->manageMonsters(TICKS_ALL);
        if (g_game->getMonsters().size() != 1 ||
            g_game->getMonsters().front().type() != TYPE_MONSTER)
        {
            LOGE("bullet vs monster: survivors %zu", g_game->getMonsters().size());
            return false;
        }

        // blocked by a boulder tile with no actor: dies, tile restored
        resetWorld();
        spawn(ballTile, TYPE_FIREBALL, 5, 5, AIM_RIGHT);
        CGame::getMap().set(6, 5, tileOf(TYPE_BOULDER));
        g_game->manageMonsters(TICKS_ALL);
        if (!g_game->getMonsters().empty() || CGame::getMap().at(5, 5) != TILES_BLANK)
        {
            LOGE("bullet vs boulder: not cleaned up");
            return false;
        }

        // range expiry: algo set and TTL exhausted -> dies even on open ground
        resetWorld();
        CActor &ball4 = spawn(ballTile, TYPE_FIREBALL, 5, 5, AIM_RIGHT);
        ball4.setAlgo(BossData::Path::ASTAR);
        ball4.setTTL(0);
        g_game->manageMonsters(TICKS_ALL);
        if (!g_game->getMonsters().empty() || CGame::getMap().at(6, 5) != TILES_BLANK)
        {
            LOGE("bullet ttl: not cleaned up");
            return false;
        }
        return true;
    }

    bool testBulletLOSTrack()
    {
        // harpy-style bullet: LOS algo, must home in on the player's cell.
        // The player's identity is their position (P0); like the MONSTERV3
        // goal fix, canMove must admit it or LineOfSight rejects the whole
        // path and the bolt stands still until its TTL expires.
        // On contact it must detonate (damage the player), not idle.
        resetWorld();
        g_game->addHealth(100); // health boots at 0; make the hit observable
        // blank test map has no diamonds/goal boss -> level "completed" ->
        // the addHealth above latched S_CLOSURE, which no-ops damage
        g_game->stats().set(S_CLOSURE, 0);
        const int base = g_game->health();
        g_game->player().move(8, 5);
        const uint16_t boltTile = tileOf(TYPE_LIGHTNING_BOLT);
        CActor &bolt = spawn(boltTile, TYPE_LIGHTNING_BOLT, 5, 5, AIM_RIGHT);
        bolt.startPath(g_game->player().pos(), BossData::LOS, 20);

        g_game->manageMonsters(4); // speed-4 gate: 1st active tick -> (7,5)
        if (!expectPos("bullet LOS: homes in, stops at player edge", bolt, 7, 5))
            return false;

        // next active tick: contact detonation, while TTL is still 18
        g_game->manageMonsters(8);
        if (!g_game->getMonsters().empty())
        {
            LOGE("bullet LOS: not detonated on player contact (ttl still running)");
            return false;
        }
        if (g_game->health() >= base)
        {
            LOGE("bullet LOS: player health %d unchanged from %d", g_game->health(), base);
            return false;
        }
        if (g_game->playerConst().pos() != Pos{8, 5})
        {
            LOGE("bullet LOS: entered the player cell");
            return false;
        }

        // straight-shot bolt (no path algo) must likewise burst against the
        // player instead of entering the cell or idling
        spawn(boltTile, TYPE_LIGHTNING_BOLT, 5, 5, AIM_RIGHT);
        for (uint32_t t = 1; t <= 5; ++t)
            g_game->manageMonsters(t * 4);
        if (!g_game->getMonsters().empty())
        {
            LOGE("bullet straight: not detonated on player contact");
            return false;
        }
        if (g_game->playerConst().pos() != Pos{8, 5})
        {
            LOGE("bullet straight: entered the player cell");
            return false;
        }
        return true;
    }

    bool testBarrelBlast()
    {
        resetWorld();
        CActor &barrel = spawn(tileOf(TYPE_BARREL), TYPE_BARREL, 5, 5, AIM_UP);
        barrel.setTTL(1); // explodes on this next active tick
        const uint16_t monsterTile = tileOf(TYPE_MONSTER, 2, AI_STICKY);
        spawn(monsterTile, TYPE_MONSTER, 5, 3, AIM_UP); // blast offset (0,-2)
        spawn(monsterTile, TYPE_MONSTER, 6, 5, AIM_UP); // blast offset (1,0)
        spawn(monsterTile, TYPE_MONSTER, 8, 5, AIM_UP); // offset (3,0): outside radius 2

        g_game->manageMonsters(TICKS_ALL);
        if (g_game->getMonsters().size() != 1)
        {
            LOGE("barrel blast: survivors %zu; expecting 1", g_game->getMonsters().size());
            return false;
        }
        if (CGame::getMap().at(5, 5) != TILES_BARREL2EX || g_game->getFx().empty())
        {
            LOGE("barrel blast: tile 0x%.2x, %zu fx",
                 CGame::getMap().at(5, 5), g_game->getFx().size());
            return false;
        }
        return true;
    }

    bool testBarrelFuse()
    {
        resetWorld();
        spawn(tileOf(TYPE_BARREL), TYPE_BARREL, 6, 5, AIM_UP);
        spawn(tileOf(TYPE_ICECUBE), TYPE_ICECUBE, 6, 6, AIM_NONE); // static blast victim
        spawn(tileOf(TYPE_FIREBALL), TYPE_FIREBALL, 4, 5, AIM_RIGHT);

        g_game->manageMonsters(TICKS_ALL); // bullet advances to (5,5)
        const int b0 = g_game->findMonsterAt(6, 5);
        if (b0 == CGame::INVALID || g_game->getMonster(b0).getTTL() != CActor::NoTTL)
        {
            LOGE("barrel fuse: armed before the bullet arrived");
            return false;
        }

        g_game->manageMonsters(TICKS_ALL); // bullet dies on the barrel -> fuse lit
        if (g_game->getMonsters().size() != 2)
        {
            LOGE("barrel fuse: bullet not consumed (count %zu)", g_game->getMonsters().size());
            return false;
        }
        const int b1 = g_game->findMonsterAt(6, 5);
        if (b1 == CGame::INVALID || g_game->getMonster(b1).getTTL() != BARREL_TTL)
        {
            LOGE("barrel fuse: ttl %d; expecting %d",
                 b1 == CGame::INVALID ? -999 : g_game->getMonster(b1).getTTL(), BARREL_TTL);
            return false;
        }

        for (int i = 0; i < BARREL_TTL - 1; ++i) // burn down to ttl 1
            g_game->manageMonsters(TICKS_ALL);

        g_game->manageMonsters(TICKS_ALL); // ttl reaches 0: explodes

        if (!g_game->getMonsters().empty() ||
            CGame::getMap().at(6, 5) != TILES_BARREL2EX ||
            CGame::getMap().at(6, 6) != TILES_BLANK)
        {
            LOGE("barrel fuse: explosion cleanup (count %zu tiles 0x%.2x/0x%.2x)",
                 g_game->getMonsters().size(), CGame::getMap().at(6, 5), CGame::getMap().at(6, 6));
            return false;
        }
        // screen flash must survive a paint-skipped tick (24Hz tick vs 12Hz
        // paint, main.cpp g_paintToggle): value <2 dies in decTimers() unseen
        if (g_game->stats().get(S_FLASH) < 2)
        {
            LOGE("barrel fuse: S_FLASH %d; expecting >= 2", g_game->stats().get(S_FLASH));
            return false;
        }
        return true;
    }

    // ---------------- bomb: pickup lifecycle (Phase 1) ----------------

    // docs/plans/new_feature_bomb.md R9-R16 + gate ruling (2026-12-22):
    // stepping on TILES_BOMB below the cap banks it (S_BOMB up, cell
    // blanked, ground-restore respawn queued when the cell attr is part of
    // the ATTR_RESPAWN band); at cap the cell denies entry locked-door
    // style; the queued bomb respawns as a TILE (not an actor); a cell
    // outside the band is consumed for good; death resets the counter.
    bool testBombPickup()
    {
        resetWorld();
        CMap &map = CGame::getMap();
        map.set(10, 11, TILES_BOMB); // cell left of the parked player (11,11)
        // gate ruling 2026-12-22: the cell attr sits in the ATTR_RESPAWN
        // band, so the consume queues the R16 ground-restore
        map.setAttr(10, 11, ATTR_RESPAWN_MIN);

        // R10: step on the tile -> counter up, ground blanked
        if (!g_game->move(AIM_LEFT) ||
            g_game->playerConst().pos() != Pos{10, 11} ||
            g_game->stats().get(S_BOMB) != 1 || map.at(10, 11) != TILES_BLANK)
        {
            LOGE("bomb pickup: pos (%d,%d) S_BOMB %d tile 0x%.2x",
                 g_game->playerConst().x(), g_game->playerConst().y(),
                 g_game->stats().get(S_BOMB), map.at(10, 11));
            return false;
        }
        // Phase 3: the pickup cell sparkles -- consume() is the last fx
        // spawner of a successful move, so back() is the pickup cue
        if (g_game->getFx().empty() || g_game->getFx().back().effectID != FX_SFX_SPARKLE)
        {
            LOGE("bomb pickup: fx %zu, back %d; expecting FX_SFX_SPARKLE",
                 g_game->getFx().size(),
                 g_game->getFx().empty() ? -1 : static_cast<int>(g_game->getFx().back().effectID));
            return false;
        }

        // R16: the pickup respawns as a tile -- the player must leave the
        // cell first (the free-cell gating holds the restore while the
        // player stands on it)
        g_game->move(AIM_RIGHT);
        for (int i = 0; i < RESPAWN_DELAY; ++i) // burn the initial delay
            g_game->manageSpawns(TICKS_ALL);
        if (map.at(10, 11) != TILES_BLANK)
        {
            LOGE("bomb respawn: tile returned before the delay elapsed");
            return false;
        }
        g_game->manageSpawns(TICKS_ALL); // delay reached 0: ground restored
        if (map.at(10, 11) != TILES_BOMB || !g_game->getMonsters().empty())
        {
            LOGE("bomb respawn: tile 0x%.2x, %zu actors; expecting TILES_BOMB and none",
                 map.at(10, 11), g_game->getMonsters().size());
            return false;
        }

        // R9: at cap the cell denies entry -- no move (player stays at
        // (11,11)), tile stays, counter stays, bump feedback fires like the
        // locked-door pattern
        g_game->stats().set(S_BOMB, BOMB_CAP);
        if (g_game->move(AIM_LEFT) ||
            g_game->playerConst().pos() != Pos{11, 11} ||
            map.at(10, 11) != TILES_BOMB || g_game->stats().get(S_BOMB) != BOMB_CAP ||
            g_game->stats().get(S_BUMP_TIMER) == 0)
        {
            LOGE("bomb cap: pos (%d,%d) tile 0x%.2x S_BOMB %d bump %d",
                 g_game->playerConst().x(), g_game->playerConst().y(),
                 map.at(10, 11), g_game->stats().get(S_BOMB),
                 g_game->stats().get(S_BUMP_TIMER));
            return false;
        }

        // gate ruling 2026-12-22: a cell OUTSIDE the ATTR_RESPAWN band (the
        // default attr 0) is consumed for good -- no ground-restore queues,
        // so the tile never returns however long the delay burns
        g_game->stats().set(S_BOMB, 0); // below the cap again: entry allowed
        map.set(11, 10, TILES_BOMB);    // attr left at 0 (cell above the player)
        if (!g_game->move(AIM_UP) || g_game->stats().get(S_BOMB) != 1 ||
            map.at(11, 10) != TILES_BLANK)
        {
            LOGE("bomb gate: pickup failed pos (%d,%d) S_BOMB %d tile 0x%.2x",
                 g_game->playerConst().x(), g_game->playerConst().y(),
                 g_game->stats().get(S_BOMB), map.at(11, 10));
            return false;
        }
        g_game->move(AIM_DOWN); // leave the cell free
        for (int i = 0; i < RESPAWN_DELAY + 2; ++i)
            g_game->manageSpawns(TICKS_ALL);
        if (map.at(11, 10) != TILES_BLANK)
        {
            LOGE("bomb gate: out-of-band cell restored (0x%.2x)", map.at(11, 10));
            return false;
        }

        // R12: death resets the counter (restartLevel routes through
        // resetStatsUponDeath)
        g_game->restartLevel();
        if (g_game->stats().get(S_BOMB) != 0)
        {
            LOGE("bomb death reset: S_BOMB %d; expecting 0", g_game->stats().get(S_BOMB));
            return false;
        }
        return true;
    }

    // ---------------- bomb: throw + detonation (Phase 2) ----------------

    // docs/plans/new_feature_bomb.md R10/R11/R14/R17 + fuse-retiming ruling
    // (2026-12-21): a throw slides the bomb tile-by-tile up to
    // ID_BOMB_THROW_RANGE (canMove probe); the fuse cue only starts at
    // touchdown (the TTL re-arms there); a throw that cannot step refuses
    // WITHOUT consuming the counter.
    bool testBombThrow()
    {
        resetWorld();
        CMap &map = CGame::getMap();
        g_game->stats().set(S_BOMB, 3);

        // R10 + slide ruling: open lane left -> born at the thrower's
        // cell (11,11), counter decrements, the actor is born with the full
        // TTL flight clock (aim = dir, identity travels with the actor per
        // P0); the fuse cue stays DARK until touchdown (fuse-retiming
        // ruling) and the landing cell stays plain ground (no residue tile)
        g_game->throwBomb(AIM_LEFT);
        if (g_game->stats().get(S_BOMB) != 2 || g_game->getMonsters().size() != 1)
        {
            LOGE("bomb throw: S_BOMB %d, %zu actor(s); expecting 2 and 1",
                 g_game->stats().get(S_BOMB), g_game->getMonsters().size());
            return false;
        }
        const int land = 11 - BOMB_RANGE;
        const int born = g_game->findMonsterAt(11, 11);
        if (born == CGame::INVALID ||
            g_game->getMonster(born).getTTL() != BOMB_FUSE ||
            g_game->getMonster(born).getAim() != AIM_LEFT ||
            g_game->getMonster(born).tileID() != TILES_BOMB ||
            map.at(land, 11) != TILES_BLANK ||
            !g_game->getFx().empty()) // fuse-retiming: no cue before touchdown
        {
            LOGE("bomb throw: birth idx %d ttl %d landing tile 0x%.2x fx %zu",
                 born,
                 born == CGame::INVALID ? -999 : g_game->getMonster(born).getTTL(),
                 map.at(land, 11), g_game->getFx().size());
            return false;
        }

        // flight: commits at elapsed 0/3/6/9 (BOMB_FLIGHT ticks per tile);
        // after (BOMB_RANGE-1)*BOMB_FLIGHT dispatches it sits mid-flight at
        // (8,11), aim still set, and the fuse cue is STILL dark
        for (int i = 0; i < (BOMB_RANGE - 1) * BOMB_FLIGHT; ++i)
            g_game->manageMonsters(TICKS_ALL);
        const int mid = g_game->findMonsterAt(land + 1, 11);
        if (mid == CGame::INVALID ||
            g_game->getMonster(mid).getAim() != AIM_LEFT || !g_game->getFx().empty())
        {
            LOGE("bomb throw: mid-flight (%d,11) idx %d aim %d fx %zu",
                 land + 1, mid,
                 mid == CGame::INVALID ? -999 : static_cast<int>(g_game->getMonster(mid).getAim()),
                 g_game->getFx().size());
            return false;
        }

        // the (BOMB_RANGE-1)*BOMB_FLIGHT+1-th dispatch commits the final
        // range tile: touchdown at (7,11), aim cleared, the TTL re-armed to
        // full (one tick burned by the same dispatch -> BOMB_FUSE - 1) and
        // the fuse cue lit AT the landing cell
        g_game->manageMonsters(TICKS_ALL);
        const int at = g_game->findMonsterAt(land, 11);
        if (at == CGame::INVALID ||
            g_game->getMonster(at).getAim() != AIM_NONE ||
            g_game->getMonster(at).getTTL() != BOMB_FUSE - 1 ||
            g_game->getFx().empty() ||
            g_game->getFx().back().effectID != FX_BOMB_FUSE_LIT)
        {
            LOGE("bomb throw: landing (%d,11) idx %d aim %d ttl %d fx %zu",
                 land, at,
                 at == CGame::INVALID ? -999
                                      : static_cast<int>(g_game->getMonster(at).getAim()),
                 at == CGame::INVALID ? -1 : g_game->getMonster(at).getTTL(),
                 g_game->getFx().size());
            return false;
        }

        // R17: adjacent obstacle -> zero steps -> refuse, counter NOT
        // consumed (the static icecube blocks the lane)
        spawn(tileOf(TYPE_ICECUBE), TYPE_ICECUBE, 10, 11, AIM_NONE);
        g_game->throwBomb(AIM_LEFT);
        if (g_game->stats().get(S_BOMB) != 2 || g_game->getMonsters().size() != 2)
        {
            LOGE("bomb throw refusal: S_BOMB %d, %zu actor(s); expecting 2 and 2",
                 g_game->stats().get(S_BOMB), g_game->getMonsters().size());
            return false;
        }

        // counter 0 -> refuse even on an open lane
        g_game->getMonsters().clear();
        g_game->rebuildMonsterGrid();
        g_game->stats().set(S_BOMB, 0);
        g_game->throwBomb(AIM_UP);
        if (g_game->getMonsters().size() != 0)
        {
            LOGE("bomb throw at 0: %zu actor(s); expecting none", g_game->getMonsters().size());
            return false;
        }

        // a wild TILES_BOMB (TYPE_PICKUP ground) blocks the probe: refuse,
        // tile untouched
        map.set(10, 11, TILES_BOMB);
        g_game->stats().set(S_BOMB, 1);
        g_game->throwBomb(AIM_LEFT);
        if (g_game->getMonsters().size() != 0 ||
            g_game->stats().get(S_BOMB) != 1 || map.at(10, 11) != TILES_BOMB)
        {
            LOGE("bomb throw wild block: %zu actor(s) S_BOMB %d tile 0x%.2x",
                 g_game->getMonsters().size(), g_game->stats().get(S_BOMB), map.at(10, 11));
            return false;
        }
        return true;
    }

    // R11/R14 (fuse-retiming ruling): the fuse re-arms at touchdown, so the
    // cue + detonation run from the landing -- the fuse expires exactly
    // ID_BOMB_FUSE_TICKS dispatches AFTER touchdown -> explosion cues
    // (flash + shake), no residue tile, actor removed
    bool testBombFuse()
    {
        resetWorld();
        CMap &map = CGame::getMap();
        g_game->stats().set(S_BOMB, 1);
        g_game->throwBomb(AIM_LEFT); // touchdown at (7,11) after (BOMB_RANGE-1)*BOMB_FLIGHT+1 dispatches

        // burn down to ttl 1: the flight dispatches + the re-armed fuse
        // minus the same-dispatch tick
        for (int i = 0; i < (BOMB_RANGE - 1) * BOMB_FLIGHT + BOMB_FUSE - 1; ++i)
            g_game->manageMonsters(TICKS_ALL);
        if (g_game->getMonsters().size() != 1)
        {
            LOGE("bomb fuse: detonated early (%zu actor(s))", g_game->getMonsters().size());
            return false;
        }

        g_game->manageMonsters(TICKS_ALL); // ttl reaches 0: explodes

        if (!g_game->getMonsters().empty() || map.at(7, 11) != TILES_BLANK)
        {
            LOGE("bomb fuse: cleanup (count %zu tile 0x%.2x); expecting none + blank ground",
                 g_game->getMonsters().size(), map.at(7, 11));
            return false;
        }
        // flash/shake mirror handleBarrel's blast budget (S_FLASH must
        // survive a paint-skipped tick: value <2 dies in decTimers unseen)
        if (g_game->getFx().empty() || g_game->stats().get(S_FLASH) < 2 ||
            g_game->stats().get(S_SHAKE_TIMER) != 4 || g_game->stats().get(S_SHAKE_MAGNITUDE) != 2)
        {
            LOGE("bomb fuse: cues (fx %zu flash %d shake %d/%d)",
                 g_game->getFx().size(), g_game->stats().get(S_FLASH),
                 g_game->stats().get(S_SHAKE_TIMER), g_game->stats().get(S_SHAKE_MAGNITUDE));
            return false;
        }
        return true;
    }

    // R3/R5/R18: the landing-cell blast deals full ID_BOMB_DAMAGE (-20) to
    // the player one tile away (center-inclusive splash), kills the mob,
    // melts the icecube, chain-lights the barrel (fuseBarrel) and chain-arms
    // a wild TILES_BOMB tile (tile removed, armed entity at the cell with the
    // full TTL -- flushed after the dispatch loop, not ticked that same tick)
    bool testBombBlast()
    {
        resetWorld();
        CMap &map = CGame::getMap();
        g_game->addHealth(100); // health boots at 0; make the hit observable
        // blank test map has no diamonds/goal boss -> level "completed" ->
        // the addHealth above latched S_CLOSURE, which no-ops damage
        // (same latch testBulletLOSTrack clears)
        g_game->stats().set(S_CLOSURE, 0);
        const int base = g_game->health();
        g_game->stats().set(S_BOMB, 1);

        // lane blocker at (9,11): the throw lands 1 step away at (10,11),
        // putting the player at (11,11) inside the splash (manhattan 1 ->
        // full damage). Victims: melt (9,11), mob kill (10,9), barrel chain
        // (8,11), wild-tile arm (11,9) -- all within radius 2 of (10,11);
        // (11,9) also stays OUTSIDE the later barrel blast box around
        // (8,11) (x offset 3 > 2), so the survivor count stays clean
        spawn(tileOf(TYPE_ICECUBE), TYPE_ICECUBE, 9, 11, AIM_NONE);
        spawn(tileOf(TYPE_VAMPLANT), TYPE_VAMPLANT, 10, 9, AIM_NONE);
        spawn(tileOf(TYPE_BARREL), TYPE_BARREL, 8, 11, AIM_UP);
        map.set(11, 9, TILES_BOMB);
        g_game->throwBomb(AIM_LEFT);

        // blocked touchdown at elapsed BOMB_FLIGHT (the icecube at (9,11)
        // refuses the next commit): the fuse re-arms there, so the boom
        // lands BOMB_FLIGHT + BOMB_FUSE dispatches in (the 69th: ttl 0)
        for (int i = 0; i < BOMB_FLIGHT + BOMB_FUSE; ++i)
            g_game->manageMonsters(TICKS_ALL);

        // R3: full ID_BOMB_DAMAGE at manhattan 1 (falloff: distance =
        // manhattan/2 == 0 -> undivided damage)
        if (g_game->health() != base - 20)
        {
            LOGE("bomb blast: health %d; expecting %d (base %d)",
                 g_game->health(), base - 20, base);
            return false;
        }
        // R18: wild tile chain-arm -- cell cleared, entity born armed with
        // the FULL TTL (flushed after the loop: not decremented same tick)
        const int wild = g_game->findMonsterAt(11, 9);
        if (map.at(11, 9) != TILES_BLANK || wild == CGame::INVALID ||
            g_game->getMonster(wild).getTTL() != BOMB_FUSE)
        {
            LOGE("bomb blast: wild arm tile 0x%.2x idx %d ttl %d",
                 map.at(11, 9), wild,
                 wild == CGame::INVALID ? -999 : g_game->getMonster(wild).getTTL());
            return false;
        }
        // barrel chain-lit by the blast (fuseBarrel). The victims were spawned
        // before the throw, so the barrel (index 2) dispatched BEFORE the bomb
        // (index 3) on the boom tick: lit but not yet decremented -> full
        // BARREL_TTL (a reordered spawn would shift this by one tick)
        const int lit = g_game->findMonsterAt(8, 11);
        if (lit == CGame::INVALID || g_game->getMonster(lit).getTTL() != BARREL_TTL)
        {
            LOGE("bomb blast: barrel ttl %d; expecting %d",
                 lit == CGame::INVALID ? -999 : g_game->getMonster(lit).getTTL(), BARREL_TTL);
            return false;
        }
        // survivors: the lit barrel + the chain-armed bomb only (mob killed,
        // icecube melted)
        if (g_game->getMonsters().size() != 2)
        {
            LOGE("bomb blast: survivors %zu; expecting 2 (barrel + chain-armed bomb)",
                 g_game->getMonsters().size());
            return false;
        }

        // burn the lit barrel down: ttl 20 reaches 0 on the BARREL_TTL-th
        // extra dispatch, leaving its residue; its blast (radius 2 around
        // (8,11)) cannot reach the chain-armed bomb at (11,9) (x offset 3)
        for (int i = 0; i < BARREL_TTL; ++i)
            g_game->manageMonsters(TICKS_ALL);
        const int survivor = g_game->findMonsterAt(11, 9);
        if (map.at(8, 11) != TILES_BARREL2EX || g_game->getMonsters().size() != 1 ||
            survivor == CGame::INVALID)
        {
            LOGE("bomb blast: barrel residue 0x%.2x, %zu survivor(s), wild idx %d",
                 map.at(8, 11), g_game->getMonsters().size(), survivor);
            return false;
        }
        return true;
    }

    // R18b (Phase 3) + gate ruling (2026-12-22): a chain-armed cell queues
    // the R16 ground-restore respawn too (its attr is part of the
    // ATTR_RESPAWN band) -- the free-cell gating holds it (delay paused)
    // while the armed entity occupies the cell, so the tile returns only
    // after the chain bomb's explosion
    bool testBombChainRespawn()
    {
        resetWorld();
        CMap &map = CGame::getMap();
        g_game->addHealth(100); // health boots at 0; the first blast must not kill
        // blank test map has no diamonds/goal boss -> level "completed" ->
        // the addHealth above latched S_CLOSURE, which no-ops damage
        g_game->stats().set(S_CLOSURE, 0);
        g_game->stats().set(S_BOMB, 1);

        // wild tile at (8,11): the LEFT throw steps (10,11), (9,11) and is
        // refused by the TYPE_PICKUP ground at (8,11) -> lands at (9,11);
        // its blast box (radius 2) chain-arms (8,11) (offset 1). The parked
        // player (11,11) sits at offset 2 of the FIRST blast (full damage,
        // survives) but outside the chain blast box around (8,11) (offset 3)
        map.set(8, 11, TILES_BOMB);
        map.setAttr(8, 11, ATTR_RESPAWN_MIN); // gate ruling: in band, the restore queues
        g_game->throwBomb(AIM_LEFT);
        // flight: commits at elapsed 0 (10,11) and 3 (9,11); elapsed 6 is
        // refused by the TYPE_PICKUP ground at (8,11) -> touchdown at (9,11),
        // 2*BOMB_FLIGHT+1 dispatches in, the fuse re-armed there (cue lit)
        for (int i = 0; i < 2 * BOMB_FLIGHT + 1; ++i)
            g_game->manageMonsters(TICKS_ALL);
        if (g_game->findMonsterAt(9, 11) == CGame::INVALID)
        {
            LOGE("bomb chain: throw did not land at (9,11)");
            return false;
        }

        // the re-armed fuse burns from the touchdown: BOMB_FUSE - 1 more
        // dispatches -> the first bomb booms on dispatch 72 total
        for (int i = 0; i < BOMB_FUSE - 1; ++i)
            g_game->manageMonsters(TICKS_ALL);
        const int armed = g_game->findMonsterAt(8, 11);
        if (map.at(8, 11) != TILES_BLANK || armed == CGame::INVALID ||
            g_game->getMonster(armed).getTTL() != BOMB_FUSE)
        {
            LOGE("bomb chain: arm (tile 0x%.2x idx %d ttl %d)", map.at(8, 11), armed,
                 armed == CGame::INVALID ? -999 : g_game->getMonster(armed).getTTL());
            return false;
        }

        // the chain-armed bomb displays the lit fuse animation from birth:
        // the boom dispatch spawns the cue at the arm cell (8,11)
        // (maintainer, 2026-12-21). Scan, not .back(): the player splash at
        // the thrower's cell (11,11) appends its hurt-ring fx (addHealth,
        // game.cpp) later in the same dispatch
        bool cue = false;
        for (const fx_t &f : g_game->getFx())
        {
            if (f.effectID == FX_BOMB_FUSE_LIT && f.ox == 8 && f.oy == 11)
                cue = true;
        }
        if (!cue)
        {
            LOGE("bomb chain: no FX_BOMB_FUSE_LIT cue at (8,11) among %zu fx after the boom",
                 g_game->getFx().size());
            return false;
        }

        // R18b gating: the queued ground-restore is HELD while the armed
        // entity occupies the cell -- the delay must not burn, the tile must
        // not return
        for (int i = 0; i < RESPAWN_DELAY + 2; ++i)
            g_game->manageSpawns(TICKS_ALL);
        if (map.at(8, 11) != TILES_BLANK)
        {
            LOGE("bomb chain: tile returned while the armed entity held the cell (0x%.2x)",
                 map.at(8, 11));
            return false;
        }

        for (int i = 0; i < BOMB_FUSE; ++i) // the chain bomb explodes
            g_game->manageMonsters(TICKS_ALL);
        if (!g_game->getMonsters().empty())
        {
            LOGE("bomb chain: %zu actor(s) after the chain blast; expecting none",
                 g_game->getMonsters().size());
            return false;
        }

        // cell free again: the held respawn burns its delay, then restores
        for (int i = 0; i < RESPAWN_DELAY; ++i)
            g_game->manageSpawns(TICKS_ALL);
        if (map.at(8, 11) != TILES_BLANK)
        {
            LOGE("bomb chain: tile returned before the delay elapsed (0x%.2x)", map.at(8, 11));
            return false;
        }
        g_game->manageSpawns(TICKS_ALL); // delay reached 0: ground restored
        if (map.at(8, 11) != TILES_BOMB || !g_game->getMonsters().empty())
        {
            LOGE("bomb chain: respawn (tile 0x%.2x, %zu actor(s)); expecting TILES_BOMB and none",
                 map.at(8, 11), g_game->getMonsters().size());
            return false;
        }
        return true;
    }

    // ---------------- Phase 3: spawns ----------------

    // Melt a respawn-flagged icecube with a bullet (the TYPE_ICECUBE death
    // path inside handleBullet is what reaches queueRespawn)
    bool queueRespawnViaMelt(const uint8_t attr)
    {
        resetWorld();
        CActor &ice = spawn(tileOf(TYPE_ICECUBE), TYPE_ICECUBE, 6, 5, AIM_NONE);
        ice.setAttr(attr);
        spawn(tileOf(TYPE_FIREBALL), TYPE_FIREBALL, 4, 5, AIM_RIGHT);
        g_game->manageMonsters(TICKS_ALL); // bullet advances to (5,5)
        g_game->manageMonsters(TICKS_ALL); // dies at the icecube: melts + queues
        if (!g_game->getMonsters().empty())
        {
            LOGE("spawn setup: melt did not clear both actors");
            return false;
        }
        return true;
    }

    bool testSpawns()
    {
        // attr ATTR_RESPAWN_MIN+1 arms two respawns
        if (!queueRespawnViaMelt(ATTR_RESPAWN_MIN + 1))
            return false;

        for (int i = 0; i < RESPAWN_DELAY; ++i) // burn the initial delay
            g_game->manageSpawns(TICKS_ALL);
        if (!g_game->getMonsters().empty())
        {
            LOGE("spawns: respawned before the delay elapsed");
            return false;
        }

        g_game->manageSpawns(TICKS_ALL); // delay reached 0: first respawn
        if (g_game->getMonsters().size() != 1)
        {
            LOGE("spawns: no respawn after the delay (count %zu)", g_game->getMonsters().size());
            return false;
        }
        const CActor &born = g_game->getMonsters().front();
        const uint16_t iceTile = tileOf(TYPE_ICECUBE);
        if (born.type() != TYPE_ICECUBE || born.pos() != Pos{6, 5} ||
            born.tileID() != iceTile || // identity travels with the actor (P0)
            CGame::getMap().at(6, 5) != TILES_BLANK) // cell keeps ground only
        {
            LOGE("spawns: respawn misplaced (type 0x%.2x at (%d,%d) tile 0x%.2x)",
                 born.type(), born.x(), born.y(), CGame::getMap().at(6, 5));
            return false;
        }

        // pretend the monster wandered off so the cell frees up again
        // (a departing actor restores the tile under it to its PU)
        g_game->getMonsters().clear();
        CGame::getMap().set(6, 5, TILES_BLANK);
        g_game->rebuildMonsterGrid();
        for (int i = 0; i < RESPAWN_DELAY; ++i)
            g_game->manageSpawns(TICKS_ALL);
        if (!g_game->getMonsters().empty())
        {
            LOGE("spawns: second respawn came too early");
            return false;
        }
        g_game->manageSpawns(TICKS_ALL);
        if (g_game->getMonsters().size() != 1)
        {
            LOGE("spawns: missing second respawn (count %zu)", g_game->getMonsters().size());
            return false;
        }

        // attr's active count is spent: never respawns again
        g_game->getMonsters().clear();
        CGame::getMap().set(6, 5, TILES_BLANK);
        g_game->rebuildMonsterGrid();
        for (int i = 0; i < RESPAWN_DELAY * 2 + 1; ++i)
            g_game->manageSpawns(TICKS_ALL);
        if (!g_game->getMonsters().empty())
        {
            LOGE("spawns: respawned past the attr's active count");
            return false;
        }
        return true;
    }

    bool testSpawnsBlocked()
    {
        if (!queueRespawnViaMelt(ATTR_RESPAWN_MIN))
            return false;

        // an actor standing on the spawn point defers the spawn indefinitely
        spawn(tileOf(TYPE_ICECUBE), TYPE_ICECUBE, 6, 5, AIM_NONE);
        for (int i = 0; i < RESPAWN_DELAY * 2; ++i)
            g_game->manageSpawns(TICKS_ALL);
        if (g_game->getMonsters().size() != 1)
        {
            LOGE("spawns: spawned onto a blocked cell (count %zu)", g_game->getMonsters().size());
            return false;
        }

        // free cell: the delay held during the block still has to elapse
        g_game->getMonsters().clear();
        g_game->rebuildMonsterGrid();
        for (int i = 0; i < RESPAWN_DELAY; ++i)
            g_game->manageSpawns(TICKS_ALL);
        if (!g_game->getMonsters().empty())
        {
            LOGE("spawns: respawn came too quickly after the block cleared");
            return false;
        }
        g_game->manageSpawns(TICKS_ALL);
        if (g_game->getMonsters().size() != 1 || g_game->findMonsterAt(6, 5) == CGame::INVALID)
        {
            LOGE("spawns: no respawn after the cell unblocked");
            return false;
        }
        return true;
    }

    bool testSpawnsPlayerBlocked()
    {
        if (!queueRespawnViaMelt(ATTR_RESPAWN_MIN))
            return false;

        // a player standing on the spawn point defers the spawn indefinitely
        g_game->player().move(6, 5);
        for (int i = 0; i < RESPAWN_DELAY * 2; ++i)
            g_game->manageSpawns(TICKS_ALL);
        if (!g_game->getMonsters().empty())
        {
            LOGE("spawns: spawned on top of the player (count %zu)", g_game->getMonsters().size());
            return false;
        }

        // player leaves: the delay held during the block still has to elapse
        g_game->player().move(8, 8);
        for (int i = 0; i < RESPAWN_DELAY; ++i)
            g_game->manageSpawns(TICKS_ALL);
        if (!g_game->getMonsters().empty())
        {
            LOGE("spawns: respawn came too quickly after the player left");
            return false;
        }
        g_game->manageSpawns(TICKS_ALL);
        if (g_game->findMonsterAt(6, 5) == CGame::INVALID)
        {
            LOGE("spawns: no respawn after the player left");
            return false;
        }
        return true;
    }

    // ---------------- Phase 4: bosses ----------------

    // real bossdata behind the same skip guard as t_boss.cpp
    const bossData_t *bossFixture()
    {
        constexpr const char *INI_DIR = "data/bosses";
        if (!std::filesystem::exists(std::string(INI_DIR) + "/bosses.ini"))
        {
            LOGI("boss: %s absent, skipping boss scenarios", INI_DIR);
            return nullptr;
        }
        if (g_bossCount == 0 && loadBossData(INI_DIR, "data/bosses/data") != 0)
        {
            LOGE("boss: loadBossData failed");
            return nullptr;
        }
        return g_bossCount > 0 ? g_bossData : nullptr;
    }

    const bossData_t *pickBoss(const bossData_t *all, std::function<bool(const bossData_t &)> pred)
    {
        for (int i = 0; i < g_bossCount; ++i)
            if (pred(all[i]))
                return &all[i];
        return nullptr;
    }

    // first declared BULLET slot with a usable payload (plan
    // skill-bullet-payload: bullets are skill slots now), nullptr if none
    static const bossSkill_t *bulletSlot(const bossData_t &d)
    {
        for (uint8_t i = 0; i < d.skillCount; ++i)
            if (g_skillDefs[d.skills[i].skill].kind == SKILL_BULLET &&
                d.skills[i].bullet.tile != TILES_BLANK && d.skills[i].rate)
                return &d.skills[i];
        return nullptr;
    }

    // manageBosses dispatch: Hidden/Death skip, speed gate, patrol->chase
    // (the plan's TTL-removal item does not exist: CBoss::getTTL is a
    // constant NoTTL and manageBosses never erases bosses)
    bool testBossStates()
    {
        const bossData_t *all = bossFixture();
        if (!all)
            return true;
        const bossData_t *data = &all[0];
        resetWorld();
        auto &bosses = g_game->getBosses();
        bosses.emplace_back(12, 12, data); // world tile (6,6)
        CBoss &boss = bosses.back();
        boss.setSpeed(1);
        g_game->player().move(6, 8); // distance 2
        boss.setState(CBoss::BossState::Hidden);
        g_game->manageBosses(1);
        if (boss.y() != 12)
        {
            LOGE("boss states: hidden boss moved to y %d", boss.y());
            return false;
        }
        boss.setState(CBoss::BossState::Death);
        g_game->manageBosses(1);
        if (boss.y() != 12)
        {
            LOGE("boss states: dead boss moved to y %d", boss.y());
            return false;
        }

        // speed gate: tick 1 fails a speed-4 gate, tick 4 passes and moves
        boss.setState(CBoss::BossState::Chase);
        boss.setSpeed(4);
        g_game->manageBosses(1);
        if (boss.y() != 12)
        {
            LOGE("boss states: boss moved off the speed gate (y %d)", boss.y());
            return false;
        }
        g_game->manageBosses(4);
        if (boss.y() == 12)
        {
            LOGE("boss states: boss did not move when the speed gate passed");
            return false;
        }

        // patrol engages chase within distance_chase
        boss.setState(CBoss::BossState::Patrol);
        boss.setSpeed(1);
        g_game->manageBosses(5);
        if (boss.state() != CBoss::BossState::Chase)
        {
            LOGE("boss states: patrol did not engage chase (state %d)", (int)boss.state());
            return false;
        }
        return true;
    }

    // Maintainer ruling 2026-11-18: barrel blast damages bosses even while
    // Hidden (off screen); blastRadius deliberately applies no state guard
    // and CBoss::sustainDamage's death guard keeps corpse hits as no-ops.
    bool testHiddenBossBlast()
    {
        const bossData_t *all = bossFixture();
        if (!all)
            return true;
        resetWorld();
        auto &bosses = g_game->getBosses();
        bosses.emplace_back(12, 10, &all[0]); // half-tile coords: world tile (6,5)
        CBoss &boss = bosses.back();
        boss.setState(CBoss::BossState::Hidden);
        const int hp0 = boss.hp();

        CActor &barrel = spawn(tileOf(TYPE_BARREL), TYPE_BARREL, 5, 5, AIM_UP);
        barrel.setTTL(1); // explodes next tick; blast radius 2 covers (6,5)

        g_game->manageMonsters(TICKS_ALL);
        if (boss.hp() >= hp0)
        {
            LOGE("hidden boss blast: hp %d -> %d; expecting blast damage", hp0, boss.hp());
            return false;
        }
        return true;
    }

    // Bug report 2026-12-13: after a boss has died, further damage (barrel
    // blast, ice cube) must not retrigger the hurt/death animation. A hit on
    // the corpse (Death, or Hidden after the death anim faded it) is a pure
    // no-op: no justDied, no state change.
    bool testDeadBossDamage()
    {
        const bossData_t *all = bossFixture();
        if (!all)
            return true;
        resetWorld();
        auto &bosses = g_game->getBosses();
        bosses.emplace_back(12, 10, &all[0]);
        CBoss &boss = bosses.back();
        if (!boss.sustainDamage(boss.hp() + 1))
        {
            LOGE("dead boss damage: first lethal hit did not report justDied");
            return false;
        }
        // zero-length death seqs park straight in Hidden (setState guard)
        const CBoss::BossState deadState = boss.state();
        if (deadState != CBoss::BossState::Death && deadState != CBoss::BossState::Hidden)
        {
            LOGE("dead boss damage: state %d after lethal hit, want Death/Hidden",
                 (int)deadState);
            return false;
        }
        if (boss.sustainDamage(10) || boss.state() != deadState || boss.hp() != 0)
        {
            LOGE("dead boss damage: corpse hit in state %d returned justDied or moved "
                 "state %d (hp %d)",
                 (int)deadState, (int)boss.state(), boss.hp());
            return false;
        }
        // faded corpse is immune too
        boss.setState(CBoss::BossState::Hidden);
        if (boss.sustainDamage(10) || boss.state() != CBoss::BossState::Hidden || boss.hp() != 0)
        {
            LOGE("dead boss damage: corpse hit in Hidden state revived it to state %d (hp %d)",
                 (int)boss.state(), boss.hp());
            return false;
        }
        return true;
    }

    // Bug report 2026-12-23: Mr. Demon hurt animation not triggering when
    // hit with ice cube. An ice cube overlapping the boss hitbox must deal
    // ID_ICE_CUBE_DAMAGE and flip the boss into Hurt (melting the cube).
    bool testIceCubeBossHurt()
    {
        const bossData_t *all = bossFixture();
        if (!all)
            return true;
        const bossData_t *data = pickBoss(
            all, [](const bossData_t &d)
            { return (d.flags & BOSS_FLAG_ICE_DAMAGE) != 0; });
        if (!data)
        {
            LOGE("boss ice: no bossdata with BOSS_FLAG_ICE_DAMAGE");
            return false;
        }
        resetWorld();
        auto &bosses = g_game->getBosses();
        bosses.emplace_back(12, 12, data); // half-tile coords: world tile (6,6)
        CBoss &boss = bosses.back();
        const int hp0 = boss.hp();

        // ice cube resting on a tile under the MAIN hitbox (demon box is
        // 4x2 half-tiles at (m_x, m_y): covers tiles (6,6) and (7,6))
        spawn(tileOf(TYPE_ICECUBE), TYPE_ICECUBE, 6, 6, AIM_NONE);

        g_game->manageBosses(TICKS_ALL);
        if (boss.hp() >= hp0)
        {
            LOGE("boss ice: hp %d -> %d; ice cube hit dealt no damage", hp0, boss.hp());
            return false;
        }
        if (boss.state() != CBoss::BossState::Hurt)
        {
            LOGE("boss ice: state %d after ice hit; expecting Hurt (%d)",
                 (int)boss.state(), (int)CBoss::BossState::Hurt);
            return false;
        }
        // the cube melts on impact
        if (g_game->findMonsterAt(6, 6) != CGame::INVALID)
        {
            LOGE("boss ice: ice cube survived the hit");
            return false;
        }
        return true;
    }

    // Bug report 2026-12-23 phase 2: the same hit via a SLIDING ice cube in
    // the real tick order (manageMonsters commits the cube's step, then
    // manageBosses scans the hitbox). The boss is pinned in Attack (the
    // state machine skips it, no patrol wander) so the geometry is
    // deterministic; the cube slides right into the MAIN hitbox tiles.
    // Also pins the distinctive white flash frame (sprite-sheet art at
    // hurt.base+1, 100% white pixels in sheet0.obl) actually showing.
    bool testIceCubeSlideBossHurt()
    {
        const bossData_t *all = bossFixture();
        if (!all)
            return true;
        const bossData_t *data = pickBoss(
            all, [](const bossData_t &d)
            { return (d.flags & BOSS_FLAG_ICE_DAMAGE) != 0; });
        if (!data)
        {
            LOGE("boss ice slide: no bossdata with BOSS_FLAG_ICE_DAMAGE");
            return false;
        }
        resetWorld();
        auto &bosses = g_game->getBosses();
        bosses.emplace_back(12, 12, data); // half-tile coords: world tile (6,6)
        CBoss &boss = bosses.back();
        boss.setState(CBoss::BossState::Attack); // pin: no patrol wander
        const int hp0 = boss.hp();
        if (hp0 <= 16)
        {
            LOGE("boss ice slide: hp %d too low for one cube hit", hp0);
            return false;
        }

        // cube slides right along row 6 into the boss tile (6,6):
        // ticks 3/6/9 carry it (4,6) -> (5,6) -> (6,6) (speed 3)
        CActor &ice = spawn(tileOf(TYPE_ICECUBE), TYPE_ICECUBE, 3, 6, AIM_RIGHT);

        bool hurtSeen = false;
        bool whiteFrameSeen = false;
        int hpAfter = hp0;
        // the hurt sequence's 2nd frame is the distinctive white flash
        // (sheet0.obl frame hurt.base+1 decodes 100% white); it stays on
        // screen for one animate() interval (speed_anime ticks) per hit
        const int whiteFrame = boss.data()->hurt.base + 1;
        for (uint32_t t = 1; t <= 30; ++t)
        {
            g_game->manageMonsters(t);
            g_game->manageBosses(t);
            if (boss.state() == CBoss::BossState::Hurt)
            {
                hurtSeen = true;
                if (boss.currentFrame() == whiteFrame)
                    whiteFrameSeen = true;
            }
            if (hpAfter == hp0 && boss.hp() < hp0)
                hpAfter = boss.hp(); // record the first hit; keep ticking
        }
        if (hpAfter >= hp0)
        {
            LOGE("boss ice slide: cube slid %s but boss hp unchanged (%d)",
                 ice.getAim() == AIM_NONE ? "to a stop" : "still sliding", hp0);
            return false;
        }
        if (!hurtSeen)
        {
            LOGE("boss ice slide: hp %d -> %d but no Hurt state seen", hp0, hpAfter);
            return false;
        }
        if (!whiteFrameSeen)
        {
            LOGE("boss ice slide: Hurt entered but the white flash frame %d never showed",
                 whiteFrame);
            return false;
        }
        if (hp0 - hpAfter != getValStore(ID_ICE_CUBE_DAMAGE))
        {
            LOGE("boss ice slide: damage %d; expecting %d",
                 hp0 - hpAfter, getValStore(ID_ICE_CUBE_DAMAGE));
            return false;
        }
        return true;
    }

    // handleBossPath: a chasing boss (path algo or fallback) closes on the player
    bool testBossPath()
    {
        const bossData_t *all = bossFixture();
        if (!all)
            return true;
        const bossData_t *data =
            pickBoss(all, [](const bossData_t &d)
                     { return d.path != BossData::Path::NONE && d.distance_pursuit >= 3; });
        if (!data)
        {
            LOGE("boss path: no bossdata with a path algo and pursuit >= 3");
            return false;
        }
        resetWorld();
        auto &bosses = g_game->getBosses();
        bosses.emplace_back(12, 12, data); // half-tile coords: world tile (6,6)
        CBoss &boss = bosses.back();
        boss.setSpeed(1);
        boss.setState(CBoss::BossState::Chase);
        g_game->player().move(6, 9); // 3 tiles below
        const int16_t y0 = boss.y();
        g_game->manageBosses(1);
        // Maintainer ruling 2026-11-18: exactly one step per tick — the
        // greedy fallback is skipped when the path AI moved the boss.
        // (Un-gated double-move would advance 2 half-tiles.)
        if (boss.y() != y0 + 1)
        {
            LOGE("boss path: chasing boss advanced %d half-tiles in one tick (y %d -> %d); expecting exactly 1",
                 boss.y() - y0, y0, boss.y());
            return false;
        }
        return true;
    }

    // Park-marker toggle end-to-end (Arachine report 2026-12-16 phase 2,
    // scoping ruling same day): an anchor-marker boss converges to
    // tile-adjacency but never parks on the player's tile (the
    // 2026-12-05 CActor isPlayerThere ruling extended to the boss branch
    // of followPath/greedy -- a parked corner freezes the chase into a
    // statue), and its lunge reads are drift-invariant
    // (CBoss::tileAlignedPos) so the stance parity cannot affect the gate.
    // The corner-marker (legacy default) half pins the scoping: the guard
    // is off and the chase parks exactly like the pre-marker bosses.
    bool testBossNoPark()
    {
        const bossData_t *all = bossFixture();
        if (!all)
            return true;
        const bossData_t *base =
            pickBoss(all, [](const bossData_t &d)
                     { return d.distance_pursuit >= 3; });
        if (!base)
        {
            LOGE("boss no-park: no bossdata with pursuit >= 3 in fixture");
            return false;
        }
        bossData_t gdata = *base;
        gdata.distanceMarker = BossData::DISTANCE_ANCHOR; // the guard rides the marker mode
        gdata.flags = 0; // pathing only: no lunge, no skills, no contact
        gdata.damage = 0;
        gdata.damage_attack = 0;
        gdata.damage_special1 = 0;
        gdata.damage_special2 = 0;
        gdata.skillCount = 0;
        resetWorld();
        auto &bosses = g_game->getBosses();
        bosses.emplace_back(8, 8, &gdata); // half-tile coords: world tile (4,4)
        CBoss &boss = bosses.back();
        boss.setSpeed(1);
        g_game->player().move(4, 6); // two tiles below the boss
        for (uint32_t t = 1; t <= 30; ++t)
        {
            boss.setState(CBoss::BossState::Chase);
            g_game->manageBosses(t);
            const Pos wp = boss.worldPos();
            if (wp.x == 4 && wp.y == 6)
            {
                LOGE("boss no-park: corner parked on player tile (4,6) at tick %u", t);
                return false;
            }
        }
        const Pos wp = boss.worldPos();
        const int dx = std::abs(static_cast<int>(wp.x) - 4);
        const int dy = std::abs(static_cast<int>(wp.y) - 6);
        if (std::max(dx, dy) != 1)
        {
            LOGE("boss no-park: chase ended at (%d,%d), want tile-adjacent to (4,6)",
                 wp.x, wp.y);
            return false;
        }

        // legacy half (corner marker, the default): the guard is off --
        // the chase parks on the player tile like the pre-marker bosses
        resetWorld();
        bossData_t ldata = *base;
        ldata.distanceMarker = BossData::DISTANCE_CORNER;
        ldata.flags = 0;
        ldata.damage = 0;
        ldata.damage_attack = 0;
        ldata.damage_special1 = 0;
        ldata.damage_special2 = 0;
        ldata.skillCount = 0;
        bosses.emplace_back(8, 8, &ldata); // half-tile coords: world tile (4,4)
        CBoss &boss2 = bosses.back();
        boss2.setSpeed(1);
        g_game->player().move(4, 6);
        bool parked = false;
        for (uint32_t t = 1; t <= 30 && !parked; ++t)
        {
            boss2.setState(CBoss::BossState::Chase);
            g_game->manageBosses(t);
            const Pos wp2 = boss2.worldPos();
            parked = (wp2.x == 4 && wp2.y == 6);
        }
        if (!parked)
        {
            LOGE("boss no-park: corner marker never parked on the player tile (4,6)");
            return false;
        }
        return true;
    }

    // handleBossBullet: chasing boss fires its BULLET slot payload on the rng
    // cadence (plan skill-bullet-payload retire: no legacy `bullet` gate)
    bool testBossBullet()
    {
        const bossData_t *all = bossFixture();
        if (!all)
            return true;
        const bossData_t *data =
            pickBoss(all, [](const bossData_t &d)
                     {
                         return bulletSlot(d) != nullptr && d.hitbox.height <= 6 &&
                                d.distance_attack >= d.hitbox.height + 1 &&
                                d.distance_pursuit >= d.distance_attack;
                     });
        if (!data)
        {
            LOGE("boss bullet: no bossdata declares a BULLET slot within reach of the map "
                 "centre (migrate data/bosses/bosses.ini to `skill BULLET` lines?)");
            return false;
        }
        const uint8_t wantType = getTileDef(bulletSlot(*data)->bullet.tile).type;
        resetWorld();
        auto &bosses = g_game->getBosses();
        bosses.emplace_back(8, 8, data); // half-tile coords: world tile (4,4)
        CBoss &boss = bosses.back();
        boss.setSpeed(1);
        const int spawnY = 4 + data->hitbox.height; // AIM_DOWN spawn row
        g_game->player().move(4, spawnY + 1);
        // the rng is seeded by the tick; keep the boss pinned so the firing
        // window does not drift while handleBossPath chases the player
        for (uint32_t t = 1; t <= 400 && g_game->getMonsters().empty(); ++t)
        {
            boss.move(Pos{8, 8});
            boss.setState(CBoss::BossState::Chase);
            g_game->manageBosses(t);
        }
        if (g_game->getMonsters().empty())
        {
            LOGE("boss bullet: none fired within 400 ticks");
            return false;
        }
        const CActor &bullet = g_game->getMonsters().front();
        if (bullet.type() != wantType || bullet.x() != 4 || bullet.y() != spawnY)
        {
            LOGE("boss bullet: wrong actor (type 0x%.2x at (%d,%d), want 0x%.2x at (4,%d))",
                 bullet.type(), bullet.x(), bullet.y(), wantType, spawnY);
            return false;
        }
        // firing the slot must park the boss in Attack state — that state is
        // what plays the attack animation sequence (bug report 2026-11-25:
        // "monster attack animation not triggering")
        if (boss.state() != CBoss::BossState::Attack)
        {
            LOGE("boss bullet: state %d after firing, want Attack", (int)boss.state());
            return false;
        }
        return true;
    }

    // §7 cast trigger: declared slots cast on the rng gate. FX slot spawns
    // the skill fx at the player tile (+telegraph iff telegraphFx >= 0),
    // rate 0 never casts; BULLET slot routes through handleBossBullet;
    // SPECIAL1 slot rate-gates the contact hit-test (no slot = unchanged).
    bool testBossSkillCast()
    {
        const bossData_t *all = bossFixture();
        if (!all)
            return true;
        const bossData_t *base = pickBoss(
            all, [](const bossData_t &d)
            {
                return d.is_goal && bulletSlot(d) != nullptr &&
                       d.hitbox.height <= 6 && d.distance_pursuit >= 6;
            });
        if (!base)
        {
            LOGE("skill cast: no goal bossdata in fixture");
            return false;
        }
        int idxBullet = -1;
        int idxFx = -1;
        int idxSpecial1 = -1;
        for (size_t i = 0; i < g_skillDefs.size(); ++i)
        {
            if (!g_skillDefs[i].name)
                continue;
            const std::string n(g_skillDefs[i].name);
            if (n == "BULLET")
                idxBullet = static_cast<int>(i);
            else if (g_skillDefs[i].kind == SKILL_FX && idxFx < 0 &&
                     g_skillDefs[i].telegraphColor == TELEGRAPH_NONE)
                idxFx = static_cast<int>(i); // first fx row with a derived tell
            else if (g_skillDefs[i].kind == SKILL_SPECIAL1)
                idxSpecial1 = static_cast<int>(i);
        }
        if (idxBullet < 0 || idxFx < 0 || idxSpecial1 < 0)
        {
            LOGE("skill cast: registry rows missing");
            return false;
        }

        // --- FX slot: rate=1 casts every tick at the player ---
        bossData_t data = *base;
        data.skillCount = 1;
        data.skills[0].skill = static_cast<uint8_t>(idxFx);
        data.skills[0].rate = 1;
        resetWorld();
        auto &bosses = g_game->getBosses();
        bosses.emplace_back(8, 8, &data); // world tile (4,4)
        CBoss &boss = bosses.back();
        boss.setSpeed(1);
        boss.setState(CBoss::BossState::Chase);
        g_game->player().move(4, 7);
        g_game->getFx().clear(); // resetWorld keeps fx alive
        g_game->manageBosses(1);
        if (g_game->pendingFx().size() != 1)
        {
            LOGE("skill cast: fx slot scheduled %zu, want 1", g_game->pendingFx().size());
            return false;
        }
        // tell severity: derived from damage by default (combat-cues ruling)
        if (g_game->pendingFx()[0].glowColor != telegraphColorFor(g_skillDefs[static_cast<size_t>(idxFx)].damage))
        {
            LOGE("skill cast: tell color %d, want derived",
                 static_cast<int>(g_game->pendingFx()[0].glowColor));
            return false;
        }
        for (int i = 0; i < g_skillDefs[idxFx].telegraphTtl; ++i)
            g_game->tickFx(); // hint window elapses -> strike spawns
        const int wantFx = g_skillDefs[idxFx].effectId;
        int fxCount = 0;
        for (const fx_t &fx : g_game->getFx())
            fxCount += fx.effectID == wantFx;
        if (fxCount != 1)
        {
            LOGE("skill cast: fx slot spawned %d instances of %d, want 1", fxCount, wantFx);
            return false;
        }

        // ... or declared on the row: a damage-free strike still tells RED
        // (the ICE_SPIKE case: freeze only, severity cannot derive from 0)
        {
            bossSkillDef_t &row = g_skillDefs[static_cast<size_t>(idxFx)];
            const int16_t savedDamage = row.damage;
            const uint8_t savedColor = row.telegraphColor;
            row.damage = 0;
            row.telegraphColor = TELEGRAPH_RED;
            resetWorld();
            bosses.emplace_back(8, 8, &data);
            bosses.back().setSpeed(1);
            bosses.back().setState(CBoss::BossState::Chase);
            g_game->player().move(4, 7);
            g_game->manageBosses(1);
            bool red = g_game->pendingFx().size() == 1 &&
                       g_game->pendingFx()[0].glowColor == TELEGRAPH_RED;
            const int gotColor = static_cast<int>(g_game->pendingFx().empty()
                                                      ? 0
                                                      : g_game->pendingFx()[0].glowColor);
            for (int i = 0; i < row.telegraphTtl && !g_game->pendingFx().empty(); ++i)
                g_game->tickFx(); // drain the pending strike
            row.damage = savedDamage;
            row.telegraphColor = savedColor;
            if (!red)
            {
                LOGE("skill cast: damage-free row told %d, want RED", static_cast<int>(gotColor));
                return false;
            }
        }

        // telegraphFx >= 0 adds a second instance; reset keeps the table clean
        const int savedTele = g_skillDefs[idxFx].telegraphFx;
        g_skillDefs[idxFx].telegraphFx = g_skillDefs[idxFx].effectId; // placeholder art
        resetWorld();
        bosses.emplace_back(8, 8, &data);
        bosses.back().setSpeed(1);
        bosses.back().setState(CBoss::BossState::Chase);
        g_game->player().move(4, 7);
        g_game->getFx().clear(); // resetWorld keeps fx alive
        g_game->manageBosses(1);
        g_skillDefs[idxFx].telegraphFx = savedTele;
        for (int i = 0; i < g_skillDefs[idxFx].telegraphTtl; ++i)
            g_game->tickFx();
        int teleCount = 0;
        for (const fx_t &fx : g_game->getFx())
            teleCount += fx.effectID == wantFx;
        if (teleCount != 2)
        {
            LOGE("skill cast: telegraph row produced %d instances, want 2", teleCount);
            return false;
        }

        // --- rate 0: declared, never cast ---
        data.skills[0].rate = 0;
        resetWorld();
        bosses.emplace_back(8, 8, &data);
        bosses.back().setSpeed(1);
        bosses.back().setState(CBoss::BossState::Chase);
        g_game->player().move(4, 7);
        g_game->getFx().clear(); // resetWorld keeps fx alive
        g_game->manageBosses(1);
        if (!g_game->getFx().empty() || !g_game->pendingFx().empty())
        {
            LOGE("skill cast: rate=0 fx slot cast anyway");
            return false;
        }
        data.skills[0].rate = 1;

        // --- boss-phases plan M2: the slot's phaseMask gates the cast on
        // the boss's derived phase (50% switch: full hp = phase 1) ---
        {
            bossData_t pdata = data; // fx slot, rate=1
            pdata.phaseCount = 1;
            pdata.phasePct[0] = 50;
            pdata.skills[0].phaseMask = 0x2; // phase 2 only
            resetWorld();
            bosses.emplace_back(8, 8, &pdata);
            bosses.back().setSpeed(1);
            bosses.back().setState(CBoss::BossState::Chase);
            g_game->player().move(4, 7);
            g_game->manageBosses(1);
            const bool gatedAt1 = g_game->pendingFx().empty();
            bosses.back().setHP(bosses.back().initialHp() / 2); // pct 50 -> phase 2
            g_game->manageBosses(2);
            const bool castAt2 = !g_game->pendingFx().empty();
            for (int i = 0; i < 64 && !g_game->pendingFx().empty(); ++i)
                g_game->tickFx(); // drain the pending strike
            if (!gatedAt1 || !castAt2)
            {
                LOGE("skill cast: phase gate %d/%d want 1/1", gatedAt1, castAt2);
                return false;
            }
        }

        // --- boss-phases plan M3: SKILL_FX_MULTI scatters N staggered
        // pending strikes around the player (N/spread mirror the
        // GamePrivate literals in game_ai.cpp: 5 targets, +-3 tiles).
        // Pinned to ICE_STORM by name: LIGHTNING_STORM shares the kind
        // but declares stagger 0 (simultaneous, checked below) ---
        {
            int idxMulti = -1;
            for (size_t i = 0; i < g_skillDefs.size(); ++i)
                if (g_skillDefs[i].name &&
                    std::string(g_skillDefs[i].name) == "ICE_STORM")
                    idxMulti = static_cast<int>(i);
            if (idxMulti < 0)
            {
                LOGE("skill cast: no ICE_STORM registry row");
                return false;
            }
            bossData_t mdata = *base;
            mdata.skillCount = 1;
            mdata.skills[0] = bossSkill_t{};
            mdata.skills[0].skill = static_cast<uint8_t>(idxMulti);
            mdata.skills[0].rate = 1;
            resetWorld();
            bosses.emplace_back(8, 8, &mdata);
            bosses.back().setSpeed(1);
            bosses.back().setState(CBoss::BossState::Chase);
            g_game->player().move(4, 7);
            g_game->getFx().clear();
            g_game->manageBosses(1);
            const auto &pending = g_game->pendingFx();
            if (pending.size() != 5)
            {
                LOGE("skill cast: multi scheduled %zu, want 5", pending.size());
                return false;
            }
            int prevTicks = -1;
            for (const CGame::pendingFx_t &p : pending)
            {
                if (p.effectId != g_skillDefs[idxMulti].effectId ||
                    std::abs(p.tileX - 4) > 3 || std::abs(p.tileY - 7) > 3)
                {
                    LOGE("skill cast: multi strike off-patch at %d,%d",
                         p.tileX, p.tileY);
                    return false;
                }
                // skill_lightning_storm regression pin: the row stagger knob
                // defaults to MULTI_STAGGER — shower leads stay staggered
                if (p.ticks <= prevTicks)
                {
                    LOGE("skill cast: multi lead %d not after %d (stagger lost)",
                         p.ticks, prevTicks);
                    return false;
                }
                prevTicks = p.ticks;
            }
            for (int i = 0; i < 64 && !g_game->pendingFx().empty(); ++i)
                g_game->tickFx(); // all staggered leads elapse
            int fxCount = 0;
            for (const fx_t &fx : g_game->getFx())
                fxCount += fx.effectID == g_skillDefs[idxMulti].effectId;
            g_game->getFx().clear();
            if (fxCount != 5)
            {
                LOGE("skill cast: multi spawned %d fx, want 5", fxCount);
                return false;
            }
        }

        // --- skill_lightning_storm: the slot's count= overrides the
        // scatter size; the row's stagger 0 lands every bolt on the same
        // tick (simultaneous burst) ---
        {
            int idxStorm = -1;
            for (size_t i = 0; i < g_skillDefs.size(); ++i)
                if (g_skillDefs[i].name &&
                    std::string(g_skillDefs[i].name) == "LIGHTNING_STORM")
                    idxStorm = static_cast<int>(i);
            if (idxStorm < 0)
            {
                LOGE("skill cast: no LIGHTNING_STORM registry row");
                return false;
            }
            bossData_t sdata = *base;
            sdata.skillCount = 1;
            sdata.skills[0] = bossSkill_t{};
            sdata.skills[0].skill = static_cast<uint8_t>(idxStorm);
            sdata.skills[0].rate = 1;
            sdata.skills[0].count = 3; // override: 3 bolts, not the kind default
            resetWorld();
            bosses.emplace_back(8, 8, &sdata);
            bosses.back().setSpeed(1);
            bosses.back().setState(CBoss::BossState::Chase);
            g_game->player().move(4, 7);
            g_game->getFx().clear();
            g_game->manageBosses(1);
            const auto &pending = g_game->pendingFx();
            if (pending.size() != 3)
            {
                LOGE("skill cast: storm scheduled %zu, want 3", pending.size());
                return false;
            }
            for (const CGame::pendingFx_t &p : pending)
            {
                if (p.effectId != g_skillDefs[idxStorm].effectId ||
                    p.ticks != g_skillDefs[idxStorm].telegraphTtl ||
                    std::abs(p.tileX - 4) > 3 || std::abs(p.tileY - 7) > 3)
                {
                    LOGE("skill cast: storm bolt off-pattern at %d,%d lead %d",
                         p.tileX, p.tileY, p.ticks);
                    return false;
                }
            }
            for (int i = 0; i < 64 && !g_game->pendingFx().empty(); ++i)
                g_game->tickFx(); // simultaneous: one lead elapses for all
            int fxCount = 0;
            for (const fx_t &fx : g_game->getFx())
                fxCount += fx.effectID == g_skillDefs[idxStorm].effectId;
            g_game->getFx().clear();
            if (fxCount != 3)
            {
                LOGE("skill cast: storm spawned %d fx, want 3", fxCount);
                return false;
            }
        }

        // --- boss-phases plan M4: TELEPORT tell -> jump beside player ---
        {
            int idxTp = -1;
            for (size_t i = 0; i < g_skillDefs.size(); ++i)
                if (g_skillDefs[i].kind == SKILL_TELEPORT)
                    idxTp = static_cast<int>(i);
            if (idxTp < 0)
            {
                LOGE("skill cast: no SKILL_TELEPORT registry row");
                return false;
            }
            bossData_t tdata = *base;
            tdata.hitbox.width = 2;  // 1-tile footprint: candidates stay open
            tdata.hitbox.height = 2;
            tdata.skillCount = 1;
            tdata.skills[0] = bossSkill_t{};
            tdata.skills[0].skill = static_cast<uint8_t>(idxTp);
            tdata.skills[0].rate = 1;
            resetWorld();
            CMap &map = CGame::getMap();
            // wall row between boss and player: the walk-chase parks at the
            // wall, so contact hits never land and the only position change
            // after the cast is the jump itself
            for (int x = 0; x < MAP_SIZE; ++x)
                map.set(x, 8, TILES_STOP);
            bosses.emplace_back(8, 8, &tdata); // world tile (4,4)
            CBoss &tb = bosses.back();
            // speed 7: the jump lands on tick ~40 (30-tick tell + 6-tick
            // silhouette after the tick-7 cast), off the %7 action gate, so
            // the boss cannot walk a step past its landing tile pre-assert
            tb.setSpeed(7);
            tb.setState(CBoss::BossState::Chase);
            g_game->player().move(4, 10); // 6 tiles: within distance_pursuit
            g_game->getFx().clear();
            g_game->manageBosses(7); // first action tick: casts the tell
            if (g_game->pendingFx().size() != 1 ||
                g_game->pendingFx()[0].effectId != CGame::TELEPORT_TELL ||
                g_game->pendingFx()[0].glowCaster != 0)
            {
                LOGE("skill cast: teleport tell has %zu entries",
                     g_game->pendingFx().size());
                return false;
            }
            g_game->tickFx(); // counts down; tickFx never consumes sentinels
            // M4b addendum: the jump can land on an action tick where the
            // boss recasts immediately, so "no sentinel" is no longer an
            // observable end state. Watch the boss instead: a locked entry
            // (tileX >= 0) opens the silhouette window (<= 6 ticks) while
            // the boss still parks at the wall; boss adjacent = jump done.
            const Pos pp0 = g_game->playerConst().pos();
            const auto adjacent = [&pp0](const Pos &p) {
                return std::abs(p.x - pp0.x) <= 1 && std::abs(p.y - pp0.y) <= 1;
            };
            bool lockedSeen = false;
            bool fired = false;
            for (int t = 5; t < 120 && !fired; ++t)
            {
                g_game->manageBosses(t);
                for (const CGame::pendingFx_t &p : g_game->pendingFx())
                    if (p.effectId == CGame::TELEPORT_TELL && p.tileX >= 0 && !lockedSeen)
                        lockedSeen = p.ticks <= 6 && !adjacent(tb.worldPos());
                fired = adjacent(tb.worldPos());
                if (!fired)
                    g_game->tickFx();
            }
            if (!lockedSeen)
            {
                LOGE("skill cast: teleport silhouette window never locked");
                return false;
            }
            if (!fired)
            {
                LOGE("skill cast: teleport never fired");
                return false;
            }
            const Pos np = tb.worldPos();
            const Pos pp = g_game->playerConst().pos();
            if (std::abs(np.x - pp.x) > 1 || std::abs(np.y - pp.y) > 1)
            {
                LOGE("skill cast: teleport landed %d,%d want adjacent to %d,%d",
                     np.x, np.y, pp.x, pp.y);
                return false;
            }
            for (int ty = np.y; ty < np.y + (tdata.hitbox.height + 1) / 2; ++ty)
                for (int tx = np.x; tx < np.x + (tdata.hitbox.width + 1) / 2; ++tx)
                    if (!map.isValid(tx, ty) ||
                        tb.isSolid(Pos{static_cast<int16_t>(tx),
                                       static_cast<int16_t>(ty)}) ||
                        (tx == pp.x && ty == pp.y))
                    {
                        LOGE("skill cast: teleport landed on blocked tile %d,%d",
                             tx, ty);
                        return false;
                    }
            // smoke cue at both jump ends; arrival marker on the landed tile
            int smoke = 0;
            for (const fx_t &fx : g_game->getFx())
                smoke += fx.effectID == FX_SMOKE_BOMB && fx.ox == np.x &&
                         fx.oy == np.y;
            g_game->getFx().clear();
            if (smoke != 1)
            {
                LOGE("skill cast: teleport arrival smoke %d, want 1", smoke);
                return false;
            }
        }

        // --- boss-phases plan M5: FIREWALL line cast + tile burn ---
        {
            int idxFw = -1;
            for (size_t i = 0; i < g_skillDefs.size(); ++i)
                if (g_skillDefs[i].kind == SKILL_FIREWALL)
                    idxFw = static_cast<int>(i);
            if (idxFw < 0)
            {
                LOGE("skill cast: no SKILL_FIREWALL registry row");
                return false;
            }
            bossData_t fdata = *base;
            fdata.skillCount = 1;
            fdata.skills[0] = bossSkill_t{};
            fdata.skills[0].skill = static_cast<uint8_t>(idxFw);
            fdata.skills[0].rate = 1;

            // line geometry: 7 tiles boss->player, staggered leads
            resetWorld();
            bosses.emplace_back(8, 8, &fdata); // world tile (4,4)
            CBoss &fb = bosses.back();
            fb.setSpeed(1);
            fb.setState(CBoss::BossState::Chase);
            g_game->player().move(10, 4); // same row: the line runs RIGHT
            g_game->getFx().clear();
            g_game->manageBosses(1);
            const auto &fw = g_game->pendingFx();
            if (fw.size() != 7)
            {
                LOGE("skill cast: firewall scheduled %zu, want 7", fw.size());
                return false;
            }
            const int fwTtl = g_skillDefs[static_cast<size_t>(idxFw)].telegraphTtl;
            for (size_t c = 0; c < fw.size(); ++c)
                if (fw[c].effectId != FX_FIRE_COLUMN || fw[c].tileX != 5 + (int)c ||
                    fw[c].tileY != 4 || fw[c].ticks != (int16_t)(fwTtl + 3 * (int)c))
                {
                    LOGE("skill cast: firewall strike %zu at %d,%d ticks %d",
                         c, fw[c].tileX, fw[c].tileY, fw[c].ticks);
                    return false;
                }
            for (int i = 0; i < 128 && !g_game->pendingFx().empty(); ++i)
                g_game->tickFx(); // all staggered strikes land
            g_game->getFx().clear();

            // a landing fire column kills the mob monster on its tile
            resetWorld();
            bosses.emplace_back(8, 8, &fdata);
            CBoss &fb2 = bosses.back();
            fb2.setSpeed(1);
            fb2.setState(CBoss::BossState::Chase);
            g_game->player().move(10, 4);
            spawn(TILES_GHOST, TYPE_GHOST, 7, 4, AIM_DOWN); // on the line
            g_game->manageBosses(1);
            for (int i = 0; i < 128 && !g_game->pendingFx().empty(); ++i)
                g_game->tickFx();
            g_game->getFx().clear();
            if (!g_game->getMonsters().empty())
            {
                LOGE("skill cast: firewall left %zu monsters alive",
                     g_game->getMonsters().size());
                return false;
            }

            // a non-immune boss standing on the line burns; the fire-immune
            // flag (BOSS_FLAG_FIRE_IMMUNE) spares it
            for (int trial = 0; trial < 2; ++trial)
            {
                resetWorld();
                bossData_t vdata = *base;
                vdata.skillCount = 0;
                vdata.flags = 0; // the fixture boss may ship fire-immune
                if (trial)
                    vdata.flags |= BOSS_FLAG_FIRE_IMMUNE;
                bosses.emplace_back(8, 8, &fdata);  // caster (4,4)
                bosses.emplace_back(14, 8, &vdata); // victim (7,4)
                CBoss &victim = bosses.back();
                victim.setSpeed(1000000); // stand still: never acts
                victim.setState(CBoss::BossState::Chase);
                bosses[0].setSpeed(1);
                bosses[0].setState(CBoss::BossState::Chase);
                g_game->player().move(10, 4);
                g_game->manageBosses(1);
                for (int i = 0; i < 128 && !g_game->pendingFx().empty(); ++i)
                    g_game->tickFx();
                g_game->getFx().clear();
                const bool burned = victim.hp() < victim.maxHp();
                if (burned == (trial != 0))
                {
                    LOGE("skill cast: firewall boss burn trial %d wrong (%d/%d hp)",
                         trial, victim.hp(), victim.maxHp());
                    return false;
                }
            }
        }

        // --- BULLET slot: casts through handleBossBullet. ---
        bossData_t bdata = *base;
        bdata.distance_attack = 1;
        bdata.skillCount = 1;
        // slots carry their own payload (plan skill-bullet-payload §3);
        // reuse the fixture boss's own BULLET slot payload
        bdata.skills[0] = *bulletSlot(*base);
        bdata.skills[0].skill = static_cast<uint8_t>(idxBullet);
        bdata.skills[0].rate = 1;
        const int by = 6;
        const int spawnY = by + bdata.hitbox.height; // AIM_DOWN spawn row
        resetWorld();
        bosses.emplace_back(12, 12, &bdata); // world tile (6,6)
        bosses.back().setSpeed(1);
        bosses.back().setState(CBoss::BossState::Chase);
        g_game->player().move(6, spawnY + 1);
        g_game->manageBosses(1);
        if (g_game->getMonsters().size() != 1)
        {
            LOGE("skill cast: BULLET slot fired %zu bullets, want 1",
                 g_game->getMonsters().size());
            return false;
        }
        // control: no slot, same setup -> no firing path, nothing fires
        bdata.skillCount = 0;
        resetWorld();
        bosses.emplace_back(12, 12, &bdata);
        bosses.back().setSpeed(1);
        bosses.back().setState(CBoss::BossState::Chase);
        g_game->player().move(6, spawnY + 1);
        g_game->manageBosses(1);
        if (!g_game->getMonsters().empty())
        {
            LOGE("skill cast: slot-less boss fired outside the legacy gate");
            return false;
        }

        // --- §5 pin (plan skill-bullet-payload): two BULLET slots cast
        // INDEPENDENT payloads. Both slots aim at the same tile, and
        // spawnBullet collides on the shared spawn tile, so a tick yields at
        // most one bullet; the pin is that BOTH payload tiles appear. ---
        bdata.skillCount = 2;
        bdata.skills[1] = bdata.skills[0];
        bdata.skills[1].bullet.tile = TILES_FIREBALL_SM;
        const uint8_t typeA = getTileDef(bdata.skills[0].bullet.tile).type;
        const uint8_t typeB = getTileDef(TILES_FIREBALL_SM).type;
        resetWorld();
        bosses.emplace_back(12, 12, &bdata);
        bosses.back().setSpeed(1);
        g_game->player().move(6, spawnY + 1);
        bool seenA = false;
        bool seenB = false;
        for (uint32_t t = 1; t <= 200 && !(seenA && seenB); ++t)
        {
            bosses.back().move(Pos{12, 12});
            bosses.back().setState(CBoss::BossState::Chase);
            g_game->manageBosses(t);
            for (const CActor &m : g_game->getMonsters())
            {
                seenA = seenA || m.type() == typeA;
                seenB = seenB || m.type() == typeB;
            }
            g_game->getMonsters().clear();
            g_game->rebuildMonsterGrid(); // resetWorld's seam: flush cleared actors
        }
        if (!seenA || !seenB)
        {
            LOGE("skill cast: BULLET slot payloads seen A=%d B=%d within 200 ticks",
                 seenA, seenB);
            return false;
        }

        // --- SPECIAL1 contact gate ---
        if (idxSpecial1 < 0)
        {
            LOGE("skill cast: SPECIAL1 row missing");
            return false;
        }
        const sprite_hitbox_t *savedHb = g_hitboxes;
        const int savedCount = g_hitboxCount;
        static sprite_hitbox_t hbTable; // referenced while the boss is alive
        const int s1Damage = 20;

        struct Case
        {
            uint8_t count;
            uint8_t rate;
            CBoss::BossState state;
            bool hurt;
        } cases[] = {
            {1, 1, CBoss::BossState::Attack, true},  // rate=1: lands every tick
            {1, 0, CBoss::BossState::Attack, false}, // rate=0: declared, never lands
            {0, 0, CBoss::BossState::Attack, true},  // no slot: unthrottled legacy contact
            // S3 (lunge-telegraph M2): outside the Attack window the box
            // whiffs even when the rate gate passes — no tell preceded it
            {1, 1, CBoss::BossState::Chase, false},
        };
        for (const Case &c : cases)
        {
            bossData_t sdata = *base;
            sdata.damage = 0; // MAIN contact must not contribute
            sdata.damage_special1 = s1Damage;
            sdata.speed_anime = 3; // ticks=1: no animate() -> stable frame
            sdata.skillCount = c.count;
            if (c.count)
            {
                sdata.skills[0].skill = static_cast<uint8_t>(idxSpecial1);
                sdata.skills[0].rate = c.rate;
            }
            resetWorld();
            bosses.emplace_back(12, 12, &sdata); // MAIN covers world tile (6,6)
            CBoss &sboss = bosses.back();
            sboss.setState(c.state); // frame key below must match this state
            hbTable.spriteID = sdata.sheet * BossData::SHEET_SPACER + sboss.currentFrame();
            hbTable.count = 1;
            hbTable.hitboxes[0] = hitbox_t{sdata.hitbox.x, sdata.hitbox.y,
                                           sdata.hitbox.width, sdata.hitbox.height,
                                           BossData::SPECIAL1};
            g_hitboxes = &hbTable;
            g_hitboxCount = 1;
            g_game->addHealth(100);
            g_game->player().move(6, 6); // contact is player-position driven (P0)
            const int before = g_game->health();
            g_game->manageBosses(1);
            const int after = g_game->health();
            if (c.hurt && after != before - s1Damage)
            {
                LOGE("skill cast: SPECIAL1 rate=%d state=%d dealt %d, want %d",
                     c.rate, static_cast<int>(c.state), before - after, s1Damage);
                g_hitboxes = savedHb;
                g_hitboxCount = savedCount;
                return false;
            }
            if (!c.hurt && after < before)
            {
                LOGE("skill cast: SPECIAL1 rate=%d state=%d dealt damage anyway",
                     c.rate, static_cast<int>(c.state));
                g_hitboxes = savedHb;
                g_hitboxCount = savedCount;
                return false;
            }
        }
        g_hitboxes = savedHb;
        g_hitboxCount = savedCount;

        // proximity lunge gate (bugfix 2026-11-25 "attack animation not
        // triggering"): a SPECIAL1 slot alone — no legacy
        // BOSS_FLAG_PROXIMITY_ATTACK — must drive the lunge that parks the
        // boss in Attack state (Arachine's only attack-animation trigger).
        // SPECIAL1 lunge telegraph plan: the lunge must be preceded by the
        // tell (YELLOW caster flash per addendum 2026-12-13, one per lunge)
        // and fire only after the lead-in has fully elapsed.
        {
            constexpr uint32_t TELL_LEAD = 8; // mirrors GamePrivate::MONSTER_TELL_LEAD
            bossData_t ldata = *base;
            ldata.flags = 0; // the slot itself must carry the lunge
            ldata.damage = 0;
            ldata.damage_attack = 0;
            ldata.damage_special1 = 20; // addendum 2026-12-13: lunge tell is
                                        // YELLOW flash regardless of damage
            ldata.damage_special2 = 0;
            ldata.skillCount = 1;
            ldata.skills[0].skill = static_cast<uint8_t>(idxSpecial1);
            ldata.skills[0].rate = 1; // rng gate hits every manage tick
            resetWorld();
            bosses.emplace_back(8, 8, &ldata); // half-tile coords: world tile (4,4)
            CBoss &lboss = bosses.back();
            lboss.setSpeed(1);
            g_game->player().move(4, 6);
            uint32_t tellTick = 0;
            uint32_t lungeTick = 0;
            for (uint32_t t = 1; t <= 4 * (TELL_LEAD + 4) && lungeTick == 0; ++t)
            {
                lboss.setState(CBoss::BossState::Chase);
                g_game->manageBosses(t);
                if (tellTick == 0 && !g_game->pendingFx().empty())
                {
                    const CGame::pendingFx_t &p = g_game->pendingFx().back();
                    if (p.effectId == -1 && p.glowCaster == 0)
                    {
                        if (p.glowColor != TELEGRAPH_YELLOW || p.tileX != 4 || p.tileY != 4)
                        {
                            LOGE("lunge tell: color %d tile (%d,%d), want YELLOW (4,4)",
                                 static_cast<int>(p.glowColor), p.tileX, p.tileY);
                            return false;
                        }
                        tellTick = t;
                    }
                }
                // one tell per lunge: the gate must not re-roll while the
                // tell is pending (test never tickFx()s, so nothing drains)
                if (tellTick != 0 && g_game->pendingFx().size() != 1)
                {
                    LOGE("lunge tell: %zu pending entries after tell tick, want 1",
                         g_game->pendingFx().size());
                    return false;
                }
                if (lboss.state() == CBoss::BossState::Attack)
                    lungeTick = t;
            }
            if (lungeTick == 0)
            {
                LOGE("skill cast: SPECIAL1 slot without proximity flag never lunged");
                return false;
            }
            if (tellTick == 0 || lungeTick < tellTick + TELL_LEAD)
            {
                LOGE("lunge tell: lunged tick %u without %u-tick lead after tell tick %u",
                     lungeTick, TELL_LEAD, tellTick);
                return false;
            }
        }
        // Ruling 2026-12-16 (PROXIMITY_ATTACK ≡ SPECIAL1): the flag alone —
        // no slot, hence no rate source — must also drive the lunge. It
        // arms unconditionally; tell-first and the lead still apply.
        {
            constexpr uint32_t TELL_LEAD = 8; // mirrors GamePrivate::MONSTER_TELL_LEAD
            bossData_t fdata = *base;
            fdata.flags = BOSS_FLAG_PROXIMITY_ATTACK; // the flag alone
            fdata.damage = 0;
            fdata.damage_attack = 0;
            fdata.damage_special1 = 20;
            fdata.damage_special2 = 0;
            fdata.skillCount = 0; // no slots at all -> special1Slot() == null
            resetWorld();
            bosses.emplace_back(8, 8, &fdata); // world tile (4,4)
            CBoss &fboss = bosses.back();
            fboss.setSpeed(1);
            g_game->player().move(4, 6);
            uint32_t tellTick = 0;
            uint32_t lungeTick = 0;
            for (uint32_t t = 1; t <= 4 * (TELL_LEAD + 4) && lungeTick == 0; ++t)
            {
                fboss.setState(CBoss::BossState::Chase);
                g_game->manageBosses(t);
                if (tellTick == 0 && !g_game->pendingFx().empty())
                {
                    const CGame::pendingFx_t &p = g_game->pendingFx().back();
                    // color/tile pinned in the slot-only block above
                    if (p.effectId == -1 && p.glowCaster == 0)
                        tellTick = t;
                }
                if (fboss.state() == CBoss::BossState::Attack)
                    lungeTick = t;
            }
            if (tellTick == 0 || lungeTick == 0 || lungeTick < tellTick + TELL_LEAD)
            {
                LOGE("flag-only lunge: tell %u lunge %u (want tell, then lunge >= tell+%u)",
                     tellTick, lungeTick, TELL_LEAD);
                return false;
            }
        }
        // Tie-break of the same ruling: a declared slot governs — rate=0
        // disables the lunge even when the flag is present.
        {
            constexpr uint32_t TELL_LEAD = 8;
            bossData_t rdata = *base;
            rdata.flags = BOSS_FLAG_PROXIMITY_ATTACK;
            rdata.damage = 0;
            rdata.damage_attack = 0;
            rdata.damage_special1 = 0;
            rdata.damage_special2 = 0;
            rdata.skillCount = 1;
            rdata.skills[0].skill = static_cast<uint8_t>(idxSpecial1);
            rdata.skills[0].rate = 0; // declared but disabled
            resetWorld();
            bosses.emplace_back(8, 8, &rdata);
            CBoss &rboss = bosses.back();
            rboss.setSpeed(1);
            g_game->player().move(4, 6);
            for (uint32_t t = 1; t <= 4 * (TELL_LEAD + 4); ++t)
            {
                rboss.setState(CBoss::BossState::Chase);
                g_game->manageBosses(t);
                if (rboss.state() == CBoss::BossState::Attack ||
                    !g_game->pendingFx().empty())
                {
                    LOGE("rate=0 slot with flag: tell/lunge leaked at tick %u", t);
                    return false;
                }
            }
        }
        return true;
    }

    // boss_skill_beserk plan §5/§7: arm -> yellow tell -> locked-line
    // charge run -> contact, on a manual 2x2-hitbox boss (no asset repo
    // needed; the shipped bosses.ini declares no BERSERK slot).
    bool testBossCharge()
    {
        int idxBeserk = -1;
        for (size_t i = 0; i < g_skillDefs.size(); ++i)
            if (g_skillDefs[i].name && g_skillDefs[i].kind == SKILL_CHARGE &&
                std::string(g_skillDefs[i].name) == "BERSERK")
                idxBeserk = static_cast<int>(i);
        if (idxBeserk < 0)
        {
            LOGE("boss charge: registry row missing");
            return false;
        }
        const int rowDmg = g_skillDefs[static_cast<size_t>(idxBeserk)].damage;
        constexpr uint32_t TELL_LEAD = 8; // mirrors GamePrivate::MONSTER_TELL_LEAD

        // one shared fixture: 2x2 hitbox, corner marker, normal walkbox,
        // greedy path, every legacy damage channel zeroed so only the
        // charge record can hurt the player
        bossData_t base{};
        base.name = "charge-ai";
        base.type = 0;
        base.hp = 10;
        base.speed = 1;
        base.aims = 1;
        base.moving.base = 10;
        base.moving.lenght = 2; // no run line: Charge animates via moving
        base.hurt.lenght = 4;   // real hurt seq: setState(Hurt) must not fall
                                // into the zero-length -> Hidden trap (§7.7
                                // needs a genuine Hurt; Hidden skips the loop)
        base.hitbox = {0, 0, 2, 2, BossData::HitBoxType::MAIN};
        base.walkboxMode = BossData::WALKBOX_NORMAL;
        base.distanceMarker = BossData::DISTANCE_CORNER;
        base.path = BossData::Path::NONE;
        base.distance_pursuit = 16;
        base.distance_chase = 16;
        base.distance_attack = 1;
        base.flags = 0; // no proximity lunge: the charge slot owns the attack
        base.skillCount = 1;
        base.skills[0].skill = static_cast<uint8_t>(idxBeserk);
        base.skills[0].rate = 1; // rng.range(0,1) hits every manage tick

        // charge world: boss at half-tile (8,8) -> world tile (4,4), player
        // at (px,py) on the blank 12x12 map; resetStats keeps shield/skill,
        // so zero them for deterministic hp/phase math
        auto chargeWorld = [&](bossData_t &d, const int px, const int py) -> CBoss & {
            resetWorld();
            g_game->stats().set(S_SHIELD, 0);
            g_game->stats().set(S_SKILL, 0);
            g_game->getBosses().emplace_back(8, 8, &d);
            CBoss &boss = g_game->getBosses().back();
            boss.setSpeed(1);
            boss.setState(CBoss::BossState::Chase);
            g_game->player().move(px, py);
            return boss;
        };

        // §7.1 aligned boss arms on tick 1: yellow tell at the boss tile,
        // due = tick + lead, state still Chase; the arm tick still paths
        {
            bossData_t d = base;
            CBoss &boss = chargeWorld(d, 10, 4); // same row -> aligned
            g_game->manageBosses(1);
            if (g_game->pendingFx().size() != 1)
            {
                LOGE("charge: arm scheduled %zu pendings, want 1",
                     g_game->pendingFx().size());
                return false;
            }
            const CGame::pendingFx_t &p = g_game->pendingFx()[0];
            if (p.effectId != -1 || p.tileX != 4 || p.tileY != 4 ||
                p.ticks != static_cast<int16_t>(TELL_LEAD) ||
                p.glowColor != TELEGRAPH_YELLOW || p.glowCaster != 0)
            {
                LOGE("charge: tell {%d, (%d,%d), %d, %d, %d}, want {-1, (4,4), %d, YELLOW, 0}",
                     static_cast<int>(p.effectId), static_cast<int>(p.tileX),
                     static_cast<int>(p.tileY), static_cast<int>(p.ticks),
                     static_cast<int>(p.glowColor), static_cast<int>(p.glowCaster),
                     static_cast<int>(TELL_LEAD));
                return false;
            }
            const auto &rec = g_game->bossCharge()[0];
            if (rec.due != 1 + TELL_LEAD || rec.phase != 0 ||
                boss.state() != CBoss::BossState::Chase || boss.x() != 9)
            {
                LOGE("charge: arm tick left due %u phase %u state %d x %d; want due %u, Chase, x 9",
                     rec.due, static_cast<int>(rec.phase), static_cast<int>(boss.state()),
                     static_cast<int>(boss.x()), 1 + TELL_LEAD);
                return false;
            }
            // ticks 2-8: the tell is never drained here (no tickFx), the
            // due gate blocks re-rolls, and nothing fires before due
            for (uint32_t t = 2; t <= 8; ++t)
            {
                g_game->manageBosses(t);
                const auto &r = g_game->bossCharge()[0];
                if (boss.state() == CBoss::BossState::Charge ||
                    r.due != 1 + TELL_LEAD || g_game->pendingFx().size() != 1)
                {
                    LOGE("charge: early fire / re-arm / tell drift at tick %u", t);
                    return false;
                }
            }
            if (boss.x() != 16)
            {
                LOGE("charge: approach ended at x %d, want 16 (greedy right x8)",
                     static_cast<int>(boss.x()));
                return false;
            }
        }
        // §7.1 off-row AND off-column: eligibility gates the roll itself,
        // so no tell, no due, no Charge across the window
        {
            bossData_t d = base;
            CBoss &boss = chargeWorld(d, 10, 5);
            for (uint32_t t = 1; t <= 3; ++t)
                g_game->manageBosses(t);
            if (g_game->bossCharge()[0].due != 0 || !g_game->pendingFx().empty() ||
                boss.state() == CBoss::BossState::Charge)
            {
                LOGE("charge: off-line boss armed anyway");
                return false;
            }
        }

        // §7.2 the tell precedes the fire: Charge only at due, direction
        // locked to facingTo at the fire tick, no homing mid-run
        {
            bossData_t d = base;
            d.skills[0].cooldown = 5;
            CBoss &boss = chargeWorld(d, 10, 4);
            for (uint32_t t = 1; t <= 8; ++t)
                g_game->manageBosses(t);
            g_game->manageBosses(9); // due edge: fire
            const auto &rec = g_game->bossCharge()[0];
            int puffs = 0;
            for (const fx_t &fx : g_game->getFx())
                puffs += fx.effectID == FX_DUST_PUFF;
            if (boss.state() != CBoss::BossState::Charge || rec.phase != 1 ||
                rec.due != 0 || rec.cdUntil != 9u + 5u || rec.steps != 0 ||
                rec.dir != static_cast<uint8_t>(JoyAim::AIM_RIGHT) ||
                rec.dmg != rowDmg || puffs != 1)
            {
                LOGE("charge: fire edge wrong: state %d phase %d due %u cd %u dir %d dmg %d puffs %d",
                     static_cast<int>(boss.state()), static_cast<int>(rec.phase), rec.due,
                     rec.cdUntil, static_cast<int>(rec.dir), static_cast<int>(rec.dmg), puffs);
                return false;
            }
            // the player steps off-row mid-run: the locked line marches on
            g_game->player().move(2, 7);
            for (uint32_t t = 10; t <= 11; ++t)
                g_game->manageBosses(t);
            if (boss.x() != 18 || boss.y() != 8 || rec.steps != 2 ||
                rec.phase != 1 || rec.dir != static_cast<uint8_t>(JoyAim::AIM_RIGHT))
            {
                LOGE("charge: run drifted off the locked line: (%d,%d) steps %d",
                     static_cast<int>(boss.x()), static_cast<int>(boss.y()),
                     static_cast<int>(rec.steps));
                return false;
            }
        }

        // §7.3 the run steps at chargeSpeed; a wall in the locked line
        // stops it back in Chase without contact (distance stays 2)
        {
            bossData_t d = base;
            d.skills[0].cooldown = 100; // no re-arm inside the window
            CBoss &boss = chargeWorld(d, 10, 4);
            CGame::getMap().set(9, 4, tileOf(TYPE_WALLS));
            for (uint32_t t = 1; t <= 8; ++t)
                g_game->manageBosses(t); // approach probes tiles 5-8 only
            g_game->manageBosses(9);     // fire: locked RIGHT at x=16
            g_game->manageBosses(10);    // step probes the new tile (9,4): wall
            const auto &rec = g_game->bossCharge()[0];
            if (rec.phase != 0 || rec.steps != 0 ||
                boss.state() != CBoss::BossState::Chase || boss.x() != 16 ||
                boss.distance(g_game->player()) != 2)
            {
                LOGE("charge: obstacle stop failed: phase %d steps %d state %d x %d",
                     static_cast<int>(rec.phase), static_cast<int>(rec.steps),
                     static_cast<int>(boss.state()), static_cast<int>(boss.x()));
                return false;
            }
            // inert afterwards: the cooldown blocks any re-arm and the
            // greedy fallback has no free axis (right walled, row level)
            for (uint32_t t = 11; t <= 12; ++t)
                g_game->manageBosses(t);
            if (rec.due != 0 || rec.phase != 0 || boss.x() != 16)
            {
                LOGE("charge: record leaked past the obstacle stop");
                return false;
            }
        }

        // §7.4 the contact lands exactly one hit through the shared
        // addHealth gate, ends the charge, and the next overlap tick is quiet
        {
            bossData_t d = base; // damageOvr -1 -> the registry row damage
            CBoss &boss = chargeWorld(d, 10, 4);
            g_game->addHealth(200); // health boots at 0; cap = maxHealth()
            // blank test map has no diamonds/goal boss -> level "completed"
            // -> the addHealth above latched S_CLOSURE, which no-ops damage
            g_game->stats().set(S_CLOSURE, 0);
            for (uint32_t t = 1; t <= 12; ++t)
                g_game->manageBosses(t); // contact at 12 ends the run
            const auto &rec = g_game->bossCharge()[0];
            const int after = g_game->health();
            int rings = 0;
            for (const fx_t &fx : g_game->getFx())
                rings += fx.effectID == FX_IMPACT_RING;
            if (after != 200 - rowDmg || rec.phase != 0 || rings != 1 ||
                boss.state() != CBoss::BossState::Chase)
            {
                LOGE("charge: contact dealt %d (want %d), rings %d, phase %d",
                     200 - after, rowDmg, rings, static_cast<int>(rec.phase));
                return false;
            }
            g_game->manageBosses(13); // still overlapping: no second dip
            if (g_game->health() != after)
            {
                LOGE("charge: double dip on the overlap tick");
                return false;
            }
        }
        // §7.4 invulnerable: the i-frame gate voids the hit but the charge
        // still ends on overlap (§5.5 -- never pin an i-framed player)
        {
            bossData_t d = base;
            CBoss &boss = chargeWorld(d, 10, 4);
            g_game->stats().set(S_PLAYER_HURT, CGame::HurtStart);
            g_game->addHealth(200);
            g_game->stats().set(S_CLOSURE, 0); // same closure latch as above
            const int before = g_game->health();
            for (uint32_t t = 1; t <= 12; ++t)
                g_game->manageBosses(t);
            const auto &rec = g_game->bossCharge()[0];
            if (g_game->health() != before || rec.phase != 0 ||
                boss.state() != CBoss::BossState::Chase)
            {
                LOGE("charge: invulnerable contact must void the hit and end the run");
                return false;
            }
        }

        // §7.5 cooldown: re-arm blocked until cdUntil (= fire + cooldown);
        // rate=0 declares the slot without ever arming it
        {
            bossData_t d = base;
            d.skills[0].cooldown = 5;
            CBoss &boss = chargeWorld(d, 10, 4);
            g_game->addHealth(200);            // the contact at tick 12 must not kill
            g_game->stats().set(S_CLOSURE, 0); // same closure latch as above
            for (uint32_t t = 1; t <= 12; ++t)
                g_game->manageBosses(t); // fire 9, contact ends 12
            auto &rec = g_game->bossCharge()[0];
            if (rec.phase != 0 || boss.state() != CBoss::BossState::Chase)
            {
                LOGE("charge: run did not end on contact");
                return false;
            }
            g_game->manageBosses(13); // 13 < cdUntil 14: still blocked
            if (rec.due != 0)
            {
                LOGE("charge: re-arm inside the cooldown (tick 13)");
                return false;
            }
            g_game->manageBosses(14); // 14 >= cdUntil: arms again
            if (rec.due != 14 + TELL_LEAD)
            {
                LOGE("charge: cooldown never expired (due %u)", rec.due);
                return false;
            }
        }
        {
            bossData_t d = base;
            d.skills[0].rate = 0;
            CBoss &boss = chargeWorld(d, 10, 4);
            for (uint32_t t = 1; t <= 4; ++t)
            {
                g_game->manageBosses(t);
                if (g_game->bossCharge()[0].due != 0 || !g_game->pendingFx().empty() ||
                    boss.state() != CBoss::BossState::Chase)
                {
                    LOGE("charge: rate=0 slot armed at tick %u", t);
                    return false;
                }
            }
        }

        // §7.6 phase gating: the slot's mask must cover the boss phase
        // (hp 10, one 50% switch, mask = phase 2 only)
        {
            bossData_t d = base;
            d.phaseCount = 1;
            d.phasePct[0] = 50;
            d.skills[0].phaseMask = 0x2;         // phase 2 only
            CBoss &boss = chargeWorld(d, 10, 4); // m_initialHp = maxHp() = 10
            for (uint32_t t = 1; t <= 3; ++t)
                g_game->manageBosses(t); // phase 1: the mask blocks the arm
            if (g_game->bossCharge()[0].due != 0 || !g_game->pendingFx().empty())
            {
                LOGE("charge: phase-1 boss armed under a phase-2 mask");
                return false;
            }
            boss.sustainDamage(6); // hp 4 -> 40% -> phase 2; sets Hurt
            boss.setState(CBoss::BossState::Chase);
            g_game->manageBosses(4);
            if (g_game->bossCharge()[0].due != 4 + TELL_LEAD)
            {
                LOGE("charge: phase-2 mask did not unlock the slot");
                return false;
            }
        }

        // §7.7 stale drop: a state change mid-tell clears the due, and the
        // dropped tell never fires (the Hurt boss never reaches the cast)
        {
            bossData_t d = base;
            CBoss &boss = chargeWorld(d, 10, 4);
            g_game->manageBosses(1); // arm: due = 9
            if (g_game->bossCharge()[0].due != 1 + TELL_LEAD)
            {
                LOGE("charge: arm failed in the stale-drop setup");
                return false;
            }
            boss.setState(CBoss::BossState::Hurt); // flinch mid-tell
            g_game->manageBosses(2);
            if (g_game->bossCharge()[0].due != 0)
            {
                LOGE("charge: stale tell survived the state change");
                return false;
            }
            for (uint32_t t = 3; t <= 4; ++t)
                g_game->manageBosses(t);
            if (g_game->bossCharge()[0].due != 0 ||
                boss.state() == CBoss::BossState::Charge)
            {
                LOGE("charge: dropped tell fired anyway");
                return false;
            }
        }

        // §7.8 self-heal: a mid-charge save restores Charge with an empty
        // record; the next manage tick demotes it (the record is not saved)
        {
            bossData_t d = base;
            d.skills[0].rate = 0; // keep the demotion assertion clean
            CBoss &boss = chargeWorld(d, 10, 4);
            boss.setState(CBoss::BossState::Charge);
            g_game->manageBosses(1);
            const auto &rec = g_game->bossCharge()[0];
            if (boss.state() != CBoss::BossState::Chase || rec.due != 0 ||
                rec.phase != 0)
            {
                LOGE("charge: Charge-with-empty-record did not self-heal");
                return false;
            }
        }
        return true;
    }

    // end-to-end on real data (plan fx-boss-skills): ini skill lines +
    // data/fx hitboxes loaded -> cast trigger -> tickFx collision drops the
    // registry damage. MAIN/contact damage zeroed and per-frame boxes hidden
    // so the fx skill is the only damage source. Skip-guarded on data/.
    bool testBossSkillEndToEnd()
    {
        const bossData_t *all = bossFixture();
        if (!all || !std::filesystem::exists(AssetMan::getPrefix() + "fx/LIGHTNING_STRIKE.json"))
            return true;
        loadFxSkills(AssetMan::getPrefix() + "fx");
        const bossData_t *decl = pickBoss(
            all, [](const bossData_t &d)
            {
                for (uint8_t i = 0; i < d.skillCount; ++i)
                    if (g_skillDefs[d.skills[i].skill].kind == SKILL_FX)
                        return true;
                return false;
            });
        if (!decl)
        {
            LOGE("skill e2e: no boss in bosses.ini declares a SKILL_FX slot");
            return false;
        }
        const sprite_hitbox_t *savedHb = g_hitboxes;
        const int savedCount = g_hitboxCount;
        g_hitboxes = nullptr;
        g_hitboxCount = 0; // no authored per-frame boxes: MAIN contact only

        bossData_t data = *decl;
        data.damage = 0; // MAIN contact cannot hurt: fx skills are the only source
        // tuning-proof the scenario: phase gating (ini `phase=` / `phase switch
        // at`) has dedicated M1/M2 coverage; here a gated slot would strand the
        // run — the boss never drops below its own threshold, so the fx skill
        // never casts and the damage-only-by-fx loop times out
        data.phaseCount = 0;
        for (uint8_t i = 0; i < data.skillCount; ++i)
            data.skills[i].phaseMask = 0xFFFFFFFFu;
        resetWorld();
        auto &bosses = g_game->getBosses();
        bosses.emplace_back(8, 8, &data); // world tile (4,4)
        bosses.back().setState(CBoss::BossState::Chase);
        g_game->player().move(4, 12); // 8 tiles: chase range, out of contact
        g_game->addHealth(100);
        const int base = g_game->health();
        bool fxSeen = false;
        int drop = 0;
        for (uint32_t t = 1; t <= 600; ++t)
        {
            g_game->manageBosses(t);
            for (const fx_t &fx : g_game->getFx())
                fxSeen = fxSeen || skillForFx(fx.effectID) != nullptr;
            g_game->tickFx();
            if (g_game->health() < base)
            {
                drop = base - g_game->health();
                break;
            }
        }
        g_hitboxes = savedHb;
        g_hitboxCount = savedCount;
        const int dmgA = g_skillDefs[2].damage; // LIGHTNING_STRIKE
        const int dmgB = g_skillDefs[3].damage; // METEOR
        if (!fxSeen || (drop != dmgA && drop != dmgB))
        {
            LOGE("skill e2e: fxSeen=%d first drop=%d want %d or %d", fxSeen, drop, dmgA, dmgB);
            return false;
        }
        return true;
    }

    // handleBossHitboxContact: player tile under the MAIN hitbox takes damage
    bool testBossHitboxContact()
    {
        const bossData_t *all = bossFixture();
        if (!all)
            return true;
        const bossData_t *data = pickBoss(
            all, [](const bossData_t &d)
            { return d.damage > 0 && d.damage < 100 && d.is_goal; });
        if (!data)
        {
            LOGE("boss contact: no goal bossdata with 0 < damage < 100");
            return false;
        }
        resetWorld();
        auto &bosses = g_game->getBosses();
        bosses.emplace_back(12, 12, data); // MAIN hitbox covers world tile (6,6)
        // pending goal boss keeps checkClosure off after addHealth
        g_game->addHealth(100); // health boots at 0; make the hit observable
        g_game->player().move(6, 6); // contact is player-position driven (P0)
        const int before = g_game->health();
        g_game->manageBosses(1); // contact runs ahead of the speed gate
        if (g_game->health() >= before)
        {
            LOGE("boss contact: health %d unchanged from %d (primary damage %d)",
                 g_game->health(), before, data->damage);
            return false;
        }
        return true;
    }

    // canMove must gate every world tile the hitbox newly covers, not just
    // the anchor tile's row/column: a half-tile step must never slide the
    // hitbox's far edge into a blocking tile (icecube collision bug)
    bool testBossHalfTileEdge()
    {
        const bossData_t *all = bossFixture();
        if (!all)
            return true;
        const bossData_t *data = pickBoss(
            all, [](const bossData_t &d)
            { return d.hitbox.width >= 2 && d.hitbox.width % 2 == 0; });
        if (!data)
        {
            LOGI("boss half-step: no even-width bossdata, skipping");
            return true;
        }
        resetWorld();
        auto &bosses = g_game->getBosses();
        bosses.emplace_back(4, 4, data); // anchor on an even half-tile coord
        CBoss &boss = bosses.back();
        CMap &map = CGame::getMap();
        if (!boss.canMove(JoyAim::AIM_RIGHT))
        {
            LOGE("boss half-step: free move rejected on a blank map");
            return false;
        }
        // wall off the tile the far edge would newly cover on one step right
        const int edgeTile = (4 + data->hitbox.width) / 2;
        if (edgeTile >= MAP_SIZE)
            return true;
        const uint16_t wall = tileOf(TYPE_WALLS);
        for (int ty = 4 / 2; ty <= (4 + data->hitbox.height - 1) / 2; ++ty)
            map.set(edgeTile, ty, wall);
        if (boss.canMove(JoyAim::AIM_RIGHT))
        {
            LOGE("boss half-step: canMove let the hitbox edge into solid tile %d", edgeTile);
            return false;
        }
        return true;
    }

    // walkbox modes in canMove (plan docs/plans/arachine-hurtbox-walkbox-plan.md
    // §3): static rect (smaller footprint, negative-edge rejection, mirrored
    // reflection) and combined/custom margin quads (per-frame stage,
    // aim-family aggregate fallback). CUSTOM shares the quad code path with
    // COMBINED; its WALK-box sourcing is pinned in t_bossdata.
    bool testBossWalkboxModes()
    {
        const bossData_t *all = bossFixture();
        if (!all)
            return true;
        const bossData_t *data = pickBoss(
            all, [](const bossData_t &d)
            { return d.hitbox.width >= 4 && d.hitbox.width <= 8 &&
                     d.hitbox.width % 2 == 0 && d.hitbox.height >= 2; });
        if (!data)
        {
            LOGI("boss walkbox: no suitable bossdata, skipping");
            return true;
        }
        resetWorld();
        CMap &map = CGame::getMap();
        const uint16_t wall = tileOf(TYPE_WALLS);

        bossData_t d = *data; // lives as long as the local bosses below
        const int w = d.hitbox.width;
        const int h = d.hitbox.height;

        // --- static: a smaller rect admits what the anchor box refused ---
        const int edgeTile = (4 + w) / 2;
        for (int ty = 4 / 2; ty <= (4 + h - 1) / 2; ++ty)
            map.set(edgeTile, ty, wall);
        CBoss anchor(4, 4, &d); // NORMAL: blocked by the wall
        if (anchor.canMove(JoyAim::AIM_RIGHT))
        {
            LOGE("boss walkbox: normal mode slipped past wall tile %d", edgeTile);
            return false;
        }
        d.walkboxMode = BossData::WALKBOX_STATIC;
        d.walkbox = hitbox_t{0, 0, w - 2, h, static_cast<int>(BossData::HitBoxType::WALK)};
        CBoss narrow(4, 4, &d);
        if (!narrow.canMove(JoyAim::AIM_RIGHT))
        {
            LOGE("boss walkbox: narrower static rect refused a free step");
            return false;
        }

        // --- static: negative left edge fails the bounds check ---
        d.walkbox = hitbox_t{-8, 0, w, h, static_cast<int>(BossData::HitBoxType::WALK)};
        if (narrow.canMove(JoyAim::AIM_LEFT))
        {
            LOGE("boss walkbox: static box overhanging x<0 admitted a move");
            return false;
        }
        d.walkboxMode = BossData::WALKBOX_NORMAL;
        if (!narrow.canMove(JoyAim::AIM_LEFT))
            return false; // normal box fits; the rejection above was the offset

        // --- static rect is the anchor: identical under mirrored aims ---
        {
            d.aims = 3;
            d.mirror = AIM_LEFT;
            d.walkboxMode = BossData::WALKBOX_STATIC;
            d.walkbox = hitbox_t{4, 0, 2, h, static_cast<int>(BossData::HitBoxType::WALK)};
            CBoss m10(10, 4, &d); // rect sits right of the legacy anchor point
            for (int ty = 4 / 2; ty <= (4 + h - 1) / 2; ++ty)
                map.set(1, ty, wall);
            if (!m10.canMove(AIM_RIGHT))
            {
                LOGE("boss walkbox: unmirrored RIGHT blocked by the far wall");
                return false;
            }
            // mirrored aim: the rect must NOT reflect toward the tile-1 wall
            if (!m10.canMove(AIM_LEFT))
            {
                LOGE("boss walkbox: static rect mirrored away from the anchor");
                return false;
            }
            d.aims = 1;
        }

        // --- combined margin quads: frame stage, aggregate fallback ---
        d.walkboxMode = BossData::WALKBOX_NORMAL;
        for (int ty = 4 / 2; ty <= (4 + h - 1) / 2; ++ty)
            map.set(2, ty, wall);
        CBoss margin(8, 4, &d); // left margin 2 reaches tile 2; bare edge stays on 3
        if (!margin.canMove(AIM_LEFT))
        {
            LOGE("boss walkbox: normal mode left edge reached the tile 2 wall");
            return false;
        }
        d.moving.base = 0;
        d.moving.lenght = 2;
        d.aims = 1;
        static const BossData::walkQuad_t framePlusAgg[] = {
            {d.sheet * BossData::SHEET_SPACER, 2, 0, 0, 0}, // slot 0, framePtr 0
            {-1, 0, 0, 0, 0}};
        static const BossData::walkQuad_t aggOnly[] = {{-1, 2, 0, 0, 0}};
        d.walkboxMode = BossData::WALKBOX_COMBINED;
        d.walkQuads = framePlusAgg;
        d.walkQuadCount = 2;
        if (margin.canMove(AIM_LEFT))
        {
            LOGE("boss walkbox: combined left margin did not reach the tile 0 wall");
            return false;
        }
        d.walkQuads = aggOnly; // no frame entry: aggregate stage applies
        d.walkQuadCount = 1;
        if (margin.canMove(AIM_LEFT))
        {
            LOGE("boss walkbox: aggregate margin fallback not applied");
            return false;
        }
        d.walkQuads = nullptr;
        d.walkQuadCount = 0;

        // --- walkbox only: zero-size hitbox, the rect alone gates motion
        // and must sit at the same spot on mirrored and unmirrored aims ---
        {
            bossData_t e = d;
            e.hitbox = hitbox_t{0, 0, 0, 0, 0};
            e.walkboxMode = BossData::WALKBOX_STATIC;
            e.walkbox = hitbox_t{4, 0, 6, 6, static_cast<int>(BossData::HitBoxType::WALK)};
            e.aims = 3;
            e.mirror = AIM_LEFT;
            CBoss only(10, 6, &e); // rect at the anchor: tiles 5..7 x 3..5
            for (int ty = 6 / 2; ty <= (6 + 6 - 1) / 2; ++ty)
            {
                map.set(8, ty, wall); // rect right edge: RIGHT must stop
                map.set(3, ty, wall); // trap: only reachable if the rect mirrors
            }
            if (only.canMove(AIM_RIGHT))
            {
                LOGE("boss walkbox: walkbox-only RIGHT stepped past its edge");
                return false;
            }
            if (!only.canMove(AIM_LEFT))
            {
                LOGE("boss walkbox: mirrored aim shifted the walkbox-only rect");
                return false;
            }

            // Arachine numbers: hitbox 0,0,0,0 + walkbox 2,2,14,10 STATIC.
            // m_x/m_y sit at the authored rect's origin (anchorBox
            // fallback), so the rect spans [m, m+14) x [m, m+10) half-tiles.
            // Wall two full tiles under the rect bottom = 4 half-steps.
            bossData_t f = e;
            f.walkbox = hitbox_t{2, 2, 14, 10, static_cast<int>(BossData::HitBoxType::WALK)};
            f.aims = 1;
            CBoss arach(2, 2, &f); // rect tiles 1..7 x 1..5
            for (int tx = 1; tx <= 7; ++tx)
                map.set(tx, 8, wall);
            int steps = 0;
            while (steps < 6 && arach.canMove(AIM_DOWN))
            {
                arach.move(AIM_DOWN);
                ++steps;
            }
            if (steps != 4)
            {
                LOGE("boss walkbox: Arachine rect took %d down steps, expected 4", steps);
                return false;
            }
        }

        // --- per-frame WALK box takes precedence over the mode-derived
        // footprint: the frame's WALK box IS the primary walkbox (plan
        // docs/plans/arachine-hurtbox-walkbox-plan.md §4) ---
        {
            resetWorld();
            bossData_t g{};
            g.name = "fwb";
            g.type = 0;
            g.hp = 2;
            g.speed = 1;
            g.aims = 1;
            g.hitbox = hitbox_t{0, 0, 4, 4, 0}; // anchor: tiles 2..3 x 3..4 at (4,6)
            g.moving.base = 0;
            g.moving.lenght = 1;
            CBoss fwboss(4, 6, &g);
            fwboss.setState(CBoss::Chase); // walk seq: frame 0 for any aim
            // wall column 6, rows 3..4: outside the anchor box, inside the
            // frame WALK box [4,12) x [6,10) half-tiles
            for (int ty = 3; ty <= 4; ++ty)
                map.set(6, ty, wall);

            static sprite_hitbox_t fwbStub;
            const sprite_hitbox_t *savedHb = g_hitboxes;
            const int savedCount = g_hitboxCount;
            fwbStub.spriteID = g.sheet * BossData::SHEET_SPACER; // frame 0
            fwbStub.count = 1;
            fwbStub.hitboxes[0] =
                hitbox_t{0, 0, 8, 4, static_cast<int>(BossData::HitBoxType::WALK)};
            g_hitboxes = &fwbStub;
            g_hitboxCount = 1;

            // one step right: the frame box edge reaches the column-6 wall
            if (fwboss.canMove(AIM_RIGHT))
            {
                LOGE("boss walkbox: frame WALK box slipped past the column 6 wall");
                g_hitboxes = savedHb;
                g_hitboxCount = savedCount;
                return false;
            }
            // retype to non-WALK: the mode-derived footprint (4x4 anchor)
            // stays clear of the wall and passes
            fwbStub.hitboxes[0].type = static_cast<int>(BossData::HitBoxType::MAIN);
            if (!fwboss.canMove(AIM_RIGHT))
            {
                LOGE("boss walkbox: mode footprint refused without a frame WALK box");
                g_hitboxes = savedHb;
                g_hitboxCount = savedCount;
                return false;
            }
            g_hitboxes = savedHb;
            g_hitboxCount = savedCount;
        }
        return true;
    }

    // D26/P2: key->bucket ops: co-located actors, per-index add/remove,
    // no overwrite-displacement
    bool testGridBuckets()
    {
        resetWorld();
        auto &mons = g_game->getMonsters();
        const uint16_t cube = tileOf(TYPE_ICECUBE);
        mons.emplace_back(Pos{5, 5}, getTileDef(cube).type);
        mons.emplace_back(Pos{5, 5}, getTileDef(cube).type);
        g_game->rebuildMonsterGrid();

        const auto *bucket = g_game->findMonstersAt(5, 5);
        if (!bucket || bucket->size() != 2)
        {
            LOGE("grid buckets: co-located actors not both keyed");
            return false;
        }
        if (g_game->findMonsterAt(5, 5) != bucket->front())
        {
            LOGE("grid buckets: findMonsterAt is not the bucket front");
            return false;
        }

        // moving one occupant relocates only its own index; the other
        // stays keyed (the old single-index overwrite made it invisible)
        if (!g_game->shadowActorMove(mons[0], AIM_DOWN))
        {
            LOGE("grid buckets: shadowActorMove refused");
            return false;
        }
        if (g_game->findMonsterAt(5, 5) != 1 || g_game->findMonsterAt(5, 6) != 0)
        {
            LOGE("grid buckets: move displaced the co-located actor");
            return false;
        }

        // removing the last occupant prunes the key entirely
        g_game->deleteMonster(1);
        if (g_game->findMonstersAt(5, 5) != nullptr)
        {
            LOGE("grid buckets: empty bucket not pruned");
            return false;
        }
        return true;
    }

    // actor freeze mechanic (M1, docs/plans/actor_freeze_concept.md):
    // hub type gate + repeat throttle, gate immobility + timer decay and
    // the held animz frame snapshot (plain + special-case draw paths).
    bool testActorFreeze()
    {
        resetWorld();
        CAnimator *animator = g_game->getAnimator();
        if (!animator)
        {
            LOGE("freeze: game animator missing");
            return false;
        }
        animator->animate(); // seed m_tileMainLayer from the animz rows

        // type gate: hazard actors are freeze-immune
        const uint16_t barrelTile = tileOf(TYPE_BARREL);
        CActor &barrel = spawn(barrelTile, TYPE_BARREL, 8, 8, AIM_UP);
        g_game->freezeActor(barrel, 10);
        if (barrel.isFrozen())
        {
            LOGE("freeze: barrel was frozen");
            return false;
        }

        // plain animated mob (TILES_DEICO rides a g_animzSeq row)
        CActor &mob = spawn(TILES_DEICO, TYPE_MONSTER, 5, 5, AIM_UP);
        if (animator->at(TILES_DEICO) == CAnimator::NO_ANIMZ)
        {
            LOGE("freeze: DEICO has no animz row to hold");
            return false;
        }
        g_game->freezeActor(mob, 10);
        if (!mob.isFrozen() || mob.freezeTimer() != 10)
        {
            LOGE("freeze: mob not frozen or timer %u; expecting 10", mob.freezeTimer());
            return false;
        }
        const uint16_t held = mob.heldAnim();
        if (held == CActor::NO_HELD_ANIM)
        {
            LOGE("freeze: plain mob holds no frame");
            return false;
        }
        // throttle: a re-hit while frozen neither re-slaves the clock nor
        // re-snapshots the held frame
        g_game->freezeActor(mob, 50);
        if (mob.freezeTimer() != 10 || mob.heldAnim() != held)
        {
            LOGE("freeze: repeat hit re-slaved the state");
            return false;
        }
        // held frame is immutable while the species clock runs on
        bool clockMoved = false;
        for (int i = 0; i < 8 && !clockMoved; ++i)
        {
            animator->animate();
            clockMoved = animator->at(TILES_DEICO) != held;
        }
        if (!clockMoved)
            LOGW("freeze: DEICO clock did not advance; held-frame check is weak");
        if (mob.heldAnim() != held)
        {
            LOGE("freeze: held frame drifted with the global clock");
            return false;
        }
        // gate: no AI dispatch, no movement; the timer decays in
        // decTimers() (M2: one decay site for every CActor)
        auto tick = []
        {
            g_game->decTimers();
            g_game->manageMonsters(TICKS_ALL);
        };
        tick();
        if (!expectPos("freeze: frozen mob moved", mob, 5, 5))
            return false;
        if (mob.freezeTimer() != 9)
        {
            LOGE("freeze: timer %u after one decay tick; expecting 9", mob.freezeTimer());
            return false;
        }
        tick(); // 8
        tick(); // 7
        if (mob.freezeTimer() != 7 || mob.heldAnim() != held)
        {
            LOGE("freeze: held/timer wrong mid-freeze");
            return false;
        }
        for (int i = 0; i < 7; ++i) // thaw on the last one
            tick();
        if (mob.isFrozen() || mob.heldAnim() != CActor::NO_HELD_ANIM)
        {
            LOGE("freeze: thaw left frozen state behind");
            return false;
        }

        // special-case mob (TILES_INSECT1 draws the calcSpecialFrame row)
        resetWorld();
        animator->animate();
        if (!animator->isSpecialCase(TILES_INSECT1))
        {
            LOGE("freeze: INSECT1 is no longer a special case");
            return false;
        }
        CActor &bug = spawn(TILES_INSECT1, TYPE_MONSTER, 5, 5, AIM_DOWN);
        g_game->freezeActor(bug, 10);
        const animzInfo_t info = animator->getSpecialInfo(TILES_INSECT1);
        const uint16_t want = static_cast<int>(AIM_DOWN) * info.frames + info.base + info.offset;
        if (bug.heldAnim() != want)
        {
            LOGE("freeze: special-case held %u; expecting %u", bug.heldAnim(), want);
            return false;
        }
        return true;
    }
}

bool test_game_ai()
{
    struct
    {
        bool (*fct)();
        const char *name;
    } scenarios[] = {
        {testIdleAttr, "idle attr"},
        {testEggWakeTell, "egg wake tell"},
        {testSpeedGating, "speed gating"},
        {testMonsterContact, "monster contact"},
        {testDrone, "drone"},
        {testCrusher, "crusher"},
        {testIceCube, "icecube"},
        {testMonsterV3, "monsterV3"},
        {testGhost, "ghost"},
        {testPlayerCellOccupancy, "player cell occupancy"},
        {testPatrolFlaglessGolden, "patrol flagless golden"},
        {testPatrolLegFailFallsBack, "patrol leg-fail fallback"},
        {testPatrolEngages, "patrol engages"},
        {testPatrolEdgeOrigin, "patrol edge origin"},
        {testPatrolDeterminism, "patrol determinism"},
        {testVamPlant, "vamplant"},
        {testEggHatch, "egg hatch"},
        {testIdentityFollowsStamp, "identity follows stamp"},
        {testBullet, "bullet"},
        {testBulletLOSTrack, "bullet LOS track"},
        {testBarrelBlast, "barrel blast"},
        {testBarrelFuse, "barrel fuse"},
        {testBombPickup, "bomb pickup"},
        {testBombThrow, "bomb throw"},
        {testBombFuse, "bomb fuse"},
        {testBombBlast, "bomb blast"},
        {testBombChainRespawn, "bomb chain respawn"},
        {testSpawns, "spawns"},
        {testSpawnsBlocked, "spawns blocked"},
        {testSpawnsPlayerBlocked, "spawns blocked by player"},
        {testBossStates, "boss states"},
        {testHiddenBossBlast, "hidden boss blast"},
        {testDeadBossDamage, "dead boss damage"},
        {testIceCubeBossHurt, "ice cube boss hurt"},
        {testIceCubeSlideBossHurt, "ice cube slide boss hurt"},
        {testBossPath, "boss path"},
        {testBossNoPark, "boss park toggle"},
        {testBossBullet, "boss bullet"},
        {testBossHitboxContact, "boss hitbox contact"},
        {testBossSkillCast, "boss skill cast"},
        {testBossCharge, "boss charge"},
        {testBossSkillEndToEnd, "boss skill end-to-end"},
        {testBossHalfTileEdge, "boss half-tile edge"},
        {testBossWalkboxModes, "boss walkbox modes"},
        {testGridBuckets, "grid buckets"},
        {testActorFreeze, "actor freeze"},
    };

    int failed = 0;
    for (const auto &s : scenarios)
    {
        if (!s.fct())
        {
            LOGE("game_ai scenario failed: %s", s.name);
            ++failed;
        }
    }

    // leave minimal singleton state for anything that still runs after us
    resetWorld();
    g_game->getMonsters().clear();
    g_game->rebuildMonsterGrid();
    CGame::getMap().resize(1, 1, TILES_BLANK, true);
    return failed == 0;
}
