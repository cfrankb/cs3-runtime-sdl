# Plan: pin the boss healthbar block under the score line

Status: **implemented 2026-12-15** (clamp + inverted test; 138/138 ctest.
Hardware path verified by compile + shared planBossDraw; manual in-game
eyeball at the top edge still open.)

## Report

The boss healthbar floats at a fixed offset above the boss sprite. When
the boss drifts to the top of the camera window the bar (and the name
row above it) clips or goes fully off screen. Fix: when the block would
go above the score line, pin it just under the score line instead of
letting it float off screen.

## Root cause

`Engine::planBossDraw` (`src/engine.cpp` ~L132) — the shared per-frame
plan both backends consume — anchors the block rigidly to the sprite:

```cpp
plan.hRect = rect_t{
    plan.bRect.x + boss.data()->hpbar_off_x,
    plan.bRect.y - HP_BAR_HEIGHT - HP_BAR_SPACING + boss.data()->hpbar_off_y,
    MAX_HP_GAUGE,
    HP_BAR_HEIGHT};
```

`hRect`/`sRect` are world px; renderers draw at `hRect - sRect`
(`EngineSW::drawBossses` `engine_sw.cpp` ~L1284, `EngineHW::drawBossses`
`engine_hw.cpp` ~L1424). The boss name is anchored at
`hRect.y - FONT_SIZE` in both. Near the window top, partial overlap
draws the block clipped; no overlap sets `hpVisible = false`
(`betweenRect`, ~L138) and the details vanish entirely.

The score/status line is drawn at pixel row `Y_STATUS = 2`
(`EngineConst` in `src/engine.h`), `FONT_SIZE = 8` tall
(`drawGameStatus` in both backends) → HUD bottom edge = y 10.

## Fix — one clamp in `planBossDraw` (both backends fall out)

Immediately after the `hRect` construction, before `hpVisible` is
computed, floor the block so the name row (bar top − `FONT_SIZE`)
starts just under the score line:

```cpp
    // top-edge pin: keep the details block under the score line when
    // the boss rides the top of the camera window (score row occupies
    // sRect.y + [Y_STATUS, Y_STATUS + FONT_SIZE); the name sits one
    // FONT_SIZE above hRect.y)
    const int hFloor = plan.sRect.y + Y_STATUS + 2 * FONT_SIZE;
    plan.hRect.y = std::max(plan.hRect.y, hFloor);
```

Pinned pose relative to the window top: name rows [10, 18), bar rows
[18, 26) — never covers the score line, never off screen. When the boss
is low, the natural `hRect.y` is already below the floor and `max` is a
no-op. `Y_STATUS`/`FONT_SIZE` are `Engine` constants, reachable from
the static member.

Notes:

- `hpVisible` stays `boss.data()->show_details && betweenRect(...)`
  evaluated **after** the clamp: vertical overlap is then always true,
  so the gate degrades to the horizontal cull + `show_details`, which
  is what we want.
- `hpbar_off_y` (bosses.ini, archived `boss-healthbar-offset-plan.md`)
  keeps working — the offset shifts the block, the pin only floors it.
  That plan's "Deliberately skipped: clamping offsets to screen" is
  exactly the need that arrived.
- No serialized state touched (pure render math; `bossData_t`
  unchanged) → no `ENGINE_VERSION` bump, no `docs/spec` boss-rendering
  module exists to hash-bump (verified by grep; re-check
  `docs/spec/README.md` at implementation).
- No new files → no `bin/refresh.py`.

## Test — invert the pinned cull case in `tests/unit/t_engine.cpp`

`test_engine_boss_draw_plan` (~L1022) currently **pins the buggy
behavior**: "healthbar block culled on its own (boss low, gauge above
window top)" expects `hpOut.hpVisible == false`. Rework that case:

- Same setup (`CBoss low(10, 11, &d)`, camera `my = 12` → natural
  hRect 19 px above the window top).
- Expect `hpVisible == true` and `hRect.y == sRect.y + Y_STATUS +
  2 * FONT_SIZE` (clamped), `hRect.x` unchanged.
- The existing `plain` case (~L980, natural hRect y 133 vs floor 98)
  already pins that the clamp is a no-op when the block floats free —
  leave it as the negative control.

## Verify

- `cmake -B build && cmake --build build && ctest --test-dir build`
  (at minimum the `t_engine` binary).
- Manual, both backends (`healthbar` config untouched — this is the
  gauge, not the player hearts): walk a boss to the top edge, bar +
  name pin under the score line, then float free on the way down.

## Deliberately skipped

- Horizontal pin for bosses at the left/right edges (same archived
  plan deferred it; not in the report). Add when reported.
- Flipping the name below the bar when pinned — one floor keeps the
  block intact.
- `m_viewShakeX/Y` compensation: shake can still nudge the pinned bar
  a few px; the HUD line itself does not shake either.
