# UI chrome patterns: panels, HW/SW mirroring, blink

Landed with professional-ui-ux-plan.md P2 (2026-12-25); P3 juice reuses
these. The rules that cost a full recon session to establish:

1. **One draw site, two renderers.** Every status/menu prompt mirrors
   in `engine_hw.cpp` + `engine_sw.cpp`. The Engine base can host
   shared geometry (e.g. `Engine::drawPanel()`, `engine.cpp`), but
   each renderer paints its own surface.
2. **`drawPanel()` surface trap.** `Engine::drawPanel()` calls the
   virtual `drawRect(rect_t, color, fill)`. On HW that is correct —
   `EngineHW::drawRect` takes LOGICAL coords and scales by SCALEF.
   On SW the virtual `drawRect` routes to `target()` (the stashed
   scene frame), NOT the bitmap being drawn into — SW must call the
   bitmap-local `drawRect(bitmap, ...)` overload instead (health-bar
   precedent, `engine_sw.cpp`).
3. **Font bgColor trap.** `drawFont`'s bgColor is not "unused
   background": a non-zero bgColor paints the full 8×8 glyph cell
   (HW `fillGlyphBg`; SW `pixColor = bit ? color : bgcolor`). For text
   on a panel pass the panel fill (`PANEL_COLOR_FILL`, `theme.h`) —
   BLACK reads as scattered blocks. Text inset: HW `2 * SCALE` device
   px, SW `2` px (1 px inside the border).
4. **Coordinate conventions differ.** HW `m_font.drawText` x/y are
   device pixels (caller multiplies by SCALE); HW `drawRect` is
   logical; SW is 1:1 (px == logical). `EngineHW::getWidth()` is
   LOGICAL (`isFullWidth` precedent).
5. **Two blink cadences, two tick sources.** Prescreen prompt:
   `((m_ticks >> 3) & 1)` (same cadence as the title's "PRESS SPACE
   TO START", `engine.cpp`). Menu/scores caret: `(m_ticks &
   CARET_SPEED)`. Engine's `m_ticks` (uint64, `setTicks`) drives the
   HW/base path; the mixin's `m_ticks` (uint32) drives SW through the
   shadow reference (EngineSW ctor). Tests set ticks explicitly per
   case.
6. **Golden refresh sites.** `t_engine.cpp` `expectFont(i, text,
   color, label)` pins x/y/scale; `t_gamemixin.cpp` `px()` /
   `nonBlack()` pin panel border/fill/text pixels. Palette: border
   `MENU_COLOR_BORDER` (DARKRED), fill `PANEL_COLOR_FILL`
   (DARKSLATEGREY), prompt text LIGHTGRAY, footer GRAY. 8px grid
   discipline: margins and offsets in multiples of 8 where the layout
   allows.
7. **Pop countdown (P3-A).** Shimmer gain edges are one frame; a scale
   pop would collide with the fixed-width status packing, so pops hold
   the GAIN color instead: `POP_FX = 6` armed on the edge frame,
   decayed on `updateNow` frames (`(m_ticks >> 1) & 1`, sugarFx
   idiom). Trap: `visualStates_t` exists **twice** — `Engine::`
   (`engine.h`) and the `CGameMixin` mirror (`gamemixin.h`) that SW
   aliases; new display-only fields go in both.
8. **Tint hex is ABGR (P3-B).** `blendTint`'s tint follows the
   canonical `0xAABBGGRR` pixel layout — red-200 is `0x0000c8`;
   `0xc80000` is **blue** (this bit three pre-existing call sites;
   `../bugs/resolved/sw-tint-hue-abgr-2026-12-25.md`). Border
   vignettes: four strips with the sides inset past the top/bottom so
   corners blend exactly once — a double-blended corner reads darker
   and breaks exact-pixel asserts.
9. **Rise-armed blink needs a below-minimum sentinel (P3-C).** A
   countdown armed by "state rose" (`ph > snap`) fires on **first
   sight** when the snapshot default (0) sits below the 1-based
   minimum — guard `snap != 0`. And run edge-detect + decay in a
   pre-pass *before* the draw loop's visibility gates (`continue`
   paths), or hidden/skipped bosses keep stale snapshots and
   false-flash the moment they return on screen.
10. **Two level files, and display is 1-based (boss-level facts).**
    Shipped `data/levels.mapz` (32 levels) ≠ trace fixture
    `tests/in/levels1.mapz` (15 levels) — boss claims must name the
    file. HUD/menu numbers are `level() + 1` (`engine.cpp:255`), so
    displayed LEVEL 13 = internal index 12. Shipped boss spawns
    (verified by loading every level): indices 3/6/12/25/27/28 —
    Mr. Demon, Ghost ×2, Harpy, **Beholder (index 12, phases
    50%/25% — the P3-C flash target)**, Arachine. The trace fixture
    spawns **0 bosses at any level**, so boss-dependent features are
    golden-invisible there; a `TRACE_LEVEL` switch cannot fix it,
    only a fixture change (golden-refresh + coverage ruling) can.