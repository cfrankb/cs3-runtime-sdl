/*
    cs3-runtime-sdl
    Copyright (C) 2025 Francois Blanchette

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
#include "../../src/attr.h"
#include "../../src/boss.h"
#include "../../src/game.h"
#include "../../src/gamestats.h"
#include "../../src/joyaim.h"
#include "../../src/logger.h"
#include "../../src/map.h"
#include "../../src/sprtypes.h"
#include "../../src/tilesdata.h"
#include "../../src/tilesdefs.h"
#include "../../src/valstore.h"
#include "t_teleport.h"

// TILES_TELEPORT rules from game.cpp (docs/plans/teleport _tile.md,
// rulings 2026-12-29): pair resolution by shared attr, activation on
// the step-onto, transit lock + iframe pin, materialize with the
// camera snap, occupied-destination deny, unpaired cells as plain
// floor, attr persistence through manageTrigger and the monster
// AI_TELEPORT gate.
// Mutates the CGame singleton; the harness resets map/stats per scenario.

namespace
{
    constexpr int MAP_SIZE = 12;
    constexpr uint8_t PAIR_A = ATTR_TELEPORT_MIN; // 0x80
    constexpr uint8_t PAIR_B = static_cast<uint8_t>(ATTR_TELEPORT_MIN + 1); // 0x81

    CGame *g_game = nullptr;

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
        g_game->getFx().clear();
        g_game->resetStats();
        g_game->clearEvents();
        g_game->player().move(MAP_SIZE - 1, MAP_SIZE - 1);
        // mirror loadLevel: the real player is TYPE_PLAYER and canMove
        // only admits the player list on that type (t_game_ai pattern)
        g_game->player().setType(TYPE_PLAYER);
        g_game->rebuildMonsterGrid(); // flush stale entries of cleared actors
    }

    void placePlayer(const int x, const int y)
    {
        g_game->player().move(static_cast<uint8_t>(x), static_cast<uint8_t>(y));
    }

    // plant a TILES_TELEPORT cell carrying pair attr at (x, y)
    void plantTeleport(const int x, const int y, const uint8_t attr)
    {
        CMap &map = CGame::getMap();
        map.set(static_cast<uint8_t>(x), static_cast<uint8_t>(y), TILES_TELEPORT);
        map.setAttr(static_cast<uint8_t>(x), static_cast<uint8_t>(y), attr);
    }

    // plant `tile` under a matching actor; keeps grid/vector in sync
    // (t_game_ai spawn pattern)
    CActor &spawn(const uint16_t tile, const uint8_t type, const int x, const int y, const JoyAim aim)
    {
        auto &monsters = g_game->getMonsters();
        monsters.emplace_back(CActor(Pos{static_cast<int16_t>(x), static_cast<int16_t>(y)}, type, aim));
        monsters.back().setTileID(tile); // identity travels with the actor (P0)
        g_game->rebuildMonsterGrid();
        return monsters.back();
    }

    bool testPairActivation()
    {
        resetWorld();
        plantTeleport(5, 5, PAIR_A);
        plantTeleport(7, 5, PAIR_A);
        placePlayer(4, 5);

        if (!g_game->move(AIM_RIGHT))
        {
            LOGE("activation: step onto the paired teleporter was denied");
            return false;
        }
        const int transit = static_cast<int>(getValStore(ID_TELEPORT_TIMER));
        if (g_game->stats().get(S_TELEPORT_TIMER) != transit)
        {
            LOGE("activation: timer %d; expected %d",
                 g_game->stats().get(S_TELEPORT_TIMER), transit);
            return false;
        }
        if (g_game->stats().get(S_PLAYER_HURT) != CGame::HurtStart)
        {
            LOGE("activation: iframe flag was not raised");
            return false;
        }
        // the player still stands on the SOURCE cell: materialize happens
        // at timer expiry (decTimers), not on the step
        if (g_game->player().pos() != Pos{5, 5})
        {
            LOGE("activation: player materialized too early");
            return false;
        }
        // attr persistence: manageTrigger must not clear the pair links
        CMap &map = CGame::getMap();
        if (map.getAttr(5, 5) != PAIR_A || map.getAttr(7, 5) != PAIR_A)
        {
            LOGE("activation: manageTrigger cleared a teleport attr");
            return false;
        }
        if (g_game->takeCameraSnap())
        {
            LOGE("activation: camera snap raised before materialize");
            return false;
        }
        // a level reset mid-transit cancels it (resetStats clears the slot)
        g_game->resetStats();
        if (g_game->stats().get(S_TELEPORT_TIMER) != 0)
        {
            LOGE("activation: resetStats did not clear the transit timer");
            return false;
        }
        return true;
    }

    bool testTransitLockAndMaterialize()
    {
        resetWorld();
        plantTeleport(5, 5, PAIR_A);
        plantTeleport(7, 5, PAIR_A);
        placePlayer(4, 5);
        if (!g_game->move(AIM_RIGHT))
        {
            LOGE("transit: setup step was denied");
            return false;
        }
        const int transit = static_cast<int>(getValStore(ID_TELEPORT_TIMER));

        // input lock: every direction is denied while the timer runs
        const JoyAim aims[] = {AIM_UP, AIM_DOWN, AIM_LEFT, AIM_RIGHT};
        for (const JoyAim aim : aims)
        {
            if (g_game->move(aim))
            {
                LOGE("transit: move() accepted input mid-transit");
                return false;
            }
        }
        if (g_game->player().pos() != Pos{5, 5})
        {
            LOGE("transit: player slid off the source cell during the lock");
            return false;
        }

        // iframe pin: simulate the mixin decay (advancePlayerPhase shaves
        // S_PLAYER_HURT every 3 ticks); one decTimers tick must re-pin it
        g_game->stats().set(S_PLAYER_HURT, CGame::HurtNone);
        g_game->decTimers();
        if (g_game->stats().get(S_PLAYER_HURT) != CGame::HurtStart)
        {
            LOGE("transit: iframe flag was not re-pinned");
            return false;
        }
        if (g_game->stats().get(S_TELEPORT_TIMER) != transit - 1)
        {
            LOGE("transit: timer did not count down");
            return false;
        }

        // run to expiry: materialize at the pair cell, snap the camera once
        for (int i = 0; i < transit + 2 && g_game->stats().get(S_TELEPORT_TIMER) > 0; ++i)
            g_game->decTimers();
        if (g_game->stats().get(S_TELEPORT_TIMER) != 0)
        {
            LOGE("transit: timer never reached zero");
            return false;
        }
        if (g_game->player().pos() != Pos{7, 5})
        {
            LOGE("transit: player did not materialize at the pair cell");
            return false;
        }
        if (!g_game->takeCameraSnap() || g_game->takeCameraSnap())
        {
            LOGE("transit: camera snap was not raised exactly once on materialize");
            return false;
        }
        // post-expiry ticks are inert: no re-materialize, timer stays 0
        g_game->decTimers();
        if (g_game->stats().get(S_TELEPORT_TIMER) != 0 || g_game->player().pos() != Pos{7, 5})
        {
            LOGE("transit: expired transit re-fired");
            return false;
        }
        return true;
    }

    bool testDenyOccupiedDestination()
    {
        resetWorld();
        plantTeleport(5, 5, PAIR_A);
        plantTeleport(7, 5, PAIR_A);
        placePlayer(4, 5);
        spawn(TILES_BLANK, TYPE_MONSTERV3, 7, 5, AIM_UP); // occupant on the pair cell

        if (g_game->move(AIM_RIGHT))
        {
            LOGE("deny: step onto a teleporter with an occupied pair was accepted");
            return false;
        }
        if (g_game->player().pos() != Pos{4, 5})
        {
            LOGE("deny: player moved despite the denial");
            return false;
        }
        if (g_game->stats().get(S_TELEPORT_TIMER) != 0)
        {
            LOGE("deny: transit armed despite the denial");
            return false;
        }
        // bump feedback mirrors the door / bomb-cap deny pattern
        if (g_game->stats().get(S_BUMP_X) != 5 || g_game->stats().get(S_BUMP_Y) != 5 ||
            g_game->stats().get(S_BUMP_TIMER) != 6)
        {
            LOGE("deny: bump feedback stats were not set");
            return false;
        }

        // the occupant leaves: the same step now commits and arms
        g_game->getMonsters().clear();
        g_game->rebuildMonsterGrid();
        if (!g_game->move(AIM_RIGHT))
        {
            LOGE("deny: step still denied after the pair cell cleared");
            return false;
        }
        if (g_game->stats().get(S_TELEPORT_TIMER) == 0)
        {
            LOGE("deny: transit not armed after the pair cell cleared");
            return false;
        }
        return true;
    }

    bool testUnpairedIsPlainFloor()
    {
        // variant A: teleporter tile without attr -- pure floor
        resetWorld();
        plantTeleport(5, 5, 0);
        placePlayer(4, 5);
        if (!g_game->move(AIM_RIGHT) || g_game->player().pos() != Pos{5, 5})
        {
            LOGE("unpaired: attr-less teleporter cell was not walkable");
            return false;
        }
        if (g_game->stats().get(S_TELEPORT_TIMER) != 0 ||
            g_game->stats().get(S_PLAYER_HURT) != CGame::HurtNone)
        {
            LOGE("unpaired: attr-less cell armed a transit");
            return false;
        }

        // variant B: attr but no partner cell -- plain floor, and the attr
        // must survive manageTrigger (the pair stays reusable)
        resetWorld();
        plantTeleport(5, 5, PAIR_A);
        placePlayer(4, 5);
        if (!g_game->move(AIM_RIGHT))
        {
            LOGE("unpaired: dangling-attr cell was not walkable");
            return false;
        }
        if (g_game->stats().get(S_TELEPORT_TIMER) != 0)
        {
            LOGE("unpaired: dangling attr armed a transit");
            return false;
        }
        if (CGame::getMap().getAttr(5, 5) != PAIR_A)
        {
            LOGE("unpaired: manageTrigger cleared the dangling attr");
            return false;
        }

        // variant C: partner exists but carries a different pair id
        resetWorld();
        plantTeleport(5, 5, PAIR_A);
        plantTeleport(7, 5, PAIR_B);
        placePlayer(4, 5);
        if (!g_game->move(AIM_RIGHT) || g_game->stats().get(S_TELEPORT_TIMER) != 0)
        {
            LOGE("unpaired: mismatched attr ids were treated as a pair");
            return false;
        }
        return true;
    }

    bool testReusableAfterMaterialize()
    {
        resetWorld();
        plantTeleport(5, 5, PAIR_A);
        plantTeleport(7, 5, PAIR_A);
        placePlayer(4, 5);
        if (!g_game->move(AIM_RIGHT))
        {
            LOGE("reuse: setup step was denied");
            return false;
        }
        const int transit = static_cast<int>(getValStore(ID_TELEPORT_TIMER));
        for (int i = 0; i < transit + 2 && g_game->stats().get(S_TELEPORT_TIMER) > 0; ++i)
            g_game->decTimers();
        if (g_game->player().pos() != Pos{7, 5})
        {
            LOGE("reuse: did not materialize");
            return false;
        }
        // step off and back on: the teleporter re-arms. consume() is NOT
        // re-run at the pair cell, so materialize cannot chain-fire.
        if (!g_game->move(AIM_LEFT) || g_game->player().pos() != Pos{6, 5})
        {
            LOGE("reuse: step off the pair cell failed");
            return false;
        }
        if (g_game->stats().get(S_TELEPORT_TIMER) != 0)
        {
            LOGE("reuse: materialize chain-fired a new transit");
            return false;
        }
        if (!g_game->move(AIM_LEFT))
        {
            LOGE("reuse: re-entry into the source cell was denied");
            return false;
        }
        if (g_game->stats().get(S_TELEPORT_TIMER) != transit)
        {
            LOGE("reuse: re-entry did not re-arm the transit timer");
            return false;
        }
        return true;
    }

    bool testMonsterAIGate()
    {
        resetWorld();
        plantTeleport(6, 5, PAIR_A);
        plantTeleport(8, 5, PAIR_A); // a pair exists: a fired hook would show
        CActor &mob = spawn(TILES_BLANK, TYPE_MONSTERV3, 5, 5, AIM_RIGHT);

        // the AI query denies: the mob's own tile def carries no
        // AI_TELEPORT (ruling 2026-12-29: only AI_TELEPORT mobs may use
        // teleporters; the player always may)
        if (mob.canMove(AIM_RIGHT))
        {
            LOGE("monster gate: canMove admitted a non-AI mob onto the teleporter");
            return false;
        }

        // direct grid commit (bypasses canMove, like a misbehaving caller):
        // the step lands on the teleporter cell but the jump hook must NOT
        // fire -- no AI_TELEPORT on the mob's tile def
        if (!g_game->shadowActorMove(mob, AIM_RIGHT))
        {
            LOGE("monster gate: shadowActorMove refused the step");
            return false;
        }
        if (mob.pos() != Pos{6, 5})
        {
            LOGE("monster gate: mob did not stay on the cell it stepped onto");
            return false;
        }
        if (g_game->findMonsterAt(6, 5) == CGame::INVALID ||
            g_game->findMonsterAt(5, 5) != CGame::INVALID)
        {
            LOGE("monster gate: grid entry was not moved with the actor");
            return false;
        }
        // NOTE: the positive jump (AI_TELEPORT mob -> pair cell, grid
        // entry follows) is content-blocked: no tile row carries
        // ai & AI_TELEPORT yet (2026-12-29); mcxz stamps the mobs.
        return true;
    }
} // namespace

bool test_teleport()
{
    return testPairActivation() &&
           testTransitLockAndMaterialize() &&
           testDenyOccupiedDestination() &&
           testUnpairedIsPlainFloor() &&
           testReusableAfterMaterialize() &&
           testMonsterAIGate();
}
