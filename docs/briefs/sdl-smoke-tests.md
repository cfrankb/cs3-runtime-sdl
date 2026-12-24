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
   `createSDLWindow`); never a hand-rolled SDL window. Exception for
   pixel oracles that need no window at all: `test_sdl_dualcolor_font`
   (2026-12-24) uses `SDL_CreateSoftwareRenderer` on a bare
   `SDL_CreateSurface` and reads back with `SDL_RenderReadPixels` —
   deterministic and independent of any render driver.
4. Skip, don't fail: SDL_Init/createSDLWindow failure → LOGW + `return
   true`, so headless CI without a GPU stays green. Asset loading degrades
   gracefully (since 2026-12-15): `loadRawFont` no longer throws when
   `data/bitfont.bin` is absent, so the paint smoke runs without the
   private data checkout.
5. Reach protected members through a test-only subclass of `CRuntime` (the
   suite exposes `handleFunctionKeys_Game` and `m_joyState` that way).
6. Feed events as hand-built `SDL_Event`s via `SDL_PushEvent`, then call
   `doInput`. SDL3 carries press/release in the event *type*
   (`SDL_EVENT_KEY_DOWN`/`SDL_EVENT_KEY_UP`) — `SDL_KeyboardEvent` has no
   `.state` field (that was SDL2).
7. `KEY_PRESSED`/`KEY_RELEASED` are protected `CGameMixin` members; free
   functions must qualify `EngineConst::KEY_PRESSED`.

Traps hit while writing the suite (logged as findings in the coverage plan;
all four fixed in src 2026-12-15 by maintainer ruling — kept here so nobody
re-"discovers" them):

- ~~An empty `icon` config key makes `loadAppIcon` read the bare asset prefix
  (`"data/"`); `fopen` succeeds on a directory → `getSize()` -1 →
  `resize(SIZE_MAX)` → `bad_alloc`.~~ **fixed 2026-12-15**:
  `AssetMan::read` rejects non-regular files (directory `ftell` is LLONG_MAX
  garbage on Linux, not the -1 the finding guessed); `t_assetman` reads the
  `tests/in` directory to pin it, and the smoke suite no longer dodges the
  empty icon key.
- ~~`CRuntime::setWorkspace` drops `AssetMan::addTrailSlash`'s return value~~
  **fixed 2026-12-15**: it assigns the normalized path now;
  `t_sdl_screenshot` passes `"tests/out"` without the slash to pin the fix
  (regression → files land concatenated, `tests/outscreenshot….png`, test red).
- ~~`BitmapFont8x8::loadRawFont` threw from `std::filesystem::file_size` when
  `data/bitfont.bin` was absent~~ **fixed 2026-12-15**: the `ec` overload +
  size guard degrade to `false`; the engine keeps going with a blank font
  atlas, so `test_sdl_paint` no longer needs a presence guard.
- ~~`GAMEPAD_REMOVED` with no menus registered dereferenced a nullptr
  (`MenuManager::get(MENUID_OPTIONMENU)`).~~ **fixed 2026-12-15**: the
  gamepad handlers null-guard the lookup; `test_sdl_input_dispatch` pushes
  the event with an empty MenuManager to pin it.
- ctest `WORKING_DIRECTORY` is the repo root; `tests/out/` is gitignored
  scratch. Screenshot names are timestamped — delete stale `screenshot*`
  matches before asserting a new one appeared.