# Pressure Point Tile — Exploration Plan

Status: **Implemented 2026-12-12** (§3 + decision log); exploration record
kept. Weight class ruled 2026-12-16 — see Decision Log.
Date: 2026-12-11. Scope: a tile that cycles its chain forward while a
sprite stands on its cell and backward while the cell is empty. This plan
explores and triages; implementation spins off only after the §5 rulings.

Companions (do not re-litigate what they closed):
[docs/briefs/automators.md](../briefs/automators.md) (forward/reverse
automator model + serialized-field ritual, shipped 2026-12-11 as
`is_reverse`, ENGINE_VERSION 0x02010007),
[docs/bugs/resolved/player-cell-occupancy-2026-12-05.md](../bugs/resolved/player-cell-occupancy-2026-12-05.md)
(cell-occupancy hazard class).

## 1. Concept

A **pressure point** is an automator whose direction is re-elected every
advance from live sprite occupancy of its cell:

- sprite present → step along `nextTile`
- cell empty     → step along `backTile`
- wanted field is 0 at a chain end → **park and wait** (never deactivate)

Unlike the shipped automator it is not fire-and-forget: it is level-long,
attr-free, and reciprocating. Unlike the crusher (an actor reciprocating
over a lane, `handleCrusher()` `game_ai.cpp:843`), it is a *tile* sequence
over an authored chain.

## 2. Codebase grounding (verified anchors)

| Fact | Anchor |
|---|---|
| Chains carry both links already: `wall_down`/`gatedown` interior tiles in `data/pixels/layer1.json` have `next` AND `back`; heads carry `next` only | parsed to `layerdata_t::nextTile/::backTile`, `src/layerdata.cpp` |
| Automator step machine = one tile + ttl + chain-field step, terminate-on-0 | `CAnimator::animate()`, `src/animator.cpp:132-156` |
| Automator boot capture (attr-driven today) | `src/game.cpp` automator gathering (`ATTR_AUTO 0xa0–0xa7`) |
| O(1) per-cell monster lookup, live-updated | `m_monsterGrid` + `CMap::toKey` find, `src/game.cpp:957` |
| Player committed cell = identity tile (`px >> 4`) | `src/actor.h:60` comment |
| Automator wire record (`tileID..is_reverse`) | `src/game_auto.h` |
| Touch-activation loop matches `a.attr == attr` | `CGame::manageTrigger()`, `src/game.cpp:480` |

Key structural fact: **chain position is fully carried by the current
tile** (interior tiles link both ways), so direction may flip mid-chain
with no extra state, and a mid-cycle savegame resumes correctly without
touching `automator_t`.

## 3. Recommended design (awaiting §5 sign-off)

1. **Asset flag, runtime table:** ~~`"pressure": 1`~~ **RULSED
   2026-12-12:** the bit exists — `TILE_FLAG_PRESSURE_PAD` in the `"flags"`
   field of `layerdata_t` (alongside `TILE_FLAG_MANUAL`,
   `TILE_FLAG_FLIP_FLOP`). Runtime table only → **no `automator_t` change,
   no `ENGINE_VERSION` bump** (briefs/automators.md ritual stays sheathed).
   Author the flag on *every* tile of the chain.
2. **Boot spawn from tile scan, not attr:** at `loadLevel`, any layer-1/2
   cell whose tile is `flags & (TILE_FLAG_MANUAL | TILE_FLAG_PRESSURE_PAD)`
   (both bits) yields an automator born
   `active = 1`, `attr = 0` (never matches the touch-trigger band, so it
   cannot be consumed), `is_reverse = 0` (irrelevant under the pressure
   policy). O(area × 2 layers) boot pass.
3. **One branch in the step loop:** when the *current* tile is `pressure`,
   the step target is `spriteAt(x, y) ? nextTile : backTile` and a 0
   target parks (ttl stays 0, ready to advance the tick occupancy
   changes); non-pressure automators keep exactly today's
   `is_reverse` rule. `spriteAt()` is a ~3-line `CGame` helper over the
   monster grid + player cell lookups above.
4. **Hysteresis is free:** direction is elected at advance time (ttl
   expired), so a plate stepped on mid-frame finishes its frame first;
   pacing comes from the chain's authored `speed` values.
5. **Boot validation:** LOGW a pressure chain whose reachable neighbor
   tiles lack the flag — a half-flagged chain silently degrades to
   one-way stepping; this is the content-bug guard.

## 4. Rejected alternatives

| Alternative | Why not |
|---|---|
| New `CPressurePlate` class/manager | duplicates the ttl/chain machinery the automator already runs |
| Press/release attr trigger pair | attrs are one-shot (`clearAttr`) and the band holds 8 slots; a pressure point is by definition level-long |
| `mode` enum replacing `is_reverse` in `automator_t` | a version bump + golden regen for state `layerdata_t` supplies for free; revisit only if a plate's mode must ever diverge from its tile authoring |
| Per-tick direction flip during ttl burn | jittery; advance-time election reads deliberate |

## 5. Open rulings (maintainer)

> R1 ruled + R4 ratified 2026-12-16 — pads answer to **all CActors except
> bullets**; R2/R3 defaults stand. See Decision Log.

| # | Question | Lean |
|---|---|---|
| R1 | "Sprite" = who? Player-only is the classic Catacomb plate; player + monster grid is free (both lookups exist); bosses live in `m_bosses` outside the grid, so boss-weight is a deliberate extra | player + monster grid; bosses out |
| R2 | Trap hazard: a plate cycling solid tiles can close on a monster or a walking player — `layer->set()` in the animator stays unchecked today. Keep authoring responsibility (as with reverse automators) or add one occupancy check in the step loop now | keep unchecked until a level proves the need; the check belongs in the shared step branch if added |
| R3 | Reversal feedback cue (creak/vent on direction flip)? Crusher precedent: reversal fx ruled jarring 2026-12-06 (`feedback-cues-skip-notes`) | no cue until playtest |
| R4 | Do plates care what *kind* of weight distinguishes e.g. boulder pushes vs player? (boulders are actors too) | out of scope; uniform occupancy |

## 6. Verification plan (for the spin-off)

- One new case beside `test_animator_automators` (`tests/unit/t_animator.cpp`):
  flagged 3-tile scratch chain; drive `animate()` ticks with the player
  cell off/on the plate; assert advance-while-present, retreat-while-absent,
  park-at-ends with `active` staying 1. No new fixtures — the test already
  pokes `CGame` map/automators directly.
- Full `ctest`; if R1 lands as-is, `test_trace_levels1` goldens must be
  unaffected (no pressure tiles authored yet → zero behavior delta on
  existing levels); any golden flip is a regression signal, not a regen.
- Manual: author one plate on a test level (candidate chains:
  `wall_down`/`gatedown` already bidirectional) + playtest cadence/speed.

## 7. Spin-off sketch (only after §5)

Touch list, in order: `src/layerdata.h`/`.cpp` (flag + parse), `src/game.cpp`
(boot scan + `spriteAt()`), `src/animator.cpp` (step branch),
`tests/unit/t_animator.cpp` (case), assets (one authored test chain).
Estimate: smallest of the three automator eras (no serialization change, no
version bump, one loop branch).

## Decision Log

- 2026-12-11: concept framed; design chosen = layerdata flag + boot tile
  scan + advance-time election; `automator_t` deliberately untouched.
  Awaiting R1–R4 before spinning off an implementation plan.
- 2026-12-12: maintainer ruled the flag vocabulary — `layerdata_t::manual`
  became a `flags` bit field (`TILE_FLAG_MANUAL/PRESSURE_PAD/FLIP_FLOP`,
  json `"flags"`, legacy `"manual"` key retained). Bits defined and
  plumbed; PRESSURE_PAD/FLIP_FLOP mechanics still gated on R1–R4.
  `TILE_FLAG_FLIP_FLOP` has no assigned behavior yet — name reserved.
- 2026-12-12: PRESSURE_PAD mechanic implemented per §3 with the §5 leans
  as defaults (R1 player+monster grid via `CGame::spriteAt()`, bosses
  out; R2 `layer->set()` unchecked; R3 no cue; R4 uniform occupancy).
  `test_animator_pressure_pad` pins press/release/park. Trace goldens
  unmoved (nothing authored yet). Flip R1–R3 only by explicit ruling.
- 2026-12-12: maintainer ruled the pairing model — pressure pad is the
  master, `TILE_FLAG_FLIP_FLOP` group followers travel the same direction,
  linked through a shared `ATTR_AUTO` slot; the attr on a pad cell is
  **not stripped** (it is the link key, stored on `automator_t::attr`).
  Implemented: gather skips pad cells + born-activates FLIP_FLOP tiles,
  follower step elects direction from the linked pad's `spriteAt()`.
  `FLIP_FLOP` behavior assigned; no wire change, no version bump.
- 2026-12-12: maintainer ruled `is_reverse_origin` — boot orientation is
  latched on `automator_t` (wire field, `ENGINE_VERSION` 0x02010008 +
  mirrored `EXPECTED_VERSION`) and dictates the press/release flip for
  pads and followers (`fwd = origin ? !pressed : pressed`), so
  tail-authored chains press backward correctly. Trace golden regenerated
  (hash stream widened); tile trace byte-identical — behavior unmoved.
- 2026-12-16: maintainer ruled the pad weight class — pads answer to
  **all CActors** (player, monsters, boulders; uniform occupancy per R4)
  with the **sole exception of bullets**: `spriteAt()` scans the cell
  bucket skipping `isBulletType()` (TYPE_FIREBALL/TYPE_LIGHTNING_BOLT),
  flipping R1's grid-inclusive lean to exception-based; bosses stay out
  (ISprite, outside the grid). R2/R3 defaults stand. Motivation: an idle
  bullet parked on a pad cell (blocked path burning TTL) held the pad
  pressed. Pinned in `test_animator_pressure_pad` (fireball injected on
  the cell: pad holds at the chain head, never presses). No wire change,
  no version bump; trace goldens unmoved (nothing authored yet).
