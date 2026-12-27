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

// Engine (engine.cpp) is an abstract base with zero SDL references; the
// TestEngine stub below records the eight pure-virtual draw hooks so the
// real dispatch/layout logic in engine.cpp runs headless.

#include <cstring>
#include "../../src/engine.h"
#include "../../src/runtime.h"
#include "../../src/game.h"
#include "../../src/map.h"
#include "../../src/layer.h"
#include "../../src/actor.h"
#include "../../src/gamesfx.h"
#include "../../src/gamestats.h"
#include "../../src/statedata.h"
#include "../../src/states.h"
#include "../../src/events.h"
#include "../../src/tilesdata.h"
#include "../../src/chars.h"
#include "../../src/font8x8.h"
#include "../../src/menu.h"
#include "../../src/menumanager.h"
#include "../../src/animator.h"
#include "../../src/gameui.h"
#include "../../src/theme.h"
#include "../../src/summary.h"
#include "../../src/boss.h"
#include "../../src/bossdata.h"
#include "../../src/logger.h"

namespace
{
class TestEngine : public Engine
{
public:
    struct FontCall
    {
        int x;
        int y;
        std::string text;
        Color color;
        int scaleX;
        int scaleY;
        int dual; // dualMode argument as passed (-1 = follow valstore flag)
    };
    struct RectCall
    {
        rect_t rect;
        Color color;
        bool fill;
    };
    std::vector<FontCall> fonts;
    std::vector<RectCall> rects;
    int screens = 0;
    int colorMaps = 0;
    int splashes = 0;
    int titlePixCalls = 0;
    int menuDraws = 0;
    int menuX = 0;
    int menuY = 0;
    CMenu *lastMenu = nullptr;
    int fazes = 0;
    int fazeStr = -1;

    void drawScreen() override { ++screens; }
    void updateColorMaps(const ColorMaps &) override { ++colorMaps; }
    void drawMenu(CMenu &menu, const int x, const int y) override
    {
        ++menuDraws;
        lastMenu = &menu;
        menuX = x;
        menuY = y;
    }
    void drawRect(const rect_t &r, const Color &c, const bool fill) override
    {
        rects.push_back({r, c, fill});
    }
    void drawFont(const int x, const int y, const char *text,
                  const Color color = WHITE, const int scaleX = 1,
                  const int scaleY = 1, const Color /*bgcolor*/ = BLACK,
                  const int dualMode = -1) override
    {
        fonts.push_back({x, y, text, color, scaleX, scaleY, dualMode});
    }
    int drawTitlePix(int) override
    {
        ++titlePixCalls;
        return 40;
    }
    void drawSplash() override { ++splashes; }
    void fazeScreen(int str = 0xe0) override
    {
        ++fazes;
        fazeStr = str;
    }

    // protected seam exposure (t_gamemixin pattern)
    using Engine::bossDraw_t;
    using Engine::cameraContext_t;
    using Engine::getEventText;
    using Engine::message_t;
    using Engine::planBossDraw;
    using Engine::resizeGameMenu;
    using Engine::sprite_t;

    void attach(CGame *game, MenuManager *menus, CAnimator *animator,
                CGameMixin *mixin)
    {
        m_game = game;
        m_menus = menus;
        m_animator = animator;
        m_gameMixin = mixin;
    }
    Summary &summary() { return m_summary; }
    uint64_t summaryBase_() const { return m_summaryBase; }
    using Engine::SUMMARY_HEADER_DWELL;
    using Engine::SUMMARY_STEP_TICKS;
    using Engine::SUMMARY_DONE_PAUSE;
    void clearCalls()
    {
        fonts.clear();
        rects.clear();
        menuDraws = 0;
        fazes = 0;
        titlePixCalls = 0;
    }
    bool expectFont(size_t i, const std::string &text, Color color,
                    const char *what)
    {
        if (i >= fonts.size() || fonts[i].text != text || fonts[i].color != color)
        {
            LOGE("engine: %s font[%zu] '%s' color %d; expecting '%s' color %d",
                 what, i, i < fonts.size() ? fonts[i].text.c_str() : "<none>",
                 i < fonts.size() ? (int)fonts[i].color : -1, text.c_str(),
                 (int)color);
            return false;
        }
        return true;
    }
};

// CRuntime is default-constructible headless (see t_gamemixin); it doubles as
// the CGameMixin instance Engine needs and as the drift-guard twin of
// Engine::getEventText.
class TestMixin : public CRuntime
{
public:
    using CRuntime::clearScores;
    using CRuntime::getEventText;
    using CRuntime::INVALID;

    int &event() { return m_currentEvent; }
    uint32_t &ticks() { return m_ticks; }
    int &scoreRank_() { return m_scoreRank; }
    bool &recordScore_() { return m_recordScore; }
};

EngineState eventState(const int event, const int countdown = 0)
{
    EngineState s{};
    s.m_currentEvent = event;
    s.m_countdown = countdown;
    return s;
}
} // namespace

bool test_engine_gather_sprites()
{
    CGame *game = CGame::getGame();
    CMap &map = game->getMap();
    map.clear();
    map.resize(10, 10, TILES_BLANK, true);
    map.getMainLayer()->set(2, 2, TILES_ZOMBIE);
    map.getMainLayer()->set(5, 5, TILES_ZOMBIE);
    map.getMainLayer()->set(1, 1, TILES_BLANK);

    auto &monsters = game->getMonsters();
    monsters.clear();
    monsters.emplace_back(2, 2, TYPE_MONSTERV3); // in viewport, special tile
    monsters.back().setTileID(TILES_ZOMBIE);     // identity lives in the actor (P0)
    monsters.emplace_back(5, 5, TYPE_MONSTERV3); // out of viewport
    monsters.back().setTileID(TILES_ZOMBIE);
    monsters.emplace_back(1, 1);            // in viewport, blank tileID
    game->rebuildMonsterGrid();

    TestEngine engine;
    engine.attach(game, nullptr, game->getAnimator(), nullptr);
    engine.resize(64, 48); // 4 cols x 3 rows visible

    std::vector<TestEngine::sprite_t> sprites;
    const TestEngine::cameraContext_t ctx{0, 0, 0, 0};
    engine.gatherActors(sprites, *game, game->getMap(), 4, 3, ctx);

    monsters.clear();
    game->rebuildMonsterGrid();

    if (sprites.size() != 1)
    {
        LOGE("gatherActors kept %zu sprites; expecting 1", sprites.size());
        return false;
    }
    // P3 (D30 R3): sprite coords are world px (tile << 4 for idle actors)
    if (sprites[0].tileID != TILES_ZOMBIE || sprites[0].x != 2 * 16 || sprites[0].y != 2 * 16)
    {
        LOGE("gatherActors monster sprite (%d,%d) tile 0x%x", sprites[0].x,
             sprites[0].y, sprites[0].tileID);
        return false;
    }

    // empty viewport keeps nothing
    std::vector<TestEngine::sprite_t> none;
    const TestEngine::cameraContext_t farCtx{100, 0, 100, 0};
    engine.gatherActors(none, *game, game->getMap(), 4, 3, farCtx);
    if (!none.empty())
    {
        LOGE("gatherActors kept %zu sprites off-screen", none.size());
        return false;
    }
    return true;
}

bool test_engine_event_text()
{
    CGame *game = CGame::getGame();
    TestEngine engine;
    engine.attach(game, nullptr, nullptr, nullptr);

    struct
    {
        int event;
        const char *line;
        Color color;
    } cases[] = {
        {EVENT_SECRET, "SECRET !", CYAN},
        {EVENT_PASSAGE, "PASSAGE", LIGHTGRAY},
        {EVENT_EXTRA_LIFE, "EXTRA LIFE", GREEN},
        {EVENT_GOD_MODE, "GOD MODE!", BLACK},
        {EVENT_RAGE, "RAGE !!!", DARKORANGE},
        {EVENT_FREEZE, "FREEZE TRAP", WHITE},
        {EVENT_TRAP, "TRAP", RED},
        {EVENT_BOAT, "BOAT FOUND", BROWN},
    };
    for (const auto &c : cases)
    {
        engine.updateEngineState(eventState(c.event));
        engine.setTicks(0);
        const auto msg = engine.getEventText(100);
        if (msg.lines[0] != c.line || msg.color != c.color || msg.baseY != 100 ||
            msg.scaleX != 2 || msg.scaleY != 1)
        {
            LOGE("event 0x%x: '%s' color %d baseY %d scales %d/%d", c.event,
                 msg.lines[0].c_str(), (int)msg.color, msg.baseY, msg.scaleX,
                 msg.scaleY);
            return false;
        }
    }

    // SUGAR RUSH colour blinks with the tick bit
    engine.updateEngineState(eventState(EVENT_SUGAR_RUSH));
    engine.setTicks(8);
    if (engine.getEventText(100).color != LIME)
    {
        LOGE("sugar rush at tick 8 not LIME");
        return false;
    }
    engine.setTicks(0);
    {
        const auto msg = engine.getEventText(100);
        if (msg.color != ORANGE || msg.scaleX != 2 || msg.scaleY != 2)
        {
            LOGE("sugar rush at tick 0 not ORANGE 2/2");
            return false;
        }
    }

    // SUGAR mirrors game->sugar()
    engine.updateEngineState(eventState(EVENT_SUGAR));
    {
        char want[40];
        snprintf(want, sizeof(want), "YUMMY %d/%d", game->sugar(),
                 CGame::MAX_SUGAR_RUSH_LEVEL);
        const auto msg = engine.getEventText(100);
        if (msg.lines[0] != want || msg.color != PURPLE)
        {
            LOGE("sugar text '%s' expecting '%s'", msg.lines[0].c_str(), want);
            return false;
        }
    }

    // SHIELD mirrors the stat
    engine.updateEngineState(eventState(EVENT_SHIELD));
    {
        char want[40];
        snprintf(want, sizeof(want), "SHIELD %d%%",
                 25 * game->stats().get(S_SHIELD));
        const auto msg = engine.getEventText(100);
        if (msg.lines[0] != want || msg.color != LIME)
        {
            LOGE("shield text '%s' expecting '%s'", msg.lines[0].c_str(), want);
            return false;
        }
    }

    // EXIT_OPENED blinks and lifts the text by one tile
    engine.updateEngineState(eventState(EVENT_EXIT_OPENED));
    engine.setTicks(8);
    {
        const auto msg = engine.getEventText(100);
        if (msg.lines[0] != "EXIT DOOR IS OPENED" || msg.baseY != 84 ||
            msg.color != SEAGREEN)
        {
            LOGE("exit-opened '%s' baseY %d", msg.lines[0].c_str(), msg.baseY);
            return false;
        }
    }
    engine.setTicks(0);
    if (!engine.getEventText(100).lines[0].empty())
    {
        LOGE("exit-opened not blanked at tick 0");
        return false;
    }

    // MSG0 splits map state text into up to three lines
    game->getMap().states().setS(MSG0, "alpha\nbeta");
    engine.updateEngineState(eventState(MSG0));
    {
        const auto msg = engine.getEventText(100);
        if (msg.lines[0] != "alpha" || msg.lines[1] != "beta" ||
            !msg.lines[2].empty() || msg.color != DARKGRAY || msg.baseY != 84)
        {
            LOGE("msg0 '%s' '%s' baseY %d", msg.lines[0].c_str(),
                 msg.lines[1].c_str(), msg.baseY);
            return false;
        }
    }

    // unknown event: warned, empty message
    engine.updateEngineState(eventState(EVENT_NONE));
    if (!engine.getEventText(100).lines[0].empty())
    {
        LOGE("EVENT_NONE produced text");
        return false;
    }

    // drift guard: Engine::getEventText must agree with CGameMixin's twin
    TestMixin rt;
    const int driftEvents[] = {EVENT_SECRET, EVENT_PASSAGE, EVENT_EXTRA_LIFE,
                               EVENT_SUGAR_RUSH, EVENT_GOD_MODE, EVENT_SUGAR,
                               MSG0, EVENT_RAGE, EVENT_FREEZE, EVENT_TRAP,
                               EVENT_EXIT_OPENED, EVENT_SHIELD, EVENT_BOAT};
    for (const int ev : driftEvents)
    {
        for (const uint32_t tick : {0u, 8u})
        {
            engine.updateEngineState(eventState(ev));
            engine.setTicks(tick);
            rt.event() = ev;
            rt.ticks() = tick;
            const auto mine = engine.getEventText(64);
            const auto theirs = rt.getEventText(64);
            if (mine.lines[0] != theirs.lines[0] ||
                mine.lines[1] != theirs.lines[1] ||
                mine.lines[2] != theirs.lines[2] || mine.color != theirs.color ||
                mine.scaleX != theirs.scaleX || mine.scaleY != theirs.scaleY ||
                mine.baseY != theirs.baseY)
            {
                LOGE("getEventText drift at event 0x%x tick %u: engine '%s' "
                     "mixin '%s'",
                     ev, tick, mine.lines[0].c_str(), theirs.lines[0].c_str());
                return false;
            }
        }
    }
    return true;
}

bool test_engine_level_summary()
{
    CGame *game = CGame::getGame();
    MenuManager menus;
    TestMixin mixin;
    TestEngine engine;
    engine.attach(game, &menus, nullptr, &mixin);

    // initLevelSummary over an empty map: no counters -> 100 %
    const int savedLevel = game->level();
    const int savedLives = game->lives();
    game->setLevel(0);
    engine.updateEngineState(eventState(EVENT_NONE, 1));
    engine.resize(400, 300);
    engine.setTicks(0);
    engine.initLevelSummary();
    auto &sum = engine.summary();
    // pin the percentage formula against the game's own reports
    {
        const MapReport r0 = game->originalMapReport();
        const MapReport r1 = game->currentMapReport();
        const int wantFruits = r0.fruits ? 100 * (r0.fruits - r1.fruits) / r0.fruits : 100;
        const int wantBonuses = r0.bonuses ? 100 * (r0.bonuses - r1.bonuses) / r0.bonuses : 100;
        const int wantSecrets = r0.secrets ? 100 * (r0.secrets - r1.secrets) / r0.secrets : 100;
        if (sum.ppFruits != wantFruits || sum.ppBonuses != wantBonuses ||
            sum.ppSecrets != wantSecrets)
        {
            LOGE("summary %d/%d/%d; formula %d/%d/%d", sum.ppFruits,
                 sum.ppBonuses, sum.ppSecrets, wantFruits, wantBonuses,
                 wantSecrets);
            return false;
        }
    }
    if (sum.timeTaken != game->timeTaken())
    {
        LOGE("summary timeTaken %d; game %d", sum.timeTaken, game->timeTaken());
        return false;
    }

    // seven lines; wide layout uses 2x header
    engine.clearCalls();
    engine.drawLevelSummary();
    char want[128];
    snprintf(want, sizeof(want), "LEVEL %.2d COMPLETED", game->level() + 1);
    if (engine.fonts.size() != 7 || !engine.expectFont(0, want, YELLOW, "summary") ||
        engine.fonts[0].scaleX != 2)
    {
        LOGE("wide summary drew %zu lines", engine.fonts.size());
        return false;
    }
    // narrow layout scales the header 1x2
    engine.resize(200, 300);
    engine.clearCalls();
    engine.drawLevelSummary();
    if (engine.fonts.empty() || engine.fonts[0].scaleX != 1 ||
        engine.fonts[0].scaleY != 2)
    {
        LOGE("narrow summary header scale");
        return false;
    }
    // countdown 0 + blinking tick + fully revealed -> continue prompt
    engine.updateEngineState(eventState(EVENT_NONE, 0));
    engine.skipLevelSummaryAnim(); // reveal now; prompt gate is animation-done
    engine.setTicks(8);
    engine.clearCalls();
    engine.drawLevelSummary();
    if (engine.fonts.size() != 7 ||
        engine.fonts[6].text != "PRESS SPACE TO CONTINUE")
    {
        LOGE("continue prompt missing (last='%s')", engine.fonts[6].text.c_str());
        return false;
    }

    // ---- staged reveal animation ----------------------------------------
    // slot order: 0 header, 1 fruits, 2 treasures, 3 secrets, 4 time
    engine.setTicks(0);
    engine.initLevelSummary(); // restart reveal clock + clear the skip flag
    sum.ppFruits = 100; // 10 steps
    sum.ppBonuses = 87; // 9 steps (final step shows the exact 87)
    sum.ppSecrets = 0;  // 0 steps; shows "0 %" once past
    sum.timeTaken = 83; // 10 s/step (10 s > 10 %): 9 steps to 01:23
    engine.updateEngineState(eventState(EVENT_NONE, 1)); // hide the prompt
    engine.clearCalls();
    engine.drawLevelSummary();
    // header-only dwell: no counting lines before SUMMARY_HEADER_DWELL
    if (engine.fonts.size() != 7 || !engine.fonts[1].text.empty() ||
        !engine.fonts[2].text.empty() || !engine.fonts[4].text.empty() ||
        engine.summaryAnimDone())
    {
        LOGE("reveal dwell: '%s' '%s' '%s'", engine.fonts[1].text.c_str(),
             engine.fonts[2].text.c_str(), engine.fonts[4].text.c_str());
        return false;
    }
    // prompt waits for the full reveal: countdown 0 + blink-on mid-ramp must
    // still show nothing (ticks 47, (47 >> 3) & 1 == 1)
    engine.updateEngineState(eventState(EVENT_NONE, 0));
    engine.setTicks(engine.SUMMARY_HEADER_DWELL + 5 * engine.SUMMARY_STEP_TICKS + 8);
    engine.clearCalls();
    engine.drawLevelSummary();
    if (!engine.fonts[6].text.empty())
    {
        LOGE("prompt shown before full reveal: '%s'", engine.fonts[6].text.c_str());
        return false;
    }
    engine.updateEngineState(eventState(EVENT_NONE, 1));
    // fruits mid-ramp; treasures stage (start 10) not reached
    engine.setTicks(engine.SUMMARY_HEADER_DWELL + 5 * engine.SUMMARY_STEP_TICKS);
    engine.clearCalls();
    engine.drawLevelSummary();
    if (engine.fonts[1].text != "Fruits Collected: 50 %" ||
        !engine.fonts[2].text.empty())
    {
        LOGE("reveal mid-fruits: '%s' '%s'", engine.fonts[1].text.c_str(),
             engine.fonts[2].text.c_str());
        return false;
    }
    // time line mid-ramp (stage starts at step 19; step 22 shows 3 x 10 s)
    engine.setTicks(engine.SUMMARY_HEADER_DWELL + 22 * engine.SUMMARY_STEP_TICKS);
    engine.clearCalls();
    engine.drawLevelSummary();
    if (engine.fonts[4].text != "Time Taken: 00:30")
    {
        LOGE("reveal mid-time: '%s'", engine.fonts[4].text.c_str());
        return false;
    }
    // past the 28-step ramp + settle pause: every line shows its final
    // value and the prompt may blink (ticks 201, (201 >> 3) & 1 == 1)
    engine.updateEngineState(eventState(EVENT_NONE, 0));
    engine.setTicks(engine.SUMMARY_HEADER_DWELL + 43 * engine.SUMMARY_STEP_TICKS +
                    engine.SUMMARY_DONE_PAUSE);
    engine.clearCalls();
    engine.drawLevelSummary();
    if (!engine.summaryAnimDone() ||
        engine.fonts[6].text != "PRESS SPACE TO CONTINUE" ||
        engine.fonts[1].text != "Fruits Collected: 100 %" ||
        engine.fonts[2].text != "Treasures Collected: 87 %" ||
        engine.fonts[3].text != "Secrets: 0 %" ||
        engine.fonts[4].text != "Time Taken: 01:23")
    {
        LOGE("reveal done: '%s' '%s' '%s' '%s'", engine.fonts[1].text.c_str(),
             engine.fonts[2].text.c_str(), engine.fonts[3].text.c_str(),
             engine.fonts[4].text.c_str());
        return false;
    }
    // skip mid-flight reveals everything; 7000 s ramps by 700 s steps
    // (10 % > 10 s) and the display caps at 99:59
    engine.initLevelSummary(); // restarts the reveal clock
    sum.timeTaken = 7000;
    engine.setTicks(engine.summaryBase_() + 3 * engine.SUMMARY_STEP_TICKS);
    engine.clearCalls();
    engine.drawLevelSummary();
    if (engine.summaryAnimDone() || !engine.fonts[1].text.empty() ||
        !engine.fonts[2].text.empty())
    {
        LOGE("reveal pre-skip: '%s' '%s'", engine.fonts[1].text.c_str(),
             engine.fonts[2].text.c_str());
        return false;
    }
    engine.skipLevelSummaryAnim();
    engine.clearCalls();
    engine.drawLevelSummary();
    if (!engine.summaryAnimDone() ||
        engine.fonts[1].text != "Fruits Collected: 100 %" ||
        engine.fonts[4].text != "Time Taken: 99:59")
    {
        LOGE("reveal skip: '%s' '%s'", engine.fonts[1].text.c_str(),
             engine.fonts[4].text.c_str());
        return false;
    }

    // ---- drawScores -----------------------------------------------------
    mixin.clearScores();
    auto &hi = mixin.getHiScoreAtIndex(3);
    hi.score = 1234;
    hi.level = 2;
    memset(hi.name, 0, sizeof(hi.name));
    strcpy(hi.name, "TESTER");
    mixin.scoreRank_() = 3;
    mixin.recordScore_() = true;
    engine.resize(320, 240); // 4:3 -> header 2x2
    engine.setTicks(8);      // caret bit set (8 & CARET_SPEED)
    engine.clearCalls();
    engine.drawScores();
    if (engine.fonts.size() != 21) // header, rule, 18 scores, prompt
    {
        LOGE("scores drew %zu lines; expecting 21", engine.fonts.size());
        return false;
    }
    if (!engine.expectFont(0, "HALL OF HEROES", WHITE, "scores") ||
        engine.fonts[0].scaleX != 2 || engine.fonts[0].scaleY != 2)
    {
        return false;
    }
    // raw glyph code: both font decoders map CHARS_CARET to the same slot
    const char caret = static_cast<char>(CHARS_CARET);
    snprintf(want, sizeof(want), " %.8d %.2d %s%c", 1234, 2, "TESTER", caret);
    if (!engine.expectFont(2 + 3, want, YELLOW, "ranked row"))
    {
        return false;
    }
    if (engine.fonts[2 + 4].color != DEEPSKYBLUE || engine.fonts[2 + 6].color != LIGHTGRAY)
    {
        LOGE("unranked row colors %d/%d; expecting %d/%d",
             (int)engine.fonts[2 + 4].color, (int)engine.fonts[2 + 6].color,
             (int)DEEPSKYBLUE, (int)LIGHTGRAY);
        return false;
    }
    if (engine.fonts[20].text != "PLEASE TYPE YOUR NAME AND PRESS ENTER.")
    {
        LOGE("record-score prompt missing ('%s')", engine.fonts[20].text.c_str());
        return false;
    }

    // ranked but not recording: cyan row, no prompt
    mixin.recordScore_() = false;
    engine.clearCalls();
    engine.drawScores();
    if (engine.fonts.size() != 20 ||
        engine.fonts[2 + 3].color != CYAN)
    {
        LOGE("non-recording scores: %zu lines, row color %d",
             engine.fonts.size(), (int)engine.fonts[2 + 3].color);
        return false;
    }

    // no rank at all: apology line, no cyan row
    mixin.scoreRank_() = TestMixin::INVALID;
    engine.clearCalls();
    engine.drawScores();
    if (engine.fonts.size() != 21 ||
        engine.fonts[20].text != " SORRY, YOU DIDN'T QUALIFY.")
    {
        LOGE("unranked footer missing ('%s')", engine.fonts[20].text.c_str());
        return false;
    }

    // non-4:3 halves the header scale
    engine.resize(300, 300);
    engine.clearCalls();
    engine.drawScores();
    if (engine.fonts.empty() || engine.fonts[0].scaleX != 1 ||
        engine.fonts[0].scaleY != 1)
    {
        LOGE("non-4:3 header scale %d/%d", engine.fonts[0].scaleX,
             engine.fonts[0].scaleY);
        return false;
    }

    // prompt centres on its drawn width and shrinks to fit: at 512x384
    // (4:3, scoreScaleX 2) the 38-char prompt is 608 px > 512 wide, so it
    // drops to 1x and centres at x=104; at 640x480 it fits at 2x (x=16).
    // The old 1x formula over-shifted the 2x prompt off the right edge.
    mixin.scoreRank_() = 3;
    mixin.recordScore_() = true;
    engine.resize(512, 384);
    engine.clearCalls();
    engine.drawScores();
    if (engine.fonts.size() != 21 || engine.fonts[20].scaleX != 1 ||
        engine.fonts[20].x != (512 - 38 * 8) / 2)
    {
        LOGE("prompt shrink x=%d scale=%d", engine.fonts[20].x,
             engine.fonts[20].scaleX);
        return false;
    }
    engine.resize(640, 480);
    engine.clearCalls();
    engine.drawScores();
    if (engine.fonts.size() != 21 || engine.fonts[20].scaleX != 2 ||
        engine.fonts[20].x != (640 - 38 * 8 * 2) / 2)
    {
        LOGE("prompt centring x=%d scale=%d", engine.fonts[20].x,
             engine.fonts[20].scaleX);
        return false;
    }

    // ---- drawHelpScreen -------------------------------------------------
    auto &help = mixin.helptext();
    help = {"~HEAD", "!MID", "plain"};
    engine.resize(200, 100);
    engine.clearCalls();
    engine.drawHelpScreen();
    help.clear();
    if (engine.fonts.size() != 3 || !engine.expectFont(0, "HEAD", YELLOW, "help") ||
        engine.fonts[0].x != 0 ||
        !engine.expectFont(1, "MID", WHITE, "help") ||
        engine.fonts[1].x != (200 - 3 * 8) / 2 ||
        !engine.expectFont(2, "plain", WHITE, "help") || engine.fonts[2].x != 0)
    {
        return false;
    }

    // ---- menu dispatch screens ------------------------------------------
    engine.clearCalls();
    engine.drawOptions();
    if (engine.menuDraws != 1 || engine.lastMenu != menus.get(MENUID_OPTIONMENU) ||
        engine.menuX != 48 || engine.menuY != 32)
    {
        LOGE("drawOptions menu (%d,%d)", engine.menuX, engine.menuY);
        return false;
    }
    // headers: centered; 2x2 glyphs when they fit the width, else 1x2
    // (drawMenuHeader). At 320 the 21-glyph hunter header needs the 1x2
    // fallback (336 > 320); the 15-glyph difficulty header keeps 2x2.
    engine.resize(320, 240);
    engine.clearCalls();
    engine.drawUserMenu();
    const int usersH = menus.get(MENUID_USERS)->height();
    if (engine.menuDraws != 1 || engine.lastMenu != menus.get(MENUID_USERS) ||
        engine.menuX != 48 ||
        !engine.expectFont(0, "SELECT DIAMOND HUNTER", WHITE, "usermenu") ||
        engine.fonts[0].x != (320 - 21 * 8) / 2 || engine.fonts[0].scaleX != 1 ||
        engine.fonts[0].scaleY != 2)
    {
        LOGE("drawUserMenu mismatch");
        return false;
    }
    // trait line + controls footer (Q1); the harness menu is empty, so the
    // trait index parks on 0 (Annie) and the footer is bottom-anchored
    if (engine.fonts.size() != 3 ||
        !engine.expectFont(1, "TRAIT: +1 LIFE", LIGHTGRAY, "trait") ||
        engine.fonts[1].x != (320 - 14 * 8) / 2 ||
        engine.fonts[1].y != (240 - usersH) / 2 + usersH + 8 ||
        !engine.expectFont(2, "WASD/ARROWS MOVE - SPACE CONFIRM", GRAY, "footer") ||
        engine.fonts[2].x != (320 - 32 * 8) / 2 ||
        engine.fonts[2].y != 240 - 8 - 8)
    {
        LOGE("drawUserMenu trait/footer mismatch");
        return false;
    }
    engine.clearCalls();
    engine.drawSkillMenu();
    if (engine.menuDraws != 1 || engine.lastMenu != menus.get(MENUID_SKILLS) ||
        engine.menuX != -1 ||
        !engine.expectFont(0, "GAME DIFFICULTY", WHITE, "skillmenu") ||
        engine.fonts[0].x != (320 - 15 * 8 * 2) / 2 || engine.fonts[0].scaleX != 2 ||
        engine.fonts[0].scaleY != 2)
    {
        LOGE("drawSkillMenu mismatch");
        return false;
    }
    // wider canvas: the hunter header fits at 2x2 too
    engine.resize(400, 300);
    engine.clearCalls();
    engine.drawUserMenu();
    if (engine.fonts.empty() || engine.fonts[0].x != (400 - 21 * 8 * 2) / 2 ||
        engine.fonts[0].scaleX != 2 || engine.fonts[0].scaleY != 2)
    {
        LOGE("wide drawUserMenu header scale");
        return false;
    }

    game->setLevel(savedLevel);
    game->setLives(savedLives);
    return true;
}

bool test_engine_resize_game_menu()
{
    CGame *game = CGame::getGame();
    MenuManager menus;
    TestEngine engine;
    engine.attach(game, &menus, nullptr, nullptr);
    CMenu *menu = menus.get(MENUID_GAMEMENU);

    struct
    {
        int width;
        int scaleX;
        int scaleY;
    } cases[] = {
        {600, 4, 3}, // 1200 > 1024
        {450, 3, 3}, // 900 > 800
        {320, 2, 2}, // 640 >= MIN_WIDTH_FULL * 2
        {300, 1, 2}, // small fallback
    };
    for (const auto &c : cases)
    {
        engine.resize(c.width, 300);
        engine.resizeGameMenu();
        if (menu->scaleX() != c.scaleX || menu->scaleY() != c.scaleY)
        {
            LOGE("resizeGameMenu width %d -> scale %d/%d; expecting %d/%d",
                 c.width, menu->scaleX(), menu->scaleY(), c.scaleX, c.scaleY);
            return false;
        }
    }
    return true;
}

bool test_engine_keyboard()
{
    CGame *game = CGame::getGame();
    TestEngine engine;
    engine.attach(game, nullptr, nullptr, nullptr);

    CGameUI *ui = engine.virtualKeyboard();
    const auto &buttons = ui->buttons();
    if (buttons.size() != 26 + 10 + 10 + 3)
    {
        LOGE("keyboard has %zu buttons; expecting 49", buttons.size());
        return false;
    }
    if (buttons[0].id != 'A' || buttons[26].id != '0' || buttons[45].id != '!' ||
        buttons[46].id != ' ' || buttons[47].id != 8 || buttons[48].id != '\n')
    {
        LOGE("keyboard layout ids: 0='%c' 26='%c' 46=%d 47=%d 48=%d",
             buttons[0].id, buttons[26].id, buttons[46].id, buttons[47].id,
             buttons[48].id);
        return false;
    }

    // HW/SW font-decoder parity: the same text byte must map to the same
    // atlas slot (glyphSlot mirrors the software decoder's convention).
    if (BitmapFont8x8::glyphSlot(CHARS_CARET) != CHARS_CARET - CHARS_CUSTOM + CHARS_CUSTOM_BASE ||
        BitmapFont8x8::glyphSlot(CHARS_TRIGHT) != CHARS_TRIGHT - CHARS_CUSTOM + CHARS_CUSTOM_BASE ||
        BitmapFont8x8::glyphSlot('A') != 'A' - ' ' || BitmapFont8x8::glyphSlot('\r') != 0)
    {
        LOGE("glyphSlot parity: caret=%d tright=%d A=%d cr=%d", BitmapFont8x8::glyphSlot(CHARS_CARET),
             BitmapFont8x8::glyphSlot(CHARS_TRIGHT), BitmapFont8x8::glyphSlot('A'), BitmapFont8x8::glyphSlot('\r'));
        return false;
    }

    engine.resize(300, 200);
    engine.setTicks(16); // caret bit set ((16 >> 4) & 1)
    engine.clearCalls();
    std::string buffer = "AB";
    engine.drawVirtualKeyboard("TITLE", buffer);
    if (engine.rects.size() != buttons.size() * 2)
    {
        LOGE("drawUI rects %zu; expecting %zu", engine.rects.size(),
             buttons.size() * 2);
        return false;
    }
    const int baseX = 300 - ui->width() - ui->margin();
    // baseY comes from getHeight(): the base drawUI once used getWidth()
    // here and parked the keyboard 100 px low on this 300x200 canvas
    const int baseY = 200 - ui->height() - ui->margin();
    if (engine.rects[0].rect.x != baseX + buttons[0].x ||
        engine.rects[0].rect.y != baseY + buttons[0].y ||
        engine.rects[0].fill != true || engine.rects[1].color != RED)
    {
        LOGE("drawUI first rect mismatch");
        return false;
    }
    const size_t n = engine.fonts.size();
    if (n != buttons.size() + 2)
    {
        LOGE("keyboard fonts %zu; expecting %zu", n, buttons.size() + 2);
        return false;
    }
    if (!engine.expectFont(n - 2, "TITLE", LIGHTGRAY, "kb title") ||
        engine.fonts[n - 2].x != (300 - 5 * 8 * 2) / 2 ||
        engine.fonts[n - 2].scaleX != 2)
    {
        return false;
    }
    const std::string typed = std::string("AB") + static_cast<char>(CHARS_CARET);
    if (!engine.expectFont(n - 1, typed, YELLOW, "kb buffer"))
    {
        return false;
    }

    // caret off on the other half of the blink
    engine.setTicks(0);
    engine.clearCalls();
    engine.drawVirtualKeyboard("TITLE", buffer);
    if (engine.fonts.back().text != "AB ")
    {
        LOGE("kb buffer without caret is '%s'", engine.fonts.back().text.c_str());
        return false;
    }
    return true;
}

bool test_engine_screens()
{
    CGame *game = CGame::getGame();
    MenuManager menus;
    TestEngine engine;
    engine.attach(game, &menus, nullptr, nullptr);
    engine.resize(320, 240);

    // stub hooks are just counted
    engine.drawScreen();
    engine.fazeScreen();
    engine.fazeScreen(128);
    if (engine.screens != 1 || engine.fazes != 2 || engine.fazeStr != 128)
    {
        LOGE("stub counters screens %d fazes %d str %d", engine.screens,
             engine.fazes, engine.fazeStr);
        return false;
    }
    ColorMaps colormaps;
    engine.updateColorMaps(colormaps);
    if (engine.colorMaps != 1)
    {
        LOGE("updateColorMaps not recorded");
        return false;
    }

    // blinking start prompt: maintainer ruling 2026-12-25 keeps the
    // 14-glyph "CLICK TO START" (digest §3 relabel dropped); hidden on
    // the other half of the (m_ticks >> 3) & 1 cadence
    engine.setTicks(8);
    engine.clearCalls();
    engine.drawPreScreen();
    if (!engine.expectFont(0, "CLICK TO START", WHITE, "prescreen") ||
        engine.fonts[0].x != (320 - 14 * 8) / 2)
    {
        return false;
    }
    engine.setTicks(0);
    engine.clearCalls();
    engine.drawPreScreen();
    if (!engine.fonts.empty())
    {
        return false;
    }

    engine.clearCalls();
    engine.drawTest();
    if (!engine.expectFont(0, "COMING SOON 2026", YELLOW, "drawTest") ||
        engine.fonts[0].scaleX != 2)
    {
        return false;
    }

    // level intro per game mode
    const auto savedMode = game->mode();
    const int savedLevel = game->level();
    const int savedLives = game->lives();
    char want[64];

    game->setLevel(0);
    game->setMode(CGame::MODE_LEVEL_INTRO);
    engine.clearCalls();
    engine.drawLevelIntro();
    snprintf(want, sizeof(want), "LEVEL 01");
    if (!engine.expectFont(0, want, YELLOW, "intro") || engine.fonts.size() < 2)
    {
        game->setMode(savedMode);
        return false;
    }

    game->setMode(CGame::MODE_RESTART);
    game->setLives(3);
    engine.clearCalls();
    engine.drawLevelIntro();
    if (!engine.expectFont(0, "LIVES LEFT 03", YELLOW, "restart"))
    {
        game->setMode(savedMode);
        return false;
    }
    game->setLives(1);
    engine.clearCalls();
    engine.drawLevelIntro();
    if (!engine.expectFont(0, "LAST LIFE !", YELLOW, "last life"))
    {
        game->setMode(savedMode);
        return false;
    }

    game->setMode(CGame::MODE_GAMEOVER);
    engine.clearCalls();
    engine.drawLevelIntro();
    if (!engine.expectFont(0, "GAME OVER", YELLOW, "gameover") ||
        engine.fonts.size() != 1) // game-over skips title and hint lines
    {
        game->setMode(savedMode);
        return false;
    }

    // victory banner: 3x headline, hint line skipped like game-over
    // (docs/plans/you_win.md)
    game->setMode(CGame::MODE_YOU_WIN);
    engine.clearCalls();
    engine.drawLevelIntro();
    if (!engine.expectFont(0, "YOU WIN", YELLOW, "youwin") ||
        engine.fonts.size() != 1 || engine.fonts[0].scaleX != 3)
    {
        game->setMode(savedMode);
        return false;
    }

    game->setMode(CGame::MODE_TIMEOUT);
    engine.clearCalls();
    engine.drawLevelIntro();
    if (!engine.expectFont(0, "OUT OF TIME", YELLOW, "timeout"))
    {
        game->setMode(savedMode);
        return false;
    }

    game->setMode(CGame::MODE_CHUTE);
    engine.clearCalls();
    engine.drawLevelIntro();
    if (!engine.expectFont(0, "DROP TO LEVEL 01", YELLOW, "chute"))
    {
        game->setMode(savedMode);
        return false;
    }

    // narrow screens drop the hint line but keep the title
    engine.resize(200, 240);
    game->setMode(CGame::MODE_RESTART);
    engine.clearCalls();
    engine.drawLevelIntro();
    if (engine.fonts.size() != 1)
    {
        LOGE("narrow restart drew %zu lines; expecting 1", engine.fonts.size());
        game->setMode(savedMode);
        return false;
    }
    game->setMode(savedMode);
    game->setLevel(savedLevel);
    game->setLives(savedLives);

    // title screen: the start prompt shows while the main menu has never
    // been displayed; once the menu has been shown the prompt is retired
    // for good (maintainer ruling 2026-12-24)
    CMenu *mainMenu = menus.get(MENUID_MAINMENU);
    engine.resize(600, 400); // width * 2 > 800 shifts the menu down
    menus.setActive(MENUID_MAINMENU, false);

    // menu never shown, blink ON: "PRESS SPACE TO START" leads the font list --
    // BLACK drop shadow (+2/+2) then WHITE, single-color (dual 0), 1x2,
    // x-centered, 32px above the scroller (ruling 2026-12-24)
    menus.setActive(MENUID_MAINMENU, false);
    engine.setTicks(8);
    engine.clearCalls();
    engine.drawTitleScreen("SCROLL");
    if (engine.fazes != 0 || engine.menuDraws != 0 || engine.fonts.size() != 4)
    {
        LOGE("inactive title screen still drew menu");
        return false;
    }
    if (!engine.expectFont(0, "PRESS SPACE TO START", BLACK, "prompt shadow") ||
        engine.fonts[0].scaleX != 1 || engine.fonts[0].scaleY != 2 ||
        !engine.expectFont(1, "PRESS SPACE TO START", WHITE, "start prompt") ||
        engine.fonts[1].dual != 0 || engine.fonts[1].scaleX != 1 ||
        engine.fonts[1].scaleY != 2 ||
        engine.fonts[1].x != (600 - 20 * 8) / 2 ||
        engine.fonts[1].y != 400 - 8 * 2 - 32 ||
        engine.fonts[0].x != engine.fonts[1].x + 2 ||
        engine.fonts[0].y != engine.fonts[1].y + 2 ||
        !engine.expectFont(2, "SCROLL", BLACK, "scroll shadow") ||
        engine.fonts[3].color != MENU_COLOR_ITEM_SELECTED ||
        engine.fonts[2].y != engine.fonts[3].y + 2)
    {
        return false;
    }

    // menu never shown, blink OFF: prompt hidden, scroller layout unchanged
    engine.setTicks(0);
    engine.clearCalls();
    engine.drawTitleScreen("SCROLL");
    if (engine.fonts.size() != 2)
    {
        LOGE("blink-off title screen drew %zu fonts; expecting 2",
             engine.fonts.size());
        return false;
    }

    // main menu displayed: faze + menu draw + scroller only; this arms the
    // retire latch
    menus.setActive(MENUID_MAINMENU, true);
    engine.clearCalls();
    engine.drawTitleScreen("SCROLL");
    if (engine.titlePixCalls != 1 || engine.fazes != 1 || engine.fazeStr != 128 ||
        engine.menuDraws != 1 || engine.lastMenu != mainMenu ||
        engine.menuY != 124 || engine.fonts.size() != 2)
    {
        LOGE("active title screen: fazes %d menu %d at %d fonts %zu",
             engine.fazes, engine.menuDraws, engine.menuY, engine.fonts.size());
        return false;
    }
    if (!engine.expectFont(0, "SCROLL", BLACK, "scroll shadow") ||
        engine.fonts[1].color != MENU_COLOR_ITEM_SELECTED ||
        engine.fonts[0].y != engine.fonts[1].y + 2)
    {
        return false;
    }

    // menu closed again after being displayed, blink phase ON: the prompt
    // must stay retired
    menus.setActive(MENUID_MAINMENU, false);
    engine.setTicks(8);
    engine.clearCalls();
    engine.drawTitleScreen("SCROLL");
    if (engine.fazes != 0 || engine.menuDraws != 0 || engine.fonts.size() != 2)
    {
        LOGE("retired start prompt reappeared after menu display (%zu fonts)",
             engine.fonts.size());
        return false;
    }
    return true;
}

// P5b (identity_reconciliation.md §2.2 gather, boss dialect): the shared
// Engine::planBossDraw anchor/cull math both backends' drawBossses consume.
bool test_engine_boss_draw_plan()
{
    bossData_t d{};
    d.name = "planner";
    d.type = 0;
    d.hp = 2;
    d.speed = 1;
    d.aims = 3;
    d.mirror = AIM_LEFT;
    d.moving.base = 0;
    d.moving.lenght = 1;
    d.death.lenght = 1; // keeps setState(Death/Corpse) from bouncing to Hidden
    d.hitbox = hitbox_t{4, 2, 2, 2, 0}; // main doubles as draw anchor
    d.show_details = true;
    d.hpbar_off_x = 3;
    d.hpbar_off_y = -1;
    d.sheet = 0;

    CBoss boss(10, 20, &d);
    boss.setAim(AIM_UP); // normalises to slot 0, not mirrored

    const auto plain = TestEngine::planBossDraw(boss, 16, 32, 5, 10, 40, 30);
    if (plain.mirrored || plain.bRect.x != 48 || plain.bRect.y != 144 ||
        plain.bRect.width != 16 || plain.bRect.height != 32)
    {
        LOGE("boss plan plain anchor (%d, %d) %dx%d mirrored %d; expecting (48, 144) 16x32 mirrored 0",
             plain.bRect.x, plain.bRect.y, plain.bRect.width, plain.bRect.height,
             plain.mirrored);
        return false;
    }
    if (plain.sRect.x != 40 || plain.sRect.y != 80 || plain.sRect.width != 320 ||
        plain.sRect.height != 240)
    {
        LOGE("boss plan screen rect (%d, %d) %dx%d; expecting (40, 80) 320x240",
             plain.sRect.x, plain.sRect.y, plain.sRect.width, plain.sRect.height);
        return false;
    }
    if (plain.hRect.x != 51 || plain.hRect.y != 133 || plain.hRect.width != 64 ||
        plain.hRect.height != 8)
    {
        LOGE("boss plan hp rect (%d, %d) %dx%d; expecting (51, 133) 64x8",
             plain.hRect.x, plain.hRect.y, plain.hRect.width, plain.hRect.height);
        return false;
    }
    if (!plain.visible || !plain.hpVisible)
    {
        LOGE("boss plan plain in-camera case culled");
        return false;
    }

    // aims-3 mirrored twin: frame reflected about the anchor-box centre
    boss.setAim(AIM_LEFT);
    const auto mirror = TestEngine::planBossDraw(boss, 16, 32, 5, 10, 40, 30);
    if (!mirror.mirrored || mirror.bRect.x != 112 || mirror.bRect.y != 144)
    {
        LOGE("boss plan mirror anchor (%d, %d) mirrored %d; expecting (112, 144) mirrored 1",
             mirror.bRect.x, mirror.bRect.y, mirror.mirrored);
        return false;
    }

    // extents cull: far right of the camera window
    CBoss away(500, 20, &d);
    away.setAim(AIM_UP);
    const auto culled = TestEngine::planBossDraw(away, 16, 32, 5, 10, 40, 30);
    if (culled.visible)
    {
        LOGE("boss plan failed to cull off-screen bRect x %d", culled.bRect.x);
        return false;
    }
    // details follow the sprite: an off-screen boss shows no gauge
    if (culled.hpVisible)
    {
        LOGE("boss plan hpVisible for off-screen boss");
        return false;
    }

    // boss a full frame above the window top: the top-pin used to pull the
    // gauge into the window; the details block must now cull with the sprite
    CBoss above(10, 7, &d);
    above.setAim(AIM_UP);
    const auto abovePlan = TestEngine::planBossDraw(above, 16, 32, 5, 10, 40, 30);
    if (abovePlan.visible || abovePlan.hpVisible)
    {
        LOGE("boss plan off-top details not culled: sprite %d hp %d hRect y %d",
             abovePlan.visible, abovePlan.hpVisible, abovePlan.hRect.y);
        return false;
    }

    // show_details=false gates hpVisible
    d.show_details = false;
    if (TestEngine::planBossDraw(boss, 16, 32, 5, 10, 40, 30).hpVisible)
    {
        LOGE("boss plan hpVisible without show_details");
        return false;
    }
    d.show_details = true;

    // dead boss (Death/Corpse): the sprite still draws, but the name and
    // hp gauge must disappear (beholder boss bug). idle.lenght goes to 1
    // only for the block: the zero-length idle seq is what pins every aim
    // on frame 0 for the walkbox pins below (setState would otherwise
    // bounce the restore to Hidden).
    d.idle.lenght = 1;
    for (const CBoss::BossState dead : {CBoss::BossState::Death, CBoss::BossState::Corpse})
    {
        boss.setState(dead);
        const auto deadPlan = TestEngine::planBossDraw(boss, 16, 32, 5, 10, 40, 30);
        if (!deadPlan.visible || deadPlan.hpVisible)
        {
            LOGE("boss plan state %d: sprite %d hp %d; expecting 1 0",
                 dead, deadPlan.visible, deadPlan.hpVisible);
            d.idle.lenght = 0;
            return false;
        }
    }
    boss.setState(CBoss::BossState::Patrol);
    d.idle.lenght = 0;

    // top-edge pin (boss-healthbar-top-pin plan): boss at the window top
    // used to cull the gauge; now the block floors under the score line
    // at sRect.y + Y_STATUS + 2 * FONT_SIZE, x untouched
    CBoss low(10, 11, &d);
    low.setAim(AIM_UP);
    const auto hpPinned = TestEngine::planBossDraw(low, 16, 32, 5, 12, 40, 30);
    if (!hpPinned.visible || !hpPinned.hpVisible ||
        hpPinned.hRect.y != hpPinned.sRect.y + 2 + 2 * 8 ||
        hpPinned.hRect.x != 51)
    {
        LOGE("boss plan hp-pin case: sprite %d hp %d hRect (%d, %d); expecting "
             "1 1 (51, %d)",
             hpPinned.visible, hpPinned.hpVisible,
             hpPinned.hRect.x, hpPinned.hRect.y, hpPinned.sRect.y + 18);
        return false;
    }

    // static hp bar style (plan docs/plans/new_boss_hp_bar_style.md §3):
    // the screen-fixed 192px gauge centers in the window, pinned at the
    // top-pin floor under the score line; healthbar_offset is ignored;
    // hpVisible drops the camera-cull terms but keeps the show_details
    // master gate and Death/Corpse hiding. The layout keys off the
    // ownership flag the backend passes, not the data style alone.
    {
        bossData_t sd = d;
        sd.hp_bar_style = BossData::HP_BAR_STATIC;
        CBoss sboss(10, 20, &sd);
        sboss.setAim(AIM_UP); // normalises to slot 0, not mirrored
        // window (40, 80) 320x240: bar x = 40 + (320-192)/2 = 104,
        // y = 80 + Y_STATUS + 2*FONT_SIZE + 4 (lowered, ruling 2026-12-27)
        // = 102
        const auto stat = TestEngine::planBossDraw(sboss, 16, 32, 5, 10, 40, 30, true);
        if (!stat.hpVisible || stat.hRect.x != 104 || stat.hRect.y != 102 ||
            stat.hRect.width != 192 || stat.hRect.height != 8)
        {
            LOGE("boss plan static hRect (%d, %d) %dx%d hp %d; expecting "
                 "(104, 102) 192x8 hp 1",
                 stat.hRect.x, stat.hRect.y, stat.hRect.width, stat.hRect.height,
                 stat.hpVisible);
            return false;
        }
        // "always present": an off-camera static boss keeps its bar (the
        // default style would cull it)
        CBoss away(2000, 2000, &sd);
        away.setAim(AIM_UP);
        const auto awayStat = TestEngine::planBossDraw(away, 16, 32, 5, 10, 40, 30, true);
        if (awayStat.visible || !awayStat.hpVisible)
        {
            LOGE("boss plan static cull: sprite %d hp %d; expecting 0 1",
                 awayStat.visible, awayStat.hpVisible);
            return false;
        }
        // a losing static boss (staticBar=false) plans the default 64px
        // block: ownership, not the data style, selects the layout
        const auto loser = TestEngine::planBossDraw(sboss, 16, 32, 5, 10, 40, 30, false);
        if (loser.hRect.width != 64)
        {
            LOGE("boss plan static loser hRect width %d; expecting 64", loser.hRect.width);
            return false;
        }
        // show_details stays the master gate (ruling 2026-12-27)
        sd.show_details = false;
        if (TestEngine::planBossDraw(sboss, 16, 32, 5, 10, 40, 30, true).hpVisible)
        {
            LOGE("boss plan static bar visible without show_details");
            return false;
        }
        sd.show_details = true;
        // Death/Corpse still hide the static bar
        sd.idle.lenght = 1; // keeps setState from bouncing the restore to Hidden
        for (const CBoss::BossState dead : {CBoss::BossState::Death, CBoss::BossState::Corpse})
        {
            sboss.setState(dead);
            if (TestEngine::planBossDraw(sboss, 16, 32, 5, 10, 40, 30, true).hpVisible)
            {
                sd.idle.lenght = 0;
                LOGE("boss plan static bar visible in state %d", dead);
                return false;
            }
        }
        sboss.setState(CBoss::BossState::Patrol);
        sd.idle.lenght = 0;
    }

    // walkbox only: zero-size hitbox, the static rect is the draw anchor;
    // the rect is centred on the 16px frame here, so the mirrored twin
    // must land on the SAME cell (stationary flip, the Arachine swing bug)
    d.hitbox = hitbox_t{0, 0, 0, 0, 0};
    d.walkboxMode = BossData::WALKBOX_STATIC;
    d.walkbox = hitbox_t{0, 2, 2, 2, static_cast<int>(BossData::HitBoxType::WALK)};
    boss.setAim(AIM_UP);
    const auto walkOnly = TestEngine::planBossDraw(boss, 16, 32, 5, 10, 40, 30);
    if (walkOnly.mirrored || walkOnly.bRect.x != 80 || walkOnly.bRect.y != 144)
    {
        LOGE("boss plan walkbox-only anchor (%d, %d) mirrored %d; expecting (80, 144) mirrored 0",
             walkOnly.bRect.x, walkOnly.bRect.y, walkOnly.mirrored);
        return false;
    }
    boss.setAim(AIM_LEFT); // mirrored twin: centred rect flips in place
    const auto walkMirror = TestEngine::planBossDraw(boss, 16, 32, 5, 10, 40, 30);
    if (!walkMirror.mirrored || walkMirror.bRect.x != walkOnly.bRect.x ||
        walkMirror.bRect.y != walkOnly.bRect.y)
    {
        LOGE("boss plan walkbox-only mirror anchor (%d, %d) mirrored %d; expecting (%d, %d) mirrored 1",
             walkMirror.bRect.x, walkMirror.bRect.y, walkMirror.mirrored,
             walkOnly.bRect.x, walkOnly.bRect.y);
        return false;
    }

    // draw_walkbox overlay: the walkbox-only probe rect sits at the anchor
    // (m_x, m_y) on mirrored and unmirrored aims alike, and the flag gates
    // visibility
    d.showWalkbox = true;
    const auto wbUp = TestEngine::planBossDraw(boss, 16, 32, 5, 10, 40, 30);
    if (!wbUp.wbVisible || wbUp.wbRect.x != 80 || wbUp.wbRect.y != 160 ||
        wbUp.wbRect.width != 16 || wbUp.wbRect.height != 16)
    {
        LOGE("boss plan walkbox rect (%d, %d) %dx%d visible %d; expecting (80, 160) 16x16 visible 1",
             wbUp.wbRect.x, wbUp.wbRect.y, wbUp.wbRect.width, wbUp.wbRect.height,
             wbUp.wbVisible);
        return false;
    }
    boss.setAim(AIM_LEFT);
    const auto wbMir = TestEngine::planBossDraw(boss, 16, 32, 5, 10, 40, 30);
    if (wbMir.wbRect.x != wbUp.wbRect.x || wbMir.wbRect.y != wbUp.wbRect.y ||
        wbMir.wbRect.width != wbUp.wbRect.width || wbMir.wbRect.height != wbUp.wbRect.height)
    {
        LOGE("boss plan mirrored walkbox rect (%d, %d) %dx%d; expecting the static rect",
             wbMir.wbRect.x, wbMir.wbRect.y, wbMir.wbRect.width, wbMir.wbRect.height);
        return false;
    }
    d.showWalkbox = false;
    if (TestEngine::planBossDraw(boss, 16, 32, 5, 10, 40, 30).wbVisible)
    {
        LOGE("boss plan wbVisible without draw_walkbox");
        return false;
    }

    // per-frame WALK box overlay: the frame's WALK box replaces the
    // mode-derived rect (the same rule canMove applies), anchor-relative
    // and mirrored about the anchor centre (anchor = walkbox {0,2,2,2}
    // here; idle seq {0,0} keeps every aim on frame 0)
    d.showWalkbox = true;
    static sprite_hitbox_t wbStub;
    const sprite_hitbox_t *savedHb = g_hitboxes;
    const int savedCount = g_hitboxCount;
    wbStub.spriteID = 0; // sheet 0, frame 0
    wbStub.count = 1;
    wbStub.hitboxes[0] = hitbox_t{2, 2, 4, 2, static_cast<int>(BossData::HitBoxType::WALK)};
    g_hitboxes = &wbStub;
    g_hitboxCount = 1;

    boss.setAim(AIM_UP); // unmirrored: offset = c.xy - anchor.xy = (2, 0)
    const auto wbFrame = TestEngine::planBossDraw(boss, 16, 32, 5, 10, 40, 30);
    if (!wbFrame.wbVisible || wbFrame.wbRect.x != 96 || wbFrame.wbRect.y != 160 ||
        wbFrame.wbRect.width != 32 || wbFrame.wbRect.height != 16)
    {
        LOGE("boss plan frame walkbox rect (%d, %d) %dx%d visible %d; "
             "expecting (96, 160) 32x16 visible 1",
             wbFrame.wbRect.x, wbFrame.wbRect.y, wbFrame.wbRect.width,
             wbFrame.wbRect.height, wbFrame.wbVisible);
        g_hitboxes = savedHb;
        g_hitboxCount = savedCount;
        return false;
    }
    boss.setAim(AIM_LEFT); // mirrored: 0 + 2 - 2 - 4 = -4 offsets left
    const auto wbFrameMir = TestEngine::planBossDraw(boss, 16, 32, 5, 10, 40, 30);
    if (wbFrameMir.wbRect.x != 48 || wbFrameMir.wbRect.y != 160 ||
        wbFrameMir.wbRect.width != 32 || wbFrameMir.wbRect.height != 16)
    {
        LOGE("boss plan mirrored frame walkbox rect (%d, %d) %dx%d; expecting (48, 160) 32x16",
             wbFrameMir.wbRect.x, wbFrameMir.wbRect.y, wbFrameMir.wbRect.width,
             wbFrameMir.wbRect.height);
        g_hitboxes = savedHb;
        g_hitboxCount = savedCount;
        return false;
    }

    // per-aim anchor shift (plan arachine-pivot-anchor-plan.md §3): an
    // ANCHOR box on the shared frame 0 shifts the mirrored LEFT aim only
    // (anchor {0,2,2,2}: out_UP=(4,2) vs out_LEFT=(-4,2) -> d=(8,0) ht =
    // 64px); the cell AND the probe box ride it. UP/RIGHT draw the frame
    // unmirrored -> d=(0,0), no shift
    wbStub.count = 2;
    wbStub.hitboxes[1] = hitbox_t{4, 4, 2, 2, static_cast<int>(BossData::HitBoxType::ANCHOR)};
    boss.setAim(AIM_UP);
    const auto shiftUp = TestEngine::planBossDraw(boss, 16, 32, 5, 10, 40, 30);
    if (shiftUp.bRect.x != 80 || shiftUp.bRect.y != 144 ||
        shiftUp.wbRect.x != 96 || shiftUp.wbRect.y != 160)
    {
        LOGE("boss plan anchor-shift UP cell (%d, %d) wb (%d, %d); expecting (80, 144) wb (96, 160)",
             shiftUp.bRect.x, shiftUp.bRect.y, shiftUp.wbRect.x, shiftUp.wbRect.y);
        g_hitboxes = savedHb;
        g_hitboxCount = savedCount;
        return false;
    }
    boss.setAim(AIM_LEFT);
    const auto shiftMir = TestEngine::planBossDraw(boss, 16, 32, 5, 10, 40, 30);
    // centred anchor: the mirror flip lands in place, so the cell moves by
    // exactly d; wb (48 + 64, 160)
    if (!shiftMir.mirrored || shiftMir.bRect.x != 144 || shiftMir.bRect.y != 144 ||
        shiftMir.wbRect.x != 112 || shiftMir.wbRect.y != 160)
    {
        LOGE("boss plan anchor-shift LEFT cell (%d, %d) wb (%d, %d); expecting (144, 144) wb (112, 160)",
             shiftMir.bRect.x, shiftMir.bRect.y, shiftMir.wbRect.x, shiftMir.wbRect.y);
        g_hitboxes = savedHb;
        g_hitboxCount = savedCount;
        return false;
    }
    d.showWalkbox = false;
    g_hitboxes = savedHb;
    g_hitboxCount = savedCount;
    return true;
}

// hw-sw cue parity gap 1: the shake formula shared by both viewport passes
bool test_engine_shake_math()
{
    int sx = 99;
    int sy = 99;
    // idle: timer or magnitude zero zeroes both axes for any clock phase
    for (int clock = 0; clock < 4; ++clock)
    {
        Engine::calcShake(2, 0, clock, sx, sy);
        if (sx || sy)
        {
            LOGE("shake: timer 0 clock %d gave (%d, %d); expecting (0, 0)", clock, sx, sy);
            return false;
        }
        Engine::calcShake(0, 3, clock, sx, sy);
        if (sx || sy)
        {
            LOGE("shake: magnitude 0 clock %d gave (%d, %d); expecting (0, 0)", clock, sx, sy);
            return false;
        }
    }
    // camera-clock parity sign flips, magnitude scales (hw-sw identical
    // because both backends call this one home)
    const int expect[4][2] = {{-2, -2}, {2, -2}, {-2, 2}, {2, 2}};
    for (int clock = 0; clock < 4; ++clock)
    {
        Engine::calcShake(2, 3, clock, sx, sy);
        if (sx != expect[clock][0] || sy != expect[clock][1])
        {
            LOGE("shake: mag 2 clock %d gave (%d, %d); expecting (%d, %d)",
                 clock, sx, sy, expect[clock][0], expect[clock][1]);
            return false;
        }
    }
    Engine::calcShake(1, 1, 1, sx, sy);
    if (sx != 1 || sy != -1)
    {
        LOGE("shake: mag 1 clock 1 gave (%d, %d); expecting (1, -1)", sx, sy);
        return false;
    }
    return true;
}
