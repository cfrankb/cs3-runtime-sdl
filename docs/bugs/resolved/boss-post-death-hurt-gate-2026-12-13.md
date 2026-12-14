# Boss hurt/death animation retriggers after death (resolved 2026-12-13)

Bug report 2026-12-13: "after a boss has died, additional damage (e.g.
exploding barrel) can still trigger the boss hurt animation."

## Cause

`CBoss::sustainDamage` (`src/boss.cpp`) gated only on `m_hp == 0` *inside*
the body and had no state gate. A corpse that had faded out (`Death` ->
`Hidden` in `animate()`, hp 0) failed the inner `m_state != Death` check's
intent: extra blast damage ran `setState(Death)` again, replaying the
death animation and death voice and re-reporting `justDied` to callers
(the ICE_CUBE caller in `game_ai.cpp` re-awarded `boss.data()->score`).
A boss restored or parked in `Death` was likewise one call away from a
`setState(Hurt)` flinch. The blast caller (`CGame::blastRadius`,
`src/game_ai.cpp`) deliberately applies no state guard per the
maintainer ruling 2026-11-18 (off-screen Hidden bosses take blast
damage), relying on `sustainDamage` for the death guard — so the gate
belongs there.

## Fix

Top-of-function dead-boss gate in `CBoss::sustainDamage`:

```cpp
if (m_state == Death || (m_state == Hidden && m_hp == 0))
    return false;
```

A dying (`Death`) or faded (`Hidden` with 0 hp) boss is immune: no
Hurt/Death state change, no pain/death voice, no `justDied` payout.
Alive-Hidden bosses (hp > 0) keep taking blast damage — the
2026-11-18 ruling stays pinned by `t_game_ai` "hidden boss blast".

## Pinned

`t_game_ai` "dead boss damage" (`testDeadBossDamage`): lethal hit
reports `justDied`; a follow-up hit on the corpse in `Death` and in
faded `Hidden` returns false and leaves state and hp untouched.
