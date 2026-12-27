# fullscreen upgrade

## what is needed?

- new toggle in valstore.json: fullscreen_operator
- fullscreen_operator 
    - soft (default, no resolution change)
    - hardware (not availble for WASM)

- implement the new hardware videomode change for full screen operation
- gate this new fullscreen_operator with the toggle

# implementation

## survey (what exists today)

- `CRuntime::toggleFullscreen()` (src/runtime.cpp:2043) is the single
  choke point: F5 (gamemixin.cpp:766-768), the DISPLAY menu item
  (runtime.cpp:2463-2467), and startup `fullscreen` config / `-f`
  (initOptions runtime.cpp:1939-1944 <- main.cpp:435-438) all route
  through it.
- Desktop path today: `SDL_SetWindowFullscreen(window, SDL_WINDOW_FULLSCREEN)`
  with no mode pre-set. Per the vendored SDL3 header
  (external/SDL3/include/SDL3/SDL_video.h:2405-2410), fullscreen without a
  mode is **borderless fullscreen desktop** — the display mode never
  changes. That is exactly the "soft" operator; today's behaviour is the
  soft default.
- The SDL3 hook for a real videomode change is
  `SDL_SetWindowFullscreenMode(window, mode)` (SDL_video.h:1036-1069): a
  mode from `SDL_GetFullscreenDisplayModes()` selects an exclusive
  fullscreen mode, NULL selects borderless.
  `SDL_GetClosestFullscreenDisplayMode()` (SDL_video.h:870-899) finds the
  closest mode equal-or-larger than the request (size first priority).
- `m_resolutions` (`createResolutionList()`, runtime.cpp:2682) is already
  built from `SDL_GetFullscreenDisplayModes()` — the SCREEN menu list and
  the hardware mode picker would share one source.
- valstore recipe: docs/briefs/valstore-settings.md step 5 (enum id +
  `g_valDefs` row + json entry + read at the use site).
- init order: valstore loads inside `init()` (runtime.cpp:1344-1349)
  before `initOptions()` runs (main.cpp:452 -> 454), so a web warning in
  `initOptions()` can read the stored operator.

## design

- `ID_FULLSCREEN_OPERATOR` in valstore: `0 = soft` (default, current
  behaviour), `!= 0 = hardware` — same two-state convention as
  ID_SCROLL_TEXT_ITALIC & friends; the file test pins the {0,1} domain.
- hardware: before every fullscreen *entry*, pick the closest display mode
  to the currently selected SCREEN resolution and set it with
  `SDL_SetWindowFullscreenMode()`; then enter fullscreen as today. Any
  failure (no modes, SDL refuses) -> LOGW + NULL mode -> soft fallback, so
  fullscreen always works.
- soft: `SDL_SetWindowFullscreenMode(window, NULL)` -> borderless, exactly
  today's behaviour.
- The mode is re-applied on every entry (helper below), so the
  fullscreen -> resize -> fullscreen round trip in `resize()`
  (runtime.cpp:2759-2807) stays consistent — after a SCREEN change while
  fullscreen, the mode is re-picked for the new resolution. No reset on
  exit is needed: the stored mode is only consulted when entering
  fullscreen, and every entry re-applies it.
- Aspect reference (Q3 ruling: fix here): `getLogicalPresentationMode()`
  classifies STRETCH/LETTERBOX against the mode *actually in effect* —
  `SDL_GetCurrentDisplayMode()` while the window is fullscreen,
  `SDL_GetDesktopDisplayMode()` otherwise — so a hardware mode whose
  aspect differs from desktop native is not misclassified (old code could
  stretch 16:9 content into a 4:3 running mode). The fullscreen test uses
  `SDL_GetWindowFlags()` ground truth, not `m_app.isFullscreen`: that flag
  flips at the *end* of `toggleFullscreen()`, after
  `applyRezPresentation()` already ran (runtime.cpp:2126-2137).
- WASM: the `#ifdef __EMSCRIPTEN__` branch of `toggleFullscreen()` is not
  touched — hardware is structurally unavailable there; `initOptions()`
  logs a warning when the operator asks for hardware on web.
- Android compiles the desktop branch; if the platform exposes no modes
  the failure fallback degrades to soft (no extra gate).
- No ENGINE_VERSION bump: valstore is not serialized state and no
  CActor/CMap/CLayer member changes (AGENTS.md rule not triggered).

## steps

1. **valstore** (src/valstore.h, src/valstore.cpp, data/valstore.json)
   - `ID_FULLSCREEN_OPERATOR` in `ValStoreId`, before `ID_VALSTORE_COUNT`.
   - `{ID_FULLSCREEN_OPERATOR, "ID_FULLSCREEN_OPERATOR", 0}` in `g_valDefs`
     (default 0 = soft; behaviour without the json file is unchanged).
   - json entry: `value` 0, `original_name` `ID_FULLSCREEN_OPERATOR`,
     `source` `src/runtime.cpp`, description "0 = soft (borderless
     fullscreen, no resolution change), 1 = hardware (exclusive videomode,
     closest mode to the selected SCREEN resolution); not available on
     WASM (soft)".

2. **helper** (src/runtime.h, src/runtime.cpp)
   - private `void applyFullscreenVideomode();` declared next to
     `applyRezPresentation()` (runtime.h:119), defined in the non-Emscripten
     part of runtime.cpp:

   ```cpp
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
           if (SDL_GetClosestFullscreenDisplayMode(
                   display, rez.w, rez.h, 0.0f, false, &closest) &&
               SDL_SetWindowFullscreenMode(m_app.window, &closest))
           {
               LOGI("fullscreen videomode: %dx%d @ %.1fHz",
                    closest.w, closest.h, closest.refresh_rate);
               return;
           }
           LOGW("hardware fullscreen unavailable (%s); soft fallback",
                SDL_GetError());
       }
       SDL_SetWindowFullscreenMode(m_app.window, NULL);
   }
   ```

   - `m_resolutions` is guaranteed non-empty after `createSDLWindow()`:
     `findResolutionIndex()` appends the window size when nothing matches
     (runtime.cpp:2742-2745). `SDL_GetDisplayForWindow()` failure yields
     display 0 -> closest-mode lookup fails -> fallback.

3. **wire the toggle** (src/runtime.cpp)
   - `toggleFullscreen()` desktop entry branch: call
     `applyFullscreenVideomode()` right before
     `SDL_SetWindowFullscreen(m_app.window, SDL_WINDOW_FULLSCREEN)`
     (runtime.cpp:2119). Already inside the desktop `#else`, no extra guard.
   - `resize()` fullscreen re-entry (runtime.cpp:2797): same call before
     re-entering, wrapped in `#ifndef __EMSCRIPTEN__` (resize() itself
     compiles everywhere; precedent: the `#if !defined(__EMSCRIPTEN__) &&
     !defined(__ANDROID__)` guard around `createResolutionList()`,
     runtime.cpp:346).
   - `initOptions()` after the fullscreen config block (~runtime.cpp:1944):

   ```cpp
   #ifdef __EMSCRIPTEN__
       if (getValStore(ID_FULLSCREEN_OPERATOR) != 0 && !m_quiet)
           LOGW("fullscreen_operator=hardware is not available on web; using soft");
   #endif
   ```

4. **fullscreen aspect reference + sync (Q3 ruling)** (src/runtime.cpp)
   - `getLogicalPresentationMode()` (runtime.cpp:465): pick the mode in
     effect — `SDL_GetCurrentDisplayMode(display)` when
     `SDL_GetWindowFlags(m_app.window) & SDL_WINDOW_FULLSCREEN`, else
     `SDL_GetDesktopDisplayMode(display)`; the NULL -> STRETCH fallback
     stays. Window flags, not `m_app.isFullscreen`: the entry path calls
     `applyRezPresentation()` before the flag flips (runtime.cpp:2126-2137)
     and `resize()`'s re-entry never flips it.
   - mode switches are asynchronous on some windowing systems
     (SDL_video.h:1043-1047, 2412-2415): add `SDL_SyncWindow(m_app.window)`
     right after the fullscreen-entry `SDL_SetWindowFullscreen(..., true)`
     in both `toggleFullscreen()` (desktop else branch) and `resize()`
     re-entry, so the `refreshOutputViewport()/applyRezPresentation()`
     reads that follow see the mode in effect.
   - no unit oracle: the dummy driver cannot produce distinct desktop vs
     current modes; the manual smoke below covers it.

5. **test observability** (src/runtime.h)
   - one-line public getter so the smoke test can assert the state flip
     (`m_app` / `m_fullscreen` are private; no other src refactor):
     `bool isFullscreen() const { return m_app.isFullscreen; }`

6. **tests**
   - tests/unit/t_valstore.cpp (three small additions, existing patterns):
     - `test_valstore_defaults`: `ID_FULLSCREEN_OPERATOR` defaults to 0.
     - `test_valstore_load_json`: add `"ID_FULLSCREEN_OPERATOR": {"value": 1}`
       to the json + check the override reads back 1.
     - `test_valstore_file`: domain pin {0,1} like ID_SCROLL_TEXT_ITALIC
       (the file value is the maintainer's; pin the domain, not the value).
   - tests/unit/t_sdl_smoke.{h,cpp}: new `test_sdl_fullscreen_operator()`:
     - window via `headlessWindow()` (dummy drivers, skip-not-fail rule);
     - `loadValStore(R"({"ID_FULLSCREEN_OPERATOR": {"value": 1}})")`
       (new include of src/valstore.h);
     - `SmokeRuntime::pressF5()` — new wrapper around
       `handleFunctionKeys_Game(Key_F5)`, same pattern as `pressF8()`
       (t_sdl_smoke.cpp:72-83); F5 routes straight to `toggleFullscreen()`;
     - assert `rt.isFullscreen()` true, pressF5() again, assert false;
     - restore the default (`{"value": 0}`) at the end;
     - the dummy driver has no real modes, so this exercises the
       LOGW + NULL hardware fallback; the contract is "no crash, state
       flips". A real-mode pick is only observable on a desktop with a
       GPU (manual smoke, step 7).
   - declare in t_sdl_smoke.h; run `python3 bin/refresh.py` to regenerate
     tests/CMakeLists.txt (never hand-edit; CI regenerates via refresh).

7. **verification**
   - `cmake -B build && cmake --build build && ctest --test-dir build`
     (out-of-source; affected suites: t_valstore, t_sdl_smoke, t_runtime-ish
     menu dispatch in t_engine).
   - after green: flip the src-checklist.md rows for runtime.cpp/.h and
     valstore.cpp/.h, then `python3 itools/gen_compliance.py` (never bump
     a hash before testing).
   - manual desktop smoke: `-f` start and F5 with operator 0 and 1;
     SCREEN change while fullscreen (mode re-picked); LOGI line shows the
     picked videomode on hardware; ESC/exit restores the windowed size;
     hardware mode with aspect != desktop native -> LETTERBOX classified
     against the running mode (Q3 fix).
   - move this plan to docs/plans/archive once implemented (AGENTS.md).

8. **docs**
   - docs/briefs/valstore-settings.md: one line noting the operator-style
     display setting (read at the use site, domain pinned in t_valstore),
     so the next display operator follows the same recipe.

## decisions (maintainer rulings, 2026-12-27)

- Q1 mode target: closest mode to the selected SCREEN resolution
  (`SDL_GetClosestFullscreenDisplayMode`) — the SCREEN menu and the mode
  picker share one source. -> steps 2-3.
- Q2 web: one-time LOGW in `initOptions()` when hardware is set on WASM
  (`initOptions()` runs once per session, so "one-time" is structural).
  -> step 3.
- Q3 aspect: fix in this plan — presentation classifies against the mode
  in effect (`SDL_GetWindowFlags` + `SDL_GetCurrentDisplayMode`) and syncs
  window state after entry. -> step 4.
- Q4 scope: valstore.json only; no OPTIONS-menu item (non-live settings
  belong in valstore per the option-menu brief).

# instructions

- create implementation plan
- provide feedback
- discuss
- wait for maintainer approval