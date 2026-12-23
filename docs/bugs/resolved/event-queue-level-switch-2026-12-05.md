# Bug: event state not cleared when switching levels

**Date:** 2026-12-05 — **Status:** RESOLVED (fix in `beginLevelIntro()` /
`restartGame()`; regression tests `test_gamemixin_event_reset` and
`test_game::testRestartGameClearsEvents`; ctest 116/116 green
2026-12-05)
**Severity:** Medium (cosmetic-to-moderate gameplay confusion: previous
level's event banner and event timers bleed into the new level)

## Symptom

After a level transition (or a new game started from the menu), the first
frames of the new level can still show the previous level's event message
("POISON!", "EXIT OPENED", the MSG0..MSGF hint lines), and the new level's
own first event is delayed by a leftover display timer.

## State involved

The event pipeline has three pieces of state:

1. `CGame::m_events` (`src/game.h:261`) — the queued-event list; popped
   one-per-presentation by `CGame::getEvent()` (`src/game.cpp:1793`).
2. `CGameMixin::m_currentEvent` / `m_eventCountdown`
   (`src/gamemixin.h:274-275`) — the banner currently on screen and its
   remaining display ticks, advanced by `manageCurrentEvent()`
   (`src/gamemixin.cpp:1107-1133`). Copied into `EngineState`
   (`src/runtime.cpp:173-183`) and drawn every MODE_PLAY frame by
   `EngineHW::drawEventText()` (`src/engine_hw.cpp:722-738`, called from
   the scene at :382) / `EngineSW::drawEventText()`
   (`src/engine_sw.cpp:587, 1240`).
3. `m_exitAnnounced` (`src/game.cpp`) — the once-per-level
   `EVENT_EXIT_OPENED` gate (fixed 2026-11-18, see
   `docs/audits/finalized/game.cpp.audit.md` L954-968 entry).

## What is already cleared (verified)

`CGame::m_events` is cleared on every *successful* level (re)load:

- `CGame::loadLevel()` — `src/game.cpp:514` (plus `m_exitAnnounced =
  false` at :515).
- `CGame::restartLevel()` — `src/game.cpp:581`.
- Savegame restore — `src/game.cpp:1531` (+ `m_exitAnnounced` reset :1534).
- `CGameMixin::nextLevel()/restartLevel()/restartGame()` —
  `src/gamemixin.cpp:474/486/495` (host pre-clear + the `loadLevel()`
  inside `beginLevelIntro()`).
- `CRuntime::load()` — `src/runtime.cpp:1544-1545` (resets *both* the
  queue and `m_currentEvent` — the reference behavior).

So the raw queue is not the main leak; see the two real holes below.

## Hole 1 — `CGame::restartGame()` does not clear the queue

`CGame::restartGame()` (`src/game.cpp:590-598`) resets stats, lives and
score but — unlike every sibling reset entry point (`restartLevel()`
:581, `loadLevel()` :514, `read()` :1531) — it never calls
`clearEvents()`. The only caller is the main-menu New Game / Skill /
Level path (`src/runtime.cpp:2222-2224`), which also performs no host
clear. Events pending at the moment the player opens the game menu
(`m_events` can hold several entries: each fruit in a sugar run pushes
`EVENT_SUGAR`, `src/game.cpp:307`; each monster hit pushes
`EVENT_POISON`, `src/game.cpp:1106`) survive the restart of the game
object. Today the *next* successful `loadLevel()` erases them — but that
clear sits **after** the BUG-C7 load-failure guards
(`src/game.cpp:480-490`), and `beginLevelIntro()`
(`src/gamemixin.cpp:1234-1244`) ignores `loadLevel()`'s `false` return,
so the queue content persists whenever a load fails. This is a
contract inconsistency in the singleton `CGame` and a latent stale-event
source; fix it at the function, not in each caller.

## Hole 2 — display state survives every transition that does not route through the mixin trio

`CGameMixin::beginLevelIntro()` (`src/gamemixin.cpp:1234`) is the common
funnel into every "level freshly loaded, intro countdown running"
transition, yet it clears no event state. Callers that do **not** go
through `CGameMixin::nextLevel()/restartLevel()/restartGame()` (the only
places that reset `m_currentEvent`) therefore enter the new level with
stale display state:

- **Timeout restart:** `manageTimer()` → `beginLevelIntro(MODE_TIMEOUT)`
  (`src/gamemixin.cpp:1158`). `m_currentEvent` keeps drawing the dead
  level's banner as soon as MODE_PLAY resumes.
- **New Game / Level select from the menu:** `src/runtime.cpp:2222-2226`
  → user select → skill select → `beginLevelIntro(MODE_LEVEL_INTRO)`
  (`src/runtime.cpp:2287`).
- **Fresh session / new archive:** `CGameMixin::init()`
  (`src/gamemixin.cpp:519`).

Additionally, `m_eventCountdown` is reset in **no** transition path at
all (only the constructor, `src/gamemixin.cpp:76`). The mixin trio
clears `m_currentEvent` but leaves the countdown, so the first ticks of
the new level just burn the leftover countdown (`manageCurrentEvent()`
:1109-1112) and the new level's first event banner is delayed by up to
`MSG_COUNTDOWN_DELAY` (6 × `TICK_RATE`, `src/engine.h:61`).

Worst-case text corruption on the stale banner: for `MSG0..MSGF` events
`getEventText()` reads the state string from the **new** map —
`m_game->getMap().states().getS(m_currentEvent)`
(`src/engine.cpp:583`) — a key that may not exist in the reloaded map.

## Related history

- `Engine::drawLevelIntro()` carries `// TODO: revisit` over a removed
  `// m_currentEvent = EVENT_NONE;` (`src/engine.cpp:205-207`). The old
  code suppressed the banner as a side effect of drawing the intro;
  removing the side effect (Engine only holds a *copy* of the state, so
  it cannot clear the host's anyway) left the reset with no owner. This
  is the missing owner Hole 2 describes.
- 2026-11-18 fix for duplicate `EVENT_EXIT_OPENED` spam
  (`docs/audits/finalized/game.cpp.audit.md`) already established "per-level event
  state must reset at `loadLevel()`" as the pattern; `m_exitAnnounced`
  follows it there and in `read()`.

## Fix plan (smallest correct change)

1. **`src/gamemixin.cpp` — `beginLevelIntro()`:** reset
   `m_currentEvent = EVENT_NONE; m_eventCountdown = 0;` before/after the
   `loadLevel()` call inside the mutex block. One guard in the shared
   funnel covers timeout, menu new-game, init, next/restart level
   (making the per-caller `m_currentEvent = EVENT_NONE` lines redundant
   — they may stay or go; keeping them is harmless).
2. **`src/game.cpp` — `CGame::restartGame()`:** add `clearEvents();` to
   match the reset-entry contract of `restartLevel()`/`loadLevel()`.
3. No serialized-state change: no members are added/removed/retyped, so
   **no `ENGINE_VERSION` bump** (AGENTS.md rule applies to data
   *structure* changes only).

## Regression checks (to add with the fix)

- `tests/unit/t_game.cpp`: seed `m_events` (e.g. via `addPoison()`),
  call `restartGame()`, assert `getEvent() == EVENT_NONE`. Fails on
  current code.
- `t_game` / mixin-level: with a seeded queue and a non-none
  `m_currentEvent`, drive `beginLevelIntro()` (friend/derivation access
  as already used in the suite) and assert both host fields are cleared.
  Fails on current code for the timeout/menu paths.
