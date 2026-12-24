# Death Curse (`S_DEATH_CURSE`) Specification

Status: **Implemented** (2026-12-23).

The `ATTR_DEATH_CURSE 0xed` attr, tagged on a pickup trigger item, curses
the player: 1 HP drains every `ID_DEATH_CURSE_INTERVAL` ticks (12 ticks =
0.5 s at `TICK_RATE` 24 Hz) until the level is restarted, the player leaves
the level, or the player dies. No presentation is specced (no tint, sound
or HUD cue yet); the curse is purely mechanical.

## 1. State

- C1. `S_DEATH_CURSE` is appended **last** in `enum GameStat`
  (`src/gamestats.h`) — raw `uint16_t` wire keys, no old key shifts.
- C2. One slot carries both the flag and the countdown: 0 = not cursed,
  otherwise ticks until the next drain. The drain re-arms the slot in the
  same tick it fires, so a nonzero value always means "cursed" — zero
  suppression in saves can never drop an armed curse.
- C3. Serialization rides the existing generic zero-suppressed kv map in
  `CGameStats`. **No `ENGINE_VERSION` bump** (same maintainer ruling D8 as
  poison, `poison-damage.md` P2: an absent key loads as 0, so old saves
  stay valid; `EXPECTED_VERSION` in `tests/t_game.cpp` stays unchanged).
- C4. Tuning: `ID_DEATH_CURSE_INTERVAL` (default 12 ticks,
  `data/valstore.json`); the damage is a flat -1 HP per fire and is not
  tunable.

## 2. Arming — `CGame::manageTrigger()`

- C5. `ATTR_DEATH_CURSE` (`0xed`, claimed from the unassigned run beside
  `ATTR_POISON_TRAP 0xec` in `src/attr.h`) → the slot is set to
  `ID_DEATH_CURSE_INTERVAL`; one-shot like its neighbours (the cell attr
  is cleared on entry). A second curse cell re-arms the countdown.

## 3. Drain — `CGame::decTimers()`

- C6. While the slot is nonzero it fires when `dec(S_DEATH_CURSE)`
  reaches 0: `addHealth(-1, /*silent=*/true, /*hitRing=*/false,
  /*ignoreShield=*/true)`, then the slot re-arms to
  `ID_DEATH_CURSE_INTERVAL`.
- C7. Damage routes through `addHealth` like poison: the god-mode /
  i-frame forfeit model (poison D1) applies — a swallowed tick still
  re-arms the curse; shields are bypassed (poison P8 convention).

## 4. Clearing

- C8. `CGame::resetStats()` clears the slot — the only cure. All three
  ends route through it: level restart (`restartLevel()`), leaving the
  level (`loadLevel()` via `nextLevel()`/`beginLevelIntro()`), and death
  (`killPlayer()` → `restartLevel()`, game over → `restartGame()`).
  Timeout restarts (`beginLevelIntro(MODE_TIMEOUT)`) load the level too.

## Tests

`t_game.cpp::testDeathCurse` (arm + no early drain, 1 HP per interval +
re-arm, second drain, `resetStats` clear, mid-countdown save/load round
trip that resumes draining). `manageTrigger()` is private, so the test
arms the slot exactly the way the trigger branch does (same convention as
`testPoisonDrain`, which drives `addPoison` directly).
