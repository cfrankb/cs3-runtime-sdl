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

#include <cstring>
#include <filesystem>

#include "../../src/boss.h"
#include "../../src/bossdata.h"
#include "../../src/events.h"
#include "../../src/game.h"
#include "../../src/gamestats.h"
#include "../../src/gamesfx.h"
#include "../../src/joyaim.h"
#include "../../src/layer.h"
#include "../../src/layerdata.h"
#include "../../src/logger.h"
#include "../../src/map.h"
#include "../../src/maparch.h"
#include "../../src/shared/FileMem.h"
#include "../../src/sprtypes.h"
#include "../../src/statedata.h"
#include "../../src/states.h"
#include "../../src/tilesdata.h"
#include "../../src/tilesdefs.h"
#include "t_game.h"

// CGame rule tests for game.cpp: save signature validation, key inventory,
// legacy fx ttl, scanPos/granular probing, level closure branches and the
// bomb save/load round trip.
// Mutates the CGame singleton; leaves map/g_layerdata/keys restored.

namespace
{
    constexpr int MAP_SIZE = 12;

    // mirrors the file-local GAME_SIGNATURE/ENGINE_VERSION in game.cpp;
    // a save-format bump must update this (and the format docs) together
    constexpr char EXPECTED_SIGNATURE[5] = {'C', 'S', '3', 'b'};
    constexpr uint32_t EXPECTED_VERSION = 0x0201000b;

    // mirrors the CLOSURE_TIMER constant in game.cpp
    constexpr int CLOSURE_TIMER = 7;

    // mirrors the ID_BOMB_FUSE_TICKS / ID_BOMB_THROW_RANGE defaults in
    // valstore.cpp (same pattern as t_game_ai.cpp); the bomb save/load
    // scenario fails if they drift
    constexpr int BOMB_FUSE = 66;
    constexpr int BOMB_RANGE = 4;
    // mirrors BOMB_FLIGHT_TICKS_PER_TILE in game_ai.cpp and TICKS_ALL in
    // t_game_ai.cpp; the mid-flight save scenario fails if they drift
    constexpr int BOMB_FLIGHT = 3;
    constexpr uint32_t TICKS_ALL = 840; // lcm(1..8): every speeds[] slot passes

    CGame *g_game = nullptr;

    void resetWorld()
    {
        g_game = CGame::getGame();
        CMap &map = CGame::getMap();
        map.clear();
        map.resize(MAP_SIZE, MAP_SIZE, TILES_BLANK, true);
        g_game->getMonsters().clear();
        g_game->getBosses().clear();
        g_game->getFx().clear();
        g_game->resetStats();
        g_game->clearEvents();
        g_game->player().move(MAP_SIZE - 1, MAP_SIZE - 1);
        g_game->rebuildMonsterGrid();
    }

    uint16_t tileOf(const uint8_t type)
    {
        for (int i = 0; i < TILES_TOTAL_COUNT; ++i)
        {
            if (getTileDef(i).type == type)
                return static_cast<uint16_t>(i);
        }
        LOGE("no tile with type 0x%.2x", type);
        return TILES_BLANK;
    }

    bool isClosed()
    {
        return g_game->stats().get(S_CLOSURE) != 0;
    }

    const bossData_t *bossFixture()
    {
        constexpr const char *INI_DIR = "data/bosses";
        if (!std::filesystem::exists(std::string(INI_DIR) + "/bosses.ini"))
        {
            LOGI("boss: %s absent, skipping closure scenarios", INI_DIR);
            return nullptr;
        }
        if (g_bossCount == 0 && loadBossData(INI_DIR, "data/bosses/data") != 0)
        {
            LOGE("boss: loadBossData failed");
            return nullptr;
        }
        return g_bossCount > 0 ? g_bossData : nullptr;
    }

    // Fresh world kept INCOMPLETE (pending goal boss) with the player alive.
    // addHealth() ends with checkClosure(), so a completed level here would
    // close before the scenario could observe the un-closed state.
    bool setupAlive(CBoss **bossOut)
    {
        const bossData_t *all = bossFixture();
        if (!all)
            return false;
        resetWorld();
        auto &bosses = g_game->getBosses();
        bosses.emplace_back(2, 2, &all[0]);
        CBoss &boss = bosses.back();
        if (!boss.isGoal())
        {
            LOGE("fixture boss 0 is not a goal boss; pick a different entry");
            return false;
        }
        g_game->stats().set(S_SHIELD, 0);
        g_game->addHealth(100);
        if (g_game->health() <= 0 || isClosed())
        {
            LOGE("setupAlive: health %d closed %d", g_game->health(), isClosed());
            return false;
        }
        *bossOut = &boss;
        return true;
    }

    bool testValidateSignature()
    {
        if (!CGame::validateSignature(EXPECTED_SIGNATURE, EXPECTED_VERSION))
        {
            LOGE("validateSignature: valid signature+version rejected");
            return false;
        }
        constexpr char badSig[5] = {'c', 's', '3', 'b'};
        if (CGame::validateSignature(badSig, EXPECTED_VERSION))
        {
            LOGE("validateSignature: bogus signature accepted");
            return false;
        }
        if (CGame::validateSignature(EXPECTED_SIGNATURE, EXPECTED_VERSION + 1))
        {
            LOGE("validateSignature: mismatched version accepted");
            return false;
        }
        return true;
    }

    bool testCountWithinBudget()
    {
        // save-count gate: allocation must not outrun the file bytes
        if (!CGame::countWithinBudget(10, 10 * 12, 12))
        {
            LOGE("countWithinBudget: exact budget rejected");
            return false;
        }
        if (CGame::countWithinBudget(11, 10 * 12, 12))
        {
            LOGE("countWithinBudget: over-budget count accepted");
            return false;
        }
        if (CGame::countWithinBudget(0xFFFFFFFFu, 1024, 12))
        {
            LOGE("countWithinBudget: hostile count accepted (overflow?)");
            return false;
        }
        if (CGame::countWithinBudget(1, -4, 12) || !CGame::countWithinBudget(0, 0, 12))
        {
            LOGE("countWithinBudget: edge handling wrong");
            return false;
        }
        return true;
    }

    // maintainer ruling 2026-11-18: engine ingest replaces layer cell values
    // outside their target table (tileDefs / g_layerdata) with blank;
    // CMap/CLayer untouched
    bool testMapTileSanitiser()
    {
        CMap &map = g_game->getMap();
        map.resize(4, 2, TILES_BLANK, true);
        map.set(1, 1, TILES_ANNIE2);
        map.set(0, 0, TILES_TOTAL_COUNT); // the count sentinel itself is not a tile
        map.set(2, 1, 0xffff);
        if (g_game->sanitiseMapTiles() != 2)
        {
            LOGE("sanitiseMapTiles: wrong replacement count");
            return false;
        }
        if (map.at(1, 1) != TILES_ANNIE2 || map.at(0, 0) != TILES_BLANK ||
            map.at(2, 1) != TILES_BLANK)
        {
            LOGE("sanitiseMapTiles: cells wrong after sanitise");
            return false;
        }
        // FG layers: cells index the animator tables and g_layerdata
        CLayer *fg = map.addLayer(CLayer::LAYER_FLOOR, "fg", 1);
        fg->set(2, 1, TOTAL_TILE_COUNT); // first value outside the table
        fg->set(3, 0, 0xffff);
        fg->set(0, 1, TOTAL_TILE_COUNT - 1); // last valid id stays
        fg->set(1, 1, 42);
        const size_t replaced = g_game->sanitiseMapTiles(); // main layer already clean
        const uint16_t blanked1 = fg->at(2, 1);
        const uint16_t blanked2 = fg->at(3, 0);
        const uint16_t kept1 = fg->at(0, 1);
        const uint16_t kept2 = fg->at(1, 1);
        map.popLayer(); // before asserts: a leak would poison later suites
        if (replaced != 2)
        {
            LOGE("sanitiseMapTiles: wrong FG replacement count");
            return false;
        }
        if (blanked1 != 0 || blanked2 != 0 ||
            kept1 != TOTAL_TILE_COUNT - 1 || kept2 != 42)
        {
            LOGE("sanitiseMapTiles: FG cells wrong after sanitise");
            return false;
        }
        return true;
    }

    bool testAddKey()
    {
        resetWorld();
        auto &keys = CGame::keys();
        memset(&keys, 0, sizeof(keys));
        constexpr uint8_t ids[CGame::MAX_KEYS] = {0x21, 0x22, 0x23, 0x24, 0x25, 0x26};
        for (const auto id : ids)
            g_game->addKey(id);
        for (uint32_t i = 0; i < CGame::MAX_KEYS; ++i)
        {
            if (!CGame::hasKey(ids[i]) || keys.tiles[i] != ids[i] ||
                keys.indicators[i] != CGame::MAX_KEY_STATE)
            {
                LOGE("addKey: slot %u tile 0x%.2x indicator %u",
                     i, keys.tiles[i], keys.indicators[i]);
                return false;
            }
        }
        g_game->addKey(ids[0]); // duplicate: inventory unchanged
        for (uint32_t i = 0; i < CGame::MAX_KEYS; ++i)
        {
            if (keys.tiles[i] != ids[i])
            {
                LOGE("addKey: duplicate 0x%.2x stored again at slot %u", ids[0], i);
                return false;
            }
        }
        g_game->addKey(0x7f); // full inventory: rejected, indicators stay in range
        if (CGame::hasKey(0x7f))
        {
            LOGE("addKey: 7th key accepted into a full inventory");
            return false;
        }
        for (uint32_t i = 0; i < CGame::MAX_KEYS; ++i)
        {
            if (keys.indicators[i] != CGame::MAX_KEY_STATE || keys.tiles[i] != ids[i])
            {
                LOGE("addKey: overflow clobbered slot %u (tile 0x%.2x indicator %u)",
                     i, keys.tiles[i], keys.indicators[i]);
                return false;
            }
        }
        memset(&keys, 0, sizeof(keys));
        return true;
    }

    bool testLegacyFxTtl()
    {
        // the "static + ttl" corner the C6/P4 sfx port leans on: tickFx
        // must end legacy host instances on the same tick boundary the
        // retired purgeSfx countdown used (timeout/ttl T lives T ticks,
        // erased before the draw of tick T+1)
        resetWorld();
        g_game->spawnFx(FX_SFX_EXPLOSION1, 1, 1);
        g_game->spawnFx(FX_SFX_EXPLOSION5, 2, 2);
        auto &fx = g_game->getFx();
        if (fx.size() != 2)
        {
            LOGE("legacy fx ttl: %zu spawned", fx.size());
            return false;
        }
        for (int i = 0; i < 9; ++i)
            g_game->tickFx();
        if (fx.size() != 2)
        {
            LOGE("legacy fx ttl: %zu alive after 9 ticks", fx.size());
            return false;
        }
        g_game->tickFx();
        if (!fx.empty())
        {
            LOGE("legacy fx ttl: %zu alive at ttl", fx.size());
            return false;
        }
        return true;
    }

    // scratch layer-tile ids in g_layerdata (unused by the animator by default)
    constexpr uint16_t ID_GRAIN = 0x43;

    struct LayerDataPatch
    {
        uint16_t idx;
        layerdata_t saved;
    };

    void patchLayerData(LayerDataPatch *patches, const uint16_t *ids, size_t count)
    {
        for (size_t i = 0; i < count; ++i)
        {
            patches[i] = {ids[i], g_layerdata[ids[i]]};
            memset(&g_layerdata[ids[i]], 0, sizeof(layerdata_t));
        }
    }

    void restoreLayerData(const LayerDataPatch *patches, size_t count)
    {
        for (size_t i = 0; i < count; ++i)
            g_layerdata[patches[i].idx] = patches[i].saved;
    }

    bool expectScan(const char *what, const Pos &pos, const uint8_t aim,
                    const bool water, const bool solid, const bool deadly)
    {
        const scan_t s = g_game->scanPos(pos, aim);
        if (s.isWater != water || s.isSolid != solid || s.isDeadly != deadly)
        {
            LOGE("scanPos %s at (%d,%d): water %d solid %d deadly %d; "
                 "expecting water %d solid %d deadly %d",
                 what, pos.x, pos.y, s.isWater, s.isSolid, s.isDeadly,
                 water, solid, deadly);
            return false;
        }
        return true;
    }

    bool testScanPos()
    {
        resetWorld();
        CMap &map = CGame::getMap();
        const uint16_t swamp = tileOf(TYPE_SWAMP);
        if (getTileDef(swamp).type != TYPE_SWAMP)
            return false;

        constexpr uint16_t ids[] = {0, 0x40, 0x41, 0x42, ID_GRAIN}; // 0: empty layer tile
        LayerDataPatch patches[5];
        patchLayerData(patches, ids, 5);

        map.set(2, 2, swamp); // main layer only
        constexpr uint16_t idDeadly = 0x40;
        constexpr uint16_t idSolid = 0x41;
        constexpr uint16_t idWater = 0x42;
        g_layerdata[idDeadly].tileType = Deadly;
        g_layerdata[idSolid].tileType = Solid;
        g_layerdata[idWater].tileType = Water;

        CLayer *fx = map.addLayer(CLayer::LAYER_DECOR, "probe", 1);
        fx->set(3, 3, idDeadly);
        fx->set(4, 4, idSolid);
        fx->set(5, 5, idWater);
        fx->set(7, 7, idDeadly);
        map.set(7, 7, swamp);

        bool ok = expectScan("swamp", {2, 2}, AIM_UP, true, false, false) &&
                  expectScan("deadly", {3, 3}, AIM_UP, false, false, true) &&
                  expectScan("solid", {4, 4}, AIM_UP, false, true, false) &&
                  expectScan("water", {5, 5}, AIM_UP, true, false, false) &&
                  expectScan("blank", {1, 1}, AIM_UP, false, false, false) &&
                  expectScan("swamp+deadly", {7, 7}, AIM_UP, true, false, true);

        // granular quadrant gate: solid only when the two facing quadrants are set
        fx->set(6, 6, ID_GRAIN);
        struct
        {
            uint8_t aim;
            uint8_t pair;
        } cases[] = {
            {AIM_UP, GranualarDL | GranualarDR},
            {AIM_DOWN, GranualarUL | GranualarUR},
            {AIM_LEFT, GranualarUR | GranualarDR},
            {AIM_RIGHT, GranualarUL | GranualarDL}};
        for (const auto &c : cases)
        {
            g_layerdata[ID_GRAIN].granular = c.pair;
            ok = expectScan("granular pair", {6, 6}, c.aim, false, true, false) && ok;
            g_layerdata[ID_GRAIN].granular = GranualarUL;
            ok = expectScan("granular half", {6, 6}, c.aim, false, false, false) && ok;
        }

        map.popLayer();
        restoreLayerData(patches, 5);
        return ok;
    }

    bool testGranularSolid()
    {
        resetWorld();
        CMap &map = CGame::getMap();
        constexpr uint16_t ids[] = {0, ID_GRAIN};
        LayerDataPatch patches[2];
        patchLayerData(patches, ids, 2);
        g_layerdata[ID_GRAIN].granular = GranualarUL | GranualarUR | GranualarDL | GranualarDR;

        bool ok = true;
        struct
        {
            uint8_t aim;
            uint8_t pair;
        } cases[] = {
            {AIM_UP, GranualarUL | GranualarUR},
            {AIM_DOWN, GranualarDL | GranualarDR},
            {AIM_LEFT, GranualarUL | GranualarDL},
            {AIM_RIGHT, GranualarUR | GranualarDR}};

        CLayer *fx = map.addLayer(CLayer::LAYER_DECOR, "grain", 1);
        fx->set(4, 4, ID_GRAIN);
        for (const auto &c : cases)
        {
            if (!g_game->isGranularSolidFromPos({4, 4}, c.aim))
            {
                LOGE("granularSolid: aim %u not solid with all quadrants set", c.aim);
                ok = false;
            }
            g_layerdata[ID_GRAIN].granular = c.pair & (c.pair - 1); // drop one bit
            if (g_game->isGranularSolidFromPos({4, 4}, c.aim))
            {
                LOGE("granularSolid: aim %u solid with pair 0x%.2x broken", c.aim, c.pair);
                ok = false;
            }
            g_layerdata[ID_GRAIN].granular = GranualarUL | GranualarUR | GranualarDL | GranualarDR;
        }
        map.popLayer();

        // main layer (baseID 0) is never probed for granularity
        map.set(6, 6, ID_GRAIN);
        if (g_game->isGranularSolidFromPos({6, 6}, AIM_UP))
        {
            LOGE("granularSolid: main layer tile reported granular-solid");
            ok = false;
        }

        restoreLayerData(patches, 2);
        return ok;
    }

    // a hit with 2 shields must still cost health; casting the float damage
    // factor to int truncated it to 0, which made shields total immunity
    bool testShieldDamage()
    {
        CBoss *boss = nullptr;
        if (!setupAlive(&boss))
            return true; // fixture absent: skip
        g_game->stats().set(S_SHIELD, 2);
        const int before = g_game->health();
        g_game->addHealth(-10);
        const int after = g_game->health();
        if (after >= before)
        {
            LOGE("shield damage: health %d -> %d with 2 shields", before, after);
            return false;
        }
        return true;
    }

    bool testClosureDeath()
    {
        CBoss *boss = nullptr;
        if (!setupAlive(&boss))
            return true; // fixture absent: skip
        g_game->addHealth(-1000);
        if (g_game->health() != 0)
        {
            LOGE("closure/death: health %d after lethal hit", g_game->health());
            return false;
        }
        if (!isClosed() || g_game->closusureTimer() != CLOSURE_TIMER)
        {
            LOGE("closure/death: closure %d timer %d", isClosed(), g_game->closusureTimer());
            return false;
        }
        return true;
    }

    bool testClosureLevelComplete()
    {
        CBoss *boss = nullptr;
        if (!setupAlive(&boss))
            return true;
        if (isClosed() || g_game->isLevelCompleted())
        {
            LOGE("closure/pending: level closed/completed with a pending goal boss");
            return false;
        }
        boss->setState(CBoss::BossState::Hidden); // goal boss down: level completed
        g_game->checkClosure();
        if (!isClosed() || g_game->closusureTimer() != CLOSURE_TIMER)
        {
            LOGE("closure/complete: closure %d timer %d", isClosed(), g_game->closusureTimer());
            return false;
        }
        if (g_game->getEvent() != EVENT_NONE)
        {
            LOGE("closure/complete: unexpected event without an exit");
            return false;
        }
        return true;
    }

    // Regression 2026-12-09: on levels where the diamonds go before the
    // goal boss, the diamond-side checkClosure() calls all ran too early
    // and nothing re-checked when the boss's death ended (no-exit levels
    // never closed). manageBosses() must fire the closure edge itself:
    // this test never calls checkClosure() directly.
    bool testClosureBossDeath()
    {
        CBoss *boss = nullptr;
        if (!setupAlive(&boss))
            return true;
        boss->setState(CBoss::BossState::Death);
        for (uint32_t i = 1; i < 4096 && !boss->isDone(); ++i)
            g_game->manageBosses(i);
        if (!boss->isDone())
        {
            LOGE("closure/boss-death: boss never reached Hidden");
            return false;
        }
        if (!isClosed() || g_game->closusureTimer() != CLOSURE_TIMER)
        {
            LOGE("closure/boss-death: closure %d timer %d",
                 isClosed(), g_game->closusureTimer());
            return false;
        }
        return true;
    }

    bool testClosureExitGate()
    {
        CBoss *boss = nullptr;
        if (!setupAlive(&boss))
            return true;
        boss->setState(CBoss::BossState::Hidden);
        CMap &map = CGame::getMap();
        constexpr int exitX = 3;
        constexpr int exitY = 4;
        map.states().setU(POS_EXIT, CMap::toKey(exitX, exitY));

        g_game->checkClosure(); // player not at the exit yet
        if (isClosed())
        {
            LOGE("closure/exit: closed while the player is away from the exit");
            return false;
        }
        if (g_game->getEvent() != EVENT_EXIT_OPENED)
        {
            LOGE("closure/exit: EVENT_EXIT_OPENED not queued");
            return false;
        }
        if (map.get(exitX, exitY) != TILES_DOORS_LEAF || g_game->stats().get(S_REVEAL_EXIT) != 1)
        {
            LOGE("closure/exit: exit tile 0x%.2x reveal %d",
                 map.get(exitX, exitY), g_game->stats().get(S_REVEAL_EXIT));
            return false;
        }
        g_game->checkClosure(); // already revealed, player still away
        if (isClosed())
        {
            LOGE("closure/exit: closed on the repeat check away from the exit");
            return false;
        }
        g_game->player().move(exitX, exitY);
        g_game->checkClosure();
        if (!isClosed())
        {
            LOGE("closure/exit: not closed once the player reached the exit");
            return false;
        }
        return true;
    }

    bool testClosureChute()
    {
        CBoss *boss = nullptr;
        if (!setupAlive(&boss))
            return true;
        g_game->player().move(5, 6);
        g_game->stats().set(S_CHUTE, 1);
        g_game->checkClosure();
        if (!isClosed())
        {
            LOGE("closure/chute: S_CHUTE did not trigger closure");
            return false;
        }
        return true;
    }
    // BUG-C7: loadLevel must reject a null archive instead of dereferencing
    // at()'s nullptr. 2026-11-18 ruling: setLevel() clamps against the loaded
    // archive, so an out-of-range m_level is no longer constructible through
    // the public API -- that clamp is pinned here; loadLevel()'s own at()
    // check stays as defense-in-depth. Mutates and restores the singleton's
    // arch/level/mode; no archive is set anywhere else in cs3-tests.
    bool testLevelBounds()
    {
        CGame *game = CGame::getGame();
        const int savedLevel = game->level();
        const CGame::GameMode savedMode = game->mode();
        bool ok = true;

        game->setMapArch(nullptr);
        game->setLevel(0);
        if (game->loadLevel(CGame::MODE_IDLE))
        {
            LOGE("loadLevel accepted a null archive");
            ok = false;
        }

        CMapArch arch;
        arch.add(std::make_unique<CMap>(MAP_SIZE, MAP_SIZE));
        game->setMapArch(&arch);
        game->setLevel(1);
        if (game->level() != 0)
        {
            LOGE("setLevel(1) of a 1-map archive did not clamp to 0");
            ok = false;
        }
        game->setLevel(-1);
        if (game->level() != 0)
        {
            LOGE("setLevel(-1) did not clamp to 0");
            ok = false;
        }

        game->setMapArch(nullptr);
        game->setLevel(savedLevel);
        game->setMode(savedMode);
        return ok;
    }

    // Poison drain (docs/plans/poison-damage-plan.md phase 1): pins addPoison/
    // decTimers pool mechanics -- clock re-arms each interval, god mode forfeits
    // (pool shrinks, HP frozen, D1 ruling), pool empties exactly, resetStats
    // clears both keys. Needs the boss fixture so the empty world does not read
    // as level-complete and trip closure; skip-not-fail otherwise.
    bool testPoisonDrain()
    {
        // mirrors the GamePrivate constants in game.cpp
        constexpr int POISON_INTERVAL = 6;
        constexpr int POISON_DRAIN = 2;
        // sized so the scenario below (4 drains) empties the pool exactly
        constexpr int POISON_DEFAULT = 4 * POISON_DRAIN;

        CBoss *boss = nullptr;
        if (!setupAlive(&boss))
            return true; // fixture absent: skip
        CGame *game = g_game;
        game->setSkill(0);
        game->stats().set(S_SHIELD, 0);
        game->addHealth(1000); // top up; skill 0 restores 1:1
        const int before = game->health();

        game->clearEvents();
        game->addPoison(POISON_DEFAULT);
        bool ok = true;
        if (game->stats().get(S_POISON) != POISON_DEFAULT ||
            game->stats().get(S_POISON_NEXT) != POISON_INTERVAL ||
            !game->isPoisoned() || game->getEvent() != EVENT_POISON)
        {
            LOGE("poison/apply: pool %d clock %d",
                 game->stats().get(S_POISON), game->stats().get(S_POISON_NEXT));
            ok = false;
        }

        // first drain: 1:1 with no shields at skill 0
        for (int i = 0; i < POISON_INTERVAL && ok; ++i)
            game->decTimers();
        if (game->health() != before - POISON_DRAIN ||
            game->stats().get(S_POISON) != POISON_DEFAULT - POISON_DRAIN ||
            game->stats().get(S_POISON_NEXT) != POISON_INTERVAL)
        {
            LOGE("poison/drain: hp %d->%d pool %d clock %d",
                 before, game->health(), game->stats().get(S_POISON),
                 game->stats().get(S_POISON_NEXT));
            ok = false;
        }

        // god mode: pool drains, damage forfeited (D1)
        game->stats().set(S_GOD_MODE_TIMER, 1000);
        const int godHp = game->health();
        for (int i = 0; i < POISON_INTERVAL; ++i)
            game->decTimers();
        if (game->health() != godHp ||
            game->stats().get(S_POISON) != POISON_DEFAULT - 2 * POISON_DRAIN)
        {
            LOGE("poison/forfeit: hp %d->%d pool %d",
                 godHp, game->health(), game->stats().get(S_POISON));
            ok = false;
        }
        game->stats().set(S_GOD_MODE_TIMER, 0);

        // drain the pool to exactly zero (2 * POISON_DRAIN left = 2 drains)
        for (int i = 0; i < 2 * POISON_INTERVAL + 1; ++i)
            game->decTimers();
        if (game->stats().get(S_POISON) != 0 || game->isPoisoned() ||
            game->stats().get(S_POISON_NEXT) != 0 ||
            game->health() != before - 3 * POISON_DRAIN)
        {
            LOGE("poison/empty: pool %d clock %d hp %d expected %d",
                 game->stats().get(S_POISON), game->stats().get(S_POISON_NEXT),
                 game->health(), before - 3 * POISON_DRAIN);
            ok = false;
        }

        // shields do not mitigate poison (spec P8): with 2 shields up the
        // drain still lands in full at skill 0
        game->stats().set(S_SHIELD, 2);
        game->stats().set(S_PLAYER_HURT, 0);
        const int shieldHp = game->health();
        game->addPoison(POISON_DRAIN);
        for (int i = 0; i < POISON_INTERVAL; ++i)
            game->decTimers();
        if (game->health() != shieldHp - POISON_DRAIN || game->isPoisoned())
        {
            LOGE("poison/shield: hp %d->%d expected %d with 2 shields",
                 shieldHp, game->health(), shieldHp - POISON_DRAIN);
            ok = false;
        }
        game->stats().set(S_SHIELD, 0);

        // resetStats clears pool and clock
        game->addPoison(10);
        game->resetStats();
        if (game->stats().get(S_POISON) != 0 || game->stats().get(S_POISON_NEXT) != 0)
        {
            LOGE("poison/reset: pool %d clock %d",
                 game->stats().get(S_POISON), game->stats().get(S_POISON_NEXT));
            ok = false;
        }

        game->addHealth(4 * POISON_DRAIN); // restore health taken (skill 0)
        game->clearEvents();
        return ok;
    }

    // Death curse (docs/spec/gamespec/death-curse.md): the ATTR_DEATH_CURSE
    // slot drains 1 HP per interval until resetStats() clears it (level
    // load/restart, leaving the level and death all route through it).
    // manageTrigger is private, so the test arms the slot exactly the way
    // the trigger branch does (same convention as testPoisonDrain, which
    // drives addPoison directly). Also pins the savegame round trip: the
    // countdown rides the CGameStats kv map, so a mid-countdown save
    // restores the curse still ticking.
    bool testDeathCurse()
    {
        // mirrors the ID_DEATH_CURSE_INTERVAL default in valstore.cpp
        constexpr int CURSE_INTERVAL = 12;

        CBoss *boss = nullptr;
        if (!setupAlive(&boss))
            return true; // fixture absent: skip
        CGame *game = g_game;
        game->setSkill(0);
        game->stats().set(S_SHIELD, 0);
        game->addHealth(1000); // top up; skill 0 restores 1:1
        const int before = game->health();

        bool ok = true;
        // arm the slot the way manageTrigger(ATTR_DEATH_CURSE) does
        game->stats().set(S_DEATH_CURSE, CURSE_INTERVAL);

        // no drain before the interval elapses
        for (int i = 0; i < CURSE_INTERVAL - 1 && ok; ++i)
            game->decTimers();
        if (game->health() != before)
        {
            LOGE("curse/early: hp %d->%d before the interval elapsed",
                 before, game->health());
            ok = false;
        }

        // one drain per interval; the slot re-arms in the firing tick
        game->decTimers();
        if (game->health() != before - 1 ||
            game->stats().get(S_DEATH_CURSE) != CURSE_INTERVAL)
        {
            LOGE("curse/drain: hp %d->%d slot %d",
                 before, game->health(), game->stats().get(S_DEATH_CURSE));
            ok = false;
        }

        // a second interval lands a second HP
        for (int i = 0; i < CURSE_INTERVAL; ++i)
            game->decTimers();
        if (game->health() != before - 2)
        {
            LOGE("curse/second: hp %d expected %d",
                 game->health(), before - 2);
            ok = false;
        }

        // resetStats ends the curse: the drain must stop dead
        game->resetStats();
        const int cured = game->health();
        for (int i = 0; i < 2 * CURSE_INTERVAL; ++i)
            game->decTimers();
        if (game->stats().get(S_DEATH_CURSE) != 0 || game->health() != cured)
        {
            LOGE("curse/reset: slot %d hp %d->%d",
                 game->stats().get(S_DEATH_CURSE), cured, game->health());
            ok = false;
        }

        // savegame round trip: a mid-countdown save restores the curse
        // still ticking (zero suppression never drops an armed slot --
        // it re-arms in the firing tick, so it is never 0 while cursed)
        game->stats().set(S_DEATH_CURSE, 5);
        CFileMem mem;
        if (!mem.open("savegame-curse", "rw+") || !g_game->write(mem))
        {
            LOGE("curse save/load: write failed");
            return false;
        }
        g_game->resetStats(); // clobber the live state
        if (!mem.seek(0) || !g_game->read(mem))
        {
            LOGE("curse save/load: read failed");
            return false;
        }
        if (g_game->stats().get(S_DEATH_CURSE) != 5)
        {
            LOGE("curse save/load: slot %d after restore",
                 g_game->stats().get(S_DEATH_CURSE));
            ok = false;
        }
        else
        {
            // the restored curse keeps draining on its old cadence
            const int restored = g_game->health();
            for (int i = 0; i < 5; ++i)
                g_game->decTimers();
            if (g_game->health() != restored - 1 ||
                g_game->stats().get(S_DEATH_CURSE) != CURSE_INTERVAL)
            {
                LOGE("curse save/load: resumed hp %d->%d slot %d",
                     restored, g_game->health(),
                     g_game->stats().get(S_DEATH_CURSE));
                ok = false;
            }
        }

        game->addHealth(2); // restore health taken (skill 0)
        game->clearEvents();
        return ok;
    }

    // BUG 2026-12-05 (docs/bugs/event-queue-level-switch-2026-12-05.md):
    // restartGame() must empty the raw event queue like restartLevel()/
    // loadLevel() do. loadLevel()'s own clear sits behind the BUG-C7
    // load-failure guards, so events queued at menu exit (poison hits,
    // sugar runs) survived a menu new-game restart without clearEvents().
    // addPoison always enqueues one EVENT_POISON; getEvent() pops.
    bool testRestartGameClearsEvents()
    {
        CGame *game = g_game;
        const int levelBefore = game->level();
        const int livesBefore = game->lives();

        game->clearEvents();
        game->addPoison(10); // seed the queue
        game->restartGame();
        bool ok = true;
        if (game->getEvent() != EVENT_NONE)
        {
            LOGE("restartGame: stale event survived the restart");
            ok = false;
        }

        // restartGame zeroed level/lives for the rest of the binary
        game->clearEvents();
        game->setLevel(levelBefore);
        game->setLives(livesBefore);
        return ok;
    }

    // Bomb plan Phase 5 + slide ruling (2026-12-21): a lit bomb MID-FLIGHT
    // plus the S_BOMB counter must survive a save/load round trip on the
    // unchanged wire -- CActor carries type + TTL + aim + the transit fields,
    // CGameStats carries the key/value map. EXPECTED_VERSION above is the
    // format pin (testValidateSignature): a wire bump must update it (and the
    // format docs) together; this test fails if any change drops the bomb
    // state or the in-flight slide.
    bool testBombSaveLoad()
    {
        resetWorld();
        g_game->stats().set(S_BOMB, 3);
        g_game->throwBomb(AIM_LEFT); // born at the player cell (11,11), slides left
        // tick mid-flight: commits at elapsed 0 -> (10,11) and elapsed 3 ->
        // (9,11), i.e. BOMB_FLIGHT + 1 dispatches in; the second commit's
        // transit is still sliding (e = 0: the draw sits 16 px behind the
        // anchor). Saving HERE is the ruling's payoff: the wire must carry
        // anchor + aim + TTL + transit fields so the flight resumes verbatim
        for (int i = 0; i < BOMB_FLIGHT + 1; ++i)
            g_game->manageMonsters(TICKS_ALL);
        const int mid = MAP_SIZE - 1 - 2; // committed cell after two commits

        CFileMem mem;
        if (!mem.open("savegame-bomb", "rw+"))
        {
            LOGE("bomb save/load: memory file open failed");
            return false;
        }
        if (!g_game->write(mem))
        {
            LOGE("bomb save/load: write failed");
            return false;
        }

        // clobber the live state (t_gamemixin savegame pattern): everything
        // asserted below must come back from the file bytes alone
        g_game->getMonsters().clear();
        g_game->rebuildMonsterGrid();
        g_game->resetStats();
        if (!mem.seek(0) || !g_game->read(mem))
        {
            LOGE("bomb save/load: read failed");
            return false;
        }

        const int at = g_game->findMonsterAt(mid, MAP_SIZE - 1);
        if (g_game->stats().get(S_BOMB) != 2 || at == CGame::INVALID ||
            g_game->getMonsters().size() != 1 ||
            g_game->getMonster(at).type() != TYPE_BOMB ||
            g_game->getMonster(at).getAim() != AIM_LEFT ||
            g_game->getMonster(at).getTTL() != BOMB_FUSE - (BOMB_FLIGHT + 1) ||
            g_game->getMonster(at).tileID() != TILES_BOMB ||
            // the slide survived: dx = -1, e = 0 -> draw 16 px right of the
            // anchor (still over the previous cell)
            g_game->getMonster(at).pxDrawX() != g_game->getMonster(at).pxX() + 16)
        {
            LOGE("bomb save/load: S_BOMB %d at %d size %zu type 0x%.2x aim %d ttl %d tile 0x%.2x px %d/%d",
                 g_game->stats().get(S_BOMB), at, g_game->getMonsters().size(),
                 at == CGame::INVALID ? 0 : g_game->getMonster(at).type(),
                 at == CGame::INVALID ? -1 : static_cast<int>(g_game->getMonster(at).getAim()),
                 at == CGame::INVALID ? -1 : g_game->getMonster(at).getTTL(),
                 at == CGame::INVALID ? 0 : g_game->getMonster(at).tileID(),
                 at == CGame::INVALID ? -1 : g_game->getMonster(at).pxDrawX(),
                 at == CGame::INVALID ? -1 : g_game->getMonster(at).pxX());
            return false;
        }
        return true;
    }

    // next-level modifier (docs/plans/next_level_modifier.md): uuid-designated
    // level jumps with sequential fallback. Synthetic 3-map archive stamped
    // with STATE_UUID; the override states are injected into the live
    // CGame::getMap() (the same static m_map nextLevel() reads), so no
    // loadLevel() is needed. Same save/restore discipline as testLevelBounds.
    bool testNextLevelUUID()
    {
        CGame *game = CGame::getGame();
        const int savedLevel = game->level();
        const CGame::GameMode savedMode = game->mode();
        bool ok = true;

        CMapArch arch;
        const char *uuids[3] = {"uuid-a", "uuid-b", "uuid-c"};
        for (int i = 0; i < 3; ++i)
        {
            auto map = std::make_unique<CMap>(MAP_SIZE, MAP_SIZE);
            map->states().setS(STATE_UUID, uuids[i]);
            arch.add(std::move(map));
        }
        game->setMapArch(&arch);

        CMap &map = CGame::getMap();
        // reset states + chute flag and position the game; the caller then
        // injects the override states and runs nextLevel() itself
        auto begin = [&](const int from, const bool chute) {
            map.states().clear();
            game->stats().set(S_CHUTE, chute ? 1 : 0);
            game->setLevel(from);
        };
        auto expect = [&](const int expected, const char *context) {
            if (game->level() != expected)
            {
                LOGE("next-level uuid (%s): level %d, expected %d", context, game->level(), expected);
                ok = false;
            }
        };

        // 1. normal jump: NEXT_LEVEL_UUID designates map 2
        begin(0, false);
        map.states().setS(NEXT_LEVEL_UUID, "uuid-c");
        game->nextLevel();
        expect(2, "forward jump");
        // 2. backwards jump
        begin(1, false);
        map.states().setS(NEXT_LEVEL_UUID, "uuid-a");
        game->nextLevel();
        expect(0, "backward jump");
        // 3. unknown uuid -> sequential fallback (D2)
        begin(0, false);
        map.states().setS(NEXT_LEVEL_UUID, "no-such-uuid");
        game->nextLevel();
        expect(1, "unknown uuid");
        // 4. no state at all -> sequential (pins the pre-modifier behavior)
        begin(0, false);
        game->nextLevel();
        expect(1, "no state");
        // 5. final index, no target: victory -- the level stays put so
        //    rankUserScore() records the final level played
        //    (docs/plans/you_win.md)
        begin(2, false);
        if (!game->nextLevel())
        {
            LOGE("next-level uuid (victory): nextLevel() returned false at the final index");
            ok = false;
        }
        expect(2, "victory keeps final level");
        // 5b. mid-archive: no victory, sequential advance
        begin(1, false);
        if (game->nextLevel())
        {
            LOGE("next-level uuid (no victory): nextLevel() returned true mid-archive");
            ok = false;
        }
        expect(2, "sequential, no victory");
        // 6a. chute: CHUTE_LEVEL_UUID wins over NEXT_LEVEL_UUID (D1)
        begin(0, true);
        map.states().setS(CHUTE_LEVEL_UUID, "uuid-b");
        map.states().setS(NEXT_LEVEL_UUID, "uuid-c");
        game->nextLevel();
        expect(1, "chute precedence");
        // 6b. chute without CHUTE_LEVEL_UUID -> sequential, NEXT_LEVEL_UUID
        //     does not cross over (D1)
        begin(0, true);
        map.states().setS(NEXT_LEVEL_UUID, "uuid-c");
        game->nextLevel();
        expect(1, "chute ignores next key");
        // 6c. chute with only CHUTE_LEVEL_UUID -> jump
        begin(0, true);
        map.states().setS(CHUTE_LEVEL_UUID, "uuid-c");
        game->nextLevel();
        expect(2, "chute jump");
        // 7. duplicate STATE_UUID -> lowest index wins (D4): a 4th map
        //    reusing "uuid-c" must not capture the query
        auto dup = std::make_unique<CMap>(MAP_SIZE, MAP_SIZE);
        dup->states().setS(STATE_UUID, "uuid-c");
        arch.add(std::move(dup));
        begin(0, false);
        map.states().setS(NEXT_LEVEL_UUID, "uuid-c");
        game->nextLevel();
        expect(2, "duplicate uuid");

        // restore shared singleton state for later suites
        map.states().clear();
        game->stats().set(S_CHUTE, 0);
        game->setMapArch(nullptr);
        game->setLevel(savedLevel);
        game->setMode(savedMode);
        return ok;
    }

    // Hunter traits (docs/plans/hunter-traits-plan.md §6): the table feeds
    // both the seeds and the select-screen label. Pins Annie's lives delta
    // (composes with hardcore), the revive loadout seeds (Lisa sugar level,
    // Alana shield, Paul bombs), the unknown-id zero row, the stale-user
    // overwrite (the menu new-game flow runs restartGame() BEFORE
    // setUserID()) and Paul's level-start top-up floor through the real
    // loadLevel() funnel (levels1.mapz fixture, t_screenfx pattern:
    // skip-not-fail when the archive is absent).
    bool testHunterTraits()
    {
        CGame *game = g_game;
        const int savedUser = game->getUserID();
        const int savedLives = game->lives();
        const int savedDefault = game->defaultLives();
        const int savedLevel = game->level();
        const CGame::GameMode savedMode = game->mode();
        const int savedSugar = game->stats().get(S_SUGAR_LEVEL);
        const int savedShield = game->stats().get(S_SHIELD);
        const int savedBomb = game->stats().get(S_BOMB);
        bool ok = true;

        auto expect = [&](const bool cond, const char *what) {
            if (!cond)
            {
                LOGE("hunter traits: %s", what);
                ok = false;
            }
        };

        // 1. Annie: +1 life over the default; the hardcore delta composes (D4)
        game->setUserID(0);
        game->restartGame();
        expect(game->lives() == savedDefault + 1, "Annie: lives = default + 1");
        game->setDefaultLives(1);
        game->restartGame();
        expect(game->lives() == 2, "Annie: hardcore = 2");
        game->setDefaultLives(savedDefault);

        // 2-4. revive loadout seeds at the resetStatsUponDeath() tail
        game->setUserID(1); // Lisa: internal 2 -> HUD "Lvl 3" (D1)
        game->resetStatsUponDeath();
        expect(game->stats().get(S_SUGAR_LEVEL) == 2, "Lisa: sugar level 2");
        game->setUserID(2); // Alana: revive shield (D2: seed, not cap)
        game->resetStatsUponDeath();
        expect(game->stats().get(S_SHIELD) == 1, "Alana: shield 1");
        game->setUserID(3); // Paul: bombs
        game->resetStatsUponDeath();
        expect(game->stats().get(S_BOMB) == 3, "Paul: bombs 3");

        // 5. the loadout seed must not refund a spent life
        game->killPlayer();
        const int afterKill = game->lives();
        game->restartLevel();
        expect(game->lives() == afterKill, "revive: lives not refunded");

        // 6. unknown ids: zeroed row, safe to read
        expect(CGame::hunterTrait(4).label[0] == '\0' && CGame::hunterTrait(4).livesDelta == 0 &&
                   CGame::hunterTrait(-1).bombs == 0,
               "unknown id: zeroed row");

        // 7. stale-user overwrite (SELECT_USER contract, plan §2): Lisa's
        //    sugar level must not ride into a Paul run
        game->setUserID(1);
        game->resetStatsUponDeath();
        game->setUserID(3);
        game->seedHunterLoadout();
        expect(game->stats().get(S_SUGAR_LEVEL) == 0 && game->stats().get(S_BOMB) == 3,
               "stale user: loadout overwritten");

        // 8. Paul's level-start floor through the real loadLevel() funnel
        //    (D3: top-up -- carried surplus survives, 0 tops up to 3; Lisa's
        //    floor of 0 is a no-op)
        CMapArch arch;
        if (!arch.read("tests/in/levels1.mapz"))
        {
            LOGW("hunter traits: tests/in/levels1.mapz absent, skipping floor scenarios");
        }
        else
        {
            game->setMapArch(&arch);
            game->setLevel(0);
            game->setUserID(3);
            game->stats().set(S_BOMB, 5);
            expect(game->loadLevel(CGame::MODE_PLAY) && game->stats().get(S_BOMB) == 5,
                   "Paul: carried surplus survives the floor");
            game->stats().set(S_BOMB, 0);
            expect(game->loadLevel(CGame::MODE_PLAY) && game->stats().get(S_BOMB) == 3,
                   "Paul: floor tops up to 3");
            game->setUserID(1);
            game->stats().set(S_BOMB, 2);
            expect(game->loadLevel(CGame::MODE_PLAY) && game->stats().get(S_BOMB) == 2,
                   "Lisa: no bomb floor");
            game->setMapArch(nullptr);
        }

        // restore shared singleton state for later suites (the floor
        // scenarios left the real level's map/monsters behind; health stays
        // at the level default -- addHealth clamps/mitigates, and this is
        // the last suite in the binary)
        game->setLevel(savedLevel);
        game->setMode(savedMode);
        game->setUserID(savedUser);
        game->setDefaultLives(savedDefault);
        game->setLives(savedLives);
        game->stats().set(S_SUGAR_LEVEL, savedSugar);
        game->stats().set(S_SHIELD, savedShield);
        game->stats().set(S_BOMB, savedBomb);
        resetWorld();
        return ok;
    }
} // namespace

bool test_game()
{
    return testValidateSignature() &&
           testCountWithinBudget() &&
           testMapTileSanitiser() &&
           testAddKey() &&
           testLegacyFxTtl() &&
           testScanPos() &&
           testGranularSolid() &&
           testClosureDeath() &&
           testShieldDamage() &&
           testClosureLevelComplete() &&
           testClosureBossDeath() &&
           testClosureExitGate() &&
           testClosureChute() &&
           testLevelBounds() &&
           testPoisonDrain() &&
           testDeathCurse() &&
           testRestartGameClearsEvents() &&
           testBombSaveLoad() &&
           testNextLevelUUID() &&
           testHunterTraits();
}
