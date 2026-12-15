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

// Phase F of docs/plans/coverage-round2-test-plan.md: SDL dummy-driver smoke
// over the CRuntime window path (runtime.cpp + engine_hw.cpp). Each ctest
// entry runs in its own process (run_suite), so every SDL test re-arms the
// dummy drivers itself. Skip rule per plan: when the environment cannot do
// SDL (or private assets are absent), LOGW and return true so headless CI
// stays green.

#include <cstdlib>
#include <filesystem>

#include "../../src/game.h"
#include "../../src/joyaim.h"
#include "../../src/logger.h"
#include "../../src/runtime.h"
#include "t_sdl_smoke.h"

namespace
{
    // Dummy video+audio drivers; must run before any SDL call in the process.
    void armDummyDrivers()
    {
        setenv("SDL_VIDEODRIVER", "dummy", 1);
        setenv("SDL_AUDIODRIVER", "dummy", 1);
    }

    // Headless window path: initSDL -> createSDLWindow. The engine is
    // deliberately NOT initialized here: only the paint test needs it, and
    // EngineHW's preloadAssets throws without the private data/ checkout.
    // false = environment cannot render; callers skip (plan Phase F rule).
    bool headlessWindow(CRuntime &rt)
    {
        armDummyDrivers();
        rt.setQuiet(true);
        // An empty icon key would make loadAppIcon read the bare asset prefix
        // ("data/"), and fopen succeeds on a directory there -> getSize() ==
        // -1 -> resize(SIZE_MAX). Point at a missing file instead: open fails,
        // AssetMan::read returns {}, loadAppIcon LOGEs and continues.
        rt.setConfig("icon", "smoke-no-such-icon.png");
        if (!rt.initSDL())
        {
            LOGW("SDL_Init failed; skipping SDL smoke: %s", SDL_GetError());
            return false;
        }
        if (!rt.createSDLWindow())
        {
            LOGW("createSDLWindow failed; skipping SDL smoke: %s", SDL_GetError());
            return false;
        }
        return true;
    }

    // EngineHW::preloadAssets() calls BitmapFont8x8::loadRawFont, whose
    // std::filesystem::file_size throws when data/bitfont.bin is absent (CI
    // without the cs3-data-private checkout). Same skip-not-fail guard as
    // the other asset-dependent suites.
    bool assetsPresent()
    {
        if (std::filesystem::exists("data/bitfont.bin"))
            return true;
        LOGW("data/bitfont.bin absent; skipping hardware-engine smoke");
        return false;
    }

    struct SmokeRuntime : CRuntime
    {
        // handleFunctionKeys_Game is protected; F8 routes to takeScreenshot().
        void pressF8()
        {
            handleFunctionKeys_Game(Key_F8);
        }
        uint8_t joyAt(JoyAim aim) const
        {
            return m_joyState[aim];
        }
    };
}

bool test_sdl_parse_config()
{
    // Pure buffer parse, no SDL needed. splitString2 is whitespace-delimited;
    // parseConfig NUL-terminates lines in place (processLine).
    CRuntime rt;
    rt.setQuiet(true);

    char buf[] =
        "[config]\n"
        "test true\n"
        "[musics]\n"
        "theme.ogg\n"
        "[sounds]\n"
        "shot.wav\n"
        "[assets]\n"
        "tiles.png,font.png\n"
        "[users]\n"
        "alice\n"
        "[layers]\n"
        "base\n";
    if (!rt.parseConfig(reinterpret_cast<uint8_t *>(buf)))
    {
        LOGE("parseConfig rejected a well-formed buffer");
        return false;
    }
    // observable effect: preRun honours [config] test=true
    rt.preRun();
    if (CGame::getGame()->mode() != CGame::MODE_TEST)
    {
        LOGE("preRun did not enter MODE_TEST from parsed config");
        return false;
    }

    // Error paths, one per LOGE branch: unterminated section header (the
    // section still becomes "config"), a key/value line that does not split
    // into two parts, and an item under an unknown section. parseConfig
    // reports all of them with LOGE only and still returns true.
    char broken[] =
        "[config\n"
        "value\n"
        "[junk]\n"
        "item\n";
    if (!rt.parseConfig(reinterpret_cast<uint8_t *>(broken)))
    {
        LOGE("parseConfig rejected the malformed buffer (expected LOGE + true)");
        return false;
    }
    return true;
}

bool test_sdl_window_init()
{
    SmokeRuntime rt;
    if (!headlessWindow(rt))
        return true; // skip guard: headless CI stays green

    const Rez win = rt.getWindowSize();
    if (win.w <= 0 || win.h <= 0)
    {
        LOGE("dummy window reports invalid size %dx%d", win.w, win.h);
        return false;
    }
    if (!rt.isRunning())
    {
        LOGE("runtime is not running after window init");
        return false;
    }
    return true;
}

bool test_sdl_input_dispatch()
{
    SmokeRuntime rt;
    if (!headlessWindow(rt))
        return true;

    SDL_Event ev{};
    // keyboard: W down/up routes keyReflector + the AIM_UP joyState branch.
    // SDL3 carries press/release in the event type, not a state field.
    ev.type = SDL_EVENT_KEY_DOWN;
    ev.key.key = SDLK_W;
    SDL_PushEvent(&ev);
    ev.type = SDL_EVENT_KEY_UP;
    SDL_PushEvent(&ev);
    // F8: recorded in m_keyStates only (the screenshot fires from mainLoop's
    // handleFunctionKeys; covered by test_sdl_screenshot)
    ev.type = SDL_EVENT_KEY_DOWN;
    ev.key.key = SDLK_F8;
    SDL_PushEvent(&ev);
    ev.type = SDL_EVENT_KEY_UP;
    SDL_PushEvent(&ev);
    // mouse in the default MODE_TITLE with an empty MenuManager: menuItemAt
    // returns -1 and the setActive/toggle branches are map writes (safe).
    // GAMEPAD_REMOVED is deliberately NOT pushed: with no menus registered,
    // its handler dereferences MenuManager::get(MENUID_OPTIONMENU) == nullptr.
    ev.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    ev.button.button = SDL_BUTTON_LEFT;
    ev.button.x = 10;
    ev.button.y = 10;
    SDL_PushEvent(&ev);
    ev.type = SDL_EVENT_MOUSE_BUTTON_UP;
    SDL_PushEvent(&ev);
    ev.type = SDL_EVENT_MOUSE_MOTION;
    ev.motion.x = 12;
    ev.motion.y = 14;
    ev.motion.state = 0;
    SDL_PushEvent(&ev);
    ev.type = SDL_EVENT_MOUSE_WHEEL;
    ev.wheel.y = 1;
    SDL_PushEvent(&ev);
    ev.type = SDL_EVENT_FINGER_DOWN;
    ev.tfinger.x = 0.2f;
    ev.tfinger.y = 0.3f;
    SDL_PushEvent(&ev);
    // gamepad with a fake device id: the handlers are NULL-safe for unknown
    // pads (AXIS/BUTTON paths never dereference the controller)
    ev.type = SDL_EVENT_GAMEPAD_ADDED;
    ev.gdevice.which = 99;
    SDL_PushEvent(&ev);
    ev.type = SDL_EVENT_GAMEPAD_AXIS_MOTION;
    ev.gdevice.which = 99;
    ev.gaxis.axis = SDL_GAMEPAD_AXIS_LEFTX;
    ev.gaxis.value = 8000;
    SDL_PushEvent(&ev);
    ev.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    ev.gbutton.button = SDL_GAMEPAD_BUTTON_DPAD_UP;
    SDL_PushEvent(&ev);
    ev.type = SDL_EVENT_GAMEPAD_BUTTON_UP;
    SDL_PushEvent(&ev);

    // dispatch everything: doInput -> keyReflector / onMouseEvent /
    // onGamePadEvent, then inputArbitration(3) (axis dominance)
    rt.doInput();

    // W and the dpad were both released by their UP events
    if (rt.joyAt(AIM_UP) != EngineConst::KEY_RELEASED)
    {
        LOGE("AIM_UP should be released after the key/gamepad ups, got %d", static_cast<int>(rt.joyAt(AIM_UP)));
        return false;
    }
    // wheel y=1 presses AIM_LEFT (mode != MODE_PLAY) and nothing releases it
    if (rt.joyAt(AIM_LEFT) != EngineConst::KEY_PRESSED)
    {
        LOGE("AIM_LEFT should stay pressed after wheel up-scroll, got %d", static_cast<int>(rt.joyAt(AIM_LEFT)));
        return false;
    }
    // stickX=1.0 -> inputArbitration(3) axis dominance claims AIM_RIGHT
    if (rt.joyAt(AIM_RIGHT) != EngineConst::KEY_PRESSED)
    {
        LOGE("AIM_RIGHT should be pressed by axis-dominance arbitration, got %d", static_cast<int>(rt.joyAt(AIM_RIGHT)));
        return false;
    }
    return true;
}

bool test_sdl_paint()
{
    SmokeRuntime rt;
    if (!headlessWindow(rt))
        return true;
    if (!assetsPresent())
        return true;

    // MODE_TEST paints via Engine::drawTest (font text only — no menu or
    // tileset dependencies), unlike the default MODE_TITLE which draws menus
    // the bare runtime never registered.
    rt.setConfig("test", "true");
    rt.preRun();
    if (CGame::getGame()->mode() != CGame::MODE_TEST)
    {
        LOGE("preRun did not enter MODE_TEST");
        return false;
    }
    rt.initEngine();
    // full composite path: bitmap fill, engine state, drawTest, present
    rt.paint();
    return true; // smoke: survived paint + presentFrame on the dummy renderer
}

bool test_sdl_screenshot()
{
    SmokeRuntime rt;
    if (!headlessWindow(rt))
        return true;

    // Trailing slash is deliberate: CRuntime::setWorkspace drops the return
    // value of AssetMan::addTrailSlash, so the workspace string is used
    // verbatim (latent bug logged in the coverage plan findings).
    rt.setWorkspace("tests/out/");
    // stale screenshots would make the existence assert meaningless
    for (const auto &entry : std::filesystem::directory_iterator("tests/out"))
    {
        if (entry.path().filename().string().rfind("screenshot", 0) == 0)
            std::filesystem::remove(entry.path());
    }

    rt.pressF8(); // handleFunctionKeys_Game(Key_F8) -> takeScreenshot()

    bool found = false;
    for (const auto &entry : std::filesystem::directory_iterator("tests/out"))
    {
        if (entry.path().filename().string().rfind("screenshot", 0) == 0)
            found = true;
    }
    if (!found)
    {
        LOGE("takeScreenshot wrote no png into tests/out");
        return false;
    }
    return true;
}