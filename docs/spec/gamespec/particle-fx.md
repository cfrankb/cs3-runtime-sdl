# Ambient Particule FX (`PARTICLE_FX`) Specification

Status: **Implemented** (2026-12-27: descriptor table + stateless tick
position math + HW/SW front passes; tests `t_particulefx`,
`t_gamemixin_particulefx`; same day: per-particle jitter knobs — fall
speed / streak length / shade — tuned onto both rows, then the §2 backlog
shipped: leaves, ash, embers, bubbles, dust, fireflies + `blinkPeriod`,
then `Snow2` (the mix row: half snow, half ash) and `Rain2` (drizzle) on
user request). Plan of record:
[`particle-fx-plan.md`](../../plans/archive/particle-fx-plan.md) (shipped;
its §2 carries the future-effect backlog verbatim).

Ambient particule effects (weather, drifting debris, fireflies) toggleable per map through the map's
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
| 3           | `ParticuleFx_Leaves`                       |
| 4           | `ParticuleFx_Ash`                          |
| 5           | `ParticuleFx_Embers` (rising)              |
| 6           | `ParticuleFx_Bubbles` (rising)             |
| 7           | `ParticuleFx_Dust`                         |
| 8           | `ParticuleFx_Fireflies` (blinking)         |
| 9           | `ParticuleFx_Snow2` (mix: half snow, half ash) |
| 10          | `ParticuleFx_Rain2` (drizzle: gentler rain) |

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
  content, so the `ParticuleFx` values 0..10 must never be renumbered,
  inserted into or retyped — new effects append past `ParticuleFx_Rain2`
  (10), and the gate clamp tracks the last enumerator.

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
| `vyJit`     | `uint8_t`  | fall-speed jitter amplitude, px/tick (0 = uniform speed) |
| `hJit`      | `uint8_t`  | streak-length jitter amplitude, px (0 = fixed `h`) |
| `shadeJit`  | `uint8_t`  | darkening amplitude, 0..255 (0 = full brightness) |
| `blinkPeriod` | `uint8_t` | blink cycle in ticks (0 = never blinks)          |
| `mix`         | `const ParticuleFxDef *` | mix row: odd indices draw with these params (`nullptr` = none) |

All three appended fields carry defaults — the jitter fields zero-fill in
pre-jitter 10-value initializers (uniform look), and `blinkPeriod` /
`mix` default via NSDMI (0 / `nullptr`), so shorter initializers omit them.

`getParticuleFxDef(fx)`: `ParticuleFx_None` → `nullptr` (the pass returns
early). Initial rows — tuning knobs, calibrate on a real map, not on paper:

| fx   | count | vx, vy | w×h  | sway          | color             | jitter (speed / length / shade) |
|------|-------|--------|------|---------------|-------------------|--------------------------------|
| Snow | 96    | 0, +2  | 2×2  | amp 6, period 96 | white `ffffff`  | ±1 / ±1 / 0..48                |
| Rain | 128   | +1, +5 | 1×3  | none          | pale blue `b0c4de` | ±2 / ±1 / 0..64               |
| Leaves | 32  | 0, +2  | 2×2  | amp 10, period 120 | olive `809030` | ±1 / ±1 / 0..32          |
| Ash  | 48    | 0, +2  | 1×1  | none          | gray `9a9a9a`    | ±1 / none / 0..16              |
| Embers | 32  | 0, −2  | 1×1  | amp 2, period 48  | orange `ff5a1e` | ±1 / none / 0..96              |
| Bubbles | 24 | 0, −2  | 1×1  | amp 4, period 72  | light blue `90e0ff` | ±1 / none / 0..32         |
| Dust | 32    | +1, +1 | 1×1  | none          | gray `8a8a8a`    | ±2 / none / 0..64              |
| Fireflies | 16 | +1, 0  | 1×1  | amp 3, period 100 | yellow-green `ccff33` | ±1 / none / none   |
| Snow2 | 96    | 0, +2  | 2×2  | amp 6, period 96 | white `ffffff` + ash mix | ±1 / ±1 / 0..48 |
| Rain2 | 64    | 0, +2  | 1×2  | none          | pale blue `b0c4de` | ±1 / none / 0..32              |

Fireflies are the blink case: `blinkPeriod` 90 ticks, hover on purpose
(vy 0 ± 1); every other row has `blinkPeriod` 0. Falling rows keep
`vy − vyJit ≥ 1` so no flake hovers; embers/bubbles rise; dust lets
`vyJit` exceed `vy` for per-seed mixed-sign drift. Snow2 is the mix case:
its `mix` points at the ash row — even indices draw the snow params above,
odd indices ash's (`particuleFxRow`); the even count makes the split
exactly 50/50, and the shared seed stream (index `i` differs) keeps the
two halves at distinct positions. Rain2 is drizzle: half rain's density
at a slower, upright fall with uniform short streaks and a gentler shade
ramp.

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
- **jitter** (per-particle, seed-derived from a second mix
  `(seed + 0x165667b1) * 0x9E3779B97F4A7C15`, disjoint high bit ranges,
  time-invariant): effective `vy` offset in `[-vyJit, +vyJit]` (breaks the
  rigid sheet — equal-speed drops keep their spacing forever), streak
  height offset in `[-hJit, +hJit]` clamped to 1..255, and darkening
  `dim` in `[0, shadeJit]`;
- **blink** (`blinkPeriod > 0`, fireflies only): per-particle phase
  `(t + i * 37) % blinkPeriod` (the offset desyncs the swarm); drawn iff
  the phase sits in the on half — the first `(blinkPeriod + 1) / 2` ticks
  of the cycle. The off half degenerates the effective height to 0: a
  zero-area rect draws nothing in either backend, so the pass stays
  renderer-generic with no blink branch in the draw loops;
- **screen-space (view-relative), not world-anchored**: flakes fall past the
  camera — the classic weather look.

`particuleFxShade(def, dim)` scales RGB by `(256 - dim) / 256` (integer,
`dim = 0` exact, `dim = 255` black) — the renderers' per-particle color
source, so shade jitter needs no blend mode on either backend.

Tick source: the renderers' existing `m_ticks`. **Pause freezes the flakes**
(the accepted poison-aura-clock behavior — cosmetic). Deterministic for
free; zero sim/savegame impact.

## 5. Draw passes (both renderers)

`EngineHW::drawParticuleFx(sx, sy)` / `EngineSW::drawParticuleFx(bitmap,
sx, sy)` (~20 lines each): gate → `getParticuleFxDef` → loop `count`, row
via `particuleFxRow` (mix support, §3), pos via §4, fill one `w×ph` rect
with the jittered height, color per particle via `particuleFxShade` (HW:
`SDL_FRect` scaled by `SCALEF`, `SColor::toSColor`; SW: `rect_t` + `Color`
through the clipping `drawRect`).
No art asset — filled rects only. A blink off-phase (`ph = 0`) is a
zero-area rect — nothing drawn, no backend branch (pinned in the SW
oracle). View size from the renderer's view getters (`EngineSW` delegates
to the mixin — the H2 base rule).

- I5. **Frontmost**: called after the boss pass and before the locked-door
  bump flash, in both renderers' `drawViewPortDynamic`.
- I6. **Glued to the shaking viewport**: `+sx/+sy` like every other pass.

## 6. Future effects (backlog — shipped 2026-12-27)

The plan's §2 backlog (leaves, ash, embers, bubbles, dust, fireflies)
shipped the same day on user request, as enum values 3..8 with the §3 rows
above; the archive keeps the sketches verbatim. The ship checklist remains
the recipe for anything appended past fireflies: enum value + descriptor
row (§3) + test row; new knobs get appended fields with defaults
(`blinkPeriod`'s NSDMI is the precedent). **No renderer change ever** —
the pass is generic by construction (I4 append-only rule).

## 7. Tests

- `t_particulefx` — descriptor sanity for all 10 rows (+ blink is the
  fireflies' trade: only that row carries `blinkPeriod`; + mix is the
  Snow2 trade: it points at the ash row at an even count — exact 50/50 via
  `particuleFxRow`, and no other row mixes; + editor visibility via
  `getKeyOptions()`), position math (wrap across many ticks and odd view
  sizes, negative-`vy` rise, bounded sway, determinism, zero-velocity
  defs), jitter (speed/length/shade ranges **and** variation, `h ≥ 1`
  clamp, `particuleFxShade` exactness, shipped-row jitter regression
  pins), blink (every particle toggles within one period; `h` only ever 0
  or `def.h`), bounds for every shipped row under jitter and mix row
  selection, gate (absent → None, 1..10 → each effect, 11 = first
  unshipped → None).
- `t_gamemixin_particulefx` — SW pixel oracle (TestRuntime fixture):
  off → two draws at the same tick are pixel-identical; snow on → only
  shade-variant white flakes change (opaque gray ramp derived from the
  descriptor's `shadeJit`), bounded by `count * w * (h + hJit)` (flake
  overlap and edge clipping only lower the count); snow2 on → changed
  pixels are opaque grays in either the snow or the ash ramp, bounded by
  the combined half-and-half areas; plus the mechanism pin behind blink —
  a zero-area rect draws nothing.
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
