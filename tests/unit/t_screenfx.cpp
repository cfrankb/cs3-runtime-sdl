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

// Level transition effects (docs/plans/level-transition-fx-plan.md Step 6):
// knob/window-length math, scatter permutation properties, and the
// frozen-window / deferred-switch state machine in CGameMixin::mainLoop.
// The HW overlay itself is verified by manual smoke (HW has no coverage).

#include "t_screenfx.h"

#include <algorithm>
#include <vector>

#include "../../src/engine.h"
#include "../../src/game.h"
#include "../../src/logger.h"
#include "../../src/maparch.h"
#include "../../src/runtime.h"

namespace
{
    bool fail(const char *what)
    {
        LOGE("test_screenfx: FAILED %s", what);
        return false;
    }

    // headless host (TestRuntime pattern), plus access to the frozen window
    // state and the deferred switch plumbing. The CHUTE switch keeps the test
    // clear of the Engine-backed summary and music paths.
    class FxRuntime : public CRuntime
    {
    public:
        using CRuntime::armExitTransition;
        using CRuntime::beginLevelIntro;
        using CRuntime::PENDING_CHUTE;
        using CRuntime::PENDING_NONE;

        int &countdown_() { return m_countdown; }
        int &pending_() { return m_pendingSwitch; }
        int &timer_() { return m_timer; }
    };
} // namespace

bool test_screenfx_knobs()
{
    const Engine::ScreenFx fxBefore = Engine::screenFx();

    // default tri-state is off: no windows
    Engine::setScreenFx(Engine::FX_NONE);
    if (Engine::screenFxTicks(true) != 0 || Engine::screenFxTicks(false) != 0)
        return fail("FX_NONE must have zero-length windows");

    Engine::setScreenFxShutter(8, 12, 6);
    Engine::setScreenFx(Engine::FX_SHUTTER);
    if (Engine::screenFxTicks(true) != 8 || Engine::screenFxTicks(false) != 12)
        return fail("shutter window lengths");
    if (Engine::screenFxSlats() != 6)
        return fail("shutter slats");

    Engine::setScreenFxDissolve(20, 30, 5);
    Engine::setScreenFx(Engine::FX_DISSOLVE);
    if (Engine::screenFxTicks(true) != 20)
        return fail("dissolve reveal window");
    // closing window = scatter passes + churn hold
    if (Engine::screenFxTicks(false) != 35 || Engine::screenFxDissolveCoverTicks() != 30)
        return fail("dissolve closing window split");

    // churn hold animation toggle, default off
    if (Engine::screenFxChurnAnim())
        return fail("churn anim should default off");
    Engine::setScreenFxChurnAnim(true);
    if (!Engine::screenFxChurnAnim())
        return fail("churn anim toggle");
    Engine::setScreenFxChurnAnim(false);

    // knobs clamp to >= 1 so an armed window can never be zero-length
    Engine::setScreenFxShutter(0, -5, 0);
    Engine::setScreenFx(Engine::FX_SHUTTER);
    if (Engine::screenFxTicks(true) != 1 || Engine::screenFxTicks(false) != 1 ||
        Engine::screenFxSlats() != 1)
        return fail("knob clamping");

    Engine::setScreenFx(fxBefore);
    return true;
}

// check one pattern: every row is a permutation of 0..cols-1 (exact-once
// coverage, scatter never a wipe)
bool checkPermutation(const std::vector<uint16_t> &pass, const int rows, const int cols,
                      const char *what)
{
    if (pass.size() != (size_t)rows * cols)
        return fail(what);
    std::vector<bool> seen((size_t)cols, false);
    for (int row = 0; row < rows; ++row)
    {
        std::fill(seen.begin(), seen.end(), false);
        for (int col = 0; col < cols; ++col)
        {
            const int p = pass[(size_t)row * cols + col];
            if (p < 0 || p >= cols || seen[(size_t)p])
                return fail(what);
            seen[(size_t)p] = true;
        }
    }
    return true;
}

bool test_screenfx_permutations()
{
    constexpr int rows = 15;
    constexpr int cols = 20;
    std::vector<uint16_t> coverA, revealA, coverB, revealB;
    Engine::buildFxPermutations(rows, cols, 999, coverA, revealA);
    if (!checkPermutation(coverA, rows, cols, "cover pattern not a per-row permutation"))
        return false;
    if (!checkPermutation(revealA, rows, cols, "reveal pattern not a per-row permutation"))
        return false;

    // deterministic for a fixed seed (no g_randomz dependency)
    Engine::buildFxPermutations(rows, cols, 999, coverB, revealB);
    if (coverA != coverB || revealA != revealB)
        return fail("permutations not seed-deterministic");

    // different seed scatters differently (not a hidden wipe)
    Engine::buildFxPermutations(rows, cols, 1000, coverB, revealB);
    if (coverA == coverB)
        return fail("cover pattern identical across seeds");

    // degenerate geometries must not crash or emit garbage
    Engine::buildFxPermutations(0, cols, 1, coverB, revealB);
    if (!coverB.empty() || !revealB.empty())
        return fail("zero rows must clear patterns");
    Engine::buildFxPermutations(3, 1, 1, coverB, revealB);
    if (!checkPermutation(coverB, 3, 1, "single-column pattern"))
        return false;
    return true;
}

bool test_screenfx_windows()
{
    const Engine::ScreenFx fxBefore = Engine::screenFx();
    FxRuntime rt;
    CGame &game = *CGame::getGame();
    const auto modeBefore = game.mode();

    // reveal window: countdown drains in mainLoop while all gameplay logic
    // (and the m_timer tick inside it) is frozen
    Engine::setScreenFxShutter(8, 8, 6);
    Engine::setScreenFx(Engine::FX_SHUTTER);
    game.setMode(CGame::MODE_PLAY);
    rt.countdown_() = 3;
    rt.pending_() = FxRuntime::PENDING_NONE;
    rt.timer_() = 100;
    rt.mainLoop();
    if (rt.countdown_() != 2 || rt.timer_() != 100)
        return fail("reveal window did not freeze gameplay");
    rt.mainLoop();
    if (rt.countdown_() != 1 || rt.timer_() != 100)
        return fail("reveal window mid-drain");

    // the switch runs nextLevel() -> loadLevel(), so the real levels
    // archive is required (t_trace fixture)
    CMapArch arch;
    if (!arch.read("tests/in/levels1.mapz"))
    {
        LOGW("test_screenfx: tests/in/levels1.mapz not available; skipping switch tests");
        rt.countdown_() = 0;
        game.setMode(modeBefore);
        Engine::setScreenFx(fxBefore);
        return true;
    }
    game.setMapArch(&arch);
    game.setLevel(0);
    if (!game.loadLevel(CGame::MODE_PLAY))
        return fail("fixture level load");

    // hide window: armed completion stays deferred (frozen) until the
    // countdown expires, then the pending switch runs
    rt.pending_() = FxRuntime::PENDING_CHUTE;
    rt.countdown_() = 2;
    rt.mainLoop();
    if (rt.countdown_() != 1 || game.mode() != CGame::MODE_PLAY || rt.timer_() != 100)
        return fail("hide window did not defer the switch");
    rt.mainLoop();
    if (game.mode() != CGame::MODE_CHUTE)
        return fail("pending switch not run at window end");
    if (rt.pending_() != FxRuntime::PENDING_NONE)
        return fail("pending switch not cleared");
    if (rt.countdown_() <= 0)
        return fail("chute countdown missing");

    // FX_NONE: the completion switch runs immediately, no window
    Engine::setScreenFx(Engine::FX_NONE);
    game.setMode(CGame::MODE_PLAY);
    rt.countdown_() = 0;
    rt.armExitTransition(FxRuntime::PENDING_CHUTE);
    if (game.mode() != CGame::MODE_CHUTE || rt.pending_() != FxRuntime::PENDING_NONE)
        return fail("FX_NONE did not switch through immediately");

    // a stale deferred switch must not survive a level (re)load
    rt.beginLevelIntro(CGame::MODE_LEVEL_INTRO);
    rt.pending_() = FxRuntime::PENDING_CHUTE;
    rt.beginLevelIntro(CGame::MODE_LEVEL_INTRO);
    if (rt.pending_() != FxRuntime::PENDING_NONE)
        return fail("stale pending survived beginLevelIntro");

    // restore shared singleton state for later suites
    rt.countdown_() = 0;
    game.setMapArch(nullptr);
    game.setMode(modeBefore);
    Engine::setScreenFx(fxBefore);
    return true;
}
