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
#include <fstream>
#include <vector>

#include "../../src/color.h"
#include "../../src/font8x8.h"
#include "../../src/game.h"
#include "../../src/joyaim.h"
#include "../../src/logger.h"
#include "../../src/runtime.h"
#include "../../src/valstore.h"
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
    // deliberately NOT initialized here: only the paint test needs it.
    // false = environment cannot render; callers skip (plan Phase F rule).
    bool headlessWindow(CRuntime &rt)
    {
        armDummyDrivers();
        rt.setQuiet(true);
        // Empty icon key on purpose: loadAppIcon reads the bare asset prefix
        // ("data/"), a directory where fopen succeeds — AssetMan::read now
        // rejects non-regular files (finding 2 fixed), returns {} and
        // loadAppIcon LOGEs and continues.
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

    struct SmokeRuntime : CRuntime
    {
        // handleFunctionKeys_Game is protected; F8 routes to takeScreenshot().
        void pressF8()
        {
            handleFunctionKeys_Game(Key_F8);
        }
        // F5 routes straight to toggleFullscreen() (desktop-only case in
        // handleFunctionKeys_Game).
        void pressF5()
        {
            handleFunctionKeys_Game(Key_F5);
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
    // GAMEPAD_REMOVED with no menus registered: the handler must null-guard
    // MenuManager::get(MENUID_OPTIONMENU) (coverage-plan finding 4, fixed).
    ev.type = SDL_EVENT_GAMEPAD_REMOVED;
    ev.gdevice.which = 99;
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

    // No trailing slash on purpose: setWorkspace must normalize via
    // AssetMan::addTrailSlash (coverage-plan finding 1, fixed 2026-12-15).
    rt.setWorkspace("tests/out");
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

bool test_sdl_dualcolor_font()
{
    // Pixel oracle for the dual-color main-menu glyphs (valstore
    // ID_TITLE_FONT_DUALCOLOR): draw a synthetic solid-block font through
    // drawText(..., dualTop), read the pixels back and check the split
    // follows DUAL_COLOR_CUT with the top half at dualColorTop(). No window
    // (brief rule 3 is about windows): software renderer on a bare surface,
    // deterministic under the dummy drivers. Environment cannot render ->
    // LOGW + true (brief rule 4).
    const auto fontPath = std::filesystem::temp_directory_path() / "cs3_t_sdl_smoke_font.bin";
    {
        std::ofstream f(fontPath, std::ios::binary);
        if (!f)
        {
            LOGW("cannot write %s; skipping dualcolor oracle", fontPath.string().c_str());
            return true;
        }
        std::vector<uint8_t> solid(128 * 8, 0xff); // every glyph fully on
        solid[('C' - ' ') * 8 + 3] = 0x00;         // 'C' row 3 punched empty
                                                   // (glyphSlot is ASCII-offset):
                                                   // lets the chip bg show through in dual mode
        f.write(reinterpret_cast<const char *>(solid.data()), static_cast<std::streamsize>(solid.size()));
    }

    BitmapFont8x8 font;
    const bool loaded = font.loadRawFont(fontPath.string().c_str());
    std::filesystem::remove(fontPath);
    if (!loaded)
    {
        LOGW("cannot load the synthetic font; skipping dualcolor oracle");
        return true;
    }

    armDummyDrivers();
    if (!SDL_Init(SDL_INIT_VIDEO))
    {
        LOGW("SDL_Init failed; skipping dualcolor oracle: %s", SDL_GetError());
        return true;
    }
    SDL_Surface *target = SDL_CreateSurface(32, 32, SDL_PIXELFORMAT_ARGB8888);
    SDL_Renderer *r = target ? SDL_CreateSoftwareRenderer(target) : nullptr;
    if (!r)
    {
        LOGW("software renderer unavailable; skipping dualcolor oracle: %s", SDL_GetError());
        if (target)
            SDL_DestroySurface(target);
        return true;
    }
    if (!font.buildAtlas(r))
    {
        LOGW("buildAtlas failed; skipping dualcolor oracle: %s", SDL_GetError());
        SDL_DestroyRenderer(r);
        SDL_DestroySurface(target);
        return true;
    }

    // Mid-tone designated color: every lightened channel stays below 255,
    // so a wrong lighten cannot accidentally match.
    const pixel_t bottomPx = RGB(0x30, 0x60, 0x90);
    const pixel_t topPx = dualColorTop(bottomPx);
    const SDL_Color bottom{static_cast<Uint8>(bottomPx), static_cast<Uint8>(bottomPx >> 8), static_cast<Uint8>(bottomPx >> 16), 255};
    const SDL_Color top{static_cast<Uint8>(topPx), static_cast<Uint8>(topPx >> 8), static_cast<Uint8>(topPx >> 16), 255};

    const SDL_Color bgRed{255, 0, 0, 255};

    SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
    SDL_RenderClear(r);
    // 'A' (slot 33) dual at (0,0), 'B' (slot 34) single at (16,0), 'C'
    // (slot 0x43) dual with a chip bg at (0,16): the solid glyphs push
    // every cell pixel through the assertions.
    font.drawText(r, "A", bottom, nullptr, 0, 0, 1.0f, 1.0f, false, &top);
    font.drawText(r, "B", bottom, nullptr, 16, 0, 1.0f, 1.0f);
    font.drawText(r, "C", bottom, &bgRed, 0, 16, 1.0f, 1.0f, false, &top);

    SDL_Surface *out = SDL_RenderReadPixels(r, nullptr);
    bool ok = true;
    if (!out)
    {
        LOGE("SDL_RenderReadPixels failed: %s", SDL_GetError());
        ok = false;
    }
    else
    {
        if (SDL_BITSPERPIXEL(out->format) != 32)
        {
            LOGE("readback surface is not 32bpp");
            ok = false;
        }
        else
        {
            const SDL_PixelFormatDetails *fmt = SDL_GetPixelFormatDetails(out->format);
            auto pixelAt = [&](int row, int col, Uint8 *rr, Uint8 *gg, Uint8 *bb, Uint8 *aa) {
                auto *line = reinterpret_cast<Uint32 *>(static_cast<Uint8 *>(out->pixels) + static_cast<size_t>(row) * out->pitch);
                SDL_GetRGBA(line[col], fmt, nullptr, rr, gg, bb, aa);
            };
            for (int row = 0; row < 8 && ok; ++row)
            {
                for (int col = 0; col < 8; ++col)
                {
                    Uint8 rr, gg, bb, aa;
                    pixelAt(row, col, &rr, &gg, &bb, &aa);
                    const SDL_Color &want = row < DUAL_COLOR_CUT[col] ? top : bottom;
                    if (rr != want.r || gg != want.g || bb != want.b)
                    {
                        LOGE("dual glyph col %d row %d: got (%u,%u,%u); want (%u,%u,%u)", col, row, rr, gg, bb, want.r, want.g, want.b);
                        ok = false;
                        break;
                    }
                }
            }
            // single-color 'B' keeps the whole cell designated (the
            // flag-off contract), and the canvas outside both glyphs stays
            // the cleared black
            if (ok)
            {
                Uint8 rr, gg, bb, aa;
                pixelAt(4, 16, &rr, &gg, &bb, &aa);
                if (rr != bottom.r || gg != bottom.g || bb != bottom.b)
                {
                    LOGE("single glyph col 16 row 4: got (%u,%u,%u); want (%u,%u,%u)", rr, gg, bb, bottom.r, bottom.g, bottom.b);
                    ok = false;
                }
                // dual + bgColor ('C' cell at row 16): the punched row shows
                // the chip (status-bar strings rely on it under the all
                // flag); the other rows keep the dual split
                for (int row = 0; row < 8 && ok; ++row)
                {
                    for (int col = 0; col < 8 && ok; ++col)
                    {
                        pixelAt(16 + row, col, &rr, &gg, &bb, &aa);
                        const SDL_Color want = row == 3 ? bgRed : (row < DUAL_COLOR_CUT[col] ? top : bottom);
                        if (rr != want.r || gg != want.g || bb != want.b)
                        {
                            LOGE("dual+bg glyph col %d row %d: got (%u,%u,%u); want (%u,%u,%u)", col, row, rr, gg, bb, want.r, want.g, want.b);
                            ok = false;
                        }
                    }
                }
                pixelAt(24, 0, &rr, &gg, &bb, &aa);
                if (rr != 0 || gg != 0 || bb != 0)
                {
                    LOGE("background bled: got (%u,%u,%u); want (0,0,0)", rr, gg, bb);
                    ok = false;
                }
            }
        }
        SDL_DestroySurface(out);
    }
    SDL_DestroyRenderer(r);
    SDL_DestroySurface(target);
    SDL_Quit();
    return ok;
}

bool test_sdl_fullscreen_operator()
{
    // valstore ID_FULLSCREEN_OPERATOR=1 (hardware) through the F5 path: the
    // dummy driver has no real modes, so this exercises the LOGW + NULL-mode
    // soft fallback; the contract is "no crash, flag flips" both ways. A real
    // mode pick is only observable on a GPU desktop (manual smoke).
    SmokeRuntime rt;
    if (!headlessWindow(rt))
        return true; // skip guard: headless CI stays green

    if (!loadValStore(R"({"ID_FULLSCREEN_OPERATOR": {"value": 1}})"))
    {
        LOGE("loadValStore rejected the hardware-operator json");
        return false;
    }

    rt.pressF5(); // handleFunctionKeys_Game(Key_F5) -> toggleFullscreen()
    if (!rt.isFullscreen())
    {
        LOGE("F5 did not enter fullscreen (operator=hardware)");
        return false;
    }

    rt.pressF5();
    if (rt.isFullscreen())
    {
        LOGE("F5 did not leave fullscreen");
        return false;
    }

    // restore the compiled default for any later test in this process
    loadValStore(R"({"ID_FULLSCREEN_OPERATOR": {"value": 0}})");
    return true;
}