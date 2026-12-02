# P0 identity detach — landing notes (2026-12-02)

P0 of `identity_reconciliation.md` is implemented: actors live only in
the actor list; map cells hold ground/decoration only. All §1 stamp-reader
branches were deleted, not migrated. 113/113 ctest green, warning-free.

## Serialized state

- `CActor::m_pu` removed (its only maintainer was `move()`'s cell
  rotation, retired). `setPU()` deleted; `getPU()` is now derived:
  `CGame::getMap().at(m_x, m_y)`.
- `ENGINE_VERSION` bumped `(0x0200<<16)+0x0013` → `+0x0014`
  (`src/game.cpp`), mirrored `EXPECTED_VERSION` in `tests/unit/t_game.cpp`.

## Model rules established

- Occupancy: uniform `findMonsterAt()` refusal in `CActor::canMove`
  (self-exempt: pathfinding probes teleport the sprite without moving
  its grid entry); player-position equality replaces all
  `def.type == TYPE_PLAYER` cell reads.
- Stripped monster/crusher cells become `TILES_BLANK`; stray authored
  `TILES_ANNIE2` is stripped globally once after spawn resolution
  (`m_map.replaceTile`) and skipped defensively in `tile2Frame` /
  `getMainLayerTile`.
- Draw layering (both backends): pass A (player via `player2Frame` +
  plain actors) after the tile loop but before `drawFx(false)`; pass B
  (special-case mobs + sfx) after fx-back. `gatherSprites` (both copies)
  takes tileID from `actor.tileID()`, skips `TILES_BLANK` tileIDs, and
  dropped the `isSpecialCase` gather filter.
- `spawnBullet` never spawns on the player's cell (the old ANNIE stamp
  rejected it); a bullet facing the player detonates the same pass.
- `CBoss::isSolid` / `isGhostBlocked`, boss hitbox player/icecube/barrel
  predicates, `handleVamPlant`, `manageMonsters` def, `queueRespawn` and
  both `gatherSprites` copies are grid/actor-identity driven.
- `scanPos` stays ground-only: strip/occupancy yields identical walk
  verdicts in every crossing case (water-refusal vs occupancy-refusal
  both reject).

## Accepted micro-diffs vs. the stamped model

1. **Crusher steps on player (fatal tick):** the crusher's vacated cell
   no longer carries the player stamp mid-tick, so on the lethal tick the
   player can render under the crusher tile for one frame. Old model:
   the stamp hid the player. Gameplay identical.
2. **Egg hatch ground:** hatch sets the ground cell to
   `TILES_EGG_CRACKED` immediately; the dragon overlay's transparency
   shows the cracked art through it. Old model stamped the crack only
   when the shell actor died. Visually equivalent end state.

Both are pixel-identical outside the single transition tick and were
accepted as inherent to the identity detach.

## Vocabulary note

Spec prose in `docs/spec/gamespec/ghost-ai.md`,
`gamespec/patrol-ai.md`, `ipath-implementations.md` and
`ipath-algorithm-candidates.md` that says "stamped player cell" should
be read as "the player's cell (position)": the invariants they pin
(goal reachability in `canMove`, never entered by movement) are
unchanged; only the identity mechanism changed.
