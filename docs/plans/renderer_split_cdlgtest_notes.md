# CDlgTest → EngineSW migration — change notes for `cs3-map-edit`

Status: **implementation notes, pre-execution**. Companion to
`docs/plans/archive/renderer_split_plan.md` (Step 6); rulings D27/D28/D29 and the
Step 3 stub allowance live there. Target repo:
`/home/cfrankb/toolkit/qt/cs3-map-edit` (qmake project `src/mapedit.pro`,
engine sources vendored under `src/runtime/`). All facts below verified
against that checkout 2026-11-28.

## Prerequisites (engine repo, Steps 1–5 + 7 + 8 merged)

- `EngineSW : Engine` exists (`engine_sw.{h,cpp}`); after the **Step 8
  re-cut** the scene members live only on `EngineSW` (the abstract
  `Engine` carries just the host-facing menu/screen surface). The host
  drives the SW scene through the concrete entry points
  `renderScene(CFrame&)` / `renderLevelIntro(CFrame&)` (stash the
  bitmap, render into it).
- `CGameMixin` no longer holds an engine seam: Step 8 deleted the
  `setSceneEngine()` hook and all `draw*` forwarders. The editor's
  `paintEvent` must therefore call `m_scene->…` directly **in the same
  commit** as the re-vendor (old editor keeps compiling against the old
  vendored tree until then).
- Transition helper H1 is in: `Engine` has **no ctor** and
  `virtualKeyboard()` is lazily built in `engine.cpp`. Consequence for
  this repo: only `engine.h` (header-only base surface: inline
  `resize`/`updateEngineState`/`setTicks`/`presentFrame`) plus
  `engine_sw.cpp` need to be added to the vendor tree. `engine.cpp`,
  `menu.*`, `summary.cpp` are **not** required — `EngineSW` uses
  `CGameMixin::gatherSprites`, never `Engine::gatherSprites` (HW-only).

## 1. Re-vendor (`src/runtime/`)

Add: `engine.h`, `engine_sw.h`, `engine_sw.cpp`.
Refresh: `gamemixin.h` (new `#include "engine.h"`), `gamemixin.cpp`,
plus whatever drifted since the last vendor sync.

Include-closure check (done 2026-11-28): every header `engine.h` pulls
is already vendored — `shared/interfaces/ISound.h`, `color.h`,
`animator.{h,cpp}`, `colormap.{h,cpp}`, `rect.h`, `summary.h`, and
`shared/Frame.{h,cpp}`/`FrameSet.{h,cpp}` for `CFrame`. No action.

Gate: `engine.h` and `engine_sw.*` must compile with **no SDL include**.
If Step 3 drift ever drags SDL in, split/forward-declare on the engine
side — never vendor SDL here.

## 2. `src/mapedit.pro`

- `SOURCES += runtime/engine_sw.cpp`
- `HEADERS += runtime/engine.h runtime/engine_sw.h`
  (explicit list, keep the file's no-wildcard style).

## 3. `src/dlgtest.h`

Add: `std::unique_ptr<EngineSW> m_scene;` (Step 7: the **host owns** the
implementation object; the mixin only keeps a non-owning view). Plus
`#include "runtime/engine_sw.h"` and `<memory>`.
`public CGameMixin` stays (game loop, asset framesets,
`m_joyState`/`AIM_*` input, zoom duties are the mixin's permanent job).

## 4. `src/dlgtest.cpp`

Verified draw surface (2026-11-28): `paintEvent()` (L95) is the **only**
draw consumer — `drawLevelIntro(bitmap)` (L105, modes CHUTE/TIMEOUT/
LEVEL_INTRO/RESTART/GAMEOVER) and `drawScreen(bitmap)` (L108, MODE_PLAY);
every other `CGame::mode` case is an explicit no-op. That is exactly the
surface the engine-side stub allowance covers, so no editor code may
start consuming menus/title/scores/keyboard in this migration.

Changes:

- Constructor (before/inside `init()`):
  `m_scene = std::make_unique<EngineSW>(*this);` — Step 8 keeps the
  mixin engine-free, so `m_scene` is the editor's only scene handle.
- `paintEvent()`: swap the two draw calls to the concrete backend —
  `drawLevelIntro(bitmap)` → `m_scene->renderLevelIntro(bitmap)`,
  `drawScreen(bitmap)` → `m_scene->renderScene(bitmap)` (Step 8).
- `CFrame bitmap(getWidth(), getHeight())`, the `QImage`
  `Format_RGBX8888` wrap (L126) and the zoom/paint code stay as-is.
- Delete the commented `//m_cameraMode = CAMERA_MODE_DYNAMIC;` (L45) —
  static mode is gone (D27). Expected visible effect: the preview runs
  the dynamic camera (accepted by D27; the STATIC default previously
  applied even in the editor).
- `init()` (L40: `setZoom(true); CGameMixin::init(mapfile, level);`),
  the `TICK_RATE` `QTimer`→`mainLoop()` wiring, `changeZoom`/`setZoom`,
  `preloadAssets()` and all asset-member feeding: **untouched**.
  EngineSW binds its state shadow-refs at construction, so order the
  `m_scene` creation after the mixin subobject exists (any ctor body
  works).

## 5. Link-time expectations

If the qmake link demands `Engine::` symbols, that is a Step 3/H1 slip
(a non-inline base member referenced from the SW path) — fix on the
engine side (inline it in `engine.h`), do **not** vendor `engine.cpp`.

## 6. Ship order and verification

1. Engine repo Steps 1–7 land first; this repo keeps building against
   the old vendored tree (forwarders keep both call paths identical).
2. Re-vendor + apply §1–§4 as one editor commit.
3. A/B gate: same test level, capture the `paintEvent` `QImage` before
   and after migration → pixel-identical (only accepted delta: the D27
   camera switch, visible only if the pre-migration tree predates
   engine Step 1).
4. Forwarder question is moot: Step 8 deleted the `CGameMixin::draw*`
   forwarders; `renderScene`/`renderLevelIntro` on the host-owned
   `EngineSW` are the permanent editor entry points.

Suggested commit name: `feat(dlgtest): host EngineSW scene backend via renderScene/renderLevelIntro (renderer split Step 6, Step 8 contract)`.
