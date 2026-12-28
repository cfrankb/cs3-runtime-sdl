# Exploration — snow particle effects, per-map toggle

Status: **SUPERSEDED** by [`particle-fx-plan.md`](archive/particle-fx-plan.md)
(2026-12-27): rendering half kept (option B, stateless pass); the ini
sidecar toggle is dropped — the per-map carrier is the existing
`PARTICLE_FX = 0x7e` map state (`src/statedata.h`), values None/Snow/Rain.

## 0. Ground (verified 2026-12-27 @ working tree)

- **No particle system exists** (`grep particle|weather|snow` over `src/`:
  zero hits). Anything here is new machinery.
- **Extended FX (`fx_t`/`g_fxData`) is instance-based and serialized**:
  every live `fx_t` rides the savegame (spec `docs/spec/gamespec/
  extended-fx.md` §4 N1). Spawning weather flakes as fx instances would put
  hundreds of cosmetic records in every save.
- **The blessed ambient precedent is S5 (poison aura)**: derived draw
  entries, free-running clock (`CGame::m_fxTick`), *never instantiated,
  never serialized* (extended-fx.md §2 S5). Ambient weather belongs to this
  pattern, not the instance pattern.
- **Both renderers already have filled-rect primitives** for particle-ish
  draws: HW `EngineHW::drawRect(SDL_Renderer&, SDL_FRect, ...)` + blend mode
  (bump-flash pass `src/engine_hw.cpp:1281-1299`), SW
  `EngineSW::drawRect(CFrame&, rect_t, Color, fill)` (`src/engine_sw.cpp:260`).
  Snow is 1–2 px filled rects — no sprite art required.
- **Front/back fx draw points exist per renderer** (`drawFx(false/true, ...)`
  in `EngineHW::drawViewPortDynamic` `src/engine_hw.cpp:1251,1271`): a snow
  pass slots in beside them with the same view-origin math (spec R2).
- **Per-map identity today**: maps come from a `CMapArch` archive
  (`data/levels.mapz`, `-m` override) and carry a stable `title()` (XTR
  section, `src/map.cpp:270-322`), already displayed in the UI
  (`src/engine.cpp:328`). `CGame::loadLevel()` is the chokepoint every level
  start routes through (`src/game.cpp:742` comment).
- **Ini sidecar pattern is established**: `colormaps/<name>.ini` under the
  asset prefix (`src/runtime.cpp:2973`), `bosses.ini` grammar
  (`src/bossdata.cpp`), planned `hostiles.ini`. A new `data/*.ini` fits
  without inventing anything.
- **Map file format has an optional XTR extension section** with its own
  version (`XTR_VER0/1`, `src/map.cpp:32-51`) — but the XTR_VER1 reader
  hands the rest of the file to `readStates()` immediately after the title
  (`src/map.cpp:310-314`), so inserting a flags byte before states would be
  misread by current readers, and `MapVersion` bumps are governed by the
  AGENTS.md serialized-state rule (CMap data change ⇒ `ENGINE_VERSION` +
  `tests/t_game.cpp` `EXPECTED_VERSION` mirror, new version branch only).

## 1. Rendering options

### A. Reuse extended FX (`FX_REPEATABLE` instances) — rejected

Machinery exists (spawn/tick/cull/draw, both renderers consume `fxDraw_t`),
but: instances serialize into saves (N1) → weather bloats every savegame and
rides the versioned record; per-flake spawn/erase churn for something that
is pure decoration; the spec's own S5 ruling says ambient effects must not
be instantiated. Wrong tool.

### B. Dedicated stateless particle pass — **recommended**

Flakes are a pure function of the game tick and per-flake constants —
no update loop, no state to serialize, nothing to clear on level change:

```cpp
// per flake i (fixed count, e.g. 96), constants seeded once:
//   x = (seedX[i] + tick * driftX[i]) % viewW
//   y = (seedY[i] + tick * fallY[i])   % viewH   // wrap = respawn at top
```

- Positions derived in the renderer from `m_ticks` (already consumed there
  for the bump flash) + a small per-flake constant table in `CGame` (shared
  by SW/HW like all fx state). Deterministic for free; cosmetic-only, so
  replay/sim semantics are untouched (same status as `m_fxTick`).
- Drawn as 1–2 px white filled rects in a front pass beside `drawFx(true)`
  in both renderers, reusing the existing view-origin/parity math (R2).
- Screen-space (view-relative), not world-anchored: flakes fall past the
  camera, which is the classic weather look; world-anchoring adds camera
  offset bookkeeping for no visible gain. Whether the pass shakes with the
  camera (`+sx/+sy` like tiles) is a one-line aesthetic choice — recommended:
  yes, glued to the viewport like every other pass.
- Cost: ~40–60 lines total (constant table + 2 draw hooks + gate check).
  No art asset; if authored flakes are ever wanted, `fxData_t`/sheet F1–F3
  is the upgrade path and `docs/briefs/vfx_sources.md` lists local packs.

### C. Scrolling tile-overlay layer — rejected

Tile machinery could scroll a noise layer, but it reads as texture, not
particles, and drags layer semantics (baseID, draw order) into a cosmetic
need. No advantage over B at any size.

## 2. Per-map toggle options

### 1. `MapVersion` bump / new `CMap` member (`m_weather`) — rejected for now

The "official" home, but the most expensive path by far: CMap data-structure
change ⇒ AGENTS.md serialized-state rule (`ENGINE_VERSION` bump + mirrored
`EXPECTED_VERSION` + new `VERSION4` branch in `readCommon`, never widened
old branches), mirrored write path, and the external map editor must learn
to emit it. The XTR section looks like a cheaper piggyback but the VER1
reader delegates the file tail to `readStates()` right after the title —
a flags byte there breaks current readers. Correct home only if the
maintainer wants weather as permanent authored map data; not for a
cosmetic toggle.

### 2. Title-keyed ini sidecar (`data/weather.ini`) — **recommended**

```ini
# weather.ini — per-map ambient effects, keyed by map title
[Snowfield]
snow on

[Frozen Lake]
snow on
density 160        # optional, default 96; future keys live here
```

- Grammar mirrors `bosses.ini`/`colormaps/*.ini` conventions; loader is a
  small fork of the existing ini helpers (or reuse `parseColorMaps`-style
  tokenising) — ~60 lines.
- Lookup at `CGame::loadLevel()` (the chokepoint) by `title()`; missing
  file/section/title = snow off, no warning spam (absence is the default,
  unlike bosses.ini where a missing file is anomalous).
- Works with custom archives (`-m`): authors opt in by adding a section —
  no engine rebuild, no format change.
- Weakness: titles are not guaranteed unique (same-title maps share
  weather — acceptable, they share identity anyway) and empty titles are
  legal (`size != 0` check, `src/map.cpp:296`) — empty-title maps simply
  can't opt in; document it.

### 3. Hardcoded code table (title/index → snow) — fallback only

Zero data files, but content-in-code and custom maps can't opt in. The ini
is barely more work and is the repo's pattern; pick this only if the
maintainer refuses a new `data/` file.

### 4. Options-menu / valstore master toggle — complementary, not this task

The task says *per map*. A session-global "weather: OFF" master switch is
the `docs/briefs/option-menu-toggle.md` recipe (session-only, no
persistence) and can layer on top later if requested. YAGNI now.

## 3. Recommendation

**B + 2**: stateless tick-derived flake pass drawn in both renderers,
gated by a title-keyed `data/weather.ini` lookup at `loadLevel()`.

- No `ENGINE_VERSION` bump (nothing serialized; options precedent:
  option-menu-toggle.md — cosmetic/session state is not savegame state).
- No map format change, no editor change, no art asset.
- Rough size: ~120–150 lines + loader + tests.

### Tests

- `tests/unit/`: ini loader (section hit/miss, `density` default, missing
  file = empty + success) — patterned on the t_hostiledata fixture plan.
- Flake math: pure-function assertions (wrap stays in `[0, viewW/H)`,
  count constant) — smallest runnable check, no framework.
- Gate: `loadLevel()` on a fixture archive sets/clears the weather flag by
  title; SW draw pass emits exactly `density` rects when on, zero when off
  (SW pixel oracle convention, `tests/unit/t_gamemixin.cpp`).
- No determinism-harness goldens move (cosmetic pass, sim untouched).

### Open questions for the maintainer

1. Screen-space flakes (recommended) vs world-anchored?
2. Flake count/density default (96 proposed) and shake-glue choice.
3. Ship `data/weather.ini` with a seeded section for an existing
   `levels.mapz` title, or empty file + docs only?
4. Later: master OFF in the options menu (option-menu-toggle brief) —
   in or out of first cut?
