# Secret & passage hint cadence — Implementation Plan

Status: **IMPLEMENTED 2026-12-09** (automated: `test_fx_secret_hint`,
full ctest green; playtest step open). Small,
self-contained retune of the *shipped* B2 secret/passage telegraph hint
(`manageSecretShimmer`). Unrelated to the combat tracks in
[combat-cues-implementation-plan.md](combat-cues-implementation-plan.md);
separate plan = separate commit.

## The ruling (verbatim, 2026-12-09)

> secret and passages have an existing telegraph cue/hint. these cues
> should only last no longer than 1s from the time they came into view
> and should not repeated for another 5s to 25s (randomly selected).
> any given cues/hint end when the attributes is removed.

## Ground truth (verified 2026-12-09)

| Fact | Site |
|------|------|
| B2 hint: per-secret-attr group (`0x40-4f`) cells breathe `FX_KEY_GLOW` motes, refreshed forever while any group cell is within 4 tiles of the player | `manageSecretShimmer`, `game.cpp:2150-2196` |
| `FX_KEY_GLOW` mote `ttl = 24` ticks = **exactly 1 s** at 24 Hz | `gamesfx.cpp:69` |
| Called from the mixin tick (`game.manageSecretShimmer(m_ticks)`), where the camera `m_cx/m_cy` (CAMERA_SCALE fixed-point) and `viewGeometry()` already live | `gamemixin.cpp:425`, `centerCamera` `gamemixin.cpp:101-109` |
| Tile-visible rect derivable via `Engine::calcViewGeometry(cx, cy, w, h, mapW, mapH)` → `g.mx, g.my, g.viewCols, g.viewRows` (same call both renderers use) | `engine.h:369`, `engine_hw.cpp:927` |
| Game-side rng already replay-safe (`rng.range`, boss casts) — input replay re-consumes the stream identically | `game_ai.cpp:356` |
| `clearAttr()` on opened secrets already removes group cells from `m_map.attrs()` | skip-notes §4 design |
| Locked-door key-glow (A2) is a *separate* `FX_KEY_GLOW` consumer on denial | `game.cpp` move() A2 branch |

The ttl already equals the ruling's 1 s ceiling — the violation today is
the endless re-spawn loop (`ticks % ttl` gate + "not live → spawn").

## Changes (1 file + 1 call site)

`src/game.cpp` `manageSecretShimmer` + `src/game.h` (signature + one
runtime member) + `src/gamemixin.cpp:425` (pass the view rect):

1. **View-rect trigger replaces player proximity**: signature becomes
   `manageSecretShimmer(const uint32_t ticks, const fxView_t &viewTiles)`;
   the mixin computes the tile rect from its own `calcViewGeometry`
   result and passes it. Trigger: a secret attr group has ≥1 cell inside
   the rect (the SHIMMER_RANGE player-distance pass 1 is deleted).
   Game-side single pass ⇒ identical behavior on HW and SW for free.
2. **One-shot pulse ≤ 1 s**: on trigger, spawn the in-phase `FX_KEY_GLOW`
   burst across the group's cells (existing pass-2 code, minus the
   "live" keep-alive refresh); the mote's own ttl (24 ticks) ends the
   cue. No re-spawn while a cooldown entry exists.
3. **Random 5–25 s silence**: runtime-only cooldown table
   `std::vector<std::pair<uint8_t /*attr*/, int16_t /*ticks*/>>
   m_secretHints;` inserted at pulse time with
   `rng.range(120, 600)` ticks (5–25 s at 24 Hz), decremented per call;
   expired ⇒ the group may pulse again on next in-view pass. Not saved
   (sibling of `m_pendingFx`, "not saved") ⇒ **no `ENGINE_VERSION`
   touch** — no `CActor`/`CMap`/`CLayer` member changes anywhere.
4. **Ends when the attr is removed**: in the same maintenance pass, any
   cooldown entry whose attr value has no remaining cell in
   `m_map.attrs()` is erased, **and** live `FX_KEY_GLOW` motes whose
   `ox/oy` cell lost its secret attr are erased from `m_fx` (tiny
   scan; motes are rare). A hint therefore dies with the attribute even
   mid-pulse.

Ponytail: cooldown table is a flat vector (≤16 groups/level); rng reuse
instead of per-group timers; no new fx ids, no ini knobs — the four
constants (24/120/600) live next to the function.

## Explicitly out of scope

- Locked-door `FX_KEY_GLOW` denial hint (A2) — event-driven per failed
  push, not an ambient telegraph; ruling is about secrets/passages.
- Passage *opening* cues (`SOUND_PASSAGE_RUMBLE` + sparkle) — one-shot
  event cues, not hints.
- Combat Track B telegraph colors (other plan).

## Verification

1. `cmake -B build && cmake --build build && ctest --test-dir build`.
2. Extend `tests/unit/t_fx.cpp` with one check-group (no fixtures):
   secret attr cell inside a fake view → exactly one burst; a second
   in-view call inside the cooldown → no new motes; attr cleared →
   motes and cooldown entry gone; forced cooldown expiry + in view →
   pulses again.
3. Playtest: the B2 shimmer in a secrets level breathes once when the
   wall scrolls into view, goes dark, wanders back within 5–25 s;
   opening the secret stops everything immediately.
4. Compliance: flip the B2 open item in `docs/compliance/` + refresh
   its module SHA256 **after** tests pass. (Skipped 2026-12-09: no B2
   item exists under `docs/compliance/` — cue status lives in
   `docs/plans/feedback-cues-skip-notes.md`, updated in place.)
