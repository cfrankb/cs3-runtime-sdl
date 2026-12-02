# Identity reconciliation — P2 landing notes (cache-grid buckets, D26)

Landed 2026-12-02. `CGame::m_monsterGrid` is now
`unordered_map<uint16_t, std::vector<int>>` — key -> bucket of actor
indices. Key packing (tile keys over committed positions) unchanged, per
D30 superseding the D7 re-key.

## What landed

- `findMonsterAt` keeps its signature and returns the bucket FRONT. The
  single-occupant invariant still holds (every move/spawn/push refusal
  enforces it), so all ~20 callers are verdict-identical; per-site
  multi-occupant "victim/chain rules" (the P2 open sub-item) stay open
  until P3 actually creates shared cells.
- New plural accessor `findMonstersAt(x, y)` -> `const std::vector<int> *`
  (nullptr when empty; pointer valid until the next grid mutation).
- `updateMonsterGrid` is an ADD op (dedup push, never overwrite — the old
  `[key]=idx` clobber made displaced actors invisible, D26's complaint).
- New private `removeFromGrid(x, y, idx)` erases one index; empty buckets
  prune the key.
- `shadowActorMove` resolves the moving actor's OWN index by address scan
  of `m_monsters` (was: adopting whatever index sat at the old key — the
  second half of the overwrite bug) and refuses when the actor is not
  registered at its own cell (mirrors the old INVALID bail-out).
  `ponytail:` comment marks the linear scan; upgrade path is a grid-slot
  back-pointer on `CActor`.
- All accessors reject out-of-range coords before `CMap::toKey` (uint8 key
  packing would alias them onto valid cells) — guard carried from the old
  `findMonsterAt`.
- `deleteMonster` / `manageMonsters` deletion path keep their
  erase-then-`rebuildMonsterGrid` behavior.

## Check

`tests/unit/t_game_ai.cpp` scenario "grid buckets": two actors co-located
via injection + rebuild -> bucket size 2, `findMonsterAt` == front;
`shadowActorMove` of one occupant relocates only its index (the other
stays keyed); `deleteMonster` prunes the emptied key.

## Exit bar

All AI/path suites unchanged — same results, bucketed keys (113/113,
warning-free).
