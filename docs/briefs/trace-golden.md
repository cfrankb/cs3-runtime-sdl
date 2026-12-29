# Byte-pinned trace golden (t_trace)

`tests/unit/t_trace.cpp` runs level 12 from `tests/in/levels1.mapz` for
840 ticks and hashes the **full serialized state** (`CGame::write`,
FNV-1a) every tick against
`tests/in/refs/trace_levels1_L12_tickhash.txt`. Regen knob:
`TRACE_REGEN=1` — but the golden is only regenerated **with maintainer
word**: it pins intended behavior, not just format.

The golden pins every wire byte, not just behavior. The non-obvious
contributors:

- **Animator dead slots.** `CAnimator::animate()` rewrites
  `m_tileMainLayer[srcTile]` for **every** `g_animzSeq` row each tick,
  and `CGame::write` → `CAnimator::write` serializes that 256-entry
  array. Adding a row for a tile no shipped map carries flips a dead
  `0xffff` slot and diverges the golden from the first animate tick
  (`m_ticks % 3` cadence in `CGameMixin`, so tick 3 in practice).
  2026-12-29: the TILES_TELEPORT row — first parked (SEQ_COUNT 29),
  then landed the same day with the portalrings pixels and a
  maintainer-approved regen, behavior-neutrality proven by a
  byte-identical 840-tick actor tile trace (spec C16 in
  `docs/spec/gamespec/teleport-tile.md`).
- **Insertion order of `unordered_map` payloads.** `CGameStats` and
  `CMap` attr serialization iterate `unordered_map`s: iteration order
  = insertion history. Zero-valued stat entries are skipped on write
  but still shift live-entry order, so a possibly-absent key must be
  read with the non-inserting `at()` and never blind-`set(0)` in
  `resetStats()` (spec C3a).
- **Tile-ID space.** `CGame::sanitiseMapTiles()` clamps main-layer tile
  IDs to `TILES_TOTAL_COUNT`; raising that count (additive tile
  constant) makes previously-invalid map bytes resolve to real tiles —
  check the level maps before blaming engine code.

## Diagnosis recipe (the 2026-12-29 episode)

First hypothesis (stats insertion order) was **wrong**. The tell: the
divergence hash was **byte-identical before and after the fix** — a
fix that does not change the hash cannot be the cause. What worked: a
scratch tree under `/tmp/opencode` (never inside the repo) with engine
files reverted to `HEAD` in batches while content WIP stays untouched;
rebuild `t_trace` per batch. HEAD-engine PASS + your batch FAIL pins
the culprit file; diff it against HEAD. Two traps in scratch trees:
`data/` may still be the **symlink** to the live `cs3-data-private`
repo (see the warning in [valstore-settings.md](valstore-settings.md) —
never `rm` through it), and `git show HEAD:<path>` fails for untracked
files that exist on disk, which is itself a useful existence check.
