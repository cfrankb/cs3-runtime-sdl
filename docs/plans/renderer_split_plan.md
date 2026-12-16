# Renderer interface split — implementation plan

Status: **engine-side landed; Step 6 editor-side committed** (updated
2026-12-15: direct scan of `cs3-map-edit` — `CDlgTest` migration
committed 2026-12-08, re-vendor synced `2e4fce6`, qmake `.pro`
dropped; residue minor, see Step 6 status). Derived from
`docs/plans/exploration_plan.md` phase P-1, rulings D27 (static viewport
removed), D28 (both renderer backends are permanent), D29 (split
mechanism: `engine.h` interface, `engine_sw` + `engine_hw` implement it).

## Goal

Both the software and the hardware renderer implement one common
interface declared in `engine.h`. The software rendering scene code moves
out of `CGameMixin` into a new `EngineSW`; `EngineHW` re-implements the
same interface. Behavior-neutral: pixel-identical output, no logic
changes. After this plan, later phases (P0 identity detach and beyond in
the exploration plan) make draw-path changes against one seam, not two
forks.

## Current facts (probed 2026-11-28)

- `engine.h` already declares an abstract `Engine` with virtuals
  `drawScreen()`, `drawMenu()`, `drawFont()`, `drawRect()`,
  `drawSplash()` and friends, plus an `EngineState` snapshot struct and a
  shared `gatherSprites`. `EngineHW : public Engine`
  (`engine_hw.h` L34) is the **only** subclass.
- `CRuntime::initEngine()` (`runtime.cpp` L3240–3244) instantiates
  `EngineHW` **unconditionally**; the runtime frame loop calls
  `m_engine->drawScreen()` etc. then `SDL_RenderPresent`.
- The software scene renderer is a set of 23 `CGameMixin::draw*(CFrame
  &...)` members (`gamemixin.cpp` L104–L2788: `drawFont`, `font6x6`,
  `drawRect`, `drawTile` ×2, `drawTileFaz`, `drawKeys`, `drawScreen`,
  `drawScroll`, `drawTimeout`, `drawFx`, `drawViewPortDynamic`,
  `drawViewPortStatic`, `drawBossses`, `drawLevelIntro`, `drawScores`,
  `drawHelpScreen`, `drawPreScreen`, `drawEventText`, `drawSugarMeter`,
  `drawHealthBar`, `drawGameStatus`, `drawUI`) inherited by `CRuntime`.
  **External production consumer (maintainer note 2026-11-28):**
  `CDlgTest` in the sibling Qt repo `cs3-map-edit`
  (`src/dlgtest.cpp`) also inherits `CGameMixin` — its `paintEvent`
  calls `drawScreen(bitmap)`/`drawLevelIntro(bitmap)`, a `QTimer` at
  `TICK_RATE` drives `mainLoop()`, and it populates mixin asset members
  (`m_tiles`, `m_animz`, `m_users`, sheets, `m_fontData`, `m_colormaps`,
  `m_layerTiles`) and input members (`m_joyState`, `AIM_*`) directly.
  `tests/unit/t_gamemixin.cpp` exercises the same surface via
  `using CRuntime::…` shims. So `CGameMixin`'s scene-draw + state-member
  surface is a **cross-repo API**.
- `dlgtest.cpp` L45 is a commented-out `//m_cameraMode =
  CAMERA_MODE_DYNAMIC;` — the editor's test dialog runs today's
  `CAMERA_MODE_STATIC` default, so D27's deletion silently switches the
  editor preview to the dynamic camera. Accepted by D27, but it is a
  visible cross-repo behavior change.
- State duplication: `CAMERA_MODE_STATIC/DYNAMIC` enums in both
  `engine.h` L179 and `gamemixin.h` L124; `m_cameraMode` in both
  `engine.h` L44 and `gamemixin.h` L289; `ENGINE_TICK_RATE` duplicated
  (exploration plan F3). `EngineHW` consumes its own `m_state`
  (`updateEngineState` + `setTicks`, runtime.cpp L180–181).
- Static viewport call sites (D27 deletions): `gamemixin.cpp` L514/L938,
  `engine_hw.cpp` L347/L702, `runtime.cpp` L1944 (`viewport` config key)
  + L2573 (debug menu toggle), `t_gamemixin.cpp` L692/L709/L725/L1749/
  L1759 test coverage. **Correction 2026-11-28:** `centerCamera()` is
  *called* mode-agnostic from `beginLevelIntro()` (`gamemixin.cpp`
  L2755) and `CRuntime::load()` (`runtime.cpp` L1515) — the dynamic path
  depends on that load-time centering today. Keep `centerCamera()` and
  both call sites; delete only the `drawViewPortStatic` branches. Keep
  the `t_gamemixin` `centerCamera` assertions (L700–708) — they are
  dynamic-path coverage. Orphans to delete with Step 1:
  `MENU_ITEM_CAMERA` (`engine.h` L126) and `EngineState::m_cameraMode`
  (process-internal struct — no `ENGINE_VERSION` bump: no
  `CActor`/`CMap`/`CLayer` layout change, mixin `read`/`write`
  untouched, savegame wire records untouched).
- `EngineHW::drawScreen()` renders straight to `SDL_Renderer`
  (`SDL_RenderGeometry`-style path), duplicating the viewport loop,
  sprite class split and tile lookups that `CGameMixin::
  drawViewPortDynamic` performs into a `CFrame`.

## Target structure

```
engine.h        Engine (abstract): scene draw interface + EngineState
                + single CAMERA_MODE enum + single TICK_RATE constant
engine_sw.*     EngineSW : Engine — all scene logic rendering into a
                CFrame framebuffer (code moved from CGameMixin),
                presents via the CFrame->surface/texture blit
engine_hw.*     EngineHW : Engine — unchanged externally; keeps its
                SDL_Renderer implementations
gamemixin.*     CGameMixin keeps game-state mixin duties + its full
                public surface; scene draw* bodies move to EngineSW and
                the mixin members become thin forwarders (Step 3;
                transitional — deleted in Step 6.8) so CRuntime and
                CDlgTest compile unchanged during the cross-repo window
runtime.cpp     initEngine() selects EngineSW or EngineHW (config
                `renderer = software|hardware`, default hardware =
                today's behavior)
```

## Transition helpers

Seam fixes needed by both the forwarder bootstrap and the SW present
step. H1/H2 **implemented 2026-11-28** (behavior-neutral; 112/112
`ctest` green). H3's mixin half (lazy `sceneRenderer()` + `m_scene`)
**landed with Step 3 2026-11-28**; the `CRuntime` raw-view half lands
with Step 4.

- **H1 — `Engine` link-closure shrink (`engine.h`/`engine.cpp`):**
  the `Engine` ctor is removed; `virtualKeyboard()` (declared in
  `engine.h`, defined in `engine.cpp`) lazily builds `CGameUI` +
  `initVirtualKeyboard()`. Effect: the Qt host links `EngineSW` with
  only `engine.h` + `engine_sw.*` vendored — **no `engine.cpp` /
  `menu.*` re-vendoring**. `CGameMixin::gatherSprites` already exists
  (`gamemixin.h` L355) so `EngineSW` never references
  `Engine::gatherSprites` (HW-only).
- **H2 — present/resize seam:** `Engine::resize` is now `virtual`
  (`EngineSW` will resize its internal `CFrame` in Step 3); new
  `virtual void presentFrame() {}` on `Engine`, `EngineHW` override is
  `SDL_RenderPresent(m_renderer)`, and the runtime loop calls
  `m_engine->presentFrame()` instead of `SDL_RenderPresent` directly.
  `EngineSW::presentFrame()` (Step 3) blits its `CFrame` — reuse the
  existing `SDL_UpdateTexture`/`SDL_RenderTexture` pattern in
  `runtime.cpp` L236–249.
- **H3 — mixin-owned lazy `EngineSW` (Step 3):** the Step 3 forwarders
  need a live `EngineSW` even where `initEngine()` built HW (and in
  headless `TestRuntime`, which never initializes an engine). Rule:
  `CGameMixin` owns it —
  `EngineSW &sceneRenderer()` lazily constructs
  `std::unique_ptr<EngineSW> m_scene` (`new EngineSW(*this)`);
  forwarders call `sceneRenderer().render…`. When config
  `renderer=software`, `initEngine()` points the frame loop at this
  same instance (no duplicate): keep `std::unique_ptr<Engine> m_hw`
  for the HW backend and make `m_engine` a raw non-owning view set to
  whichever backend is active (drop `m_engine.reset()` semantics in
  `~CRuntime` accordingly). `CDlgTest` calls `sceneRenderer()` too —
  **no new member in `dlgtest.h`**.

`EngineSW` must stay **SDL-free** (renders into caller-provided/owned
`CFrame`, reads shared `CFrameSet`/`CAnimator`/colormap state only):
`CDlgTest` converts the `CFrame` to a `QImage` itself, so a Qt host must
keep being able to use the SW scene renderer without an SDL app.

Scene-sequence unification (one gather/frame-lookup pass hoisted **above**
the interface) is explicitly **not** this plan — that is P5 of the
exploration plan. This plan only builds the seam and relocates code.

## Steps (each lands green: `cmake -B build && cmake --build build` +
`ctest --test-dir build`)

### Step 1 — Delete the static viewport (D27) — **landed 2026-11-28**

Spec/compliance follow-up — **done 2026-11-28**: `docs/spec/gamespec/
extended-fx.md` R1/R2 rewritten for D27 (two dynamic passes, static
passes noted as deleted); `src-checklist.md` hashes/checkpoint refreshed
(122 files incl. `engine_sw.*`, verified tally recomputed after 112/112
`ctest` green at HEAD `ead1094`).

- `drawViewPortStatic` in `gamemixin.cpp` and `engine_hw.cpp`;
  `centerCamera()` and its call sites (verify dynamic path does not use
  it before deleting — if it recenters on level load, keep a private
  load-time center helper inside the dynamic path).
- `CAMERA_MODE_STATIC` from both enums; the mode branch in both
  `drawScreen`s; `m_cameraMode` becomes constant/removed.
- `runtime.cpp`: `viewport=static` config value → `LOGW` + run dynamic
  (graceful, per AGENTS.md compat rule — maintainer-authorized deletion);
  drop the STATIC/DYNAMIC menu item.
- Tests: delete/adapt the `drawViewPortStatic` cases in
  `t_gamemixin.cpp`.

### Step 2 — Collapse duplicate constants — **landed 2026-11-28**

`CAMERA_MODE`/`m_cameraMode` already deleted in Step 1. The 39 constants
`Engine` and `CGameMixin` redeclared with identical values now live once in
`namespace EngineConst` (`engine.h`); both classes re-export them via
alphabetized `using`-declarations so every existing lookup
(`CRuntime::TICK_RATE`, `using CGameMixin::FONT_SIZE`, CDlgTest's
`TICK_RATE` timer) keeps working. Values verified equal across both headers
before merging; all merged entries had explicit values (no renumbering);
sequential enums (`Prompt`, mixin `BUTTON_*`/`DPAD_*`, engine `MENU_ITEM_*`)
stay per-class. `gamemixin.h` now `#include "engine.h"`. Engine-only
(`MENU_*`, `MAX_NAME_LENGTH`, `VK_*`, `SPLASH_DURATION`, scale) and
mixin-only (gamepad) constants untouched. Note for Step 6 re-vendor: the
editor's `gamemixin.h` copy gains the `engine.h` include (already covered
in the CDlgTest notes).

### Step 3 — `EngineSW : Engine`

- New `engine_sw.h/.cpp`; move the 23 `CGameMixin::draw*` bodies in,
  keeping their `CFrame &bitmap` signatures (a `renderScene(CFrame &)`
  composition mirroring today's `drawScreen(CFrame&)`). The
  interface-conforming no-arg `drawScreen()` override renders into an
  internal `CFrame` and performs the SDL present (surface blit / texture
  upload) — SDL use stays quarantined in that present step so the scene
  code remains Qt-hostable (CDlgTest feeds itself the `CFrame`).
- `CGameMixin::draw*` members stay as **one-line forwarders** to its
  `EngineSW` — that preserves the cross-repo API for `CDlgTest` and the
  `using CRuntime::…` test shims with zero external edits. These
  forwarders are transitional: deleted only in Step 6.8, per AGENTS.md
  compat-layer clearance granted 2026-11-28.
- `EngineSW`'s context is the `CGameMixin` it serves (state it already
  reads: `m_game`, `m_animator`, colormaps, camera x/y, ticks, joy):
  both hosts inherit the mixin, so a mixin reference is the smallest
  honest context — no new state-bag, no `CRuntime` back-pointer.
  Bootstrap per H3: the mixin owns it via lazy `sceneRenderer()`.
- **Helper membership rule:** the moved bodies keep calling the mixin
  helpers that are *not* in the 23 (`tile2Frame`, `calcSpecialFrame`,
  `plotLine`, `tintTelegraphTile`, `flashScreen`, `fazeScreen`,
  `centerCamera`, `gatherSprites`, `startCountdown`, `clearVisualStates`
  …) through the context reference — helpers stay in the mixin, which
  also keeps the `t_gamemixin` `using CRuntime::…` shims valid.
- **Stub allowance (maintainer ruling 2026-11-28):** the screen
  dispatchers with no client consumer (`drawScores`, `drawOptions`,
  `drawVirtualKeyboard`, menus, title, splash) need no working
  `EngineSW` primitives — `drawMenu` no-op, `drawTitlePix` returns 0,
  `drawSplash` no-op; those modes render blank under
  `renderer=software`. `EngineSW` implements only what the scene path
  and `t_gamemixin` oracle exercise: `drawScreen`, `drawFont`,
  `drawRect`, `fazeScreen`, `updateColorMaps` (mixin-colormap no-op).
  If a screen later gains a consumer, implement the primitive then.
- `t_gamemixin.cpp`: **unchanged** (forwarders keep the shims alive);
  its pixel assertions remain the SW-backend oracle, which is exactly
  the cross-repo API lock too.

**Step 3 LANDED 2026-11-28** (build clean, 112/112 `ctest`).
Implementation notes / deltas:
- 22 bodies moved verbatim (21 names + the `drawTile` overload pair);
  `drawScores` **stayed in the mixin untouched** instead of being
  stubbed — `Engine::drawScores()` is a non-virtual dispatcher that
  never routes through the mixin, so an `EngineSW::drawScores` stub
  would have had zero callers (YAGNI); stub the primitive when a
  consumer appears, per the allowance's own rule. `flashScreen` stayed
  in the mixin (wrapper in `EngineSW`).
- Context binding: `EngineSW` is a `friend` of `CGameMixin` (and
  `CGame`, matching the existing `Engine`/`EngineHW` friends there) and
  binds **shadow reference members** to the live mixin state
  (`m_game`, `m_cx/m_cy`, `m_ticks`, `m_visualStates`, sheet pointers,
  …) in its ctor, so moved bodies compile verbatim; nested mixin types
  (`sprite_t`, `cameraContext_t`, `visualCues_t`, `visualStates_t`,
  `message_t`, `Prompt`) are re-exported as aliases, hiding Engine's
  parallel copies inside `EngineSW` scope, and the six compared
  `PROMPT_*` enumerators are hidden via `static constexpr int` aliases
  (values verified equal in Step 2). `getWidth()`/`getHeight()`
  wrappers hide `Engine`'s base accessors so bodies read the mixin's
  live size. Helpers staying in the mixin are reached by thin wrappers
  (`tile2Frame`, `calcSpecialFrame`, `gatherSprites`, `flashScreen`,
  `tintTelegraphTile`, `getEventText`, `fazFilter`).
- Qt-hostability: `engine_sw.cpp` includes SDL only under
  `#if __has_include(<SDL3/SDL.h>)`; the renderer enters via
  `setSDLRenderer(void *)` (opaque, Step 4 wires it);
  `presentFrame()` creates/recreates an XBGR8888 streaming texture
  (same format as `runtime.cpp`) and does update+render+present.
  `frame()` exposes the internal `CFrame`; `renderScene(CFrame &)` /
  `renderLevelIntro(CFrame &)` are the CDlgTest-facing entry points per
  the notes doc. `resize()` override resizes the internal frame and
  drops the texture; `updateColorMaps` is a no-op (mixin colormaps are
  live state); `drawMenu`/`drawSplash` no-op, `drawTitlePix` returns 0.
- `src/CMakeLists.txt` is generated (gitignored) and picked up
  `engine_sw.cpp` on refresh; `~CGameMixin` (already out-of-line) kills
  the `unique_ptr<EngineSW>`.

### Step 4 — Renderer selection

- `initEngine()` branches on config `renderer` (`software` |
  `hardware`, default `hardware`); debug menu gains a SW/HW toggle if
  cheap. Both backends must construct and render the same **scene**;
  menu/title/keyboard modes may be blank under `software` (stub
  allowance, Step 3). Software mode reuses the mixin's `sceneRenderer()`
  instance per H3.

**Step 4 LANDED 2026-11-28** (build clean, 112/112 `ctest`, headless
`SDL_VIDEODRIVER=dummy` smoke runs of both backends).
Implementation notes:
- The config key is read from `CRuntime::m_config` (ini `[config]`
  section: `renderer software`) — the established key→map mechanism;
  no `CGameConfig` field or `parseArgs` flag was added (the plan's
  earlier sketch predated locating the real config path). Unknown
  values warn and fall back to hardware.
- `runtime.h`: `std::unique_ptr<EngineHW> m_engine` became
  `std::unique_ptr<EngineHW> m_engineHW` + `Engine *m_engine` raw
  non-owning view (all 21 `m_engine->` call sites already used only
  `Engine`-declared members, verified by the type change compiling).
- Software branch: `sceneRenderer()` (H3 instance) +
  `setSDLRenderer(m_app.renderer)` + `resize()` + `SDL_SetRenderVSync(…,0)`
  (full-frame texture present would be vsync-throttled). The legacy
  `renderBitmap`/`m_bitmap` blit path in `CRuntime::draw` stays dead in
  both modes (`EngineSW::presentFrame()` owns the SW upload).
- `~CRuntime` destruction order: `m_engineHW.reset()` then
  `m_scene->setSDLRenderer(nullptr)` (releases the SW present texture)
  before renderer/window/SDL_Quit; `m_scene` outlives the body as a
  base member, so it must be defused explicitly.
- Debug-menu SW/HW toggle **skipped** — mid-run backend swap needs a
  full engine re-init (HW owns renderer-bound textures); not "cheap".
  Process-level selection via ini is the shipped UX.

### Step 5 — Interface hygiene pass over `EngineHW`

- Satisfy the interface strictly (no public surface `CRuntime` uses that
  isn't on `Engine`; move leftover HW-only helpers to private).
- `EngineHW` behavior and output unchanged — its fold onto shared scene
  logic waits for P5.

**Step 5 LANDED 2026-11-28** (build clean, 112/112 `ctest`, headless
smoke runs of both backends, no new warnings).
Implementation notes:
- Maintainer architecture ruling recorded: `engine_sw.*` = SW engine,
  `engine_hw.*` = HW engine, `gamemixin` = neutral abstraction (no HW
  render code ever; the SW one-line `draw*` forwarders + H3
  `sceneRenderer()` are **safe at this stage**, retired with the
  Step-6 editor migration). `runtime.cpp` hosts the game (HW);
  `CDlgTest` is the external SW-engine client.
- Follow-up: the one multi-line SW body left in the mixin,
  `drawScores(CFrame&)`, moved verbatim to `EngineSW` (three new shadow
  refs: `m_hiscores`, `m_recordScore`, `m_scoreRank`); the mixin keeps
  only the one-line forwarder.
- `engine_hw.h` public section trimmed to ctor/dtor + `Engine`
  overrides: `getWidth()/getHeight()` deleted as redundant shadows of
  the `Engine` base inlines (same base `m_width/m_height`, set by the
  ctor); `initGPUDevice()` moved to private — it has **zero callers**
  repo-wide but is kept per the no-compat-deletion rule (flagged for
  maintainer).
- `protected:` → `private:` for the whole backend detail layer (no
  `EngineHW` subclass exists; `t_engine`'s `TestEngine` derives from
  `Engine`). `fazeScreen`/`drawTitlePix` override base virtuals and
  remain callable through `Engine &`; dropped a redundant `virtual`
  beside `override`.
- Dead-but-committed `CRuntime::drawMenu(CFrame&, CMenu&, …)` (zero
  call sites both repos) **restored untouched** after an exploratory
  deletion — compat layer, needs maintainer clearance to remove.

### Step 7 (reorders Step 6) — Mixin binds the abstract `Engine`

Maintainer directive: "gamemixin interacts with the abstract Engine;
runtime and CDlgTest provide the implementation object; the magic
happens automatically."

**Step 7 LANDED 2026-11-28** (build clean, 112/112 `ctest`, headless
smoke of both backends crash-free, no new format violations).
Implementation notes:
- `Engine`: adds `setSceneTarget(CFrame *)` + `m_sceneTarget`, the
  scene-member virtual set (`drawViewPortDynamic`, `drawFx`,
  `drawBossses`, `drawScroll`, `drawEventText`, `drawTimeout`,
  `drawKeys`, `drawSugarMeter`, `drawHealthBar`, `drawGameStatus`,
  `drawFont6x6`, `drawTile` x2, `drawTileFaz` — empty defaults), and
  virtualizes the `drawPreScreen/drawLevelIntro/drawScores/
  drawHelpScreen/drawUI(CGameUI&)` dispatchers. `drawFont` gains a
  trailing `Color bgcolor = BLACK` (HW ignores it; SW honors it — the
  param is appended so no existing call shifts meaning). The shared
  nested structs (`visualStates_t`, `visualCues_t`, …) moved to the
  public section; `CGameMixin::visualCues_t` is now an alias of
  `Engine::visualCues_t` (was a duplicate definition).
- `EngineSW` ingests the `CFrame *` and feeds it behind the scenes:
  `target()` = stashed target else own `m_frame`; every abstract
  entry-point feeds `target()` to the verbatim CFrame member bodies.
  `renderScene/renderLevelIntro` now route through the abstract too.
- `EngineHW`: its ten private scene twins became real `override`s
  (immediate-mode SDL, ignore the stash); `drawFont` accepts (and
  ignores) `bgcolor`.
- `CGameMixin`: H3 final form — `Engine *m_scene` + protected
  `setSceneEngine(Engine *)` / `sceneEngine()`; the 23 `draw*`
  forwarders stash `&bitmap` then dispatch through the abstract with
  identical signatures (host contract: inject before drawing). The
  mixin names no backend class except the `friend class EngineSW;`
  access grant.
- `CRuntime` owns the active backend (`m_engineHW`/`m_engineSW`) and
  injects it (`setSceneEngine(m_engine)`); teardown defuses the SW
  SDL hook via the typed member, then nulls the mixin view.
- `TestRuntime` (headless) self-injects its own `EngineSW`;
  `TestEngine::drawFont` takes the new trailing param.
- Consequence for Step 6: the editor contract shrinks — `CDlgTest`
  adds a `std::unique_ptr<EngineSW>` member + one `setSceneEngine()`
  line in its ctor; `paintEvent` keeps calling `drawScreen(bitmap)` /
  `drawLevelIntro(bitmap)` unchanged. The mixin forwarders are now
  backend-neutral permanent plumbing; retiring them is optional.

### Step 8 — Interface re-cut (maintainer ruling 2026-11-29) — **landed**

Ruling: `Engine` had become an *abstraction of the two backends*
(14 scene virtuals with empty-default band-aids, half of them
SW-only — `drawFont6x6` is the exemplar: it solves a SW problem).
Wrong breakdown. The common interface is what the **hosts** use
(`runtime.cpp` `m_engine` frame/menu loop, and post-Step-6
`CDlgTest`); backend scene methods belong in `engine_sw`/`engine_hw`
respectively. Call-graph probe confirmed zero polymorphic consumers of
the scene block: its only dispatch sites were the mixin's own 23
forwarders.

- `engine.h`: deleted the 14 scene virtuals (`drawViewPortDynamic`,
  `drawFx`, `drawBossses`, `drawScroll`, `drawEventText`, `drawTimeout`,
  `drawKeys`, `drawSugarMeter`, `drawHealthBar`, `drawGameStatus`,
  `drawFont6x6`, `drawTile` ×2, `drawTileFaz`) plus
  `setSceneTarget`/`m_sceneTarget`. Kept: the 8 pure primitives,
  `presentFrame`, `resize`, plumbing, shared menu/screen base bodies
  (`drawPreScreen`/`drawLevelIntro`/`drawScores`/`drawHelpScreen`/
  `drawUI` — real `Engine*` consumers in `runtime.cpp`), and the
  `EngineConst` + nested-struct vocabulary the mixin still shares.
- `EngineSW`: scene set + `setSceneTarget`/`target()`/`m_sceneTarget`
  are now plain backend-local API (no `override`); `renderScene`/
  `renderLevelIntro` remain the Qt-host entry points.
- `EngineHW`: its 10 scene twins are private non-virtual members
  (all call sites were `this`-calls); `fazeScreen`/`drawTitlePix`
  keep `override` (base `drawTitleScreen` dispatches through `this`).
- `CGameMixin`: deleted all 23 forwarders + `m_scene`/
  `setSceneEngine`/`sceneEngine` and the public `drawHelpScreen`
  virtual — the mixin now *interacts* with no Engine object at all
  (it shares only `EngineConst`/type vocabulary). Helper-membership
  members (`flashScreen`, `plotLine`, `tile2Frame`, `calcSpecialFrame`,
  `tintTelegraphTile`, `getEventText`, `gatherSprites`, `fazFilter`)
  stay for the `EngineSW` friend wrappers.
- `CRuntime`: dropped the two `setSceneEngine()` calls and the dead
  `drawMenu(CFrame&, …)` (already flagged dead in Step 4; it was the
  only non-test caller of the `drawFont`/`drawTileFaz` forwarders —
  maintainer may re-implement on `EngineSW` if a caller ever appears).
- `t_gamemixin`: pixel oracles call the concrete `EngineSW` via
  `rt.sw()` (CFrame-first signatures, no arg reshuffle). `t_engine`
  untouched.

Verification: 112/112 `ctest`; both-backend `SDL_VIDEODRIVER=dummy`
smoke crash-free; format violations down on every touched file.
This supersedes the Step 7 mixin-seam contract; the Step 6 notes are
corrected accordingly.

### Step 6 — Migrate `CDlgTest` to `EngineSW` (cs3-map-edit repo)
Full implementation notes for the editor repo, verified against
`/home/cfrankb/toolkit/qt/cs3-map-edit` 2026-11-28:
**`docs/plans/renderer_split_cdlgtest_notes.md`**. Summary:

The mixin forwarders (Step 3) exist **only** so this repo and the
editor can ship independently; Step 7 made them backend-neutral
permanent plumbing, so this step no longer retires them — it just
moves backend ownership to the host.

1. **Re-vendor** into `cs3-map-edit/src/runtime/`: add `engine.h`,
   `engine_sw.{h,cpp}`; refresh `gamemixin.{h,cpp}` (post Step 2 it
   includes `engine.h`). Verified 2026-11-28: the vendored tree already
   covers `engine.h`'s whole include closure (`shared/interfaces/
   ISound.h`, `color.h`, `animator.*`, `colormap.*`, `rect.h`,
   `summary.h`, `shared/Frame*`). No `engine.cpp`/`menu.*` needed (H1);
   no SDL enters the editor build.
2. **`src/mapedit.pro`**: `SOURCES += runtime/engine_sw.cpp`;
   `HEADERS += runtime/engine.h runtime/engine_sw.h` (explicit list, no
   wildcards).
3. **`dlgtest.h`**: add `std::unique_ptr<EngineSW> m_scene;` (host
   owns the implementation object, Step 7). Keep `public CGameMixin`
   and all asset/input/zoom/game-loop duties untouched.
4. **`CDlgTest` ctor**: `m_scene = std::make_unique<EngineSW>(*this);
   setSceneEngine(m_scene.get());` — the mixin forwarders then reach
   the SW backend through the abstract `Engine` automatically.
5. **`CDlgTest::paintEvent()`**: **unchanged** — `drawScreen(bitmap)` /
   `drawLevelIntro(bitmap)` keep calling the (now neutral) forwarders.
6. Delete the commented-out `//m_cameraMode = CAMERA_MODE_DYNAMIC;`
   (`dlgtest.cpp` L45) — the static mode no longer exists (D27).
7. **Ship order**: engine-side Steps 1–7 land first with forwarders in
   place; the editor migration is an independent later commit. Both
   call paths execute identical code, so any interim combination
   (new engine + old editor, or re-vendored editor) is correct.
8. ~~Final engine-side step: delete the `CGameMixin::draw*`
   forwarders~~ — **withdrawn by Step 7**: the forwarders dispatch
   through the abstract interface and are permanent neutral plumbing;
   retirement is optional and no longer gates this plan.

**Status 2026-12-15: editor-side landed; residue cleared same day
(maintainer go).** Migration
committed in `cs3-map-edit` 2026-12-08 (`6b8721e`): the ctor binds
`m_scene = std::make_unique<EngineSW>(*this)` and `paintEvent` calls
`m_scene->renderScene/renderLevelIntro` directly — EngineSW's
Qt-hostable entry points, a deviation from item 5's "unchanged"
plan over the same code path. Item 2 moot: `mapedit.pro` deleted
2026-12-15 (`2e4fce6`, re-vendor sync) — CMake is the editor build
and covers every vendored `.cpp` but `sn_sdl.cpp`. Residue:

- `recorder.cpp` divergence resolved same day: vendored copy synced
  to match engine (editor staged, post-`2e4fce6`); `bin/sync.py`
  no longer excludes `recorder.*`.
- Item 6 done 2026-12-15: dead `//m_cameraMode = CAMERA_MODE_DYNAMIC;`
  comment deleted (`dlgtest.cpp:48`; symbols gone from `gamemixin.h`,
  so it could never be uncommented). Editor incremental build green
  after the deletions.
- A/B pixel gate: **waived 2026-12-15** (maintainer go). Rationale: the
  Step 3+ gate already accepts the D27 static→dynamic camera switch, so
  strict pixel-identity with the pre-migration path was never
  achievable; migration verified by direct scan (2026-12-15) and the
  editor CMake-only build is green.
- Cleanup ruled 2026-12-15: dead tracked `statedata copy.h`
  (2026-11-06 pre-rename snapshot, zero refs) and `anniedata.h`
  (zero refs, not engine-side) **deleted** — editor-only files outside
  `bin/sync.py`'s glob scope, so they will not reappear. `ISound.h`
  **kept**: the earlier "stale" label was wrong — it is live on both
  sides (`engine.h:19` and `game.cpp:35` include it;
  `CGame::attach(std::shared_ptr<ISound>)` is a live API and the editor
  compiles those vendored files). `sn_sdl.{cpp,h}` **kept** editor-side:
  zero refs and not built there, but the engine builds `implementers_lib`
  from them — editor-only deletion would create vendor drift for no gain.

   AGENTS.md compat-layer clearance (2026-11-28: do not perform
   earlier) satisfied — engine-side Steps 1–5+7+8 landed before
   the editor migration.

## Verification gates

- Step 1: all suites green; `t_gamemixin` dynamic-viewport pixel
  assertions unchanged.
- Step 3: `t_gamemixin` passes with **zero test edits** (forwarders keep
  the shims pointing at the same mixin surface).
- Step 3+: sibling Qt repo `cs3-map-edit` (consumes the engine sources
  under `src/runtime/`, built by CMake — qmake `.pro` dropped
  2026-12-15) builds after re-vendoring; its test dialog renders
  identically except the accepted D27 static→dynamic camera switch.
- Step 6: `CDlgTest` via `EngineSW` renders pixel-identical to the
  pre-migration forwarder path (A/B screenshot of the same test level;
  A/B gate waived 2026-12-15 — see status);
  after Step 6.8, grep shows no callers of `CGameMixin::draw*` outside
  `EngineSW`/`t_gamemixin`, and `t_gamemixin` is green with shims
  re-pointed.
- Step 4: manual A/B — same level, `renderer=hardware` output identical
  to pre-plan (HW code untouched); `renderer=software` boots to gameplay
  and matches `t_gamemixin` composites; title/menu/keyboard modes blank
  is accepted (Step 3 stub allowance).
- Transition helpers H1/H2 (done 2026-11-28): 112/112 `ctest` green;
  `renderer=hardware` present path unchanged.
- Formatting: clang-format per repo style; new files carry the standard
  GPL header; `bin/refresh.py` for CMakeLists.

## Out of scope (do not creep)

- Scene-pass unification above the interface (exploration plan P5).
- Any actor/monster-grid/coordinate change (P0+).
- Deleting `engine_hw.cpp` or `EngineSW` (D28: both ship forever).
- `t_gamemixin` pixel-expectation changes — any that seem needed is a
  behavior change; stop and re-scope.

## Risks

- **Cross-repo API:** `CGameMixin` has two known client implementations
  — `CRuntime` (this repo, `runtime.h` L46) and `CDlgTest`
  (`cs3-map-edit/src/dlgtest.cpp`, which also touches asset/input members
  directly). The mixin's draw + state-member surface is frozen from the
  outside; the Step 3 forwarders are a *transitional* compatibility
  lock, removed in Step 6.8 only after the editor ships on `EngineSW`.
  Grep the
  editor repo for further `CGameMixin` subclasses before Step 3 (checked
  2026-11-28: `CDlgTest` is the only one there). Note the editor
  **vendors** engine sources under its `src/runtime/`, so "builds
  unchanged" means after it re-vendors the updated tree.
- `CGameMixin::draw*` reads mixin/game state directly (~23 functions);
  the move is mechanical but broad. Mitigate: pure relocation commits,
  `git mv`-style diffs, oracle suite is already pixel-based.
- Forwarders make `CGameMixin`'s surface look stable while bodies moved;
  any host doing more than calling draw* (e.g. CDlgTest poking
  `m_joyState`, asset members) keeps working only because the *members*
  stay put in the mixin — do not relocate state members during this
  plan.
- `centerCamera()` may have load-time roles beyond static mode — check
  before deleting in Step 1.
