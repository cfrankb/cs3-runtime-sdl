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

#include "../../src/boss.h"
#include "../../src/bossdata.h"
#include "../../src/game.h"
#include "../../src/gamestats.h"
#include "../../src/logger.h"
#include "../../src/map.h"
#include "../../src/names.h"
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
        // positive hp is not damage
        if (game->addHealth(5, /*silent=*/true))
        {
            LOGE("addHealth landed: heal returned true");
            return false;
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

bool test_combatcues()
{
    return testSoundAlignment() && testAddHealthLanded();
}
