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

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "../../src/animzdata.h"
#include "../../src/boss.h"
#include "../../src/bossdata.h"
#include "../../src/game.h"
#include "../../src/gamestats.h"
#include "../../src/logger.h"
#include "../../src/map.h"
#include "../../src/names.h"
#include "../../src/sfx_private.h"
#include "../../src/sounds.h"
#include "../../src/tilesdata.h"
#include "../../src/tilesdefs.h"
#include "t_combatcues.h"

// Combat-cues Track A wiring checks (docs/plans/combat-cues-implementation-
// plan.md Verification 2): the sound uid = [sounds] cfg line index + 1, so
// the enum / kSounds[] / game.cfg lists must stay aligned — that is the one
// thing that silently shifts every uid after an append. Plus the addHealth
// "damage landed" contract the species attack voices ride on.

namespace
{
    constexpr int MAP_SIZE = 12;

    bool testSoundAlignment()
    {
        // the repo copy is authoritative; the runtime asset dir (data/
        // symlink) is a fallback for trees without setup/
        const char *cfgPath = std::filesystem::exists("setup/data/game.cfg")
                                  ? "setup/data/game.cfg"
                                  : "data/game.cfg";
        std::ifstream f(cfgPath);
        if (!f.is_open())
        {
            LOGI("%s absent, skipping sound alignment", cfgPath);
            return true;
        }
        std::vector<std::string> files;
        bool inSounds = false;
        std::string line;
        while (std::getline(f, line))
        {
            const size_t hash = line.find('#');
            if (hash != std::string::npos)
                line.erase(hash);
            const size_t b = line.find_first_not_of(" \t\r\n");
            if (b == std::string::npos)
                continue;
            line = line.substr(b);
            line.erase(line.find_last_not_of(" \t\r\n") + 1);
            if (line.front() == '[')
            {
                inSounds = (line == "[sounds]");
                continue;
            }
            if (inSounds)
                files.push_back(line);
        }
        if (files.size() != static_cast<size_t>(SOUND_COUNT - 1))
        {
            LOGE("sound alignment: [sounds] has %zu lines, SOUND_COUNT-1 is %d",
                 files.size(), SOUND_COUNT - 1);
            return false;
        }

        // 2. kSounds[] must run parallel to the enum: entry i resolves to i
        for (int i = 0; i < SOUND_COUNT; ++i)
        {
            if (resolveSound(kSounds[i].name) != static_cast<uint32_t>(i))
            {
                LOGE("sound alignment: kSounds[%d] '%s' resolves to a different value",
                     i, kSounds[i].name);
                return false;
            }
        }

        // 3. every listed file must exist in the repo sounds dir
        for (size_t i = 0; i < files.size(); ++i)
        {
            const std::string rel = "sounds/" + files[i];
            if (!std::filesystem::exists("setup/data/" + rel) &&
                !std::filesystem::exists("data/" + rel))
            {
                LOGE("sound alignment: cfg line %zu file '%s' missing from sounds/",
                     i + 1, files[i].c_str());
                return false;
            }
        }
        return true;
    }

    bool testAddHealthLanded()
    {
        // keep the level INCOMPLETE (pending goal boss), else addHealth's
        // trailing checkClosure() shuts the world before the gated calls
        // (same fixture trick as t_game setupAlive)
        if (!std::filesystem::exists("data/bosses/bosses.ini"))
        {
            LOGI("data/bosses/bosses.ini absent, skipping addHealth landed checks");
            return true;
        }
        if (g_bossCount == 0 && loadBossData("data/bosses", "data/bosses/data") != 0)
        {
            LOGE("loadBossData failed");
            return false;
        }
        if (g_bossCount == 0 || !g_bossData[0].is_goal)
        {
            LOGE("fixture boss 0 is not a goal boss");
            return false;
        }
        CGame *game = CGame::getGame();
        CMap &map = CGame::getMap();
        map.clear();
        map.resize(MAP_SIZE, MAP_SIZE, TILES_BLANK, true);
        game->getMonsters().clear();
        game->getBosses().clear();
        game->getFx().clear();
        game->resetStats();
        game->clearEvents();
        game->player().move(MAP_SIZE - 1, MAP_SIZE - 1);
        game->getBosses().emplace_back(2, 2, &g_bossData[0]);
        game->stats().set(S_SHIELD, 0);
        game->addHealth(100);

        // landed hit returns true
        if (!game->addHealth(-1, /*silent=*/true))
        {
            LOGE("addHealth landed: clean hit returned false");
            return false;
        }
        // emulate the mixin's per-tick i-frame latch (gamemixin sets
        // S_PLAYER_HURT on the health-drop edge): next hit in the window lost
        game->stats().set(S_PLAYER_HURT, CGame::HurtStart);
        if (game->addHealth(-1, /*silent=*/true))
        {
            LOGE("addHealth landed: i-frame window hit returned true");
            return false;
        }
        game->stats().set(S_PLAYER_HURT, CGame::HurtNone);
        // god mode gate
        game->stats().set(S_GOD_MODE_TIMER, 10);
        if (game->addHealth(-1, /*silent=*/true))
        {
            LOGE("addHealth landed: god-mode hit returned true");
            return false;
        }
        game->stats().set(S_GOD_MODE_TIMER, 0);
        // frozen latch: the mixin parks its stage machine while frozen, so
        // addHealth must latch S_PLAYER_HURT itself — exactly one hit lands
        // per freeze instance (ICE_SPIKE/freeze-trap instakill fix)
        game->player().freeze(50);
        game->stats().set(S_PLAYER_HURT, CGame::HurtNone);
        if (!game->addHealth(-1, /*silent=*/true))
        {
            LOGE("addHealth landed: first frozen hit returned false");
            return false;
        }
        if (game->addHealth(-1, /*silent=*/true))
        {
            LOGE("addHealth landed: second frozen hit should be i-framed");
            return false;
        }
        game->player().freeze(0);
        game->stats().set(S_PLAYER_HURT, CGame::HurtNone);
        // positive hp is not damage
        if (game->addHealth(5, /*silent=*/true))
        {
            LOGE("addHealth landed: heal returned true");
            return false;
        }
        return true;
    }

    bool testFxTableAlignment()
    {
        // a sheet regen shifts the generated Fx ids; g_fxData must stay
        // parallel with the enum (fxDataAt indexes by effectID) and the
        // Track V marker row must point at the baked sheet runs
        if (g_fxData.size() != static_cast<size_t>(MAX_FX_ALL))
        {
            LOGE("fx table alignment: g_fxData has %zu rows, MAX_FX_ALL is %d",
                 g_fxData.size(), MAX_FX_ALL);
            return false;
        }
        const fxData_t *mark = fxDataAt(FX_TARGET_MARK);
        if (!mark || mark->sheet != FX_SHEET_FX ||
            mark->front.base != FX_TARGET_MARK_RED_BASEID ||
            mark->front.count != FX_TARGET_MARK_RED_FRAMES)
        {
            LOGE("fx table alignment: FX_TARGET_MARK row does not match the baked sheet");
            return false;
        }
        // the FX_SFX_* dialect hosts must follow at the shifted MAX_FX base
        const fxData_t *flame = fxDataAt(FX_SFX_FLAME);
        if (!flame || flame->sheet != FX_SHEET_ANIMZ || flame->front.base != ANIMZ_FLAME)
        {
            LOGE("fx table alignment: FX_SFX_FLAME row lost its animz sequence");
            return false;
        }
        if (FX_TARGET_MARK_YELLOW_FRAMES != FX_TARGET_MARK_RED_FRAMES)
        {
            LOGE("fx table alignment: yellow marker variant frame count differs");
            return false;
        }
        return true;
    }

    // front-pass telegraph hints keyed by target tile (-1 = none found)
    int hintColor(CGame *game, const int tx, const int ty)
    {
        std::vector<fxDraw_t> draws;
        game->getFxToDraw(fxView_t{-4096, -4096, 4096, 4096}, true, draws);
        for (const fxDraw_t &d : draws)
            if (d.telegraphColor != TELEGRAPH_NONE && d.ox == tx && d.oy == ty)
                return d.telegraphColor;
        return TELEGRAPH_NONE;
    }

    bool testTelegraphSeverity()
    {
        // combat-cues B1 picker: heavy (>= TELEGRAPH_RED_DAMAGE) tells RED,
        // everything lighter YELLOW (plan Verification)
        const int reds[] = {TELEGRAPH_RED_DAMAGE, 16, 24};
        const int yellows[] = {5, 9, 10, TELEGRAPH_RED_DAMAGE - 1};
        for (const int d : reds)
            if (telegraphColorFor(d) != TELEGRAPH_RED)
            {
                LOGE("telegraph picker: damage %d should be RED", d);
                return false;
            }
        for (const int d : yellows)
            if (telegraphColorFor(d) != TELEGRAPH_YELLOW)
            {
                LOGE("telegraph picker: damage %d should be YELLOW", d);
                return false;
            }
        return true;
    }

    bool testTellPipeline()
    {
        CGame *game = CGame::getGame();
        CMap &map = CGame::getMap();
        map.clear();
        map.resize(MAP_SIZE, MAP_SIZE, TILES_BLANK, true);
        game->getMonsters().clear();
        game->getBosses().clear();
        game->getFx().clear();
        game->clearEvents();
        for (int i = 0; i < 1000 && !game->pendingFx().empty(); ++i)
            game->tickFx(); // drain leftovers from earlier tests in-suite

        // tile tell, YELLOW (addendum 2026-12-13): flashes the caster, emits
        // NO tile marker — but the entry must survive with its glow color so
        // the renderers' glowAtTile/glowForBoss find it
        game->scheduleTell(3, 4, 3, TELEGRAPH_YELLOW, -1);
        if (game->pendingFx().size() != 1)
        {
            LOGE("tell pipeline: scheduleTell did not queue an entry");
            return false;
        }
        if (hintColor(game, 3, 4) != TELEGRAPH_NONE)
        {
            LOGE("tell pipeline: YELLOW tell leaked a tile marker");
            return false;
        }
        if (game->pendingFx()[0].glowColor != TELEGRAPH_YELLOW)
        {
            LOGE("tell pipeline: YELLOW tell lost its caster glow color");
            return false;
        }
        // tile tell, RED (meteor/lightning): emits the tile marker
        game->scheduleTell(5, 6, 3, TELEGRAPH_RED, -1);
        if (hintColor(game, 5, 6) != TELEGRAPH_RED)
        {
            LOGE("tell pipeline: RED tile (5,6) hint is not RED");
            return false;
        }
        for (int i = 0; i < 3; ++i)
            game->tickFx();
        if (!game->pendingFx().empty() || !game->getFx().empty() ||
            hintColor(game, 5, 6) != TELEGRAPH_NONE)
        {
            LOGE("tell pipeline: tell-only entry must expire without spawning fx");
            return false;
        }

        // caster-glow-only entry (boss bullet muzzle): no tile hint, index kept
        game->scheduleTell(-1, -1, 2, TELEGRAPH_RED, 0);
        if (game->pendingFx().size() != 1 || game->pendingFx()[0].glowCaster != 0)
        {
            LOGE("tell pipeline: muzzle tell did not keep caster index 0");
            return false;
        }
        if (hintColor(game, -1, -1) != TELEGRAPH_NONE)
        {
            LOGE("tell pipeline: caster-only tell leaked a tile hint");
            return false;
        }
        for (int i = 0; i < 2; ++i)
            game->tickFx();

        // nothing to tell (no tile, no caster) is rejected
        game->scheduleTell(-1, -1, 4, TELEGRAPH_RED, -1);
        if (!game->pendingFx().empty())
        {
            LOGE("tell pipeline: tile-less caster-less tell was queued");
            return false;
        }
        return true;
    }

    bool testBossSoundDefaults()
    {
        // hurt_sound/death_sound ini overrides (combat-cues ledger):
        // absent key = generic voice, explicit key = per-boss pick
        if (!std::filesystem::exists("data/bosses/bosses.ini"))
        {
            LOGI("data/bosses/bosses.ini absent, skipping boss sound defaults");
            return true;
        }
        if (g_bossCount == 0 && loadBossData("data/bosses", "data/bosses/data") != 0)
        {
            LOGE("loadBossData failed");
            return false;
        }
        for (int i = 0; i < g_bossCount; ++i)
        {
            const bossData_t &d = g_bossData[i];
            int wantHurt = SOUND_BOSS_HURT;
            int wantDeath = SOUND_BOSS_DIE;
            if (d.type == 0xb1)
            {
                // Ghost: explicit SOUND_NONE (silent ruling)
                wantHurt = wantDeath = SOUND_NONE;
            }
            else if (d.type == 0xb2)
            {
                // Harpy picks (approval ledger 2026-12-10)
                wantHurt = SOUND_MONSTER_07;
                wantDeath = SOUND_SCREAM_01;
            }
            else if (d.type == 0xb3)
            {
                // Beholder picks (approval ledger 2026-12-10)
                wantHurt = SOUND_ALIEN_03;
                wantDeath = SOUND_WEIRD_05;
            }
            else if (d.type == 0xb4)
            {
                // Arachine picks (provisional, bosses.ini 2026-12-12)
                wantHurt = SOUND_MONSTER_07;
                wantDeath = SOUND_SCREAM_01;
            }
            if (d.hurt_sound != wantHurt || d.death_sound != wantDeath)
            {
                LOGE("boss 0x%x hurt/death sound not the picked voice",
                     static_cast<unsigned>(d.type));
                return false;
            }
            if (d.type == 0xb2 && d.attack_sound != SOUND_SCREAM_02)
            {
                LOGE("harpy attack_sound not SOUND_SCREAM_02");
                return false;
            }
            if (d.type == 0xb4 && d.attack_sound != SOUND_BOSS_ARACHINE_HISS)
            {
                LOGE("arachine attack_sound not SOUND_BOSS_ARACHINE_HISS");
                return false;
            }
        }
        return true;
    }
}

// suite entry points (registered per-test by ctest)
bool test_sound_alignment()
{
    return testSoundAlignment();
}

bool test_addhealth_landed()
{
    return testAddHealthLanded();
}

bool test_boss_sound_defaults()
{
    return testBossSoundDefaults();
}

bool test_telegraph_severity()
{
    return testTelegraphSeverity();
}

bool test_fx_table_alignment()
{
    return testFxTableAlignment();
}

bool test_tell_pipeline()
{
    return testTellPipeline();
}

bool test_combatcues()
{
    return testSoundAlignment() && testAddHealthLanded() && testBossSoundDefaults() &&
           testTelegraphSeverity() && testTellPipeline() && testFxTableAlignment();
}
