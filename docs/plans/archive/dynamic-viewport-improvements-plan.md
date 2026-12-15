# Dynamic viewport improvement plan

Date: 2026-11-29. Status: proposed. No behavior changes intended; every
step is pinned by `test_gamemixin_viewports`
(`tests/unit/t_gamemixin.cpp:654`) plus full `ctest`.

Targets (from the examination, ranked): duplicated camera math across the
SW/HW viewport twins, triplicated edge-clip rect math with two different
clipping models, `break`-driven loop bounds sized from the wrong extent,
duplicated SDL viewport boilerplate with function-local static state, and
per-frame vector churn.

Rules that bind every step: no serialized-state change (so **no
`ENGINE_VERSION` bump** — this is all render/camera-local), keep all
compat layers, MS-style clang-format, out-of-source build:
`cmake -B build && cmake --build build && ctest --test-dir build`.

## Step 1 — Shared view geometry struct — **landed 2026-11-29**

> Landed note: the struct + `calcViewGeometry` factory live on **`Engine`**
> (public shared scene vocabulary, engine.h) rather than `CGameMixin`, so
> `EngineHW`/`Engine::gatherSprites` (the third extent-math copy found during
> implementation) can reach them without a mixin dependency. `CGameMixin`
> aliases `viewGeometry_t` and adds a live `viewGeometry()` wrapper;
> `EngineSW` calls it via `m_ctx`. `EngineHW` deliberately keeps its own
> sources (`EngineState` snapshot + `Engine` view size) and calls
> `calcViewGeometry` directly — only the math is shared, no behavior change.
> Step 5 (buffer reuse) deferred by maintainer request.

Single source of truth for the parity math both twins recompute today
(`engine_sw.cpp:812-824`, `engine_hw.cpp:903-914`, `centerCamera`,
`moveCamera`, `gatherSprites`).

- Add to `CGameMixin` (next to `cameraContext_t`, `gamemixin.h:206`):

  ```cpp
  struct viewGeometry_t
  {
      int mx, ox, my, oy;      // m_cx/2, m_cx&1, ...
      int maxRows, maxCols;    // getHeight()/TILE_SIZE, ...
      int rows, cols;          // min(max*, map dims)
      int halfOffset;          // TILE_SIZE / 2
      int fxLeft, fxTop;       // mx*TILE_SIZE + (ox ? halfOffset : 0)
      int viewRows, viewCols;  // rows + oy, cols + ox (draw extents)
  };
  viewGeometry_t viewGeometry() const;
  ```

- `EngineSW` reads it live like the other shadowed state (or calls the
  helper through `m_ctx`); `EngineHW` calls it on `m_state`. Replace the
  local recomputations in both `drawViewPortDynamic` bodies,
  `centerCamera`, `moveCamera`, `gatherSprites`, and the `fxLeft/fxTop`
  pair (spec `extended-fx.md` R2 stays the pinned semantics; add a
  comment on the struct pointing there).
- Verify: `test_gamemixin_viewports` + `t_engine` gather tests green,
  byte-identical pixels not required (tests assert pixels).

## Step 2 — One edge-clip rect helper — **landed 2026-11-29**

> Landed note: `EngineSW::viewportEdgeRect(g, x, y, rect, dx, dy)` owns the
> rect **and** the draw dest (the tile loop's `firstX ? 0 : px` and the
> sprite loop's `px - (x && ox ? half : 0)` rules were proven identical:
> both are `x > 0 ? x*16 - (ox ? 8 : 0) : 0`), so the tile loop's running
> `px`/`py` counters were deleted with it. HW untouched — it deliberately
> lets SDL clip.

The SW tile loop (`engine_sw.cpp:876-888`) and sprite loop
(`:916-940`) carry the same `firstX/lastX/firstY/lastY` ternary soup.

- Add a private `EngineSW` helper
  `bool edgeRect(const viewGeometry_t &, int x, int y, rect_t &rect) const`
  returning whether the (x,y)-relative tile at viewport coords needs
  clipping, filling `rect` with the existing half-tile logic; the draw
  dx/dy rule (`!firstX ? px : 0`) moves into a tiny sibling or stays at
  the two call sites — keep whichever keeps the helper honest, do not
  abstract HW (HW deliberately lets SDL clip; do **not** unify the
  clipping models).
- Verify: same suite; the odd/even offset and edge-tile assertions are
  the oracle.

## Step 3 — Hoist per-layer draw extents — **landed 2026-11-29**

> Landed note: hoisted `visCols`/`visRows` clamps in both SW and HW
> `drawViewPortDynamic` layer loops; per-row `break` conditions deleted.
> Negative clamps (camera past layer edge) simply skip the loop.

Both passes size the loops from `map->width()` but break on
`layer->width()`; rows past the map bottom still iterate-and-break.

- In both `drawViewPortDynamic` bodies, replace the per-row `break`
  conditions with hoisted per-layer clamps:
  `visCols = std::min(viewCols, layer->width() - mx)` (skip layer if
  `<= 0`), likewise `visRows`. Loop `x < visCols`, `y < visRows`.
  `firstX/lastX` still key off `ox && x == 0` / `ox && x == cols` — do
  not change which columns are flagged; the "edge half-column drawn"
  test pins this at the right map edge.
- Verify: `test_gamemixin_viewports` (both edge tests), plus run the
  `tests/scripts` suites to catch map-edge regressions.

## Step 4 — SDL viewport plumbing dedup (runtime.cpp) — **landed 2026-11-29**

> Landed note: split into two helpers — `refreshOutputViewport()`
> (retry-until-valid + `SDL_SetRenderViewport`, false = keep viewport,
> BUG-H21 LOGW) and `applyRezPresentation()` (logical presentation from
> `m_resolutions[m_resolution]`), because the resize path's logical
> block differs (`getWidth()*SCALE` with change-guard) and stays at its
> call site. `handleWindowResize` now also retries via the helper
> (strictly safer against transient 0x0 output sizes); statics replaced
> by members `m_lastLogicalW`/`m_lastLogicalH`.

- Extract `CRuntime::applyOutputViewport()`: the
  `SDL_GetRenderOutputSize` retry loop + `SDL_SetRenderViewport` +
  `SDL_SetRenderLogicalPresentation(currentRez...)` block duplicated at
  `runtime.cpp:1994-2009` and `2049-2069`.
- Replace the function-local `static int last_sx/last_sy` in
  `handleWindowResize` (`runtime.cpp:413-414`) with members
  `m_lastLogicalW/m_lastLogicalH` on `CRuntime`.
- Keep the BUG-H21 behavior: `SDL_GetRenderOutputSize` failure → `LOGW`
  + keep viewport.
- Verify: `t_runtime` green; manual smoke: resize + F11 fullscreen
  toggle both renderers.

## Step 5 (optional, only if frame time ever matters) — buffer reuse

Promote `sprites`/`overlays` to reused, `reserve`d members. Skipped by
default (ponytail: no perf problem measured; add when the SW pass shows
up in a profile).

## Done criteria

- Steps 1-4 each land as their own commit with `ctest` green.
- Zero changes to `CActor`/`CMap`/`CLayer` data, savegame, recorder.
- Update `docs/compliance/src-checklist.md` hashes for `gamemixin.cpp`,
  `engine_sw.cpp`, `engine_hw.cpp`, `runtime.cpp` after the final
  rebuild+retest (hash last, per AGENTS.md).
- Move this file to `docs/plans/archive/` when landed.
