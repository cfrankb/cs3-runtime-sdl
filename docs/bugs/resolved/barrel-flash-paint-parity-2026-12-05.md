# Barrel explosion doesn't always show screen flash

Resolved 2026-12-05.

## Symptom

`S_FLASH` (screen flash on barrel detonation) appeared only on roughly
half of the explosions.

## Root cause

`CGame::handleBarrel` (`src/game_ai.cpp`) armed `S_FLASH` with a lifetime
of **one tick**, but the clocks disagree:

- Game ticks run at 24Hz (`CGameMixin::mainLoop` via `loop_handler`,
  `src/main.cpp`).
- `paint()` — the only reader (`EngineSW::drawScreen`
  `src/engine_sw.cpp:548`, `EngineHW::drawScreen`
  `src/engine_hw.cpp:341`) — runs only every other tick (12Hz
  `g_paintToggle`, `src/main.cpp:74-87`).
- `decTimers()` (`src/game.cpp:625`) decrements `S_FLASH` at the top of
  every tick, ahead of paint within the iteration.

An explosion landing on a paint-skipped tick had its single flash tick
decremented to 0 by the next `decTimers()` before any `paint()` observed
it — parity-dependent, ~50% visible.

## Fix

`handleBarrel` now sets `S_FLASH` to 2 so it survives one paint-skipped
tick; both parities render exactly one flashed frame. Serialized shape is
unchanged (no `ENGINE_VERSION` bump); `t_trace` goldens are unaffected
(no barrel detonation inside the traced tick range).

Regression check: `tests/unit/t_game_ai.cpp` `testBarrelFuse` now asserts
`S_FLASH >= 2` right after the detonation tick.

Verified: full `ctest` suite, 116/116 pass.
