/*
    cs3-runtime-sdl
    Copyright (C) 2024  Francois Blanchette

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
#include <ctime>
#include <cstdio>
#include <chrono>
#include <cstring>
#include <algorithm>
#include <memory>
#include <math.h>
#if defined(_WIN32) && !defined(__MINGW32__)
// For MSVC/Clang-MSVC
#include <io.h>
#include <process.h>
// If you were using sleep(), use Windows.h or SDL_Delay()
#include <windows.h>
#else
// For Linux/MinGW
#include <unistd.h>
#endif

#include "SDL3/SDL_gamepad.h"
#include "SDL3/SDL_render.h"
#include "runtime.h"
#include "game.h"
#include "shared/Frame.h"
#include "shared/FrameSet.h"
#include "shared/FileWrap.h"
#include "shared/FileMem.h"
#include "shared/implementers/mu_sdl.h"
#include "shared/implementers/sn_sdl.h"
#include "chars.h"
#include "skills.h"
#include "menu.h"
#include "strhelper.h"
#include "sounds.h"
#include "assetman.h"
#include "valstore.h"
#include "logger.h"
#include "attr.h"
#include "color.h"
#include "filemacros.h"
#include "font8x8.h"
#include "statedata.h"
#include "recorder.h"
#include "gamestats.h"
#include "tilesdata.h"
#include "tilesdefs.h"
#include "animator.h"
#include "gamesfx.h"
#include "states.h"
#include "boss.h"
#include "engine_hw.h"
#include "engine_sw.h"
#include "menumanager.h"
#include "maparch.h"
#include "scopeguard.h"

#define _f(x) static_cast<float>(x)

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <emscripten/html5.h>
#endif
constexpr const char HISCORE_FILE[] = "hiscores-cs3.dat";
constexpr const char SAVEGAME_FILE[] = "savegame-cs3.dat";

constexpr const int SCALE = 2;
constexpr const float SCALEF = 2.0f;
constexpr const int SCALE_2X = 4;

// #define PROFILE

CRuntime::CRuntime() : CGameMixin()
{
    m_music = nullptr;
    m_app = App();
    m_startLevel = 0;
    m_skill = 0;
    m_verbose = false;
    m_hasFocus = false;
    m_menus = std::make_unique<MenuManager>();
    m_input = "";

#ifdef __EMSCRIPTEN__
    mountFS();
#endif
}

CRuntime::~CRuntime()
{
    if (m_music != nullptr)
        m_music->close();
    for (SDL_Gamepad *pad : m_gameControllers)
        SDL_CloseGamepad(pad);
    m_gameControllers.clear();
    // engine owns renderer-bound TileSet textures; members destruct after this
    // body, so destroy them before the renderer/window/SDL_Quit below
    m_engineHW.reset();
    if (m_engineSW)
        m_engineSW->setSDLRenderer(nullptr); // releases the SW present texture before SDL teardown
    m_engine = nullptr;
    if (m_app.window)
    {
        if (!m_quiet)
            LOGI("detroying SDL3 objects");
        SDL_DestroyTexture(m_app.texture);
        SDL_DestroyRenderer(m_app.renderer);
        SDL_DestroyWindow(m_app.window);
        m_app.window = nullptr;
    }
    delete m_bitmap;
    m_bitmap = nullptr;
    delete[] m_scroll;
    // ~CSndSDL does Mix_CloseAudio; release it while SDL audio is still open
    // (CGame's reference is dropped earlier, in main, via CGame::destroy)
    m_sound.reset();
    SDL_Quit();
}

/**
 * @brief Composite the screen and send it to the renderer
 *
 */
void CRuntime::paint()
{
    /*
    CGame &game = *m_game;
     if (game.level() == 4)
     {
         LOGI("paint IN");
     }
     ScopeGuard scope = game.level() == 4 ? ScopeGuard([]()
                                                       { LOGI("paint OUT"); })
                                          : ScopeGuard(nullptr);
    */
#if defined(PROFILE)
    auto nowMs = []() {
        using namespace std::chrono;
        return duration_cast<milliseconds>(
                   steady_clock::now().time_since_epoch())
            .count();
    };
    uint64_t a, b;
    b = nowMs();
#endif
    if (!m_bitmap)
    {
        m_bitmap = new CFrame(getWidth(), getHeight());
    }

    SDL_SetRenderDrawColor(m_app.renderer, 0, 0, 0, 255);
    SDL_RenderClear(m_app.renderer);
    bool renderBitmap = false;

    CFrame &bitmap = *m_bitmap;
    bitmap.fill(BLACK);

    // update EngineState
    EngineState engineState{
        m_paused,
        m_prompt,
        m_musicMuted,
        m_currentEvent,
        m_playerFrameOffset,
        m_cx,
        m_cy,
        m_countdown,
        m_pendingSwitch != PENDING_NONE,
    };
    m_engine->updateEngineState(engineState);
    m_engine->setTicks(m_ticks);

    switch (m_game->mode())
    {
    case CGame::MODE_LEVEL_INTRO:
    case CGame::MODE_RESTART:
    case CGame::MODE_GAMEOVER:
    case CGame::MODE_YOU_WIN:
    case CGame::MODE_TIMEOUT:
    case CGame::MODE_CHUTE:
        m_mutex.lock();
        m_engine->drawLevelIntro();
        m_mutex.unlock();
        break;
    case CGame::MODE_PLAY:
        m_mutex.lock();
        m_engine->drawScreen();
        m_mutex.unlock();
        break;
    case CGame::MODE_HISCORES:
        m_engine->drawScores();
        break;
    case CGame::MODE_CLICKSTART:
        m_engine->drawPreScreen();
        break;
    case CGame::MODE_HELP:
        m_engine->drawHelpScreen();
        break;
    case CGame::MODE_TITLE:
        m_engine->drawTitleScreen(m_scroll);
        updateScroller();
        break;
    case CGame::MODE_OPTIONS:
        m_engine->drawOptions();
        break;
    case CGame::MODE_IDLE:
        break;
    case CGame::MODE_USERSELECT:
        m_engine->drawUserMenu();
        break;
    case CGame::MODE_LEVEL_SUMMARY:
        m_engine->drawLevelSummary();
        break;
    case CGame::MODE_SKLLSELECT:
        m_engine->drawSkillMenu();
        break;
    case CGame::MODE_NEW_INPUTNAME:
        m_engine->drawVirtualKeyboard("ENTER YOUR NAME", m_input);
        break;
    case CGame::MODE_TEST:
        m_engine->drawTest();
        break;
    case CGame::MODE_SPLASH:
        m_engine->drawSplash();
    };

    if (renderBitmap)
    {
        SDL_UpdateTexture(m_app.texture, nullptr, bitmap.getRGB().data(), getWidth() * sizeof(uint32_t));
#if defined(__ANDROID__)
        rect_t safeArea = getSafeAreaWindow();
        SDL_FRect rectDest{.x = _f(safeArea.x), .y = _f(safeArea.y), .w = _f(safeArea.width), .h = _f(safeArea.height)};
#else
        int width;
        int height;
        SDL_GetWindowSize(m_app.window, &width, &height);
        SDL_FRect rectDest{0, 0, static_cast<float>(width), static_cast<float>(height)};
#endif
        SDL_RenderTexture(m_app.renderer, m_app.texture, nullptr, &rectDest);
    }
    m_engine->presentFrame();
#if defined(PROFILE)
    a = nowMs();
    LOGI("%llu", a - b);
#endif
}

/**
 * @brief Initialize the SDL3 library. Create window, texture and surface.
 *
 * @return true
 * @return false
 */
bool CRuntime::initSDL()
{
    if (!m_quiet)
        LOGI("SDL Init()");
    if (!SDL_Init(SDL_INIT_VIDEO))
    {
        LOGE("SDL could not initialize video! SDL_Error: %s", SDL_GetError());
        return false;
    }
    return true;
}

bool CRuntime::createSDLWindow()
{
    const std::string title = m_config.count("title") ? m_config["title"] : "CS3v2 Runtime";
    SDL_WindowFlags windowFlags = SDL_WINDOW_HIGH_PIXEL_DENSITY |
                                  SDL_WINDOW_INPUT_FOCUS |
                                  SDL_WINDOW_MOUSE_CAPTURE;
#if defined(__ANDROID__) || defined(__EMSCRIPTEN__)
    windowFlags |= SDL_WINDOW_BORDERLESS;
#endif
    atexit(cleanup);

#if defined(__EMSCRIPTEN__)
    SDL_SetHint(
        SDL_HINT_EMSCRIPTEN_KEYBOARD_ELEMENT,
        "#canvas");
#endif

    const int width = PIXEL_SCALE * getWidth();
    const int height = PIXEL_SCALE * getHeight();
    m_app.window = SDL_CreateWindow(title.c_str(), width, height, windowFlags);
    if (m_app.window == nullptr)
    {
        LOGE("Window could not be created! SDL_Error: %s", SDL_GetError());
        return false;
    }
    else
    {
        if (!m_quiet)
            LOGI("SDL Window created: %d x %d", width, height);
        m_app.renderer = SDL_CreateRenderer(m_app.window, nullptr);
        if (m_app.renderer == nullptr)
        {
            LOGE("Failed to create renderer: %s", SDL_GetError());
            return false;
        }
        if (!m_quiet)
            LOGI("SDL Rendered created");

        // SDL_SetRenderIntegerScale(renderer, SDL_TRUE);
        // SDL_SetRenderScale(renderer, scale, scale);

        // create streaming texture used to composite the screen
        m_app.texture = SDL_CreateTexture(
            m_app.renderer,
            SDL_PIXELFORMAT_XBGR8888, SDL_TEXTUREACCESS_STREAMING, getWidth(), getHeight());
        if (m_app.texture == nullptr)
        {
            LOGE("Failed to create texture: %s", SDL_GetError());
            return false;
        }
        if (!m_quiet)
            LOGI("texture created: %dx%d", getWidth(), getHeight());

        // this prevents the pixelart from looking fuzy
        if (!SDL_SetTextureScaleMode(m_app.texture, SDL_SCALEMODE_NEAREST))
        {
            LOGE("SDL_SetTextureScaleMode  failed: %s", SDL_GetError());
            return false;
        }
    }

    if (!loadAppIcon())
    {
        LOGE("Failed to load appIcon");
    }

#if !defined(__EMSCRIPTEN__) && !defined(__ANDROID__)
    createResolutionList();
#endif
    m_resolution = findResolutionIndex();

    SDL_SetRenderLogicalPresentation(
        m_app.renderer,
        width,  // e.g. 640
        height, // e.g. 480
        getLogicalPresentationMode(width, height));

    return true;
}

void CRuntime::debugSDL()
{
    int w = 0;
    int h = 0;
    if (!SDL_GetCurrentRenderOutputSize(m_app.renderer, &w, &h))
    {
        LOGE("SDL_GetCurrentRenderOutputSize failed: %s", SDL_GetError());
    }
    LOGI("SDL_GetCurrentRenderOutputSize() %d x %d", w, h);

    const int displayIndex = SDL_GetDisplayForWindow(m_app.window);
    SDL_DisplayOrientation currentOrientation = SDL_GetCurrentDisplayOrientation(displayIndex);
    const Rez rezScreen = getScreenSize();
    LOGI("SCREENSIZE: %d x %d; Orientation: %d", rezScreen.w, rezScreen.h, currentOrientation);

    rect_t safeAreaWmd = getSafeAreaWindow();
    LOGI("safeAreaWnd: x: %d, y: %d, w: %d, h: %d", safeAreaWmd.x, safeAreaWmd.y, safeAreaWmd.width, safeAreaWmd.height);
    rect_t safeAreaTexture = windowRect2textureRect(safeAreaWmd);
    LOGI("safeAreaTexture: x: %d, y: %d, w: %d, h: %d", safeAreaTexture.x, safeAreaTexture.y, safeAreaTexture.width, safeAreaTexture.height);

    int pixelW = 0, pixelH = 0;
    if (!SDL_GetWindowSizeInPixels(m_app.window, &pixelW, &pixelH))
    {
        LOGE("SDL_GetWindowSizeInPixels failed: %s", SDL_GetError());
    }
    LOGI("SDL_GetWindowSizeInPixels() w: %d h:%d", pixelW, pixelH);
}

void CRuntime::cleanup()
{
    LOGI("cleanup()");
}

void CRuntime::run()
{
    mainLoop();
}

bool CRuntime::refreshOutputViewport()
{
    // wait until the renderer output size becomes valid (REQUIRED after
    // window resize and fullscreen switches)
    int w = 0;
    int h = 0;
    bool ok = false;
    for (int i = 0; i < 5 && !ok; ++i)
    {
        ok = SDL_GetRenderOutputSize(m_app.renderer, &w, &h) && w != 0 && h != 0;
        SDL_Delay(1);
    }
    if (!ok)
    {
        LOGW("SDL_GetRenderOutputSize failed: %s; keeping viewport", SDL_GetError());
        return false;
    }
    const SDL_Rect vp{0, 0, w, h};
    SDL_SetRenderViewport(m_app.renderer, &vp);
    LOGI("render output %dx%d", w, h);
    return true;
}

void CRuntime::applyRezPresentation()
{
    // Use the currently selected resolution as the logical content size
    const Rez &currentRez = m_resolutions[m_resolution];
    SDL_SetRenderLogicalPresentation(
        m_app.renderer,
        currentRez.w,
        currentRez.h,
        getLogicalPresentationMode(currentRez.w, currentRez.h));
}

#ifndef __EMSCRIPTEN__
// Pick the fullscreen videomode per the valstore operator before every
// SDL_SetWindowFullscreen(..., true): hardware = closest mode to the
// selected SCREEN resolution; soft (or any failure) = borderless NULL.
void CRuntime::applyFullscreenVideomode()
{
    if (getValStore(ID_FULLSCREEN_OPERATOR) != 0)
    {
        const SDL_DisplayID display = SDL_GetDisplayForWindow(m_app.window);
        const Rez &rez = m_resolutions[m_resolution];
        SDL_DisplayMode closest{};
        if (SDL_GetClosestFullscreenDisplayMode(display, rez.w, rez.h, 0.0f, false, &closest) &&
            SDL_SetWindowFullscreenMode(m_app.window, &closest))
        {
            LOGI("fullscreen videomode: %dx%d @ %.1fHz", closest.w, closest.h, closest.refresh_rate);
            return;
        }
        LOGW("hardware fullscreen unavailable (%s); soft fallback", SDL_GetError());
    }
    SDL_SetWindowFullscreenMode(m_app.window, NULL);
}
#endif

void CRuntime::handleWindowResize()
{
    if (!refreshOutputViewport())
        return; // BUG-H21: LOGW logged; keep viewport

    // Calculate your exact original dynamic layout sizes
    const int sx = getWidth() * SCALE;  // e.g., 640
    const int sy = getHeight() * SCALE; // e.g., 480

    // Only apply the logical presentation if the frame size actually changed.
    // On High DPI screens, this breaks the recursive event feedback loop.
    if (sx != m_lastLogicalW || sy != m_lastLogicalH)
    {
        m_lastLogicalW = sx;
        m_lastLogicalH = sy;

        SDL_SetRenderLogicalPresentation(
            m_app.renderer,
            sx, // logical width
            sy, // logical height
            getLogicalPresentationMode(sx, sy));
    }

    LOGI("Resize handled");
}

/**
 * @brief Determine whether to use STRETCH or LETTERBOX based on aspect ratio match
 *
 * @param logicalW Logical content width
 * @param logicalH Logical content height
 * @return SDL_RendererLogicalPresentation
 */
SDL_RendererLogicalPresentation CRuntime::getLogicalPresentationMode(const int logicalW, const int logicalH)
{
    // Compare against the mode actually in effect: hardware fullscreen
    // (ID_FULLSCREEN_OPERATOR) can run a videomode that differs from
    // desktop native. The window flags are the ground truth here --
    // m_app.isFullscreen flips only at the END of toggleFullscreen(),
    // after applyRezPresentation() already ran.
    const SDL_DisplayID display = SDL_GetDisplayForWindow(m_app.window);
    const bool isFull = (SDL_GetWindowFlags(m_app.window) & SDL_WINDOW_FULLSCREEN) != 0;
    const SDL_DisplayMode *displayMode = isFull ? SDL_GetCurrentDisplayMode(display)
                                                : SDL_GetDesktopDisplayMode(display);
    if (displayMode)
    {
        // Cross-multiply to compare aspects: logicalW/logicalH vs displayW/displayH
        // → logicalW * displayH vs displayW * logicalH
        const bool aspectMatches = (logicalW * displayMode->w) == (displayMode->h * logicalH);
        return aspectMatches ? SDL_LOGICAL_PRESENTATION_STRETCH : SDL_LOGICAL_PRESENTATION_LETTERBOX;
    }
    // Fallback to STRETCH if we can't get display info
    return SDL_LOGICAL_PRESENTATION_STRETCH;
}

/**
 * @brief Read input devices for user inputs
 *
 */
void CRuntime::doInput()
{
    SDL_Event event;
    bool skip = false;
    while (SDL_PollEvent(&event))
    {
        // SDL_Window *window = SDL_GetWindowFromID(event.window.windowID);
        SDL_ConvertEventToRenderCoordinates(m_app.renderer, &event);
        uint8_t keyState = KEY_RELEASED;
        switch (event.type)
        {
        case SDL_EVENT_KEY_DOWN:
            keyState = KEY_PRESSED;
            [[fallthrough]];
        case SDL_EVENT_KEY_UP:
            keyReflector(event.key.key, keyState);
            if (keyState == KEY_PRESSED && event.key.key == SDLK_SPACE &&
                m_game->mode() == CGame::MODE_CLICKSTART)
            {
                // click-to-start parity (digest §3): Space starts too.
                // Swallow the reflected key state so the title/splash loop
                // cannot consume the stray press.
                m_keyStates[Key_Space] = KEY_RELEASED;
                if (isTrue(m_config["splash"]))
                    enterSplash();
                else
                    enterGame();
            }
            switch (event.key.key)
            {
            case SDLK_W:
            case SDLK_UP:
                m_joyState[AIM_UP] = keyState;
                continue;
            case SDLK_S:
            case SDLK_DOWN:
                m_joyState[AIM_DOWN] = keyState;
                continue;
            case SDLK_A:
            case SDLK_LEFT:
                m_joyState[AIM_LEFT] = keyState;
                continue;
            case SDLK_D:
            case SDLK_RIGHT:
                m_joyState[AIM_RIGHT] = keyState;
                continue;
            }
            break;

        case SDL_EVENT_JOYSTICK_ADDED:
            [[fallthrough]];
        case SDL_EVENT_GAMEPAD_AXIS_MOTION:
            [[fallthrough]];
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
            [[fallthrough]];
        case SDL_EVENT_GAMEPAD_BUTTON_UP:
            [[fallthrough]];
        case SDL_EVENT_GAMEPAD_ADDED:
            [[fallthrough]];
        case SDL_EVENT_GAMEPAD_REMOVED:
            [[fallthrough]];
        case SDL_EVENT_GAMEPAD_REMAPPED:
            [[fallthrough]];
        case SDL_EVENT_GAMEPAD_TOUCHPAD_DOWN:
            onGamePadEvent(event);
            break;

        case SDL_EVENT_MOUSE_BUTTON_UP:
            [[fallthrough]];
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            [[fallthrough]];
        case SDL_EVENT_FINGER_DOWN:
            [[fallthrough]];
        case SDL_EVENT_FINGER_UP:
            [[fallthrough]];
        case SDL_EVENT_FINGER_MOTION:
            [[fallthrough]];
        case SDL_EVENT_MOUSE_MOTION:
            [[fallthrough]];
        case SDL_EVENT_MOUSE_WHEEL:
            onMouseEvent(event);
            break;

        case SDL_EVENT_QUIT:
            onSDLQuit();
            break;

        case SDL_EVENT_WINDOW_SHOWN:
            LOGI("SDL_EVENT_WINDOW_SHOWN");
            break;
        case SDL_EVENT_WINDOW_HIDDEN:
            LOGI("SDL_EVENT_WINDOW_HIDDEN");
            break;

        case SDL_EVENT_WINDOW_SAFE_AREA_CHANGED:
            LOGI("SDL_EVENT_WINDOW_SAFE_AREA_CHANGED");
            skip = true;
            /*
            SDL_Rect safe;
            if (SDL_GetWindowSafeArea(window, &safe))
            {
                SDL_Log("Safe area changed: x=%d y=%d w=%d h=%d",
                        safe.x, safe.y, safe.w, safe.h);
            }
            */
            [[fallthrough]];

        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
            if (!skip)
                LOGI("SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED");
            skip = true;
            [[fallthrough]];

        case SDL_EVENT_WINDOW_RESIZED:
            if (!skip)
                LOGI("SDL_EVENT_WINDOW_RESIZED");

            if (!m_app.isFullscreen)
            {
                // 1. Read the dimensions directly from the event data
                int newWidth = event.window.data1;
                int newHeight = event.window.data2;
                LOGI("resized %d x %d", newWidth, newHeight);
                // 2. Pass these exact numbers to your engine instead of getWidth()/getHeight()
                //   m_engine->resize(newWidth, newHeight);
            }
            else
            {
                m_engine->resize(getWidth(), getHeight());
            }

            onOrientationChange();
            handleWindowResize();
            break;

        case SDL_EVENT_WINDOW_MINIMIZED:
            LOGI("SDL_EVENT_WINDOW_MINIMIZED");
            break;

        case SDL_EVENT_WINDOW_RESTORED:
            LOGI("SDL_EVENT_WINDOW_RESTORED");
            break;

        case SDL_EVENT_DISPLAY_ORIENTATION:
            LOGI("SDL_EVENT_DISPLAY_ORIENTATION");
            onOrientationChange();
            break;

        case SDL_EVENT_WINDOW_MOUSE_ENTER:
            // LOGI("SDL_EVENT_WINDOW_MOUSE_ENTER");
            break;
        case SDL_EVENT_WINDOW_MOUSE_LEAVE:
            memset(m_mouseButtons, BUTTON_RELEASED, sizeof(m_mouseButtons));
            // LOGI("SDL_EVENT_WINDOW_MOUSE_LEAVE");
            break;
        case SDL_EVENT_WINDOW_FOCUS_GAINED:
            LOGI("SDL_EVENT_WINDOW_FOCUS_GAINED");
            m_hasFocus = true;
            break;
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            LOGI("SDL_EVENT_WINDOW_FOCUS_LOST");
            m_hasFocus = false;
            break;

        case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
            LOGI("SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED");
            break;

        case SDL_EVENT_CLIPBOARD_UPDATE:
            LOGI("SDL_EVENT_CLIPBOARD_UPDATE");
            break;

        case SDL_EVENT_AUDIO_DEVICE_ADDED:
            LOGI("SDL_EVENT_AUDIO_DEVICE_ADDED");
            break;

        default:
            if (m_trace)
                LOGI("UNHANDLED EVENT: %d", event.type);
        }
    }

    inputArbitration(3);

#ifdef __EMSCRIPTEN__
    readGamePadJs();
#endif
}

void CRuntime::inputArbitration(int mode)
{
    if (mode == 1)
    {
        // --- EVALUATE THE ANALOG VECTOR ---
        AnalogDir currentAnalogDir = ANA_NONE;
        float magnitude = sqrtf((m_stickX * m_stickX) + (m_stickY * m_stickY));

        if (magnitude >= 0.70f)
        {
            float angle_deg = atan2f(m_stickY, m_stickX) * (180.0f / (float)M_PI);

            if (angle_deg >= -45.0f && angle_deg < 45.0f)
                currentAnalogDir = ANA_RIGHT;
            else if (angle_deg >= 45.0f && angle_deg < 135.0f)
                currentAnalogDir = ANA_DOWN;
            else if (angle_deg >= -135.0f && angle_deg < -45.0f)
                currentAnalogDir = ANA_UP;
            else
                currentAnalogDir = ANA_LEFT;
        }

        // --- SAFELY MUTATE JOYSTATE ONLY ON CHANGED ANALOG STATE ---
        if (currentAnalogDir != m_lastAnalogDir)
        {
            // 1. Release ONLY the direction that this analog stick previously pressed
            switch (m_lastAnalogDir)
            {
            case ANA_UP:
                m_joyState[AIM_UP] = KEY_RELEASED;
                break;
            case ANA_DOWN:
                m_joyState[AIM_DOWN] = KEY_RELEASED;
                break;
            case ANA_LEFT:
                m_joyState[AIM_LEFT] = KEY_RELEASED;
                break;
            case ANA_RIGHT:
                m_joyState[AIM_RIGHT] = KEY_RELEASED;
                break;
            default:
                break;
            }

            // 2. Press the new direction selected by the angle calculation
            switch (currentAnalogDir)
            {
            case ANA_UP:
                m_joyState[AIM_UP] = KEY_PRESSED;
                break;
            case ANA_DOWN:
                m_joyState[AIM_DOWN] = KEY_PRESSED;
                break;
            case ANA_LEFT:
                m_joyState[AIM_LEFT] = KEY_PRESSED;
                break;
            case ANA_RIGHT:
                m_joyState[AIM_RIGHT] = KEY_PRESSED;
                break;
            default:
                break;
            }

            // Remember this state for the next frame's comparison
            m_lastAnalogDir = currentAnalogDir;
        }
    }
    else if (mode == 2)
    {

        // --- EVALUATE THE ANALOG VECTOR USING AN 8-WAY WEDGE ---
        enum ExtendedDir
        {
            EXT_NONE,
            EXT_UP,
            EXT_DOWN,
            EXT_LEFT,
            EXT_RIGHT,
            EXT_DIAGONAL
        };
        ExtendedDir activeZone = EXT_NONE;

        float magnitude = sqrtf((m_stickX * m_stickX) + (m_stickY * m_stickY));

        if (magnitude >= 0.70f)
        {
            float angle_deg = atan2f(m_stickY, m_stickX) * (180.0f / (float)M_PI);

            // Clean 45-degree slices (8 slices total)
            if (angle_deg >= -22.5f && angle_deg < 22.5f)
            {
                activeZone = EXT_RIGHT;
            }
            else if (angle_deg >= 67.5f && angle_deg < 112.5f)
            {
                activeZone = EXT_DOWN;
            }
            else if (angle_deg >= -112.5f && angle_deg < -67.5f)
            {
                activeZone = EXT_UP;
            }
            else if (angle_deg >= 157.5f || angle_deg < -157.5f)
            {
                activeZone = EXT_LEFT;
            }
            else
            {
                // The stick is actively pushed into one of the four 45° corners (e.g., Up-Left, Down-Right)
                activeZone = EXT_DIAGONAL;
            }
        }

        // --- CONVERT THE ARCADE ZONE TO SAFE MUTATION ---
        // m_lastAnalogDir remains defined as your standard: ANA_NONE, ANA_UP, ANA_DOWN, ANA_LEFT, ANA_RIGHT
        AnalogDir targetAnalogDir = m_lastAnalogDir; // Default to holding the current state

        if (activeZone == EXT_NONE)
        {
            targetAnalogDir = ANA_NONE; // Center stick clears state
        }
        else if (activeZone != EXT_DIAGONAL)
        {
            // If the player pushes a clear orthogonal lane, explicitly switch to it
            if (activeZone == EXT_UP)
                targetAnalogDir = ANA_UP;
            else if (activeZone == EXT_DOWN)
                targetAnalogDir = ANA_DOWN;
            else if (activeZone == EXT_LEFT)
                targetAnalogDir = ANA_LEFT;
            else if (activeZone == EXT_RIGHT)
                targetAnalogDir = ANA_RIGHT;
        }
        // Note: If activeZone == EXT_DIAGONAL, targetAnalogDir retains m_lastAnalogDir.
        // This forms the "Sticky Buffer" that naturally handles physical stick variations.

        // --- EXECUTE MUTATION ONLY ON PURE CHANGES ---
        if (targetAnalogDir != m_lastAnalogDir)
        {
            // 1. Release previous analog assignment
            switch (m_lastAnalogDir)
            {
            case ANA_UP:
                m_joyState[AIM_UP] = KEY_RELEASED;
                break;
            case ANA_DOWN:
                m_joyState[AIM_DOWN] = KEY_RELEASED;
                break;
            case ANA_LEFT:
                m_joyState[AIM_LEFT] = KEY_RELEASED;
                break;
            case ANA_RIGHT:
                m_joyState[AIM_RIGHT] = KEY_RELEASED;
                break;
            default:
                break;
            }

            // 2. Claim new analog assignment
            switch (targetAnalogDir)
            {
            case ANA_UP:
                m_joyState[AIM_UP] = KEY_PRESSED;
                break;
            case ANA_DOWN:
                m_joyState[AIM_DOWN] = KEY_PRESSED;
                break;
            case ANA_LEFT:
                m_joyState[AIM_LEFT] = KEY_PRESSED;
                break;
            case ANA_RIGHT:
                m_joyState[AIM_RIGHT] = KEY_PRESSED;
                break;
            default:
                break;
            }

            m_lastAnalogDir = targetAnalogDir;
        }
    }
    else if (mode == 3)
    {
        // --- EVALUATE VIA AXIS DOMINANCE DELTA ---
        AnalogDir currentAnalogDir = ANA_NONE;

        float absX = fabsf(m_stickX);
        float absY = fabsf(m_stickY);

        // Only process if the stick has cleared your mechanical deadzone threshold
        if (absX >= 0.70f || absY >= 0.70f)
        {
            // Whichever axis has the absolute higher value is the dominant direction
            if (absX > absY)
            {
                // Horizontal Dominance
                currentAnalogDir = (m_stickX > 0.0f) ? ANA_RIGHT : ANA_LEFT;
            }
            else
            {
                // Vertical Dominance
                currentAnalogDir = (m_stickY > 0.0f) ? ANA_DOWN : ANA_UP;
            }
        }

        // --- EXECUTE MUTATION ONLY ON PURE CHANGES ---
        if (currentAnalogDir != m_lastAnalogDir)
        {
            // 1. Release previous analog assignment safely
            switch (m_lastAnalogDir)
            {
            case ANA_UP:
                m_joyState[AIM_UP] = KEY_RELEASED;
                break;
            case ANA_DOWN:
                m_joyState[AIM_DOWN] = KEY_RELEASED;
                break;
            case ANA_LEFT:
                m_joyState[AIM_LEFT] = KEY_RELEASED;
                break;
            case ANA_RIGHT:
                m_joyState[AIM_RIGHT] = KEY_RELEASED;
                break;
            default:
                break;
            }

            // 2. Claim new analog assignment safely
            switch (currentAnalogDir)
            {
            case ANA_UP:
                m_joyState[AIM_UP] = KEY_PRESSED;
                break;
            case ANA_DOWN:
                m_joyState[AIM_DOWN] = KEY_PRESSED;
                break;
            case ANA_LEFT:
                m_joyState[AIM_LEFT] = KEY_PRESSED;
                break;
            case ANA_RIGHT:
                m_joyState[AIM_RIGHT] = KEY_PRESSED;
                break;
            default:
                break;
            }

            m_lastAnalogDir = currentAnalogDir;
        }
    }
}

void CRuntime::onMouseEvent(const SDL_Event &event)
{
    const int mode = m_game->mode();
#if defined(__ANDROID__)
    bool isAndroid = true;
#else
    bool isAndroid = false;
#endif
    (void)isAndroid;
    // SDL button ids are 1-based and can exceed the known set on exotic mice
    const unsigned button = static_cast<unsigned>(event.button.button);
    const bool knownButton = button > 0 && button < sizeof(m_mouseButtons);
    if (event.type == SDL_EVENT_MOUSE_BUTTON_UP)
    {
        if (knownButton)
            m_mouseButtons[button] = BUTTON_RELEASED;
        pos_t pos = windowPos2texturePos(posF_t{event.button.x, event.button.y});
        if (m_trace)
            LOGI("SDL_EVENT_MOUSE_BUTTON_UP button: %d x=%f y=%f c=%u",
                 event.button.button, event.button.x, event.button.y, event.button.clicks);
        if (event.button.button == SDL_BUTTON_LEFT && m_menus->isMenuActive())
        {
            m_buttonState[BUTTON_A] = BUTTON_RELEASED;
        }
        else if (mode == CGame::MODE_PLAY)
        {
            handleMouse(pos.x, pos.y);
        }
    }
    else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN)
    {
        if (knownButton)
            m_mouseButtons[button] = BUTTON_PRESSED;
        pos_t pos = windowPos2texturePos(posF_t{event.button.x, event.button.y});
        if (m_trace)
        {
            LOGI("SDL_EVENT_MOUSE_BUTTON_DOWN button: %d x=%f y=%f c=%u",
                 event.button.button, event.button.x, event.button.y, event.button.clicks);
            LOGI("==>>> (%d, %d) SDL_EVENT_MOUSE_BUTTON_DOWN BTN%d[%d] from {%f, %f}",
                 pos.x, pos.y, event.button.button, event.button.clicks, event.button.x, event.button.y);
        }
        if (event.button.button != 0 && mode == CGame::MODE_CLICKSTART)
        {
            if (isTrue(m_config["splash"]))
                enterSplash();
            else
                enterGame();
        }
        else if (event.button.button == SDL_BUTTON_LEFT &&
                 (m_menus->menuItemAt(pos.x, pos.y) != INVALID))
        {
            // simulate button press
            m_buttonState[BUTTON_A] = BUTTON_PRESSED;
            manageMenu(*m_menus->last());
        }
        else if (event.button.button == SDL_BUTTON_LEFT &&
                 mode == CGame::MODE_TITLE &&
                 !m_menus->isMenuActive(MENUID_MAINMENU))
        {
            m_buttonState[BUTTON_A] = 0;
            m_menus->setActive(MENUID_MAINMENU, true);
            m_optionCooldown = MAX_OPTION_COOLDOWN;
        }
        else if (mode == CGame::MODE_PLAY)
        {
            handleMouse(pos.x, pos.y);
        }
        else if (event.button.button == SDL_BUTTON_LEFT && mode == CGame::MODE_NEW_INPUTNAME)
        {
            handleVKEY(pos.x, pos.y);
        }
    }
    else if (event.type == SDL_EVENT_FINGER_DOWN)
    {
        if (m_trace)
            LOGI("SDL_EVENT_FINGER_DOWN x=%f y=%f",
                 event.tfinger.x, event.tfinger.y);
        handleFingerDown(event.tfinger.x, event.tfinger.y);
    }
    else if (event.type == SDL_EVENT_FINGER_UP)
    {
        if (m_trace)
            LOGI("SDL_EVENT_FINGER_UP x=%f y=%f",
                 event.tfinger.x, event.tfinger.y);
    }
    else if (event.type == SDL_EVENT_FINGER_MOTION)
    {
        LOGI("SDL_EVENT_FINGER_MOTION");
    }
    else if (event.type == SDL_EVENT_MOUSE_MOTION)
    {
        if (m_trace)
            LOGI("SDL_EVENT_MOUSE_MOTION x=%f y=%f",
                 event.motion.x, event.motion.y);
        pos_t pos = windowPos2texturePos(posF_t{event.motion.x, event.motion.y});
        if (m_menus->isMenuActive())
        {
            m_menus->followPointer(pos.x, pos.y);
        }
        // motion events carry the button bitmask in motion.state, not button.button
        else if ((event.motion.state & SDL_BUTTON_LMASK) && mode == CGame::MODE_PLAY)
        {
            handleMouse(pos.x, pos.y);
        }
    }
    else if (event.type == SDL_EVENT_MOUSE_WHEEL)
    {
        if (m_game->mode() == CGame::MODE_PLAY)
            return;

        // LOGI("SDL_EVENT_MOUSE_WHEEL x=%f y=%f",
        //      event.wheel.x, event.wheel.y);
        if (static_cast<int>(event.wheel.y) == 1)
        {
            m_joyState[AIM_LEFT] = KEY_PRESSED;
        }
        else if (static_cast<int>(event.wheel.y) == -1)
        {
            m_joyState[AIM_RIGHT] = KEY_PRESSED;
        }
    }
    else
    {
        LOGW("unhandled mouseEvent: %d", event.type);
    }
}

void CRuntime::onGamePadEvent(const SDL_Event &event)
{
    int xAxisSensitivity = 8000 / 10 * m_xAxisSensitivity;
    int yAxisSensitivity = 8000 / 10 * m_yAxisSensitivity;
    if (event.type == SDL_EVENT_JOYSTICK_ADDED)
    {
        LOGI("SDL_EVENT_JOYSTICK_ADDED");
    }
    else if (event.type == SDL_EVENT_GAMEPAD_REMAPPED)
    {
        LOGI("SDL_EVENT_GAMEPAD_REMAPPED");
    }
    else if (event.type == SDL_EVENT_GAMEPAD_ADDED)
    {
        int joystick_index = event.gdevice.which;
        if (SDL_IsGamepad(joystick_index))
        {
            SDL_Gamepad *controller = SDL_OpenGamepad(joystick_index);
            if (controller)
            {
                m_gameControllers.emplace_back(controller);
                LOGI("Controller ADDED: %s (Index:%d)",
                     SDL_GetGamepadNameForID(event.cdevice.which), joystick_index);
            }
            else
            {
                LOGE("Failed to open new controller! SDL_Error: %s", SDL_GetError());
            }
        }
        // MENUID_OPTIONMENU exists only once menus are registered; a gamepad
        // event can arrive before that (coverage-plan finding 4).
        CMenu *optionMenu = m_menus->get(MENUID_OPTIONMENU);
        if (m_gameControllers.size() != 0 && optionMenu &&
            !optionMenu->containsRole(MENU_ITEM_X_AXIS_SENTIVITY))
        {
            CMenu &menu = *optionMenu;
            addGamePadOptions(menu);
            if (menu.containsRole(MENU_ITEM_RETURN_MAIN))
            {
                menu.moveItem(MENU_ITEM_RETURN_MAIN, menu.size() - 1);
            }
            else if (menu.containsRole(MENU_ITEM_RETURN_TO_GAME))
            {
                menu.moveItem(MENU_ITEM_RETURN_TO_GAME, menu.size() - 1);
            }
            m_optionCooldown = MAX_OPTION_COOLDOWN;
        }
    }
    else if (event.type == SDL_EVENT_GAMEPAD_REMOVED)
    {
        SDL_Gamepad *controller = SDL_GetGamepadFromID(event.gdevice.which);
        if (controller)
        {
            std::string controllerName = SDL_GetGamepadNameForID(event.gdevice.which);
            LOGI("Controller REMOVED: %s", controllerName.c_str());
            for (auto it = m_gameControllers.begin(); it != m_gameControllers.end(); ++it)
            {
                if (*it == controller)
                {
                    SDL_CloseGamepad(*it);
                    m_gameControllers.erase(it);
                    break;
                }
            }
        }
        if (m_gameControllers.size() == 0)
        {
            if (CMenu *optionMenu = m_menus->get(MENUID_OPTIONMENU))
            {
                optionMenu->removeRole(MENU_ITEM_X_AXIS_SENTIVITY).removeRole(MENU_ITEM_Y_AXIS_SENTIVITY);
            }
        }
    }
    else if (RANGE(event.type, SDL_EVENT_GAMEPAD_BUTTON_DOWN, SDL_EVENT_GAMEPAD_BUTTON_UP))
    {
#ifndef __EMSCRIPTEN__
        uint8_t buttonState = BUTTON_RELEASED;
        if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN)
            buttonState = BUTTON_PRESSED;

        SDL_Gamepad *controller = SDL_GetGamepadFromID(event.gdevice.which);
        switch (event.gbutton.button)
        {
        case SDL_GAMEPAD_BUTTON_DPAD_UP:
            m_joyState[AIM_UP] = buttonState;
            break;
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
            m_joyState[AIM_DOWN] = buttonState;
            break;
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT:
            m_joyState[AIM_LEFT] = buttonState;
            break;
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:
            m_joyState[AIM_RIGHT] = buttonState;
            break;
        case SDL_GAMEPAD_BUTTON_SOUTH:
            m_buttonState[BUTTON_A] = buttonState;
            break;
        case SDL_GAMEPAD_BUTTON_EAST:
            m_buttonState[BUTTON_B] = buttonState;
            break;
        case SDL_GAMEPAD_BUTTON_WEST:
            m_buttonState[BUTTON_X] = buttonState;
            break;
        case SDL_GAMEPAD_BUTTON_NORTH:
            m_buttonState[BUTTON_Y] = buttonState;
            break;
        case SDL_GAMEPAD_BUTTON_START:
            m_buttonState[BUTTON_START] = buttonState;
            break;
        case SDL_GAMEPAD_BUTTON_BACK:
            m_buttonState[BUTTON_BACK] = buttonState;
            break;
        default:
            LOGI("Controller: %s - Button %s: %s [%d]",
                 controller ? SDL_GetGamepadName(controller) : "?",
                 buttonState ? "DOWN" : "UP",
                 SDL_GetGamepadStringForButton((SDL_GamepadButton)event.gbutton.button),
                 event.gbutton.button);
        }
#endif
    }
    else if (event.type == SDL_EVENT_GAMEPAD_AXIS_MOTION)
    {
        float xSens = (xAxisSensitivity <= 0) ? 8000.0f : (float)xAxisSensitivity;
        float ySens = (yAxisSensitivity <= 0) ? 8000.0f : (float)yAxisSensitivity;

        if (event.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX || event.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHTX)
        {
            m_stickX = (float)event.gaxis.value / xSens;
            if (m_stickX > 1.0f)
                m_stickX = 1.0f;
            if (m_stickX < -1.0f)
                m_stickX = -1.0f;
        }
        else if (event.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY || event.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHTY)
        {
            m_stickY = (float)event.gaxis.value / ySens;
            if (m_stickY > 1.0f)
                m_stickY = 1.0f;
            if (m_stickY < -1.0f)
                m_stickY = -1.0f;
        }
    }
    else if (event.type == SDL_EVENT_GAMEPAD_TOUCHPAD_DOWN)
    {
        LOGI("SDL_EVENT_GAMEPAD_TOUCHPAD_DOWN");
    }
    else
    {
        LOGW("unhandled gamepad event: %d", event.type);
    }
}

void CRuntime::handleFingerDown(float x, float y)
{
    // float touchX = event.tfinger.x; // normalized [0.0, 1.0]
    // float touchY = event.tfinger.y;
    // 2. Convert Touch to Pixel Coordinates
    // int pixelX = static_cast<int>(touchX * windowWidth);
    // int pixelY = static_cast<int>(touchY * windowHeight);
    // 3. Convert to Surface Coordinates
    // If you're rendering to an SDL_Surface (e.g. software rendering): cpp
    // int surfaceX = pixelX * surface->w / windowWidth;
    // int surfaceY = pixelY * surface->h / windowHeight;
    (void)x;
    (void)y;
}

void CRuntime::handleVKEY(int x, int y)
{
    int btn = whichButton(*m_engine->virtualKeyboard(), x, y);
    if (btn != INVALID)
    {
        if (btn == VK_BACKSPACE)
        {
            if (m_input.length() != 0)
                m_input.pop_back();
        }
        else if (btn == VK_ENTER)
        {
            m_recordScore = false;
            const int j = m_scoreRank;
            if (j >= 0)
            {
                strncpy(m_hiscores[j].name, m_input.c_str(), sizeof(m_hiscores[j].name));
                saveScores();
            }
            m_game->setMode(CGame::MODE_HISCORES);
            m_countdown = getValStore(ID_HISCORE_DELAY);
            m_input.clear();
        }
        else if (m_input.length() < MAX_NAME_LENGTH - 1)
        {
            m_input += (char)btn;
        }
    }
}

void CRuntime::handleMouse(int x, int y)
{
    if (!m_ui.isVisible())
        return;
    // SDL_BUTTON_LEFT
    // SDL_BUTTON_RIGHT
    // SDL_BUTTON_MIDDLE
    clearVJoyStates();
    if (m_mouseButtons[SDL_BUTTON_LEFT] == BUTTON_PRESSED)
    {
        int btn = whichButton(m_ui, x, y);
        if (btn != INVALID)
        {
            m_vjoyState[btn] = BUTTON_PRESSED;
        }
    }
}

/**
 * @brief Read data into memory
 *
 * @param path filepath
 * @param dest memory buffer holding data
 * @param terminator add a null char terminator
 * @return true
 * @return false
 */
bool CRuntime::fetchFile(const std::string &path, char **dest, const bool terminator)
{
    CFileWrap file;
    if (m_verbose && !m_quiet)
        LOGI("loading: %s", path.c_str());
    if (file.open(path.c_str(), "rb"))
    {
        const long size = file.getSize();
        if (size <= 0)
        {
            LOGE("bad size %ld for %s", size, path.c_str());
            file.close();
            return false;
        }
        char *data = new char[terminator ? size + 1 : size];
        if (terminator)
        {
            data[size] = '\0';
        }
        if (file.read(data, static_cast<int>(size)) != IFILE_OK)
        {
            LOGE("short read for %s", path.c_str());
            delete[] data;
            file.close();
            return false;
        }
        file.close();
        if (!m_quiet)
            LOGI("-> loaded %s: %ld bytes", path.c_str(), size);
        *dest = data;
        return true;
    }
    else
    {
        LOGE("failed to open %s", path.c_str());
        return false;
    }
}

void CRuntime::preloadAssets()
{
    const std::string creditsFile = AssetMan::getPrefix() + m_config["credits"];
    data_t data = AssetMan::read(creditsFile, true);
    if (!data.empty())
    {
        std::string str = reinterpret_cast<char *>(data.data());
        std::transform(str.begin(), str.end(), str.begin(), [](char c) { return isspace(c) ? ' ' : c; });
        m_credits = str;
    }

    const std::string hintsFile = AssetMan::getPrefix() + m_config["hints"];
    data = AssetMan::read(hintsFile, true);
    if (!data.empty())
    {
        m_game->parseHints(reinterpret_cast<char *>(data.data()));
    }

    const std::string helpFile = AssetMan::getPrefix() + m_config["help"];
    data = AssetMan::read(helpFile, true);
    if (!data.empty())
    {
        parseHelp(reinterpret_cast<char *>(data.data()));
    }

    // valstore central authority (docs/plans/round_up_scattered_settings.md):
    // load the settings ledger before anything reads getValStore();
    // missing file keeps the compiled defaults

    LOGI("loading valstore.json");
    data_t valstore = AssetMan::read(AssetMan::getPrefix() + "valstore.json", true);
    if (!valstore.empty())
        loadValStore(std::string(reinterpret_cast<char *>(valstore.data()), valstore.size()));
    else
        LOGW("valstore: %s not found; using compiled defaults", "valstore.json");

    // fx sheet for the software renderer (docs/plans/extended-fx-plan.md):
    // pixels/sfx.png carries its frame rects inside a private obLT chunk
    // (parseFxSheetMeta decodes it; same metadata TileSet::loadFx uses on
    // the GPU side). Frames are cut from the png atlas in imageID order.
    // ponytail: environment-dependent (asset may be absent) -> skip-not-fail;
    // maintainer enables per environment. Null m_fxSheet => every drawFx
    // pass no-ops.
    // data = AssetMan::read(AssetMan::getPrefix() + "pixels/sfx.png");
    // if (!data.empty())
    // {
    //     std::vector<tileinfo_t> rects;
    //     CFrameSet *atlas = ...; // png -> frames at the obLT rects
    //     if (!atlas->size())
    //         LOGW("failed to extract fx sheet");
    //     else
    //         m_fxSheet.reset(atlas);
    // }
}

void CRuntime::parseHelp(char *text)
{
    const auto lines = split(std::string(text), '\n');
    const char marker[] = {'_', '_', 'E', 'M', ' '};
    m_helptext.clear();
    for (const auto &line : lines)
    {
        if (line.size() >= sizeof(marker) && memcmp(line.data(), marker, sizeof(marker)) == 0)
        {
#ifndef __EMSCRIPTEN__
            m_helptext.emplace_back(line.data() + sizeof(marker));
#endif
        }
        else
        {
            m_helptext.emplace_back(line.data());
        }
    }
}

void CRuntime::preRun()
{
    if (isTrue(m_config["test"]))
    {
        m_game->setMode(CGame::MODE_TEST);
    }
    else if (isTrue(m_config["clickstart"]))
    {
        m_game->setMode(CGame::MODE_CLICKSTART);
    }
    else if (isTrue(m_config["splash"]))
    {
        enterSplash();
    }
    else
    {
        enterGame();
    }
}

void CRuntime::initMusic()
{
    m_music = std::make_unique<CMusicSDL>(); //  new CMusicSDL();
    m_music->setVolume(ISound::MAX_VOLUME);
    if (!m_quiet)
        LOGI("volume: %d", m_music->getVolume());
}

void CRuntime::keyReflector(SDL_Keycode key, uint8_t keyState)
{
    auto range = [](auto keyCode, auto start, auto end) {
        return keyCode >= start && keyCode <= end;
    };

    uint16_t result;
    if (range(key, SDLK_0, SDLK_9))
    {
        result = key - SDLK_0 + Key_0;
    }
    else if (range(key, SDLK_A, SDLK_Z))
    {
        result = key - SDLK_A + Key_A;
    }
    else if (range(key, SDLK_F1, SDLK_F12))
    {
        result = key - SDLK_F1 + Key_F1;
    }
    else
    {
        switch (key)
        {
        case SDLK_SPACE:
            result = Key_Space;
            break;
        case SDLK_BACKSPACE:
            result = Key_BackSpace;
            break;
        case SDLK_RETURN:
            [[fallthrough]];
        case SDLK_RETURN2: // keypad Enter
            result = Key_Enter;
            break;
        case SDLK_PERIOD:
            result = Key_Period;
            break;
        case SDLK_ESCAPE:
            result = Key_Escape;
            break;
        default:
            return;
        }
    }
    m_keyStates[result] = keyState;
}

bool CRuntime::loadScores()
{
    std::string path = m_workspace + HISCORE_FILE;
    if (!m_quiet)
        LOGI("reading %s", path.c_str());
    CFileWrap file;
    if (file.open(path.c_str(), "rb"))
    {
        if (file.getSize() == sizeof(m_hiscores))
        {
            // read() returns IFILE_OK flag, not a bytecount (IFile.h contract)
            if (file.read(m_hiscores, sizeof(m_hiscores)) != IFILE_OK)
            {
                LOGE("hiscore read failed. resetting to default.");
                clearScores();
            }
            file.close();
        }
        else
        {
            LOGE("hiscore size mismatch. resetting to default.");
            clearScores();
        }
        return true;
    }
    LOGE("can't read %s", path.c_str());
    return false;
}

bool CRuntime::saveScores()
{
    std::string path = m_workspace + HISCORE_FILE;
    CFileWrap file;
    if (file.open(path.c_str(), "wb"))
    {
        if (file.write(m_hiscores, sizeof(m_hiscores)) != IFILE_OK)
        {
            LOGE("hiscore write failed.");
            file.close();
            return false;
        }
        file.close();
#ifdef __EMSCRIPTEN__
        EM_ASM(
            FS.syncfs(function(err) {
                // Error
                err ? console.log(err) : null;
            }));
#endif
        return true;
    }
    LOGE("can't write %s", path.c_str());
    return false;
}

void CRuntime::enableMusic(bool state)
{
    m_musicEnabled = state;
}

void CRuntime::stopMusic()
{
    m_musicEnabled = false;
    if (m_music)
    {
        m_music->stop();
    }
}

void CRuntime::startMusic()
{
    m_musicEnabled = true;
    if (m_music)
    {
        m_music->play();
    }
    else
    {
        initMusic();
    }
}

void CRuntime::save()
{
    std::string path = m_workspace + SAVEGAME_FILE;
    if (m_game->mode() != CGame::MODE_PLAY)
    {
        LOGE("cannot save while not playing");
        return;
    }
    std::string name{"Testing123"};
    saveToFile(path, name);
}

void CRuntime::load()
{
    std::string path = m_workspace + SAVEGAME_FILE;
    CGame &game = *m_game;
    game.setMode(CGame::MODE_IDLE);
    std::string name;
    if (!loadFromFile(path, name))
    {
        // TODO: fix this later
        LOGI("failed loading: %s", path.c_str());
    }
    game.setMode(CGame::MODE_PLAY);
    openMusicForLevel(m_game->level());
    centerCamera();
    int userID = game.getUserID();
    loadColorMaps(userID);
    m_currentEvent = EVENT_NONE;
    game.clearEvents();
}

void CRuntime::initSounds()
{
    if (!m_quiet)
        LOGI("initSound");
    m_sound = std::make_shared<CSndSDL>(); //  new CSndSDL();
    CFileWrap file;
    for (size_t i = 0; i < m_soundFiles.size(); ++i)
    {
        const auto soundName = AssetMan::getPrefix() + std::string("sounds/") + m_soundFiles[i];
        bool result = m_sound->add(soundName.c_str(), i + 1);
        if (m_verbose && !m_quiet)
            LOGI("%s %s", result ? "loaded" : "failed to load", soundName.c_str());
    }
    m_game->attach(m_sound);
}

void CRuntime::openMusicForLevel(int i)
{
    // Resolve the requested level's map from the archive, not the currently
    // loaded one: callers may start a new run *before* beginLevelIntro()
    // loads that level's map (e.g. ESC-menu New Game), so getMap() would
    // still carry the track of the level just left.
    const CMap *map = m_maparch != nullptr ? m_maparch->at(i) : nullptr;
    if (map == nullptr)
        map = &m_game->getMap(); // no archive or index out of range: legacy behaviour
    const std::string metaMusic = map->statesConst().getS(StateValue::MUSIC);
    if (metaMusic.empty() && m_musicFiles.empty())
    {
        LOGW("no music files available; skipping level music (was modulo by zero)");
        return;
    }
    const std::string filename = metaMusic.empty() ? m_musicFiles[i % m_musicFiles.size()] : metaMusic;
    openMusic(filename);
}

void CRuntime::openMusic(const std::string &filename)
{
    if (!m_quiet)
        LOGI("open music: %s", filename.c_str());
    if (filename.empty())
        return;
    const std::string music = getMusicPath(filename);
    if (m_music && m_musicEnabled && m_music->open(music.c_str()))
    {
        m_music->play();
    }
}

/**
 * @brief parse configuration from buffer
 *
 * @param filename
 * @return true
 * @return false
 */
bool CRuntime::parseConfig(uint8_t *buf)
{
    std::string section;
    char *p = reinterpret_cast<char *>(buf);
    int line = 1;
    while (p && *p)
    {
        char *next = processLine(p);
        if (p[0] == '[')
        {
            ++p;
            char *pe = strstr(p, "]");
            if (pe)
                *pe = 0;
            if (!pe)
            {
                LOGE("missing section terminator on line %d", line);
            }
            section = p;
        }
        else if (p[0])
        {
            if (section == "musics")
            {
                m_musicFiles.emplace_back(p);
            }
            else if (section == "sounds")
            {
                m_soundFiles.emplace_back(p);
            }
            else if (section == "assets")
            {
                std::vector<std::string> list = split(p, ',');
                m_assetFiles.emplace_back(list);
            }
            else if (section == "users")
            {
                m_userNames.emplace_back(p);
            }
            else if (section == "layers")
            {
                m_layers.emplace_back(p);
            }
            else if (section == "config")
            {
                StringVector list;
                splitString2(std::string(p), list);
                if (list.size() == 2)
                {
                    m_config[list[0]] = list[1];
                }
                else
                {
                    LOGE("string %s on line %d split into %zu parts", p, line, list.size());
                }
            }
            else
            {
                LOGE("item for unknown section %s on line %d", section.c_str(), line);
            }
        }
        p = next;
        ++line;
    }
    return true;
}

/**
 * @brief Ser configuration option
 *
 * @param key
 * @param val
 */
void CRuntime::setConfig(const char *key, const char *val)
{
    m_config[key] = val;
}

/**
 * @brief Set working directory
 *
 * @param workspace
 */
void CRuntime::setWorkspace(const char *workspace)
{
    m_workspace = AssetMan::addTrailSlash(workspace);
}

/**
 * @brief Draw Menu at coordinates baseX, baseY
 *
 * @param bitmap
 * @param menu
 * @param baseX
 * @param baseY
 */

void CRuntime::updateScroller()
{
    if (scrollerBufSize() < 2) // canvas narrower than the scroller: -1 would wrap
        return;
    if (m_ticks & 1 && !m_credits.empty())
    {
        for (size_t i = 0; i < scrollerBufSize() - 1; ++i)
            m_scroll[i] = m_scroll[i + 1];
        if (!m_credits[m_scrollPtr])
        {
            m_scrollPtr = 0;
        }
        else
        {
            m_scroll[scrollerBufSize() - 1] = m_credits[m_scrollPtr];
            ++m_scrollPtr;
        }
    }
}

/**
 * @brief Setup the title screen. Create Menu. Clear key/button states. etc
 *
 */
void CRuntime::setupTitleScreen()
{
    m_game->resetStatsUponDeath();
    // allocate/refresh the credits buffer: hosts that never resized (or
    // never ran init()) reach the title with m_scroll still null
    resizeScroller();
    m_scrollPtr = 0;
    clearJoyStates();
    clearKeyStates();
    clearButtonStates();
    m_optionCooldown = 5;
    m_skill = m_game->skill();
    // a stale active game menu (e.g. NEW GAME chosen from it) keeps
    // menuItemAt() hitting its old rows on the title screen and swallows
    // the left-click that should open the main menu
    m_menus->setActive(MENUID_GAMEMENU, false);
    m_menus->setLastMenu(nullptr, 0, 0);
    CMenu &menu = *m_menus->get(MENUID_MAINMENU);
    menu.clear();

    int width = getWidth() * SCALE2X;
    int heigth = getHeight() * SCALE2X;

    if (width > 1024)
    {
        menu.setScaleX(4);
    }
    else if (width > 800)
    {
        menu.setScaleX(3);
    }
    else
    {
        menu.setScaleX(2);
    }

    if (heigth >= 900)
    {
        menu.setScaleY(5);
    }
    else if (heigth >= 700)
    {
        menu.setScaleY(4);
    }
    else if (heigth >= 600)
    {
        menu.setScaleY(3);
    }
    else
    {
        menu.setScaleY(2);
    }
    menu.addItem(CMenuItem("NEW GAME", MENU_ITEM_NEW_GAME));
    menu.addItem(CMenuItem("LOAD GAME", MENU_ITEM_LOAD_GAME))
        .disable(!isValidSavegame(getSavePath()));
    menu.addItem(CMenuItem("START LV: %.2d", 0, m_game->size() - 1, &m_startLevel))
        .setRole(MENU_ITEM_LEVEL);

#if !defined(__ANDROID__)
    menu.addItem(CMenuItem("OPTIONS", MENU_ITEM_OPTIONS));
    menu.addItem(CMenuItem("HIGH SCORES", MENU_ITEM_HISCORES));
#else
    menu.addItem(CMenuItem("HIGH SCORES", MENU_ITEM_HISCORES));
    menu.addItem(CMenuItem("QUIT", MENU_ITEM_QUIT));
#endif
    m_game->setMode(CGame::MODE_TITLE);

    if (m_config["theme"] != "")
        openMusic(m_config["theme"]);
}

/**
 * @brief Take a screenshot of the game canvas and save it to a file
 *
 */
void CRuntime::takeScreenshot()
{
    int w;
    int h;
    if (!SDL_GetRenderOutputSize(m_app.renderer, &w, &h))
    {
        LOGE("SDL_GetRenderOutputSize SDL_Error: %s", SDL_GetError());
        return;
    }

    CFrame bitmap(w, h);
    SDL_Surface *surface = SDL_RenderReadPixels(m_app.renderer, nullptr);
    if (!surface)
    {
        LOGE("SDL_RenderReadPixels SDL_Error: %s", SDL_GetError());
        return;
    }
    const char *name = SDL_GetPixelFormatName(surface->format);
    LOGI("Surface format: %s\n", name);

    SDL_Surface *conv = SDL_ConvertSurface(surface, SDL_PIXELFORMAT_ABGR8888);
    SDL_DestroySurface(surface);
    if (!conv)
    {
        LOGE("SDL_ConvertSurface SDL_Error: %s", SDL_GetError());
        return;
    }

    // Copy row by row to handle pitch differences between surface and bitmap
    const uint8_t *src = static_cast<const uint8_t *>(conv->pixels);
    uint32_t *dst = bitmap.getRGB().data();
    for (int y = 0; y < h; ++y)
    {
        memcpy(dst + y * w, src + y * conv->pitch, w * sizeof(uint32_t));
    }
    SDL_DestroySurface(conv);

    std::vector<uint8_t> png;
    if (!bitmap.toPng(png))
    {
        LOGE("screenshot png failed: %s", bitmap.getLastError());
        return;
    }
    CFileWrap file;
    char filename[64];
    const auto now = std::chrono::system_clock::now();
    const std::time_t currentTime = std::chrono::system_clock::to_time_t(now);
    const std::tm *localTime = std::localtime(&currentTime);
    if (!localTime)
    {
        LOGW("std::localtime failed; using untimed screenshot name");
        snprintf(filename, sizeof(filename), "screenshot.png");
    }
    else
    {
        snprintf(filename, sizeof(filename), "screenshot%.4d%.2d%.2d-%.2d%.2d%.2d.png",
                 localTime->tm_year + 1900,
                 localTime->tm_mon + 1,
                 localTime->tm_mday,
                 localTime->tm_hour,
                 localTime->tm_min,
                 localTime->tm_sec);
    }
    const std::string path = m_workspace + filename;
    if (file.open(path.c_str(), "wb"))
    {
        file.write(png.data(), png.size());
        file.close();
        if (!m_quiet)
            LOGI("screenshot saved: %s", path.c_str());
    }
    else
    {
        LOGE("can't write png: %s", path.c_str());
    }
}

/**
 * @brief Evaluate a string to determine if it contains a True value
 *
 * @param value
 * @return true
 * @return false
 */
bool CRuntime::isTrue(const std::string &value) const
{
    auto iequals = [](const std::string &a,
                      const std::string &b) {
        return std::equal(
            a.begin(), a.end(),
            b.begin(), b.end(),
            [](char a, char b) {
                return tolower(a) == tolower(b);
            });
    };
    return (iequals(value, "true")) ||
           (value == "1");
}

/**
 * @brief Initialize options from config
 *
 */
void CRuntime::initOptions()
{
    if (isTrue(m_config["hiscore_enabled"]))
    {
        enableHiScore();
    }

    if (isTrue(m_config["music_enabled"]))
    {
        enableMusic(true);
    }

    if (isTrue(m_config["fullscreen"]))
    {
        if (!m_quiet)
            LOGI("is full screen?");
        toggleFullscreen();
    }

#ifdef __EMSCRIPTEN__
    if (getValStore(ID_FULLSCREEN_OPERATOR) != 0 && !m_quiet)
        LOGW("fullscreen_operator=hardware is not available on web; using soft");
#endif

    if (!m_config["viewport"].empty() && !m_quiet)
    {
        // D27: static viewport removed; option kept as a graceful no-op.
        LOGW("config 'viewport=%s' is obsolete (dynamic camera only)", m_config["viewport"].c_str());
    }

    if (m_config["healthbar"] == "hearts")
    {
        m_healthBar = HEALTHBAR_HEARTHS;
    }
    else
    {
        m_healthBar = HEALTHBAR_CLASSIC;
    }

    if (isTrue(m_config["level_summary"]))
    {
        m_summaryEnabled = true;
    }

    if (isTrue(m_config["hardcore"]))
    {
        m_game->setDefaultLives(1);
    }

    m_trace = isTrue(m_config["trace"]);

    // level transition fx (docs/plans/level-transition-fx-plan.md Step 5):
    // Engine statics are written here, before the game loop starts, and
    // are read-only afterwards on both threads
    const std::string transition = m_config["transition"];
    if (transition.empty() || transition == "none")
        Engine::setScreenFx(Engine::FX_NONE);
    else if (transition == "shutter")
        Engine::setScreenFx(Engine::FX_SHUTTER);
    else if (transition == "dissolve")
        Engine::setScreenFx(Engine::FX_DISSOLVE);
    else
    {
        LOGW("config 'transition=%s' unknown (none|shutter|dissolve)", transition.c_str());
        Engine::setScreenFx(Engine::FX_NONE);
    }
    auto fxKnob = [this](const char *key, const int def) {
        const std::string v = m_config[key];
        if (v.empty())
            return def;
        const int n = std::atoi(v.c_str());
        if (n <= 0)
        {
            LOGW("config '%s=%s' invalid; using %d", key, v.c_str(), def);
            return def;
        }
        return n;
    };
    Engine::setScreenFxShutter(fxKnob("shutter_open", 8),
                               fxKnob("shutter_close", 8),
                               fxKnob("shutter_slats", 6));
    Engine::setScreenFxDissolve(fxKnob("dissolve_reveal", 20),
                                fxKnob("dissolve_cover", 20),
                                fxKnob("dissolve_churn", 12));
    // cover-tile stand-in during the dissolve churn hold (off by default)
    Engine::setScreenFxChurnAnim(isTrue(m_config["dissolve_churn_anim"]));
}

#ifdef __EMSCRIPTEN__
EM_JS(void, fix_canvas_css, (), {
    if (!Module || !Module.canvas)
        return;
    const c = Module.canvas;
    c.style.width = '100vw';
    c.style.height = '100vh';
    c.style.maxWidth = 'none';
    c.style.maxHeight = 'none';
    c.style.display = 'block';
    document.body.style.margin = '0';
    document.body.style.padding = '0';
    document.body.style.overflow = 'hidden';
    // Sync the canvas's internal pixel buffer to the displayed size.
    // Without this the canvas defaults to 300x150, causing a black screen.
    // On HiDPI laptops devicePixelRatio > 1, so the buffer must be scaled
    // by it; using CSS pixels alone leaves a buffer too small to hold the
    // 640x480 content, which renders as a blank/black screen.
    const dpr = typeof window.devicePixelRatio == 'number' ? window.devicePixelRatio : 1;
    const cssW = Math.round(getComputedStyle(c).width * dpr);
    const cssH = Math.round(getComputedStyle(c).height * dpr);
    if (cssW > 0 && cssH > 0)
    {
        c.width = cssW;
        c.height = cssH;
    }
});
#endif

/**
 * @brief  Function to toggle fullscreen mode on/off
 *
 */
void CRuntime::toggleFullscreen()
{
    LOGI("toggleFullscreen");
#ifdef __EMSCRIPTEN__

    fix_canvas_css();

    if (m_config["webfullscreen"] == "true")
    {
        if (!SDL_SetRenderLogicalPresentation(
                m_app.renderer,
                640, // logical width
                480, // logical height
                getLogicalPresentationMode(640, 480)))
        {
            LOGE("toggleFullscreen >> SDL_SetRenderLogicalPresentation error: %s", SDL_GetError());
        }
    }
    else
    {
        if (!m_app.isFullscreen)
        {
            EmscriptenFullscreenStrategy strategy{};
            strategy.scaleMode = EMSCRIPTEN_FULLSCREEN_SCALE_ASPECT;
            strategy.canvasResolutionScaleMode =
                EMSCRIPTEN_FULLSCREEN_CANVAS_SCALE_STDDEF;
            strategy.filteringMode =
                EMSCRIPTEN_FULLSCREEN_FILTERING_NEAREST;
            strategy.canvasResizedCallback = nullptr;
            strategy.canvasResizedCallbackUserData = nullptr;

            // HARD fullscreen — REQUIRED for itch.io
            emscripten_request_fullscreen_strategy(
                "#canvas",
                EM_TRUE, // lock pointer
                &strategy);
        }
        else
        {
            emscripten_exit_fullscreen();
        }

        refreshOutputViewport();
    }
    applyRezPresentation();

#else
    if (m_app.isFullscreen)
    {
        // Currently in fullscreen, switch to windowed
        LOGI("Switching to windowed mode.");
        if (!SDL_SetWindowFullscreen(m_app.window, 0)) // false means windowed mode
        {
            LOGE("Switching to windowed mode failed: %s", SDL_GetError());
        }

        // Restore original window size and position
        if (!SDL_SetWindowSize(m_app.window, m_app.windowedWidth, m_app.windowedHeigth))
        {
            LOGE("SDL_SetWindowSize failed: %s", SDL_GetError());
        }

        if (!SDL_SetWindowPosition(m_app.window, m_app.windowedX, m_app.windowedY))
        {
            LOGE("SDL_SetWindowPosition failed: %s", SDL_GetError());
        }
    }
    else
    {
        // Currently in windowed, switch to fullscreen
        LOGI("Switching to fullscreen desktop mode.");

        // Save current windowed position and size before going fullscreen
        SDL_GetWindowPosition(m_app.window, &m_app.windowedX, &m_app.windowedY);
        SDL_GetWindowSize(m_app.window, &m_app.windowedWidth, &m_app.windowedHeigth);

        applyFullscreenVideomode();
        if (!SDL_SetWindowFullscreen(m_app.window, SDL_WINDOW_FULLSCREEN))
        {
            LOGE("Switching to fullscreen mode failed: %s", SDL_GetError());
        }
        // Mode switches are asynchronous on some windowing systems: block
        // until the new mode is in effect so refreshOutputViewport() and
        // applyRezPresentation() below classify against the running mode.
        SDL_SyncWindow(m_app.window);
    }

    // update renderer state AFTER the switch
    refreshOutputViewport();
    applyRezPresentation();

#endif
    if (m_verbose)
    {
        int x, y, w, h;
        SDL_GetWindowPosition(m_app.window, &x, &y);
        SDL_GetWindowSize(m_app.window, &w, &h);
        LOGI("x:%d, y:%d, w:%d, h:%d", x, y, w, h);
    }
    m_app.isFullscreen = !m_app.isFullscreen;
    m_fullscreen = (int)m_app.isFullscreen;
}

/**
 * @brief resize the scroller for the intro screen
 *
 */
void CRuntime::resizeScroller()
{
    if (m_scroll)
        delete[] m_scroll;
    size_t len = scrollerBufSize();
    m_scroll = new char[len + 1];
    memset(m_scroll, ' ', len);
    m_scroll[len] = 0;
}

/**
 * @brief handle events for the title screen
 *
 */
void CRuntime::manageTitleScreen()
{
    if (m_gameMenuCooldown)
    {
        --m_gameMenuCooldown;
    }
    else if (m_keyStates[Key_Escape] ||
             m_keyStates[Key_Space] ||
             m_buttonState[BUTTON_START])
    {
        bool active = m_menus->isMenuActive(MENUID_MAINMENU);
        if (!active || !m_keyStates[Key_Space])
        {
            m_gameMenuCooldown = GAME_MENU_COOLDOWN;
            m_prompt = PROMPT_NONE;
            m_paused = false;
            m_keyStates[Key_Escape] = 0;
            m_keyStates[Key_Space] = 0;
            m_keyRepeters[Key_Escape] = 1;
            m_keyRepeters[Key_Space] = 1;
            m_buttonState[BUTTON_START] = 0;
            m_menus->setActive(MENUID_MAINMENU, !active);
            m_menus->setLastMenu(nullptr, 0, 0);
            return;
        }
    }

    if (!m_menus->isMenuActive(MENUID_MAINMENU))
        return;

    manageMenu(*m_menus->get(MENUID_MAINMENU));
}

/**
 * @brief handles the game menu
 *
 */
bool CRuntime::manageGameMenu()
{
    if (!m_menus->isMenuActive(MENUID_GAMEMENU))
        return false;
    return manageMenu(*m_menus->get(MENUID_GAMEMENU));
}

/**
 * @brief ESC/START "back" gate for the user/skill/options screens
 * (docs/plans/archive/esc-back-ui-plan.md §3.1)
 *
 * True when back is requested and the option cooldown has drained.
 * Consumes the inputs so the destination cannot re-trigger on the same
 * press; a held key is guarded by the destination's cooldown, exactly
 * like manageTitleScreen (keyReflector re-latches SDL auto-repeat).
 * Space is deliberately not a back key: manageMenu treats it as confirm.
 *
 * @return true if a back transition should happen this tick
 */
bool CRuntime::escBack()
{
    if (m_optionCooldown ||
        !(m_keyStates[Key_Escape] || m_buttonState[BUTTON_START]))
        return false;
    m_keyStates[Key_Escape] = 0;
    m_keyRepeters[Key_Escape] = 1; // KEY_NO_REPETE, parity manageTitleScreen
    m_buttonState[BUTTON_START] = 0;
    return true;
}

/**
 * @brief handles the option screen
 *
 */
void CRuntime::manageOptionScreen()
{
    // ESC/START back-navigation (esc-back-ui plan §3.2): GAMEMENU active
    // == options opened from the in-game menu (§2 invariant), so Q1
    // returns to MODE_PLAY with the menu still active -- drawScreen()
    // repaints the overlay. Title origin gets a light RETURN TO MAIN.
    // No setupTitleScreen(): it rebuilds the menu and resets the cursor.
    if (escBack())
    {
        if (m_menus->isMenuActive(MENUID_GAMEMENU))
            m_game->setMode(CGame::MODE_PLAY);
        else
        {
            m_menus->setActive(MENUID_MAINMENU, true);
            m_game->setMode(CGame::MODE_TITLE);
        }
        m_gameMenuCooldown = GAME_MENU_COOLDOWN;
        return;
    }
    manageMenu(*m_menus->get(MENUID_OPTIONMENU));
}

/**
 * @brief handles the user menu (character selection screen
 *
 */
void CRuntime::manageUserMenu()
{
    // ESC/START back-navigation (esc-back-ui plan §3.2): USERSELECT is
    // only entered from MAINMENU, so reactivating it restores the title
    // screen as it was -- menu open, cursor on the clicked item.
    if (escBack())
    {
        m_menus->setActive(MENUID_MAINMENU, true);
        m_game->setMode(CGame::MODE_TITLE);
        m_gameMenuCooldown = GAME_MENU_COOLDOWN;
        return;
    }
    manageMenu(*m_menus->get(MENUID_USERS));
}

/**
 * @brief Handle interractions with the menu
 *
 * @param menu
 */
bool CRuntime::manageMenu(CMenu &menu)
{

    CGame &game = *m_game;
    CMenuItem &item = menu.current();
    int oldValue = item.role() ? item.value() : 0;
    if (m_optionCooldown)
    {
        --m_optionCooldown;
    }
    else if (m_joyState[AIM_UP])
    {
        if (menu.up() && m_sound != nullptr)
            m_sound->play(SOUND_SPRING05);
        m_optionCooldown = DEFAULT_OPTION_COOLDOWN;
    }
    else if (m_joyState[AIM_DOWN])
    {
        if (menu.down() && m_sound != nullptr)
            m_sound->play(SOUND_SPRING05);
        m_optionCooldown = DEFAULT_OPTION_COOLDOWN;
    }
    else if (m_joyState[AIM_LEFT])
    {
        if (item.isDisabled())
        {
            // don't allow disabled item to be changed
            return false;
        }
        if (item.left() && m_sound != nullptr)
            m_sound->play(SOUND_0009);
        m_optionCooldown = DEFAULT_OPTION_COOLDOWN;
        m_joyState[AIM_LEFT] = KEY_RELEASED;
    }
    else if (m_joyState[AIM_RIGHT])
    {
        if (item.isDisabled())
        {
            // don't allow disabled item to be changed
            return false;
        }
        if (item.right() && m_sound != nullptr)
            m_sound->play(SOUND_0009);
        m_optionCooldown = DEFAULT_OPTION_COOLDOWN;
        m_joyState[AIM_RIGHT] = KEY_RELEASED;
    }
    else if (m_keyStates[Key_Space] ||
             m_keyStates[Key_Enter] ||
             // m_mouseButtons[SDL_BUTTON_LEFT] ||
             m_buttonState[BUTTON_A])
    {
        if (m_sound)
            m_sound->play(SOUND_POUF);
        if (item.role() == MENU_ITEM_NEW_GAME ||
            item.role() == MENU_ITEM_SKILL ||
            item.role() == MENU_ITEM_LEVEL)
        {
            if (menu.id() == MENUID_GAMEMENU)
            {
                setupTitleScreen();
                return true;
            }
            m_menus->setActive(MENUID_GAMEMENU, false);
            m_menus->setActive(MENUID_MAINMENU, false);
            // esc-back-ui plan §3.3: every fresh game starts from the
            // confirmed skill -- no stale ESC-saved highlight may leak in.
            m_skillCursorSaved = -1;
            game.resetStats();
            game.restartGame();
            game.setLevel(m_startLevel);
            initUserMenu();
            game.setMode(CGame::MODE_USERSELECT);
            clearKeyStates();
            m_optionCooldown = MAX_OPTION_COOLDOWN;
        }
        else if (item.role() == MENU_ITEM_HISCORES)
        {
            if (!m_scoresLoaded)
            {
                m_scoresLoaded = loadScores();
            }
            m_countdown = getValStore(ID_HISCORE_DELAY);
            game.setMode(CGame::MODE_HISCORES);
        }
        else if (item.role() == MENU_ITEM_LOAD_GAME &&
                 !item.isDisabled())
        {
            load();
            // m_gameMenuActive = false;
            m_menus->setActive(MENUID_GAMEMENU, false);
        }
        else if (item.role() == MENU_ITEM_SAVE_GAME)
        {
            save();
            // m_gameMenuActive = false;
            m_menus->setActive(MENUID_GAMEMENU, false);
        }
        else if (item.role() == MENU_ITEM_OPTIONS)
        {
            if (menu.id() == MENUID_MAINMENU)
                initOptionMenu().addItem(CMenuItem("RETURN TO MAIN MENU", MENU_ITEM_RETURN_MAIN));
            else if (menu.id() == MENUID_GAMEMENU)
                initOptionMenu().addItem(CMenuItem("RETURN TO GAME", MENU_ITEM_RETURN_TO_GAME));
            m_game->setMode(CGame::MODE_OPTIONS);
            m_optionCooldown = DEFAULT_OPTION_COOLDOWN;
        }
        else if (item.role() == MENU_ITEM_RETURN_MAIN)
        {
            setupTitleScreen();
            m_game->setMode(CGame::MODE_TITLE);
            m_optionCooldown = DEFAULT_OPTION_COOLDOWN;
        }
        else if (item.role() == MENU_ITEM_RETURN_TO_GAME)
        {
            // m_gameMenuActive = false;
            m_menus->setActive(MENUID_GAMEMENU, false);
            m_game->setMode(CGame::MODE_PLAY);
        }
        else if (item.role() == MENU_ITEM_SELECT_USER)
        {
            int userID = item.userData();
            game.setUserID(userID);
            // Hunter traits (docs/plans/hunter-traits-plan.md §3.2): the
            // new-game flow above ran restartGame()/resetStatsUponDeath()
            // BEFORE selection, so re-seed lives + loadout for the confirmed
            // hunter -- the stale-user seeds must not ride into the run.
            game.setLives(game.defaultLives() + CGame::hunterTrait(userID).livesDelta);
            game.seedHunterLoadout();
            m_game->setMode(CGame::MODE_SKLLSELECT);
            initSkillMenu();
            // esc-back-ui plan §3.3 (Q3): restore the transient highlight
            // saved on the ESC round trip; initSkillMenu() re-snaps the
            // cursor to the last confirmed skill otherwise.
            if (m_skillCursorSaved >= 0)
                m_menus->get(MENUID_SKILLS)->setCurrent(m_skillCursorSaved);
            loadColorMaps(userID);
            m_optionCooldown = MAX_OPTION_COOLDOWN;
        }
        else if (item.role() == MENU_ITEM_SKILLGROUP)
        {
            openMusicForLevel(m_startLevel);
            // m_gameMenuActive = false;
            m_menus->setActive(MENUID_GAMEMENU, false);
            beginLevelIntro(CGame::MODE_LEVEL_INTRO);
            m_skill = item.userData();
            game.setSkill(m_skill);
            m_optionCooldown = DEFAULT_OPTION_COOLDOWN;
        }
        else if (item.role() == MENU_ITEM_QUIT)
        {
            m_isRunning = false;
        }
        else if (item.role() == MENU_ITEM_RESET_MAP)
        {
            game.addHealth(-4096);
            m_optionCooldown = MAX_OPTION_COOLDOWN;
            m_menus->setActive(MENUID_GAMEMENU, false);
            m_game->setMode(CGame::MODE_PLAY);
            // m_game->killPlayer();
        }
    }

    if (item.role() == MENU_ITEM_MUSIC &&
        oldValue != item.value())
    {
        item.value() ? stopMusic() : startMusic();
    }
    else if (item.role() == MENU_ITEM_MUSIC_VOLUME &&
             oldValue != item.value())
    {
        int volume = std::min(item.value() * MUSIC_VOLUME_STEPS,
                              static_cast<int>(MUSIC_VOLUME_MAX));
        m_music->setVolume(volume);
    }
    else if (item.role() == MENU_ITEM_SND_VOLUME &&
             oldValue != item.value())
    {
        int volume = std::min(item.value() * MUSIC_VOLUME_STEPS,
                              static_cast<int>(MUSIC_VOLUME_MAX));
        m_sound->setVolume(volume);
    }
    else if (item.role() == MENU_ITEM_RESOLUTION &&
             oldValue != item.value())
    {
        Rez &rez = m_resolutions[item.value()];
        resize(rez.w, rez.h);
    }
    else if (item.role() == MENU_ITEM_FULLSCREEN &&
             oldValue != item.value())
    {
        toggleFullscreen();
    }

    m_buttonState[BUTTON_A] = BUTTON_RELEASED;
    return true;
}

void CRuntime::setStartLevel(int level)
{
    m_startLevel = level;
}

bool CRuntime::fileExists(const std::string &name) const
{
    // return (access(name.c_str(), F_OK) != -1);
    SDL_PathInfo info;
    return SDL_GetPathInfo(name.c_str(), &info);
}

const std::string CRuntime::getSavePath() const
{
#ifdef __EMSCRIPTEN__
    return m_workspace + SAVEGAME_FILE;
#else
    return m_workspace + SAVEGAME_FILE;
#endif
}

void CRuntime::resizeGameMenu()
{
    CMenu &menu = *m_menus->get(MENUID_GAMEMENU);
    if (getWidth() > MIN_WIDTH_FULL)
    {
        menu.setScaleX(2);
    }
    else
    {
        menu.setScaleX(1);
    }
}

/**
 * @brief Toggle Game Menu On/Off (show/hide)
 *
 */
void CRuntime::toggleGameMenu()
{
    // m_gameMenuActive = !m_gameMenuActive;
    m_menus->toggleMenuActive(MENUID_GAMEMENU);
    CMenu &menu = *m_menus->get(MENUID_GAMEMENU);
    menu.clear();
    menu.setScaleX(2);
    menu.setScaleY(2);
    menu.addItem(CMenuItem("NEW GAME", MENU_ITEM_NEW_GAME));
    menu.addItem(CMenuItem("LOAD GAME", MENU_ITEM_LOAD_GAME))
        .disable(!isValidSavegame(getSavePath()));
    menu.addItem(CMenuItem("SAVE GAME", MENU_ITEM_SAVE_GAME));
    menu.addItem(CMenuItem("RESET MAP", MENU_ITEM_RESET_MAP));
#if !defined(__ANDROID__)
    menu.addItem(CMenuItem("OPTIONS", MENU_ITEM_OPTIONS));
#endif
    menu.addItem(CMenuItem("RESUME GAME", MENU_ITEM_RETURN_TO_GAME));
}

/**
 * @brief Initialize controller devices
 *
 * @return true
 * @return false
 */
bool CRuntime::initControllers()
{
    if (!m_quiet)
        LOGI("initControllers()");

    // Initialize SDL's video and game controller subsystems
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD))
    {
        LOGE("SDL could not initialize gamepad! SDL_Error: %s", SDL_GetError());
        return false;
    }

    // Check for connected controllers initially
    // SDL3 enumeration APIs return instance IDs, not array positions.
    int count = 0;
    SDL_JoystickID *joysticks = SDL_GetJoysticks(&count);
    if (!joysticks)
    {
        LOGW("SDL_GetJoysticks failed: %s", SDL_GetError());
    }
    else
    {
        for (int i = 0; i < count; ++i)
        {
            if (SDL_IsGamepad(joysticks[i]))
            {
                SDL_Gamepad *controller = SDL_OpenGamepad(joysticks[i]);
                if (controller)
                {
                    m_gameControllers.emplace_back(controller);
                    if (!m_quiet)
                        LOGI("Opened Game Controller: %d: %s", joysticks[i],
                             SDL_GetGamepadName(controller));
                }
                else
                {
                    LOGE("Could not open game controller:%d! SDL_Error: %s", joysticks[i],
                         SDL_GetError());
                }
            }
        }
        SDL_free(joysticks);
    }
    if (m_gameControllers.empty())
    {
        LOGW("No game controllers found. Connect one now!");
    }

    const std::string controllerDB = AssetMan::getPrefix() + m_config["controllerdb"];
    if (!m_config["controllerdb"].empty() &&
        SDL_AddGamepadMappingsFromFile(controllerDB.c_str()) == -1)
    {
        LOGW("SDL_AddGamepadMappingsFromFile error: %s", SDL_GetError());
    }

    return true;
}

bool CRuntime::isRunning() const
{
    return m_isRunning;
}

void CRuntime::init(CMapArch *maparch, int index)
{
    CGameMixin::init(maparch, index);
    resizeScroller();
    if (isTrue(m_config["betaui"]))
    {
        m_ui.show();
    }
}

size_t CRuntime::scrollerBufSize()
{
    return getWidth() / FONT_SIZE;
}

/**
 * @brief Initialize Option Menu
 *
 * @return CMenu&
 */
CMenu &CRuntime::initOptionMenu()
{
    CMenu &menu = *m_menus->get(MENUID_OPTIONMENU);
    menu.setScaleY(2);
    menu.setScaleX(1);
    menu.clear();
    menu.addItem(CMenuItem("MUSIC VOLUME: %d%%", 0, 10, &m_musicVolume, 0, 10))
        .setRole(MENU_ITEM_MUSIC_VOLUME);
    menu.addItem(CMenuItem("SOUND VOLUME: %d%%", 0, 10, &m_sndVolume, 0, 10))
        .setRole(MENU_ITEM_SND_VOLUME);
#if !defined(__EMSCRIPTEN__) && !defined(__ANDROID__)
    char tmp[16];
    std::vector<std::string> resolutions;
    for (const auto &rez : m_resolutions)
    {
        snprintf(tmp, sizeof(tmp), "%dx%d", rez.w, rez.h);
        resolutions.emplace_back(tmp);
    }
    menu.addItem(CMenuItem("SCREEN: %s", resolutions, &m_resolution))
        .setRole(MENU_ITEM_RESOLUTION);
    menu.addItem(CMenuItem("DISPLAY: %s", {"WINDOWED", "FULLSCREEN"}, &m_fullscreen))
        .setRole(MENU_ITEM_FULLSCREEN);
#endif
    if (!m_gameControllers.empty())
    {
        addGamePadOptions(menu);
    }

    return menu;
}

void CRuntime::addGamePadOptions(CMenu &menu)
{
    menu.addItem(CMenuItem("X-AXIS SENSITIVITY: %d%%", 0, 10, &m_xAxisSensitivity, 0, 10))
        .setRole(MENU_ITEM_X_AXIS_SENTIVITY);
    menu.addItem(CMenuItem("Y-AXIS SENSITIVITY: %d%%", 0, 10, &m_yAxisSensitivity, 0, 10))
        .setRole(MENU_ITEM_Y_AXIS_SENTIVITY);
}

/**
 * @brief Initialize the User Selection Menu Options
 *
 * @return CMenu&
 */

CMenu &CRuntime::initUserMenu()
{
    CMenu &menu = *m_menus->get(MENUID_USERS);
    menu.disableCaret();
    menu.clear();
    menu.setScaleY(2);
    menu.setScaleX(1);
    for (size_t i = 0; i < m_userNames.size(); ++i)
    {
        menu.addItem(CMenuItem(m_userNames[i].c_str(), MENU_ITEM_SELECT_USER)).setUserData(static_cast<int>(i));
    }
    return menu;
}

/**
 * @brief Create a list of available resolutions
 *
 */
void CRuntime::createResolutionList()
{
    // Get all connected displays
    int numDisplays = 0;
    SDL_DisplayID *display = SDL_GetDisplays(&numDisplays);
    if (!display || numDisplays <= 0)
    {
        LOGE("No displays found: %s", SDL_GetError());
        SDL_free(display);
        return;
    }

    const int displayIndex = 0;
    int numModes = 0;
    SDL_DisplayMode **modes = SDL_GetFullscreenDisplayModes(display[displayIndex], &numModes);
    SDL_free(display);
    if (!modes || numModes < 1)
    {
        LOGE("SDL_GetFullscreenDisplayModes failed: %s", SDL_GetError());
        SDL_free(modes);
        return;
    }
    m_resolutions.clear();
    int pw = -1;
    int ph = -1;
    for (int i = 0; i < numModes; ++i)
    {
        const SDL_DisplayMode &mode = *modes[i];
        // ignore anything larger than 720p, and anything too small to play;
        // the menu indexes m_resolutions directly so filtering belongs here
        if (mode.w > 1280 || mode.h > 800 || mode.w < 640)
            continue;
        if (mode.w != pw || mode.h != ph)
            m_resolutions.emplace_back(Rez{mode.w, mode.h});
        pw = mode.w;
        ph = mode.h;
    }
    SDL_free(modes);
}

/**
 * @brief Find resolution index in list of available resolutions
 *
 * @return int
 */
int CRuntime::findResolutionIndex()
{
    const int w = getWidth() * 2;
    const int h = getHeight() * 2;
    int i = 0;
    for (const auto &rez : m_resolutions)
    {
        if (rez.h == h && rez.w == w)
        {
            if (!m_quiet)
                LOGI("found resolution %dx%d: %d", w, h, i);
            return i;
        }
        ++i;
    }
    if (!m_quiet)
        LOGI("new resolution %dx%d: %d", w, h, i);
    m_resolutions.emplace_back(Rez{w, h});
    return i;
}

/**
 * @brief resize canvas. the provided values will be divided by 2
 *
 * @param w window width
 * @param h window height
 */
void CRuntime::resize(int w, int h)
{
    if (m_verbose && !m_quiet)
        LOGI("switch to: %dx%d", w, h);

    // Save fullscreen state and exit if active — changing window size
    // while fullscreen leaves an inconsistent state
    bool wasFullscreen = m_app.isFullscreen;
    if (wasFullscreen)
    {
        if (!SDL_SetWindowFullscreen(m_app.window, 0))
        {
            LOGE("Failed to exit fullscreen before resize: %s", SDL_GetError());
            return;
        }
    }

    setWidth(w / 2);
    setHeight(h / 2);
    SDL_SetWindowSize(m_app.window, w, h);
    auto oldTexture = m_app.texture;
    m_app.texture = SDL_CreateTexture(
        m_app.renderer,
        SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, getWidth(), getHeight());
    if (m_app.texture == nullptr)
    {
        LOGE("Failed to create texture: %s", SDL_GetError());
        return;
    }
    SDL_DestroyTexture(oldTexture);
    if (m_bitmap)
    {
        delete m_bitmap;
    }
    m_bitmap = new CFrame(getWidth(), getHeight());
    resizeScroller();
    m_engine->resize(w, h);
    m_app.windowedWidth = w;
    m_app.windowedHeigth = h;

    // Restore fullscreen state if it was active
    if (wasFullscreen)
    {
#ifndef __EMSCRIPTEN__
        applyFullscreenVideomode();
#endif
        if (!SDL_SetWindowFullscreen(m_app.window, SDL_WINDOW_FULLSCREEN))
        {
            LOGE("Failed to re-enter fullscreen after resize: %s", SDL_GetError());
        }
        // See toggleFullscreen(): block until the mode switch took effect.
        SDL_SyncWindow(m_app.window);
        // Re-apply logical presentation
        SDL_SetRenderLogicalPresentation(
            m_app.renderer,
            w,
            h,
            getLogicalPresentationMode(w, h));
    }
    else
    {
        // Not fullscreen — still update logical presentation
        SDL_SetRenderLogicalPresentation(
            m_app.renderer,
            w,
            h,
            getLogicalPresentationMode(w, h));
    }
}

/**
 * @brief list all available resolution
 *
 * @param displayIndex
 */
void CRuntime::listResolutions(int displayIndex)
{
    // Get all connected displays
    int numDisplays = 0;
    SDL_DisplayID *display = SDL_GetDisplays(&numDisplays);
    if (!display || displayIndex < 0 || displayIndex >= numDisplays)
    {
        LOGE("No displays found: %s", SDL_GetError());
        SDL_free(display);
        return;
    }

    int numModes = 0;
    SDL_DisplayMode **modes = SDL_GetFullscreenDisplayModes(display[displayIndex], &numModes);
    SDL_free(display);
    if (!modes || numModes < 1)
    {
        LOGE("SDL_GetFullscreenDisplayModes failed:%s", SDL_GetError());
        SDL_free(modes);
        return;
    }

    if (!m_quiet)
        LOGI("Available display modes:");
    for (int i = 0; i < numModes; ++i)
    {
        const SDL_DisplayMode &mode = *modes[i];
        if (!m_quiet)
            LOGI("Mode %d: %dx%d @ %fHz", i, mode.w, mode.h, mode.refresh_rate);
    }
    SDL_free(modes);
}

/**
 * @brief Enable or disable verbose
 *
 * @param enable
 */
void CRuntime::setVerbose(bool enable)
{
    m_verbose = enable;
}

/**
 * @brief Notify the runtime that ESC was pressed. this is only relevant for the web version
 *
 */
void CRuntime::notifyExitFullScreen()
{
    m_app.isFullscreen = false;
    m_fullscreen = m_app.isFullscreen;
}

/**
 * @brief check if all the music files are present, this only applies to desktop version
 *        because remote files cannot reliably be tested.
 *
 * @return true
 * @return false
 */
bool CRuntime::checkMusicFiles()
{
    bool result = true;
    for (const auto &file : m_musicFiles)
    {
        std::string music = getMusicPath(file);
        if (!fileExists(music))
        {
            LOGE("*** File not found: %s", music.c_str());
            result = false;
        }
    }
    return result;
}

/**
 * @brief Full path to the music file
 *
 * @param filename
 * @return std::string
 */
std::string CRuntime::getMusicPath(const std::string &filename)
{
#ifdef __EMSCRIPTEN__
    const std::string music = endswith(filename.c_str(), ".xm") ? AssetMan::getPrefix() + std::string("musics/") + filename : filename;
#else
    const std::string music = AssetMan::getPrefix() + std::string("musics/") + filename;
#endif
    return music;
}

/**
 * @brief Load the corresponding ColorMap for a player sprite
 *
 * @param userID
 */
void CRuntime::loadColorMaps(const int userID)
{
    if (userID < 0 || userID >= static_cast<int>(m_userNames.size()))
    {
        LOGW("loadColorMaps: user id %d out of range (max %d)", userID,
             static_cast<int>(m_userNames.size()) - 1);
        return;
    }
    std::string name = m_userNames[userID];
    std::string path = AssetMan::getPrefix() + "colormaps/" + name + ".ini";
    CFileWrap file;
    data_t data = AssetMan::read(path, true);
    if (!data.empty())
    {
        parseColorMaps(reinterpret_cast<char *>(data.data()), m_colormaps);
        m_engine->updateColorMaps(m_colormaps);
    }
    else
    {
        LOGE("can't read %s", path.c_str());
    }
}

/**
 * @brief Formely enter the game. This can be directly or after leaving ClickStart screen
 *
 */
void CRuntime::enterGame()
{
    if (!m_quiet)
        LOGI("enterGame()");
    initMusic();
    initSounds();
    initControllers();
    setupTitleScreen();
}

/**
 * @brief Manage Post Level Summary Screen
 *
 */
void CRuntime::manageLevelSummary()
{
    const bool pressed = m_keyStates[Key_Space] ||
                         m_keyStates[Key_Enter] ||
                         m_buttonState[BUTTON_A] ||
                         m_mouseButtons[SDL_BUTTON_LEFT];
    if (!pressed)
    {
        m_summaryKeyReleased = true; // ready for the next fresh press
        return;
    }
    if (m_countdown != 0 || !m_summaryKeyReleased)
    {
        return;
    }
    if (!m_engine->summaryAnimDone())
    {
        // first fresh press reveals the whole summary; the continue press
        // must come after a release
        m_engine->skipLevelSummaryAnim();
        m_summaryKeyReleased = false;
        return;
    }
    // resume to next level
    nextLevel();
}

/**
 * @brief Change game music for specific situation
 *
 * @param mode
 */
void CRuntime::changeMoodMusic(CGame::GameMode mode)
{
    if (mode == CGame::MODE_GAMEOVER)
    {
        openMusic(m_config["gameover_theme"]);
    }
    else if (mode == CGame::MODE_YOU_WIN)
    {
        openMusic(m_config["victory_theme"]);
    }
    else if (mode == CGame::MODE_RESTART)
    {
        // openMusic("death.ogg");
    }
    else if (mode == CGame::MODE_PLAY)
    {
        openMusicForLevel(m_game->level());
    }
    else if (mode == CGame::MODE_LEVEL_INTRO)
    {
    }
}

void CRuntime::manageSkillMenu()
{
    // ESC/START back-navigation (esc-back-ui plan §3.2/§3.3, Q3): save
    // the transient highlight so SELECT_USER can restore it on the way
    // back in. The user menu object was never cleared -- items and
    // cursor survive the mode switch.
    if (escBack())
    {
        m_skillCursorSaved = m_menus->get(MENUID_SKILLS)->index();
        m_game->setMode(CGame::MODE_USERSELECT);
        m_optionCooldown = MAX_OPTION_COOLDOWN;
        return;
    }
    manageMenu(*m_menus->get(MENUID_SKILLS));
}

void CRuntime::initSkillMenu()
{
    CMenu &menu = *m_menus->get(MENUID_SKILLS);
    menu.clear();
    menu.setScaleX(2);
    menu.setScaleY(2);
    menu.addItem(CMenuItem("EASY", MENU_ITEM_SKILLGROUP).setUserData(SKILL_EASY));
    menu.addItem(CMenuItem("NORMAL", MENU_ITEM_SKILLGROUP).setUserData(SKILL_NORMAL));
    menu.addItem(CMenuItem("HARD", MENU_ITEM_SKILLGROUP).setUserData(SKILL_HARD));
    menu.setCurrent(m_skill);
}

void CRuntime::clearVJoyStates()
{
    memset(m_vjoyState, 0, sizeof(m_vjoyState));
}

void CRuntime::clearMouseButtons()
{
    memset(m_mouseButtons, 0, sizeof(m_mouseButtons));
}

Rez CRuntime::getScreenSize()
{
    const SDL_DisplayID display = SDL_GetPrimaryDisplay();
    const SDL_DisplayMode *mode = SDL_GetDesktopDisplayMode(display);
    if (!mode)
    {
        LOGW("SDL_GetDesktopDisplayMode failed: %s", SDL_GetError());
        return Rez{0, 0};
    }
    return Rez{mode->w, mode->h};
}

Rez CRuntime::getWindowSize()
{
    int w;
    int h;
    if (!SDL_GetWindowSizeInPixels(m_app.window, &w, &h))
    {
        LOGE("SDL_GetWindowSizeInPixels failed ! SDL_Error: %s", SDL_GetError());
    }
    return Rez{w, h};
}

CRuntime::pos_t CRuntime::windowPos2texturePos(posF_t pos)
{
#if defined(__ANDROID__)
    rect_t safeRect = getSafeAreaWindow();
    pos.x -= safeRect.x;
    pos.y -= safeRect.y;
    float w = getWidth();
    float h = getHeight();
    return {.x = static_cast<int>(w * pos.x / safeRect.width), .y = static_cast<int>(h * pos.y / safeRect.height)};
#else
    return {
        static_cast<int>(pos.x) / PIXEL_SCALE,
        static_cast<int>(pos.y) / PIXEL_SCALE,
    };
#endif
}

void CRuntime::onOrientationChange()
{
    Rez rez = getScreenSize();
    bool isLandscape = rez.w > rez.h;
    if (!m_quiet)
        LOGI("Orientation changed - %s mode", isLandscape ? "Landscape" : "Portrait");
}

rect_t CRuntime::getSafeAreaWindow()
{
    SDL_Rect safe = {};
    if (!SDL_GetWindowSafeArea(m_app.window, &safe))
    {
        LOGE("SDL_GetWindowSafeArea() failed; error: %s", SDL_GetError());
    }
    return rect_t{
        safe.x,
        safe.y,
        safe.w,
        safe.h,
    };
}

rect_t CRuntime::windowRect2textureRect(const rect_t &wRect)
{
    Rez rez = getWindowSize();
    float w = (float)getWidth() * 2;
    // float h = (float)getHeight() * 2;
    auto _c = [rez, w](auto u) {
        return static_cast<int>(w * (float)u / rez.w);
    };
    return rect_t{
        _c(wRect.x),
        _c(wRect.y),
        _c(wRect.width),
        _c(wRect.height),
    };
}

/**
 * @brief Initialize the VirtualKeyboard UI (android)
 *
 */

void CRuntime::onSDLQuit()
{
#ifdef __EMSCRIPTEN__
    emscripten_cancel_main_loop();
    SDL_Delay(300);
#else
    if (m_app.isFullscreen)
    {
        toggleFullscreen();
    }
#endif
    if (!m_quiet)
        LOGI("SDL_QUIT");
    m_isRunning = false;
}

bool CRuntime::loadAppIcon()
{
    const std::string iconFile = AssetMan::getPrefix() + m_config["icon"];
    CFrameSet frames;
    data_t data = AssetMan::read(iconFile);
    if (!data.empty())
    {
        CFileMem mem;
        mem.replace(data.data(), data.size());
        if (frames.extract(mem) && frames.getSize() != 0)
        {
            CFrame &frame = *frames[0];
            SDL_Surface *surface = SDL_CreateSurfaceFrom(
                frame.width(), frame.height(), SDL_PIXELFORMAT_RGBA32, frame.getRGB().data(), frame.width() * sizeof(uint32_t));
            SDL_SetWindowIcon(m_app.window, surface);
            SDL_DestroySurface(surface);
        }
        return true;
    }
    return false;
}

#ifdef __EMSCRIPTEN__
EM_JS(int, pollGamepadButtons, (), {
    const gp = navigator.getGamepads()[0];
    if (!gp)
        return;
    let i = 0;
    let buttonMask = 0;
    for (const button of gp.buttons)
    {
        if (button.pressed)
        {
            buttonMask |= (1 << i);
        }
        ++i;
        if (i == 31)
            break;
    }
    return buttonMask;
});

void CRuntime::readGamePadJs()
{
    int buttonMask = pollGamepadButtons();
    if (buttonMask && (m_game->mode() == CGame::MODE_CLICKSTART))
    {
        enterGame();
    }
    else if (buttonMask && isTrue(m_config["trace"]))
    {
        LOGI("buttons: %.4x", buttonMask);
    }
    for (int i = 0; i < Button_Count; ++i)
    {
        if (buttonMask & (1 << i))
        {
            m_buttonState[i] = BUTTON_PRESSED;
        }
        else
        {
            m_buttonState[i] = BUTTON_RELEASED;
        }
    }
}

void CRuntime::mountFS()
{
    EM_ASM(
        // Make a directory other than '/'
        FS.mkdir('/offline');
        // Then mount with IDBFS type
        FS.mount(IDBFS, {autoPersist : true}, '/offline');

        // Then sync
        FS.syncfs(true, function(err) {
            //console.log(FS.readdir('/offline'));
            err ? console.log(err) : null; })

    );
}
#endif

bool CRuntime::saveToFile(const std::string filepath, const std::string name)
{
    if (!m_quiet)
        LOGI("writing: %s", filepath.c_str());
    CFileWrap tfile;
    if (tfile.open(filepath.c_str(), "wb"))
    {
        if (!write(tfile, name))
        {
            LOGE("failed to write file: %s", filepath.c_str());
            return false;
        }
        tfile.close();
#ifdef __EMSCRIPTEN__
        EM_ASM(
            FS.syncfs(function(err) {
                // Error
                err ? console.log(err) : null;
            }));
#endif
    }
    else
    {
        LOGE("can't write: %s", filepath.c_str());
        return false;
    }
    return true;
}

bool CRuntime::loadFromFile(const std::string filepath, std::string &name)
{
    if (!m_quiet)
        LOGI("reading: %s", filepath.c_str());
    CFileWrap sfile;
    if (sfile.open(filepath.c_str(), "rb"))
    {
        if (!read(sfile, name))
        {
            sfile.close();
            LOGE("incompatible file: %s", filepath.c_str());
            return false;
        }
        sfile.close();
    }
    else
    {
        LOGE("can't read: %s", filepath.c_str());
        return false;
    }
    return true;
}

bool CRuntime::isValidSavegame(const std::string &filepath)
{
    CFileWrap sfile;
    auto readfile = [&sfile](auto ptr, auto size) -> bool {
        return sfile.read(ptr, size) == IFILE_OK;
    };

    if (!fileExists(filepath))
    {
        LOGW("savegame `%s` doesn't exists", filepath.c_str());
        return false;
    }

    if (sfile.open(filepath, "rb"))
    {
        char sig[4];
        uint32_t version;
        _R(sig, sizeof(sig));
        _R(&version, sizeof(version));
        sfile.close();
        if (!CGame::validateSignature(sig, version))
        {
            LOGW("savegame invalid signature");
            return false;
        }
        return true;
    }

    LOGE("couldn't read %s", filepath.c_str());
    return false;
}

void CRuntime::initEngine()
{
    // Renderer selection (renderer split Step 4): [config] renderer=software
    // drives the game scene with the SDL-free EngineSW backend (presented
    // via the shared renderer); anything else keeps the hardware backend.
    const std::string renderer = m_config.count("renderer") ? m_config["renderer"] : "hardware";
    if (renderer == "software")
    {
        // the host provides the SW implementation object; the mixin and the
        // frame loop share it through the abstract Engine view (Step 7).
        m_engineSW = std::make_unique<EngineSW>(*this);
        EngineSW &sw = *m_engineSW;
        sw.setSDLRenderer(m_app.renderer);
        sw.resize(getWidth(), getHeight());
        // present uploads a whole-frame texture each frame; vsync would
        // throttle the loop
        SDL_SetRenderVSync(m_app.renderer, 0);
        m_engine = m_engineSW.get();
        if (!m_quiet)
            LOGI("engine backend: software (SDL present vsync=off)");
    }
    else
    {
        if (renderer != "hardware")
            LOGW("unknown renderer '%s'; using hardware", renderer.c_str());
        m_engineHW = std::make_unique<EngineHW>(m_app.renderer, m_app.window, m_assetFiles, m_animator, m_menus.get(), this, getWidth(), getHeight());
        m_engine = m_engineHW.get();
    }
}

void CRuntime::initLevelSummary()
{
    m_engine->initLevelSummary();
}

void CRuntime::enterSplash()
{
    m_game->setMode(CGame::MODE_SPLASH);
    m_countdown = Engine::SPLASH_DURATION;
}

void CRuntime::manageSplash()
{
    if (m_countdown == 0)
        enterGame();
}