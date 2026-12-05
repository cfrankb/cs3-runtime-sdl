# Regression: hostile actors can move onto the player's cell

**Date:** 2026-12-05 — **Status:** RESOLVED (ctest 115/115 green, negative
control: `t_game_ai` `player cell occupancy` scenario fails on pre-fix code)
**Severity:** High (gameplay rule broken: monsters occupy the player's tile)

## Rule to enforce

1. The player must not be able to move into a tile occupied by a
   `CActor` of type `TYPE_MONSTER`, `TYPE_MONSTERV3`, `TYPE_DRONE`,
   `TYPE_VAMPLANT`, or `TYPE_GHOST`.
2. `CActor`s of those five types must not be able to move into the
   player's tile. (Contact damage from an *adjacent* tile via
   `isPlayerThere()` is the designed interaction; overlap is not.)

## Root cause

Under the pre-P0 stamp model, the player's cell carried the player's
tile (`def.type == TYPE_PLAYER`). `CActor::canMove()` admitted only the
crusher range, and (since the dragon-stuck fix, see
`docs/bugs/resolved/dragon-stuck-firing-2026-11-19.md`) the
goal-reachability exceptions `TYPE_MONSTERV3` / `TYPE_GHOST` / bullets
onto a `TYPE_PLAYER`-stamped cell. Every other type was implicitly
refused.

Commit `014d83e` (P0 identity detach — "actors are not stamped in the
map") removed that implicit guard. `CActor::canMove()`
(`src/actor.cpp:173`) re-established **monster→monster** occupancy via
the actor grid (`findMonsterAt()`, `src/actor.cpp:207-209`) but never
re-established the **actor→player** refusal, because the player is not
in the monster grid. The ground under the player is ordinary walkable
ground (`TYPE_BACKGROUND`), so line `src/actor.cpp:218`
(`def.type == TYPE_BACKGROUND → return true`) now admits *any* mover
onto the player's cell, subject only to the `shadowActorMove`
chokepoint — which (`src/game.cpp:2322`) still refuses the player's
cell only for `TYPE_MONSTERV3` and bullet types.

### Leak matrix (current code, dest = player's cell)

| Type | canMove says | commit funnel guard | Verdict |
|---|---|---|---|
| TYPE_MONSTER | true (`TYPE_BACKGROUND` fall-through) | none | **LEAK** — wall-hug wander `findNextDir → shadowActorMove` (`src/game_ai.cpp:620-623`) |
| TYPE_DRONE | true (same fall-through) | none | **LEAK** — `handleDrone` `canMove → shadowActorMove` (`src/game_ai.cpp:661-663`) |
| TYPE_GHOST | true (same fall-through) | `CPath::followPath` only (`src/ai_path.cpp:1726`) | **LEAK** on the out-of-range / `clearPath` wall-hug tail (`src/game_ai.cpp:619-623`); `shadowActorMove`'s guard list omits `TYPE_GHOST` |
| TYPE_MONSTERV3 | true (intended goal exception) | `followPath` + `shadowActorMove` | Guarded |
| TYPE_VAMPLANT | n/a (never self-moves; spawn sites check the player first, `src/game_ai.cpp:682`) | n/a | Guarded (motionless) |

Note: the `TYPE_GHOST` wall-hug leak predates P0 — the pre-P0
`shadowActorMove` stamp guard also omitted `TYPE_GHOST`, and under the
old swap model that step even carried the player's stamped tile away.
Same family, same fix.

### Player → monster direction

Already guarded: the `findMonsterAt()` occupancy refusal at
`src/actor.cpp:207-209` blocks the player (and every mover) from any
grid-occupied cell, and `CGame::move()` (`src/game.cpp:190`) gates all
player movement (`playerMove` call sites, `src/game.cpp:194, 211`) on
`canMove`. There is no test pinning this for the five hostile types —
in-field overlap observed by the user is most plausibly the
actor→player leak above depositing a monster on the player's cell.
This direction therefore needs regression **tests**, not a code fix
(verified in Task 4).

## Fix plan

### Task 1 — restore the canMove rule (`src/actor.cpp`)

In `CActor::canMove()`, immediately after `playerThere` is computed
(`src/actor.cpp:211`) and **before** the `TYPE_BACKGROUND` branch, add
the pre-P0 type gate once, in the shared function (covers wander,
drone, wall-hug, patrol and push-chain callers alike):

```cpp
// P0 identity detach removed the TYPE_PLAYER stamp that used to block
// actor entry onto the player's cell. Only crushers (crush kill) and
// the goal-reachability exceptions below may admit it; the commit
// chokepoints (CPath::followPath, shadowActorMove) still refuse the
// actual final step for the exception types.
if (playerThere && m_type != TYPE_PLAYER &&
    !RANGE(m_type, ATTR_CRUSHER_MIN, ATTR_CRUSHER_MAX) &&
    m_type != TYPE_MONSTERV3 && !ghost && !CGame::isBulletType(m_type))
    return false;
```

Why in `canMove` and not only in the chokepoint: behavior parity.
`handleDrone` (`src/game_ai.cpp:665-668`) and the wall-hug
`findNextDir` (`src/actor.cpp:322`) branch on `canMove` to reverse /
pick another direction; refusing only at `shadowActorMove` would leave
drones and wanderers pinned facing the player instead of turning,
which is not pre-P0 behavior.

### Task 2 — close the chokepoint (`src/game.cpp`)

In `CGame::shadowActorMove()` (`src/game.cpp:2316`), add
`TYPE_GHOST` to the existing player-cell refusal:

```cpp
if (actor.type() == TYPE_MONSTERV3 || actor.type() == TYPE_GHOST ||
    isBulletType(actor.type()))
```

This keeps the Task-1 exception types (goal reachability for A*) from
ever committing the final step. Crusher/boss overlap semantics are
untouched (bosses use `CBoss::canMove`/`move`, not this funnel).

### Task 3 — regression tests (`tests/unit/t_game_ai.cpp`)

Mirror the existing MONSTERV3 assertions
(`tests/unit/t_game_ai.cpp:340-365`) for the full matrix:

- For each of `TYPE_MONSTER`, `TYPE_DRONE`, `TYPE_GHOST`,
  `TYPE_MONSTERV3`, `TYPE_VAMPLANT`: place a hostile actor adjacent to
  the player on `TYPE_BACKGROUND` ground, run its handler for enough
  ticks, assert no actor position ever equals `m_player.pos()`.
- Direct `shadowActorMove` probe: refused for all five types
  (and it already succeeds today for MONSTER/DRONE/GHOST — this is
  the smallest red test that fails on current code).
- Player direction: for each of the five types, assert
  `m_player.canMove(aim)` is false toward the occupied cell and
  `CGame::move(aim)` leaves the player in place (VAMPLANT coverage
  lands here since it never moves).
- Non-regression: crusher may still step onto the player (AUTOKILL,
  `src/game_ai.cpp:740-747`); MONSTERV3/ghost still path to adjacency
  and halt (dragon-stuck behavior preserved); drones still reverse at
  the blocked cell.

### Task 4 — determinism goldens and docs

- `tests/in/refs/trace_levels1_L*_tickhash.txt` (t_trace gate): the
  wander/drone AI takes different steps once the player's cell is
  refused; regenerate the refs via the t_trace procedure after the
  code fix and before declaring green.
- `t_game_ai` goldens if any encode the leaked overlap.
- Spec errata (stale "stamped player cell/tile" wording + new
  guarantee): `docs/spec/gamespec/ghost-ai.md`, `docs/spec/gamespec/
  patrol-ai.md` (§5.4), `docs/spec/ipath-implementations.md` (final
  -step refusal section), `docs/spec/ipath-algorithm-candidates.md`
  (§ around line 161).
- Compliance: refresh via `itools/gen_compliance.py`, update module
  SHA256/tally rows only after ctest is green (AGENTS rule: testing
  first, hash second).

## Implementation notes (2026-12-05)

- Task 1 landed as planned: pre-P0 type gate in `CActor::canMove()`
  (`src/actor.cpp`), right after `playerThere` is computed.
- Task 2 was **widened** beyond the plan: `CGame::shadowActorMove()`
  (`src/game.cpp`) now refuses the player's cell for **every non-crusher**
  grid actor instead of a growing type list — the chokepoint holds the
  invariant structurally for the five types plus future movers, and
  restores pre-P0 parity for pushed boulders/icecubes too.
- Task 3 landed as `testPlayerCellOccupancy` in
  `tests/unit/t_game_ai.cpp`: 5-type matrix (canMove expectation per type,
  `shadowActorMove` refusal, player-enters-occupied-cell refusal) plus
  drone-reversal semantics and the crusher exception. Registered as
  "player cell occupancy".
- Task 4: the t_trace tickhash refs did **not** flip (no traced level has
  a mover adjacent to the scripted player walk), so no regen was needed;
  `docs/spec/gamespec/ghost-ai.md` G8 and `docs/spec/gamespec/patrol-ai.md`
  §5.4 de-stamped; `docs/compliance/src-checklist.md` regenerated after
  ctest was green.

## Explicitly out of scope

- Bosses (`CBoss::canMove` is a separate override; boss overlap
  semantics unchanged).
- Crushers stepping onto the player — intended AUTOKILL behavior.
- Automator/spawner placement of a monster onto the player's cell at
  spawn time (not a movement path); if the maintainer wants a spawn
  refusal too, it belongs in the `loadLevel`/automator spawn path.

## Verification (AGENTS checklist)

1. `cmake -B build && cmake --build build`
2. `ctest --test-dir build` — full suite green, with the new t_game_ai
   cases demonstrated failing on pre-fix code (negative control).
3. Regenerated trace refs committed in the same change.
4. No `ENGINE_VERSION` bump: behavior-only change, no `CActor`/`CMap`/
   `CLayer` data-structure change (AGENTS rule); savegame/recorder wire
   is untouched.

Suggested commit: `fix(ai): restore player-cell occupancy refusal lost in P0 identity detach (MONSTER/DRONE/GHOST shadowActorMove + canMove gate, t_game_ai matrix, trace refs)`
