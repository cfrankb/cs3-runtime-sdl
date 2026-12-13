# Brief: Automator chains (forward and reverse)

How a map `ATTR_AUTO` trigger drives a layer tile through its authored
`next`/`back` chain, and what to touch when the chain or the record changes.
Implemented 2026-12-11 (`is_reverse`, ENGINE_VERSION 0x02010007).

## The model

- Tile chains live in the tile assets `data/pixels/layer{0,1,2}.json`: each
  tile entry carries `"next"` and `"back"` (index within the layer, `-1`/
  `0xffff` = none) plus `"speed"` and a `"flags"` bit field
  (`TILE_FLAG_MANUAL 0x1`, `TILE_FLAG_PRESSURE_PAD 0x2`,
  `TILE_FLAG_FLIP_FLOP 0x4`; the legacy standalone `"manual"` key still
  maps onto `TILE_FLAG_MANUAL` in `loadTileLayer()` — compatibility
  layer, do not remove). Parsed into `layerdata_t::nextTile` / `::backTile`
  / `::flags` by `loadTileLayer()` (`src/layerdata.cpp`). Absent fields
  default to 0 — old assets are fine.
- At `loadLevel()` (`src/game.cpp`, automator gathering) each
  `ATTR_AUTO_MIN..MAX` (0xa0–0xa7) cell whose top non-main layer tile has
  `flags & TILE_FLAG_MANUAL` captures one `automator_t`
  (`src/game_auto.h`): the current tile,
  x/y/layerID, `ttl = animeSpeed`, the trigger attr, `active = 0`, and

  ```
  is_reverse = (nextTile == 0 && backTile != 0)   // start tile decides
  ```

  so a chain-head tile that only links backwards boots as a reverse
  automator. Both fields set → forward (`next` wins). Neither → deactivates
  on first step (dead chain, same as historical behavior).
- Touching the attr cell (`CGame::manageTrigger()`) clears the attr
  (one-shot) and sets `active = 1` on all automators with that attr.
- Each `CAnimator::animate()` tick (`src/animator.cpp`): burn `ttl`; when it
  hits 0, take `is_reverse ? backTile : nextTile` of the **current** tile,
  write it into the layer, reload `ttl` from that tile's `animeSpeed`.
  The selected field being 0 deactivates the automator. One direction per
  automator, full stop — automators never bounce between chains.

Authored examples: `wall_down` and `gatedown` chains in `layer1.json` carry
`back` links; their heads (`next` absent, `back` set) are the reverse starts.

## Rules

- `backTile` is automator-only. The ambient (non-manual) tile cycler in
  `CAnimator::animate()` reads `nextTile` only — never teach it `backTile`.
- Triggers are one-shot per level (`clearAttr`). Forward and reverse of the
  same physical chain are two separately authored chains with separate attr
  slots; only 8 slots exist per level.
- `layer->set()` in the animator performs no occupancy checks: a reverse
  chain re-solidifying a cell can trap the player/monsters standing there.
  Authoring's responsibility (player-cell-occupancy bug class).

## Adding a field to `automator_t` (serialized-state ritual)

`automator_t` is savegame wire state (`readVector`/`writeVector` in
`src/animator.cpp`), so any member add/remove/retype/retypes:

1. Mirror the new field in `automator_t::read` **and** `::write`
   (`src/game_auto.cpp`), same order, appended last.
2. Bump `ENGINE_VERSION` (`src/game.cpp`) **and** the mirrored
   `EXPECTED_VERSION` (`tests/unit/t_game.cpp`) in the same change.
3. Give every test construction site an explicit initializer —
   `-Wmissing-field-initializers` is treated as a finding.
4. Rebuild, run the suites, then regenerate the trace goldens:
   `TRACE_REGEN=1 ctest --test-dir build -R test_trace_levels1` and review
   `tests/in/refs/trace_levels1_L*_tickhash.txt`. The tick hash chains over
   the serialized stream, so a widened record flips every hash even with
   identical behavior — diff the human-readable tile trace to confirm no
   behavior divergence before committing. Old savegames then reject on the
   version-mismatch path; that is accepted.

## Pressure pads (`TILE_FLAG_PRESSURE_PAD`)

Variant automator, same step machine (implemented 2026-12-12):

- Boot capture is a **tile scan** in `loadLevel` (not an attr cell): any
  layer-1/2 tile whose `flags` has `MANUAL | PRESSURE_PAD` yields an
  automator born `active = 1`, `attr = 0` (never matches the touch band).
- Step direction is elected per advance from occupancy:
  `CGame::spriteAt(x, y)` (player cell or monster grid) → `nextTile`,
  else `backTile`. A 0 target **parks** (waits, never deactivates).
- **Flip direction follows `is_reverse_origin`** (maintainer ruling
  2026-12-12, `ENGINE_VERSION` 0x02010008): the boot-derived orientation is
  latched on the wire next to `is_reverse` and never changes. A pad (or
  follower) authored at its chain head presses forward (`nextTile`) and
  releases backward; one authored at the chain tail — `nextTile == 0`,
  `backTile != 0` — presses *backward into the chain* and releases
  forward: `fwd = is_reverse_origin ? !pressed : pressed`.
- The `pressure` flag must be authored on every tile of the chain;
  `loadLevel` LOGWs a chain tile missing it (half-flagged = one-way).
- No `automator_t` change, no version bump — pressure-ness is re-derived
  from the current tile every tick, so mid-cycle savegames are correct.

### Flip-flop followers (`TILE_FLAG_FLIP_FLOP`)

A flagged group (overlay layers, `MANUAL | FLIP_FLOP` tiles) travels in
lockstep with the pad that owns its `ATTR_AUTO` slot: pressed → `nextTile`
for pad *and* followers, released → `backTile` for both.

- **Link key = the cell attr** (maintainer ruling 2026-12-12): the attr
  gather now *skips* cells whose tile carries `PRESSURE_PAD` — the attr
  stays unstripped on the map, the pad scan stores it on
  `automator_t::attr`; followers are captured by the normal attr gather
  (they are `MANUAL`) and get the same `attr`, born `active = 1`.
- Step loop elects the follower's direction by finding the automator with
  the same non-zero `attr` whose current tile has `PRESSURE_PAD`, then
  testing `spriteAt()` on *the pad's cell*. No pad found → park + boot
  LOGW.
- Followers park at chain ends like pads (never deactivate). Touching the
  pad cell runs the one-shot attr handler (sound + no-op re-activate);
  the link itself lives on the automators, not on the map attr.
- Caveat: the attr gather skips a pad cell *entirely*, so an overlay
  `MANUAL` tile stacked on a pad cell is not automated.

## Test surface

`test_animator_automators` (`tests/unit/t_animator.cpp`) pins forward
advance, blank-tile deactivation, inactive-untouched, the reverse cycle
(tile `back` chain C→B→A, terminate on `backTile == 0`) interleaved with the
forward cases, and the savegame round-trip of `is_reverse`.
`test_animator_pressure_pad` pins press/release/park for a lone pad;
`test_animator_flipflop_link` pins pad + follower advancing and retreating
together across the attr link.
