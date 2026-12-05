# Implementation Plan: Animated Level Completion Summary

Date: 2026-12-05
Target: `Engine::drawLevelSummary()` (`src/engine.cpp:228`) and its input handler
`CRuntime::manageLevelSummary()` (`src/runtime.cpp:2866`).
Reference: original level-summary behavior spec (10 %-steps for all lines,
~100 ms inter-step delay default, Space skips animation).

Status: plan only — no code written yet.

## Current behavior

- `runPendingSwitch()` PENDING_SUMMARY (gamemixin.cpp:509) calls
  `initLevelSummary()` (computes `m_summary` percentages + timeTaken), sets
  `MODE_LEVEL_SUMMARY`, `startCountdown(1 * COUNTDOWN_INTRO)` = 72 ticks (3 s @ 24 Hz).
- `drawLevelSummary()` (shared base-class code; both HW and SW backends,
  non-virtual) builds 5 text lines + 2 trailer lines every frame and draws all
  of them at once. "PRESS SPACE TO CONTINUE" blinks once `m_state.m_countdown == 0`.
- `manageLevelSummary()` polls `Key_Space || Key_Enter || BUTTON_A ||
  SDL_BUTTON_LEFT` once `m_countdown == 0` and calls `nextLevel()`.

## Desired behavior

1. Lines reveal in stages: header first, then Fruits, Treasures, Secrets and
   Time (each counting 0 → final value in 10 %-steps of its target), with a
   short pause per step.
2. Space (or Enter/A/click) during the animation reveals the whole summary at
   once; a second press after release continues.
3. Lingering keypress guard: a key still held from the level-exit transition,
   or the press that performed the skip, must not trigger `nextLevel()`.
4. Sound placeholder fires at each step increment and at final reveal
   (call site present, playback disabled).

## Design decisions

- **Drive the animation from `m_ticks` inside Engine.** `CRuntime` already
  calls `setTicks()` every frame before the mode dispatch, and
  `initLevelSummary()` is the reset hook. No new timing plumbing, no new
  timers; the existing `m_countdown` gating for input stays untouched.
- **Fixed 7-slot layout.** Keep building all 7 rows, but draw empty text for
  rows whose stage has not started. The block stays vertically centred and
  nothing shifts as lines appear.
- **Step timing constant:** `SUMMARY_STEP_TICKS = 3` (~125 ms @ 24 Hz, matches
  the original 100 ms default within a tick) and `SUMMARY_HEADER_DWELL =
  TICK_RATE` (1 s before the first counting line). Add both to `EngineConst`
  next to the other delay knobs (`engine.h`, enum near `EVENT_COUNTDOWN_DELAY`).
  Skipped: the original's user-configurable 30–500 ms delay knob (YAGNI; the
  constant is the single knob if it ever matters).
- **Line-stays-put display rule** (spec §1.4): when a line's stage begins it
  shows its current partial value; the stage advances until the target is
  shown. Non-round targets: percentage steps = `ceil(target / 10)` with the
  final step clamped to the exact target (e.g. 87 % → 10,20,…,80,87). Time
  time ramps in blocks of `max(10 % of the final time, 10 s)`: displayed
  value at step s = `min(timeTaken, s * inc)` rendered MM:SS (e.g. 83 s →
  inc 10 s → 00:10, 00:20, …, 01:20, 01:23). Displayed seconds are capped so
  the MM field stays two digits (`min(t, 99 * 60 + 59)` → `99:59`).

## Changes

### 1. `src/engine.h`

- New `EngineConst` entries: `SUMMARY_STEP_TICKS = 3`,
  `SUMMARY_HEADER_DWELL = TICK_RATE`, `SUMMARY_DONE_PAUSE = 2 * TICK_RATE`
  (settle pause after the time line before the continue prompt may show).
- New private members (next to `m_summary`, engine.h:501):
  - `uint64_t m_summaryBase = 0;` — tick captured at animation start
  - `int m_summaryTotalSteps = 0;` — cached total step count
  - `int m_summaryLastStep = -1;` — edge detector for the step-sound hook
- New public accessors (additive only; do not touch `Summary` layout —
  `m_summary` is not serialized state, so **no `ENGINE_VERSION` bump**):
  - `bool summaryAnimDone() const;` → `m_ticks - m_summaryBase >=
    header dwell + total steps * SUMMARY_STEP_TICKS` (pure computation from
    cached fields, safe to read from the main loop thread while the render
    thread draws).
  - `void skipLevelSummaryAnim();` → advances `m_summaryBase` so the whole
    summary is in the past (single write, no separate skip flag needed).

### 2. `src/engine.cpp` — `initLevelSummary()`

After the existing computation, cache:

- `steps(pct) = pct / 10 + (pct % 10 ? 1 : 0)` per percentage line,
  `steps(time) = ceil(timeTaken / max(timeTaken / 10, 10))`;
  `m_summaryTotalSteps` = sum of the four (line-to-line pause is implicit: one
  step slot per increment already spaces things out).
- `m_summaryBase = m_ticks; m_summaryLastStep = -1;`

### 3. `src/engine.cpp` — `drawLevelSummary()`

Rebuild the existing `listStr` loop:

- `elapsed = m_ticks - m_summaryBase`;
  `step = (elapsed - SUMMARY_HEADER_DWELL) / SUMMARY_STEP_TICKS` (clamp ≥ 0).
- Per line, precomputed stage-start step (cumulative). A line draws
  `min(target, (step - lineStart) * 10)` %; the time line draws
  `min(timeTaken, (step - lineStart) * max(timeTaken / 10, 10), 99 * 60 + 59)`
  as MM:SS. Before its stage start a line draws empty text (slot reserved,
  see design).
- Step-sound placeholder: when `step` changed since `m_summaryLastStep` and
  the animation is not done, call a new private no-op
  `summaryStepSound()` containing the disabled
  `// m_game->playSound(SOUND_TICKER)` call site; fire the disabled
  win-jingle placeholder (`SOUND_BELLS1`, see game.cpp:1150 availability)
  once on the transition of `summaryAnimDone()` to true.
- Trailer logic (blink / prompt) unchanged.

### 4. `src/gamemixin.h` / `src/gamemixin.cpp`

- Add `bool m_summaryKeyReleased = true;` next to `m_keyStates` (gamemixin.h:213)
  so the guard lives with the other key state and any future host shares it.
- In `runPendingSwitch()` `PENDING_SUMMARY` (gamemixin.cpp:509), after
  `initLevelSummary()`, set `m_summaryKeyReleased = false;` — the player may
  still be holding the exit key from gameplay.

### 5. `src/runtime.cpp` — `CRuntime::manageLevelSummary()`

New body (keeps the existing `m_countdown == 0` gate):

```text
pressed = Key_Space || Key_Enter || BUTTON_A || SDL_BUTTON_LEFT   (unchanged set)
if (!pressed) { m_summaryKeyReleased = true; return; }
if (!m_summaryKeyReleased) return;            // lingering press from level exit
if (!m_engine->summaryAnimDone())
{
    m_engine->skipLevelSummaryAnim();         // first press = reveal all
    m_summaryKeyReleased = false;             // consume it; require release
    return;
}
nextLevel();                                  // second press = continue
```

Note: "PRESS SPACE TO CONTINUE" already appears at `m_countdown == 0`
(~3 s in) and doubles as the skip hint while counting, matching the spec's
"Space during animation skips".

### 6. `tests/unit/t_engine.cpp`

Existing checks (lines 426–457) survive as-is: the 7-slot layout keeps
`fonts.size() == 7`, header/prompt assertions are unaffected at ticks 0–8.
Add after the current block, with explicit `sum` values injected
(`engine.summary()` is already mutable in the test):

- mid-animation draw at a chosen tick: fruits line shows the clamped partial
  percentage string, later lines are empty text;
- draw far past the end: all four final values, `summaryAnimDone()` true;
- `skipLevelSummaryAnim()`: final values + `summaryAnimDone()` true next draw.

## Rollout order

1. engine.h + engine.cpp (animation + skip + sound placeholders)
2. gamemixin + runtime (input guard/skip dispatch)
3. t_engine.cpp additions
4. `python bin/refresh.py` if new files (none expected), then
   `cmake -B build && cmake --build build && ctest --test-dir build`
   (spec_check suites for engine + t_engine).
5. Update the matching `docs/compliance/` module row + spec-module SHA256
   **after** tests pass (per AGENTS.md hash rule).

Commit suggestion: `feat(engine): staged level-summary reveal with skip and key-release guard`

## Review notes / risks

- **No serialized-state change:** new state lives in `Engine`/`CGameMixin`
  runtime members only; `m_summary` is recomputed by `initLevelSummary()` and
  not persisted → no `ENGINE_VERSION` / `EXPECTED_VERSION` bump.
- **Thread sharing:** `summaryAnimDone()` reads only `m_ticks`,
  `m_summaryBase`, `m_summaryTotalSteps` (plain integral fields, same sharing
  pattern as today's `setTicks`/EngineState copy) — no mutex needed, worst
  case a one-frame-stale skip decision.
- **Bounded animation:** worst case 3×10 + 11 time steps ≈ 5 s plus header
  dwell, regardless of level length; Space-skip still covers impatient
  players.
- **Both backends covered for free:** `drawLevelSummary` is shared
  non-virtual base code (engine.h:151); EngineHW and EngineSW inherit it.
- **Deliberately skipped:** configurable ticker delay (YAGNI), blocking
  `Sleep()` loop of the original (would freeze the render thread), per-line
  sound IDs beyond the two placeholder call sites.
