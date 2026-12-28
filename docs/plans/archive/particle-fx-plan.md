# Plan — generic ambient particle FX (PARTICLE_FX state, per map)

Status: **IMPLEMENTED** (2026-12-27 — spec of record:
[`particle-fx.md`](../../spec/gamespec/particle-fx.md); §2 backlog carried
verbatim into the archive — and shipped the same day on user request, see
the spec). Supersedes the rendering half of
[`snow-particle-exploration.md`](../snow-particle-exploration.md) (option B);
the ini-sidecar toggle idea there is **dropped** — the carrier is the map's
own state table (task ruling: `State => PARTICLE_FX = 0x7e`).

Task: generic ambient particle effect, toggleable per map —
none (default) / snow (1) / rain (2), plus suggested future effects.

## 0. Ground (verified 2026-12-27 @ working tree)

- **The state key and enum already exist, with zero consumers**:
  `StateValue::PARTICLE_FX = 0x7e` and `enum ParticuleFx { ParticuleFx_None,
  ParticuleFx_Snow, ParticuleFx_Rain }` (`src/statedata.h:31,77-82`). Keep
  the existing spelling ("Particule") — renaming is a gratuitous diff.
- **Carrier is free**: `CStates` is a generic key→u16 (`m_stateU`) /
  key→string table; `readCommon`/`writeCommon` serialize *all* pairs with no
  key whitelist (`src/states.cpp:81-139`). `getU` returns 0 for an absent
  key (`src/states.cpp:40-47`) — **None is the default for free**;
  `setU(k, 0)` erases the key (`src/states.cpp:24-30`) — None never rides a
  save. Adding a *usage* of an existing generic slot is content, not
  structure: **no `ENGINE_VERSION` bump, no `MapVersion` change, no map
  format change** (AGENTS.md serialized-state rule covers member/wire-field
  changes only).
- **Per-frame state reads at draw/tick time are an established pattern**:
  `getMap().title()` per HUD draw (`src/engine.cpp:328`), `getU(TIMEOUT)`
  per tick (`src/gamemixin.cpp:1281`), `getS(MUSIC)` at level load
  (`src/runtime.cpp:1627`).
- **Both renderers have the primitives and the front-pass slot**: HW
  `drawRect(SDL_FRect, ...)` + `SDL_BLENDMODE_BLEND` (bump-flash pass
  `src/engine_hw.cpp:1281-1299`), SW `drawRect(CFrame&, rect_t, Color,
  fill)` (`src/engine_sw.cpp:260`, palette `src/color.h`). Front fx points:
  `drawFx(true, ...)` at `src/engine_hw.cpp:1271` / `src/engine_sw.cpp:1139`;
  boss passes end at `:1277` / `:1150`. `m_ticks` is already consumed in
  both (`engine_hw.cpp:1283`, `engine_sw.cpp:1157`). View geometry (px
  bounds, shake `sx/sy`) comes from the existing `calcViewGeometry` struct
  (`g.maxCols` etc., fx spec R2).
- **Ambient precedent (S5, poison aura)**: derived draw entries, free-
  running tick clock, never instantiated, never serialized
  (`docs/spec/gamespec/extended-fx.md` §2 S5). Particle FX follows this
  status exactly: cosmetic, out of the sim, out of the savegame.
- **Editor visibility**: `g_keyOptions` (`src/statedata.cpp:23-58`) is the
  state-key list surfaced to tooling; `PARTICLE_FX` is missing from it.
- No particle/weather code exists anywhere (`grep particle|weather|snow`
  over `src/`: only the reserved enum).

## 1. Design

### 1.1 Carrier (per map)

The map's `CStates` carries `PARTICLE_FX` as a **U-type** entry (numeric,
like `TIMEOUT`/`POS_EXIT`), value = `ParticuleFx`:

| value | effect |
|---|---|
| absent / 0 | `ParticuleFx_None` (default — every existing map) |
| 1 | `ParticuleFx_Snow` |
| 2 | `ParticuleFx_Rain` |

Authored per map in the editor (state table); custom archives opt in the
same way. Out-of-range values clamp to None (silent — a per-frame LOGW at
60 fps is spam; an authoring typo degrades to "no FX", which is graceful).

### 1.2 Gate accessor (`CGame`)

```cpp
// src/game.h — next to the other state readers
ParticuleFx particuleFx() const
{
    const uint16_t v = getMap().statesConst().getU(PARTICLE_FX);
    return v <= ParticuleFx_Rain ? static_cast<ParticuleFx>(v)
                                 : ParticuleFx_None;
}
```

Read per call (unordered_map find, ns-scale, 2 renderers × 60 fps —
negligible); no cache, so savegame restore and map swaps are automatically
correct without a second chokepoint.

### 1.3 Generic effect descriptor (`src/statedata.{h,cpp}` — no new file)

The enum already lives in statedata; the parameter table and the pure
position math live beside it. One descriptor serves every effect — snow and
rain are two rows, future effects are new rows + enum values:

```cpp
struct ParticuleFxDef
{
    uint16_t count;      // particles on screen
    int16_t  vx, vy;     // px per tick; +vy falls, -vy rises
    uint8_t  w, h;       // particle size in px (1x1 dot .. 1x3 streak)
    uint8_t  swayAmp;    // horizontal sway amplitude, px (0 = none)
    uint8_t  swayPeriod; // sway period in ticks (0 = none)
    uint8_t  r, g, b;    // color (renderers map to Color / SDL_Color)
};
const ParticuleFxDef *getParticuleFxDef(ParticuleFx fx); // None -> nullptr
```

Initial rows (tuning knobs — calibrate on a real map, not on paper):

| fx | count | vx, vy | w×h | sway | color |
|---|---|---|---|---|---|
| Snow | 96 | 0, +1 | 2×2 | amp 6, period 96 | white `ffffff` |
| Rain | 128 | +1, +5 | 1×3 | none | pale blue `b0c4de` |

### 1.4 Stateless position math (pure function, shared)

```cpp
// inline in statedata.h — int math only, no dependencies
// per particle i, tick t, viewport (viewW × viewH) px:
//   seed  = i * 0x9E3779B9u            // fixed mix, no PRNG, no table
//   x = (seedX(i, viewW) + t*vx + sway(t, i)) mod viewW
//   y = (seedY(i, viewH) + t*vy)       mod viewH   // wrap = respawn edge
```

- Seeds derive from the particle index by fixed integer mixing — no seed
  array, no state, nothing to clear on level change.
- Modulo wrap is the respawn: flakes leave one edge, re-enter the opposite.
- Sway: integer triangle wave in `[-swayAmp, +swayAmp]` (or `sinf` —
  implementation choice; cosmetic-only, replays never simulate it).
- **Screen-space (view-relative), not world-anchored**: flakes fall past the
  camera — the classic weather look; world-anchoring adds camera-offset
  bookkeeping for no visible gain.
- Tick source: the renderers' existing `m_ticks`. Pause freezes the flakes
  (same behavior note as the poison aura clock — cosmetic, accepted).
- Deterministic for free; zero sim/savegame impact.

### 1.5 Draw pass (both renderers, double-render convention)

`EngineHW::drawParticuleFx(const viewGeometry&, int sx, int sy)` and the
`EngineSW` mirror, ~25 lines each: gate on `m_game->particuleFx()` →
`getParticuleFxDef` → loop `count`, compute pos via §1.4, fill one rect of
`w×h` (HW: `SDL_FRect` + blend; SW: `rect_t` + `Color`). Frontmost, glued
to the shaking viewport (`+sx/+sy` like every other pass), called after the
boss pass (`engine_hw.cpp:1277` / `engine_sw.cpp:1150`) and before the
bump-flash feedback rect. No art asset — filled rects only.

## 2. Recorded suggestions — future effect backlog

**Recorded for future reference (maintainer request, 2026-12-27).** This
section is the backlog: keep it verbatim when this plan is implemented and
moved to `docs/plans/archive` — it is the reference for what was proposed
and why. Ship none of it now: YAGNI until a map author asks.

All fit the §1.3 descriptor and the §1.4 math unchanged. Intended future
declaration (append-only):

```cpp
enum ParticuleFx
{
    ParticuleFx_None, // 0 — off (default; absent state key)
    ParticuleFx_Snow, // 1 — shipped by this plan
    ParticuleFx_Rain, // 2 — shipped by this plan
    // --- suggested backlog, ship on demand (append-only) ---
    ParticuleFx_Leaves,    // 3
    ParticuleFx_Ash,       // 4
    ParticuleFx_Embers,    // 5
    ParticuleFx_Bubbles,   // 6
    ParticuleFx_Dust,      // 7
    ParticuleFx_Fireflies, // 8 — needs a blinkPeriod descriptor field
};
```

| value | effect | params sketch | maps |
|---|---|---|---|
| 3 | `ParticuleFx_Leaves` | slow fall (vy +1), strong sway (amp 10, period 120), 2×2, olive/brown | forest, graveyard |
| 4 | `ParticuleFx_Ash` | slow fall (vy +1), no sway, 1×1, gray, sparse (count 48) | burnt, industrial |
| 5 | `ParticuleFx_Embers` | **rising** (vy −2), slight sway, 1×1, orange-red | lava, furnace, boss arenas |
| 6 | `ParticuleFx_Bubbles` | **rising** (vy −1), sway (amp 4), 1×1, pale cyan | swamp, underwater |
| 7 | `ParticuleFx_Dust` | slow drift both axes (vx +1, vy +1... mixed signs per seed), 1×1, faint gray, low count | caves, interiors |
| 8 | `ParticuleFx_Fireflies` | slow drift + **blink** (needs one new descriptor field `blinkPeriod`, 0 = off; drawn iff phase parity) 1×1, yellow-green | night garden |

Notes:

- Rise = negative `vy` — the same wrap formula re-enters at the bottom
  edge; no machinery change.
- **Append-only stability rule:** the `PARTICLE_FX` value is authored map
  content (u16 in the map's state table), so the enum values are
  quasi-serialized: 0/1/2 must never be renumbered, inserted into or
  retyped — new effects append past the last value (same spirit as the
  AGENTS.md serialized-state rule, one level down).
- Ship checklist per effect: enum value + descriptor table row (§1.3) +
  test row (§5). Fireflies additionally need the `blinkPeriod` descriptor
  field. No renderer change ever — the pass is generic by construction.

## 3. File inventory (~150 lines + tests + docs)

1. `src/statedata.h` — `ParticuleFxDef` + `getParticuleFxDef` decl + inline
   position helper (~40 lines). Enum untouched (exists).
2. `src/statedata.cpp` — descriptor table + `DEF(PARTICLE_FX)` in
   `g_keyOptions` (~25 lines).
3. `src/game.h` — `particuleFx()` accessor (~6 lines).
4. `src/engine_hw.cpp` — `drawParticuleFx` + call site (~30 lines).
5. `src/engine_sw.cpp` — mirror (~30 lines).
6. `tests/unit/t_particulefx.cpp` — new suite + `add_test_suite` in
   `tests/CMakeLists.txt`.
7. Docs: `docs/spec/gamespec/particle-fx.md` + index from
   `docs/spec/README.md` + compliance mirror (SHA256 checkpoint flipped
   only after build + ctest).

No `src/` new file ⇒ no `bin/refresh.py` run needed (verify at
implementation; if a `.cpp` is added, run it). No `ENGINE_VERSION` bump
(§0). No new data file, no asset.

## 4. Rollout

1. statedata table + helper + `CGame::particuleFx()` + unit tests. Nothing
   draws yet — zero behavior change.
2. HW + SW draw passes + SW pixel oracle. First snow map (author sets
   `PARTICLE_FX=1` in the editor, or a fixture map in tests).
3. (Later, on demand) extra effects = enum value + table row + test row.

## 5. Tests

- `t_particulefx.cpp`:
  - position math: wraps inside `[0, viewW/viewH)` across many ticks and
    odd view sizes; negative `vy` moves up (embers/bubbles case); sway
    bounded by `swayAmp`.
  - gate: state absent → None; `setU(PARTICLE_FX, 1/2)` → Snow/Rain;
    out-of-range (e.g. 99) → None.
  - SW oracle (`t_gamemixin` fixture convention): Snow on → exactly
    `count` white rects emitted by the front pass; absent → zero. Assert
    counts/bounds, not exact pixels (sway may be `sinf`).
  - states round-trip with a `PARTICLE_FX` entry through `CMap` write/read
    (generic container — light coverage; `t_states` may already own it).
- Determinism-harness goldens do not move (cosmetic pass, sim untouched).

## 6. Skipped on purpose

- fx-instance route (`fx_t` spawns): serializes into saves (extended-fx
  N1) — wrong tool for ambient FX (exploration doc §1 A).
- ini sidecar toggle: dropped by the state-carrier ruling; the map state
  table is the per-map home.
- `MapVersion`/XTR format change: unnecessary (§0) and editor-breaking.
- World-anchored flakes, depth layers, wind gusts, accumulation/snowdrift:
  add when an authored map demands them.
- Master "weather OFF" options-menu toggle: `option-menu-toggle.md` brief
  covers it if ever requested (session-global, not per-map).

## 7. Open questions

1. Editor side: confirm the external editor surfaces `getKeyOptions()` and
   can author U-type state values (assumed — same as `TIMEOUT`); if not,
   a small editor-side change is needed outside this repo.
2. Seed a demo: set `PARTICLE_FX=1` on one shipped `levels.mapz` level for
   a visible demo, or ship docs-only and let authors opt in?
3. Palette/density values in §1.3 are paper numbers — calibrate on a real
   map before signing off (knobs stay in the descriptor table).
4. Shake-glue (recommended: yes) and pause-freeze (aura precedent) —
   confirm acceptable.
