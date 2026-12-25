# Dead boss keeps name + hp bar on screen (resolved 2026-12-25)

Symptom: when the Beholder boss (and any boss) died, its name and health
bar stayed visible over the death animation and the corpse.

Cause: `Engine::planBossDraw()` (`src/engine.cpp`) gated the details
block (`hpVisible`) on `show_details` + sprite culling only — the boss
state was never consulted. Both backends (`engine_sw.cpp`,
`engine_hw.cpp`) draw the bar, phase ticks and the name inside a single
`if (draw.hpVisible)` branch, so a dead boss with `show_details true`
kept its gauge forever.

Fix: one guard in the shared plan — `hpVisible` is false while the boss
is in `BossState::Death` or `BossState::Corpse` (the sprite itself still
draws). Single point, both backends covered, no per-backend change.

Pinned: `test_engine_boss_draw_plan` in `tests/unit/t_engine.cpp` —
Death/Corpse plans must report `visible 1, hpVisible 0` for an
in-camera boss. Note the test's zero-length `idle` seq pins every aim
on frame 0 for the walkbox pins; the dead-state block temporarily sets
`idle.lenght = 1` so `setState()` does not bounce to Hidden.

Verification: `cmake --build build` + full `ctest` green except
`test_game_ai`, which fails identically on the unmodified baseline
(scenario fixtures — "bomb pickup"/"boss bullet" — data-dependent, no
draw code involved).