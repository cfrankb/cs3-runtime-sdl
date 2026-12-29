# Teleport Tile (`TILES_TELEPORT`, `TYPE_TELEPORT`) Specification

Status: **Implemented engine side** (2026-12-29). Content pending: mcxz
constants + tiledef row staged (`TILES_TELEPORT = 0xa5`,
`ANIMZ_TELEPORT.._5`), portalrings pixels ingested into
`data/pixels/{tiles,animz}.obl` (data repo, uncommitted); still open —
`AI_TELEPORT` mob stamps and the dedicated VFX sheet pass (placeholder
`FX_WHIRLPOOL` ships until then). Animation hookup (C16) landed
2026-12-29 with the maintainer-approved trace-golden regen. Design
record: `docs/plans/teleport _tile.md` (10 maintainer rulings,
2026-12-29).

Source/destination pads linked by a shared map attr in the reserved band
`ATTR_TELEPORT_MIN..MAX` (0x80–0x8f, `src/attr.h`) — 16 pair ids. Stepping
onto a paired pad teleports the player to its partner on the **same
level**, with a transit delay, a viewport snap and i-frames.

## 1. State

- C1. `S_TELEPORT_TIMER` (`src/gamestats.h`), appended after
  `S_DEATH_CURSE` — raw `uint16_t` kv wire key, no old key shifts.
- C2. Tuning: `ID_TELEPORT_TIMER` (default 24 ticks ≈ 1 s at `TICK_RATE`
  24 Hz, `data/valstore.json`; `src/valstore.{h,cpp}`).
- C3. Serialization rides the generic zero-suppressed kv map in
  `CGameStats`. **No `ENGINE_VERSION` bump** (same ruling D8 as death
  curse / poison; `EXPECTED_VERSION` in `tests/t_game.cpp` unchanged).
- C3a. **Insertion-history discipline:** `CGameStats::writeCommon`
  serializes the live kv entries in `unordered_map` iteration order
  (= insertion history), and `t_trace`'s golden pins those bytes.
  Every teleport stats read uses the non-inserting `at()` (never
  `get()`/`dec()` on a possibly-absent key), and `resetStats()`
  clears `S_TELEPORT_TIMER` conditionally (`at() != 0`) instead of
  blind `set(0)` — the key only enters the map when a teleport
  actually activates, so sessions that never teleport keep the
  pre-feature wire byte order. (Wire-stability hygiene adopted
  2026-12-29; the tick-3 trace flip found that day was C16, not this.)

## 2. Pair resolution — `findTeleportPair()` (game.cpp, file-local)

- C4. Fixed-order linear scan over map cells: the partner must carry the
  same attr value, be a `TYPE_TELEPORT` tile, and differ from the source
  cell. No RNG, deterministic scan order — recorder-replayable.
- C5. Resolved twice: at activation (validate/deny) and again at
  materialize (the layout may have changed mid-transit). No destination
  stat is stored.
- C6. Unpaired cells (no attr, dangling attr, mismatched partner id) are
  plain floor: the step commits, nothing arms.

## 3. Player flow

- C7. **Activation** — `CGame::consume()` TYPE_TELEPORT branch: the step
  onto a paired pad commits first (player stands on the source cell),
  then `S_TELEPORT_TIMER = ID_TELEPORT_TIMER`,
  `S_PLAYER_HURT = HurtStart` (i-frames), `playSound(SOUND_BOSS_TELEPORT)`
  and `FX_WHIRLPOOL` spawn on the source cell.
- C8. **Deny** — `CGame::move()` (inside the canMove branch): if the pair
  destination is monster-occupied (`findMonsterAt`), the step is denied —
  `S_BUMP_X/Y` + `S_BUMP_TIMER = 6` + `SOUND_DOOR_BUMP`, mirroring the
  door deny pattern. The player never counts as occupying the pair
  destination (counting them would deadlock one side after a
  materialize); monsters count.
- C9. **Transit lock** — `move()` refuses every input while
  `S_TELEPORT_TIMER > 0`; the player cannot slide off the source cell.
- C10. **Countdown + materialize** — `CGame::decTimers()`: the timer
  counts down and re-pins `S_PLAYER_HURT = HurtStart` each tick (outruns
  the 3-tick decay in `advancePlayerPhase`; natural decay after landing is
  the short post-landing grace). At zero the player moves to the pair
  cell and `m_cameraSnap` is raised. **Expiry with the destination
  occupied or gone cancels** (timer → 0, player stays on the source
  cell, can retry) — no overlap, no deadlock. `consume()` is not re-run
  at the pair cell, so materialize cannot chain-fire; stepping off and
  back on re-arms.
- C11. **Camera snap** — the transient `m_cameraSnap` flag (`game.h`,
  public `takeCameraSnap()` read-and-clear; never serialized) is
  consumed by `CGameMixin::moveCamera()` (every `cameraSpeed()` ticks),
  which calls `centerCamera()` instead of dead-zone stepping — a
  cross-map crawl would take minutes.

## 4. Attr persistence — `CGame::manageTrigger()`

- C12. The unconditional `m_map.setAttr(x, y, 0)` trigger clear **skips
  the teleport band**, so pair links persist and teleporters stay
  reusable.

## 5. Monsters

- C13. Gate (`CActor::canMove`, `src/actor.cpp`): only a monster whose
  **own** tile def carries `AI_TELEPORT` (0x80) may step onto a
  `TYPE_TELEPORT` ground; the player always may. `TILES_TELEPORT`'s own
  row `.ai = 0` — the gate reads the actor's tile, not the ground's.
- C14. Transit is **instant** (player-only delay package): `AI_TELEPORT`
  mobs jump to the pair cell inside `shadowActorMove` after the transit
  block — the grid entry moves with the actor (`removeFromGrid` + push at
  dest), covering A* tracking via `CPath::followPath`. Occupied pair
  (monster or player) or no pair → the mob stays on the teleporter cell.
- C15. The boss teleport skill (`SKILL_TELEPORT`, `teleportBossTo`) stays
  distinct from this tile mechanic.

## 6. Animation hookup — landed

- C16. **`g_animzSeq` row for `TILES_TELEPORT`** (SEQ_COUNT 30):
  `{TILES_TELEPORT, ANIMZ_TELEPORT, ANIMZ_TELEPORT_LEN, NO_SPECIAL_ID}`
  — the pad's 5-frame vortex (`portalrings2-16.png`, 80×16, mcxz CC0;
  pixels ingested into `data/pixels/{tiles,animz}.obl`, data repo
  uncommitted). Landed 2026-12-29 with the maintainer-approved
  `t_trace` golden regen: the row rewrites `m_tileMainLayer[0xa5]` on
  the `%3` animate cadence and no shipped map places that tile, so the
  regen delta is dead-slot bytes only — proven by the byte-identical
  840-tick actor tile trace (`tests/out/trace_levels1_L12_tiles.txt`).
  `m_seqIndex` is runtime-only (`CAnimator::write` serializes
  `m_tileMainLayer` + `m_tileLayer` + automators), so the wire format
  is unchanged. Trap documented in `docs/briefs/trace-golden.md`: a
  row for a tile no map carries moves the golden — pair any such row
  with an approved regen.

## Tests

`t_teleport.cpp` (suite `t_teleport`): activation (timer, iframe, source
cell hold, attr persistence, no early snap), transit lock + iframe re-pin
+ countdown + materialize + snap-exactly-once + inert expiry, occupied
deny (+ bump stats, re-arm after the cell clears), unpaired/mismatched
plain floor, reusability after materialize, `resetStats` cancel, and the
monster gate negative. The positive monster jump is content-blocked: no
tile row carries `ai & AI_TELEPORT` yet (mcxz).