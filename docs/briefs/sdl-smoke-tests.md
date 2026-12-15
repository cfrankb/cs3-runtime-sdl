# SDL dummy-driver smoke tests (the t_sdl_smoke pattern)

How to test SDL-bound runtime code headlessly — no mocks, no src refactors.
Reference implementation: `tests/unit/t_sdl_smoke.{h,cpp}` (Phase F of
`docs/plans/archive/coverage-round2-test-plan.md`, 2026-12-15). Empirically the
vendored SDL3 supports the full render path under dummy drivers:
`SDL_CreateRenderer(window, NULL)` and `SDL_RenderReadPixels` both succeed
with `SDL_VIDEODRIVER=dummy`.

Recipe:

1. Declare `bool test_sdl_xxx()` in `tests/unit/t_sdl_smoke.h`, define it in
   the matching `.cpp`, register with `python3 bin/refresh.py`. Never
   hand-edit the generated `tests/CMakeLists.txt` — it (and
   `src/CMakeLists.txt`) is gitignored, and CI regenerates it via refresh.py.
2. Each ctest entry runs one test function as its own process, so arm the
   drivers (`setenv` `SDL_VIDEODRIVER=dummy`, `SDL_AUDIODRIVER=dummy`)
   inside every test, before any SDL call — not once in main.
3. Build the window through the existing `CRuntime` path (`initSDL` +
   `createSDLWindow`); never a hand-rolled SDL window.
4. Skip, don't fail: SDL_Init/createSDLWindow failure → LOGW + `return
   true`, so headless CI without a GPU stays green. Anything touching
   `data/` needs its own presence guard — `EngineHW::preloadAssets` →
   `BitmapFont8x8::loadRawFont` throws when `data/bitfont.bin` is absent.
5. Reach protected members through a test-only subclass of `CRuntime` (the
   suite exposes `handleFunctionKeys_Game` and `m_joyState` that way).
6. Feed events as hand-built `SDL_Event`s via `SDL_PushEvent`, then call
   `doInput`. SDL3 carries press/release in the event *type*
   (`SDL_EVENT_KEY_DOWN`/`SDL_EVENT_KEY_UP`) — `SDL_KeyboardEvent` has no
   `.state` field (that was SDL2).
7. `KEY_PRESSED`/`KEY_RELEASED` are protected `CGameMixin` members; free
   functions must qualify `EngineConst::KEY_PRESSED`.

Traps hit while writing the suite (all logged as findings in the coverage
plan; none fixed in src):

- An empty `icon` config key makes `loadAppIcon` read the bare asset prefix
  (`"data/"`); `fopen` succeeds on a directory → `getSize()` -1 →
  `resize(SIZE_MAX)` → `bad_alloc`. Point the icon at a missing file.
- `CRuntime::setWorkspace` drops `AssetMan::addTrailSlash`'s return value —
  pass `"tests/out/"` with the trailing slash yourself, or files land
  concatenated (`tests/outscreenshot….png`).
- `GAMEPAD_REMOVED` with no menus registered dereferences a nullptr
  (`MenuManager::get(MENUID_OPTIONMENU)`, runtime.cpp:1101) — don't push it
  unless menus exist.
- ctest `WORKING_DIRECTORY` is the repo root; `tests/out/` is gitignored
  scratch. Screenshot names are timestamped — delete stale `screenshot*`
  matches before asserting a new one appeared.