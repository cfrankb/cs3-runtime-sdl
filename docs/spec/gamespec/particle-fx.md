# Ambient Particule FX (`PARTICLE_FX`) Specification

Status: **Implemented** (2026-12-27: descriptor table + stateless tick
position math + HW/SW front passes; tests `t_particulefx`,
`t_gamemixin_particulefx`). Plan of record:
[`particle-fx-plan.md`](../../plans/archive/particle-fx-plan.md) (shipped;
its §2 carries the future-effect backlog verbatim).

Ambient weather particles (snow, rain) toggleable per map through the map's
own state table. Cosmetic only — out of the sim, out of the savegame — the
S5 poison-aura precedent of [`extended-fx.md`](extended-fx.md) exactly:
derived draw entries, free-running tick clock, never instantiated, never
serialized.

## 1. Carrier — map state

`StateValue::PARTICLE_FX = 0x7e` (`src/statedata.h`), a U-type entry in the
map's `CStates`; listed in `getKeyOptions()` for editor visibility.

| value       | effect                                     |
|-------------|--------------------------------------------|
| absent / 0  | `ParticuleFx_None` (default — every existing map) |
| 1           | `ParticuleFx_Snow`                         |
| 2           | `ParticuleFx_Rain`                         |

Invariants:

- I1. **None is the default for free**: `getU` returns 0 for an absent key
  and `setU(k, 0)` erases — None never rides a save.
- I2. **No format change**: `CStates` is a generic key→u16 table serializing
  all pairs; adding a *usage* of an existing generic slot is content, not
  structure — no `ENGINE_VERSION` bump, no `MapVersion` change.
- I3. **Out-of-range values clamp to None silently**
  (`CGame::particuleFx()`): an authoring typo degrades to "no FX"; a
  per-frame LOGW at 60 fps would be spam.
- I4. **Enum values are quasi-serialized**: `PARTICLE_FX` is authored map
  content, so the `ParticuleFx` values 0/1/2 must never be renumbered,
  inserted into or retyped — new effects append past the last value (the
  plan's §2 backlog is the reference).

## 2. Gate — `CGame::particuleFx()`

`src/game.h`: reads `getMap().statesConst().getU(PARTICLE_FX)` **per call**,
no cache — savegame restores and map swaps are automatically correct
without a second chokepoint (the established per-frame state-read pattern,
cf. `getU(TIMEOUT)` per tick).

## 3. Descriptor table — `src/statedata.{h,cpp}`

`ParticuleFxDef` — one row per effect; the renderer pass is generic over
rows:

| field         | type       | meaning                                  |
|---------------|------------|------------------------------------------|
| `count`       | `uint16_t` | particles on screen                      |
| `vx`, `vy`    | `int16_t`  | px per tick; +vy falls, -vy rises        |
| `w`, `h`      | `uint8_t`  | particle size in px                      |
| `swayAmp`     | `uint8_t`  | horizontal sway amplitude, px (0 = none) |
| `swayPeriod`  | `uint8_t`  | sway period in ticks (0 = none)          |
| `r`, `g`, `b` | `uint8_t`  | color                                    |

`getParticuleFxDef(fx)`: `ParticuleFx_None` → `nullptr` (the pass returns
early). Initial rows — tuning knobs, calibrate on a real map, not on paper:

| fx   | count | vx, vy | w×h  | sway          | color             |
|------|-------|--------|------|---------------|-------------------|
| Snow | 96    | 0, +1  | 2×2  | amp 6, period 96 | white `ffffff`  |
| Rain | 128   | +1, +5 | 1×3  | none          | pale blue `b0c4de` |

## 4. Position math — `particuleFxPos()` (inline, `src/statedata.h`)

Pure function of (particle `i`, tick `t`, view `viewW × viewH`), int math
only, no PRNG, no seed table, no state to clear on level change;
`viewW`/`viewH` must be > 0:

- per-particle seed by fixed integer mixing (`i * 0x9E3779B9u`);
- position = seed + `t * v` (+ sway), modulo-wrapped — **the wrap is the
  respawn edge**: a particle leaves one side and re-enters the opposite;
  negative `vy` rises and re-enters at the bottom;
- sway: integer triangle wave in `[-swayAmp, +swayAmp]` with a per-particle
  phase offset (flakes do not sway in sync);
- **screen-space (view-relative), not world-anchored**: flakes fall past the
  camera — the classic weather look.

Tick source: the renderers' existing `m_ticks`. **Pause freezes the flakes**
(the accepted poison-aura-clock behavior — cosmetic). Deterministic for
free; zero sim/savegame impact.

## 5. Draw passes (both renderers)

`EngineHW::drawParticuleFx(sx, sy)` / `EngineSW::drawParticuleFx(bitmap,
sx, sy)` (~20 lines each): gate → `getParticuleFxDef` → loop `count`, pos
via §4, fill one `w×h` rect (HW: `SDL_FRect` scaled by `SCALEF`, color via
`SColor::toSColor(RGB(...))`; SW: `rect_t` + `Color` through the clipping
`drawRect`). No art asset — filled rects only. View size from the
renderer's view getters (`EngineSW` delegates to the mixin — the H2 base
rule).

- I5. **Frontmost**: called after the boss pass and before the locked-door
  bump flash, in both renderers' `drawViewPortDynamic`.
- I6. **Glued to the shaking viewport**: `+sx/+sy` like every other pass.

## 6. Future effects (backlog)

The shipped plan's §2 (archive) carries the recorded backlog (leaves, ash,
embers, bubbles, dust, fireflies) with parameter sketches. Ship checklist
per effect: enum value + descriptor table row (§3) + test row. Fireflies
additionally need a `blinkPeriod` descriptor field. **No renderer change
ever** — the pass is generic by construction (I4 append-only rule).

## 7. Tests

- `t_particulefx` — descriptor sanity (+ editor visibility via
  `getKeyOptions()`), position math (wrap across many ticks and odd view
  sizes, negative-`vy` rise, bounded sway, determinism, zero-velocity
  defs), gate (absent → None, 1/2 → Snow/Rain, 99 → None).
- `t_gamemixin_particulefx` — SW pixel oracle (TestRuntime fixture):
  off → two draws at the same tick are pixel-identical; snow on → only
  white pixels change, bounded by `count * w * h` (flake overlap and edge
  clipping only lower the count).
- `t_states` owns the generic `CStates` write/read round-trip — a
  `PARTICLE_FX` entry rides it (light coverage by design).
- Determinism-harness goldens do not move (cosmetic pass, sim untouched).

## 8. Skipped on purpose

- fx-instance route (`fx_t` spawns): serializes into saves — wrong tool for
  ambient FX.
- ini sidecar toggle: dropped by the state-carrier ruling.
- `MapVersion`/XTR format change: unnecessary (I2) and editor-breaking.
- World-anchored flakes, depth layers, wind gusts, accumulation/snowdrift:
  add when an authored map demands them.
- Master "weather OFF" options-menu toggle: the
  [`option-menu-toggle.md`](../../briefs/option-menu-toggle.md) brief covers
  it if ever requested (session-global, not per-map).
