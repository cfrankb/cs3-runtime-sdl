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
#include "../../src/shared/FileWrap.h"
#include "../../src/shared/helper.h"
#include "../../src/logger.h"
#include "../../src/gamemixin.h"
#include "../../src/skills.h"
#include "../../src/runtime.h"
#include "../../src/game.h"
#include "../../src/maparch.h"
#include "../../src/shared/interfaces/IMusic.h"
#include "thelper.h"
#include "t_runtime.h"

bool test_runtime()
{
    constexpr const char *GEN_FILE = "tests/out/savegame-gen.dat";
    constexpr const char *OUT_FILE = "tests/out/savegame-cs3.dat";

    // Generate the savegame with the current engine: a checked-in fixture
    // written by an older ENGINE_VERSION is rejected on load by design
    // (CGame::validateSignature), which would fail this test on every
    // version bump. Default-constructed CRuntime holds a default CGame.
    std::string name = "test";
    CRuntime runtime;
    runtime.setQuiet(true);

    // a default (0x0, layerless) map can't round-trip: zero dimensions are
    // written as 0 but read back as MAX_SIZE; give the game map real content
    if (!CGame::getMap().resize(20, 25, 0, true))
    {
        LOGE("failed to resize game map");
        return false;
    }

    if (!runtime.saveToFile(GEN_FILE, name))
    {
        LOGE("failed to write %s", GEN_FILE);
        return false;
    }

    if (!runtime.loadFromFile(GEN_FILE, name))
    {
        LOGE("read error: %s", GEN_FILE);
        return false;
    }

    if (!runtime.saveToFile(OUT_FILE, name))
    {
        LOGE("failed to write %s", OUT_FILE);
        return false;
    }

    if (!compareFiles(GEN_FILE, OUT_FILE))
    {
        LOGE("%s and %s differ", GEN_FILE, OUT_FILE);
        return false;
    }

    // clean up
    std::filesystem::remove(GEN_FILE);
    std::filesystem::remove(OUT_FILE);

    // hiscore round-trip regression (2026-11-22): the BUG-H19 read check
    // compared the IFILE_OK flag against sizeof(m_hiscores), so every
    // successful loadScores() reported "hiscore read failed" and cleared
    // the scores. loadScores/saveScores are private overrides of the
    // protected pure-virtuals; the using-decls lift base access.
    {
        struct ScoreRT : CRuntime
        {
            using CGameMixin::loadScores;
            using CGameMixin::saveScores;
            using CGameMixin::clearScores;
        };
        constexpr const char HISCORE_DAT[] = "tests/out/hiscores-cs3.dat";
        ScoreRT scores;
        scores.setQuiet(true);
        scores.setWorkspace("tests/out/");
        CRuntime::hiscore_t &hi = scores.getHiScoreAtIndex(3);
        hi.score = 12345;
        hi.level = 7;
        strncpy(hi.name, "zztop", sizeof(hi.name));
        if (!scores.saveScores())
        {
            LOGE("hiscores: saveScores failed");
            return false;
        }
        scores.clearScores();
        if (!scores.loadScores())
        {
            LOGE("hiscores: loadScores failed");
            return false;
        }
        const CRuntime::hiscore_t &back = scores.getHiScoreAtIndex(3);
        if (back.score != 12345 || back.level != 7 || strncmp(back.name, "zztop", 5) != 0)
        {
            LOGE("hiscores: round-trip lost data");
            return false;
        }
        std::filesystem::remove(HISCORE_DAT);
    }

    // Music selection regression (2026-12-28): openMusicForLevel(i) must
    // play the MUSIC meta of the map at archive index i, not the map
    // currently loaded. The ESC-menu New Game path calls it *before*
    // beginLevelIntro() loads the new run's map, so the loaded map still
    // carried the track of the level just left.
    {
        struct FakeMusic : IMusic
        {
            std::string lastOpened;
            bool open(const char *file) override
            {
                lastOpened = file;
                m_valid = true;
                return true;
            }
            bool play(int) override { return true; }
            void stop() override {}
            void close() override { m_valid = false; }
            bool isValid() override { return m_valid; }
            int getVolume() override { return 0; }
            void setVolume(int) override {}
            const char *signature() const override { return "fake"; }
        };
        struct MusicRT : CRuntime
        {
            // openMusicForLevel is private in CRuntime but protected in
            // CGameMixin; the using-decl lifts the base access (ScoreRT
            // pattern above).
            using CGameMixin::openMusicForLevel;
            void setArch(CMapArch *a) { m_maparch = a; }
            std::unique_ptr<IMusic> &musicSlot() { return CRuntime::musicSlot(); }
            bool &musicEnabled() { return CRuntime::musicEnabledFlag(); }
        };
        CMapArch arch;
        auto level0 = std::make_unique<CMap>(16, 16, 0);
        level0->states().setS(StateValue::MUSIC, "track0.xm");
        auto level1 = std::make_unique<CMap>(16, 16, 0);
        level1->states().setS(StateValue::MUSIC, "track1.xm");
        arch.add(std::move(level0));
        arch.add(std::move(level1));

        MusicRT rt;
        rt.setQuiet(true);
        rt.musicEnabled() = true;
        auto fake = std::make_unique<FakeMusic>();
        FakeMusic *fakePtr = fake.get();
        rt.musicSlot() = std::move(fake);
        rt.setArch(&arch);

        // the "level just left": the loaded map still carries its own track
        CGame::getMap().states().setS(StateValue::MUSIC, "stale.xm");

        // level 0 must resolve through the archive, not through the loaded map
        rt.openMusicForLevel(0);
        if (fakePtr->lastOpened.find("track0.xm") == std::string::npos ||
            fakePtr->lastOpened.find("stale.xm") != std::string::npos)
        {
            LOGE("music: level 0 opened %s", fakePtr->lastOpened.c_str());
            return false;
        }
        rt.openMusicForLevel(1);
        if (fakePtr->lastOpened.find("track1.xm") == std::string::npos)
        {
            LOGE("music: level 1 opened %s", fakePtr->lastOpened.c_str());
            return false;
        }
        // out-of-range index falls back to the loaded map (legacy behaviour)
        rt.openMusicForLevel(7);
        if (fakePtr->lastOpened.find("stale.xm") == std::string::npos)
        {
            LOGE("music: out-of-range fallback opened %s", fakePtr->lastOpened.c_str());
            return false;
        }
    }
    return true;
}
