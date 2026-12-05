# Level transition effects plan (reveal + hide; shutter / dissolve / none)

Date: 2026-12-05. Status: implemented (Steps 1-6; `t_screenfx` green,
full ctest green under default `transition=none`; HW overlay pending
manual smoke; `engine_sw` deferred per plan).
Replaces play-open-transition-fx-plan.md (deleted; two-window flow per
maintainer ruling). Spec:
[docs/spec/external/retro_screen_effects.md](../spec/external/retro_screen_effects.md)
§1 (MM shutter) and §2 (BD cover/reveal dissolve).

Target flow per level cycle:

```
intro (static text, unchanged)
  → REVEAL transition (opens on the new level)
    → play
      → HIDE transition (closes on the completed level)
        → level summary / chute text (unchanged)
          → next intro ...
```

One tri-state switch — `mm shutter | bd dissolve | none (default)` —
drives both windows; same effect kind in both directions. Renderer in
**`EngineHW` only — `EngineSW` deferred**.

Rules binding every step: no `CActor`/`CMap`/`CLayer` data change, no new
serialized member → **no `ENGINE_VERSION` bump**. The effect timer
*reuses* `m_countdown`, already on the savegame wire
(`gamemixin.cpp:829/854`). `transition=none` (default) is
behavior-identical to HEAD. Compat layers untouched. MS-style
clang-format. Build/test per step: `cmake -B build && cmake --build build
&& ctest --test-dir build`.

## Design

### Tri-state switch (Engine)

`enum ScreenFx { FX_NONE, FX_SHUTTER, FX_DISSOLVE };` private static +
`setScreenFx()/screenFx()` — exact precedent `setCameraSimulDiagonal()`
(`engine.h:375-379`, storage `engine.cpp:443`). Written once at config
parse before the game loop starts; read-only afterwards on both threads.
Phase/pass knobs are `Engine` statics set the same way (Step 5).
`screenFxTicks(open|close)` returns the armed window length for the
direction.

### Both windows are one mechanism

Both are `mode == MODE_PLAY && m_countdown > 0 && screenFx() != FX_NONE`:

- `mainLoop()` already decrements `m_countdown` outside title/clickstart
  modes (`gamemixin.cpp:116-121`) — no new tick counter.
- The `MODE_PLAY` dispatch (`gamemixin.cpp:211-213`) gates
  `manageGamePlay()` on `m_countdown == 0 || screenFx() == FX_NONE`:
  during either window no gameplay logic, level timer, animator or
  `stepGamePlay(joyState)` runs (input frozen, scene static) while
  `m_ticks` (`gamemixin.cpp:115`) keeps the overlay animating.
- Paint needs no new case: `MODE_PLAY → drawScreen()`
  (`runtime.cpp:197-201`); the overlay rides inside `drawScreen()`.
- Direction: an armed pending-switch flag distinguishes **closing**
  (hide) from **opening** (reveal).

### Reveal window (open-only)

At intro-expiry (`gamemixin.cpp:176-180`, where `setMode(MODE_PLAY)` +
`m_timer = TICK_RATE` already happen): if fx on,
`m_countdown = Engine::screenFxTicks(/*open*/ true)`. Gameplay starts
the tick the countdown clears. This single hook also serves the
chute-death and timeout restart paths, since they all expire through
this block into `MODE_PLAY`.

### Hide window (close-only) + pending switch

The three level-completion decision points in `stepGamePlay()`
(`gamemixin.cpp:436-461`) still run with mode `MODE_PLAY` and the
completed scene loaded. Replace each direct action with an
`armExitTransition(action)`:

- `FX_NONE` → run the action inline (today's code verbatim: `nextLevel()`
  `:440-443`, `initLevelSummary()+MODE_LEVEL_SUMMARY+countdown`
  `:454-456`, `nextLevel()` `:460`).
- else → `m_pendingSwitch = action`
  (`PENDING_NONE/NEXT/CHUTE/SUMMARY`, plain member, **not** serialized),
  `m_countdown = Engine::screenFxTicks(/*open*/ false)`, return; the
  closure block lives inside the now-frozen `stepGamePlay()`, so no
  re-entry.
- `mainLoop()` after the countdown decrement: if
  `mode == MODE_PLAY && m_countdown == 0 && m_pendingSwitch` → run the
  pending action (the moved statements) and clear the flag.

The actual scene swap then happens inside the pending action
(`nextLevel()`/`beginLevelIntro`) while the playfield is hidden behind
the text screens — spec §1's cover→swap→open and §2's "churn while the
next cave is generated" are satisfied without deferring the load into
the animation.

Savegame semantics (no wire change, self-healing):
- Save mid-**reveal**: `m_countdown` + `MODE_PLAY` round-trip → window
  resumes exactly on restore.
- Save mid-**hide**: restore has `MODE_PLAY`, countdown>0, pending lost
  → window drains, gameplay resumes, the still-true `isClosure()`
  re-arms the hide window (same action re-derived from game state).
  Effect replays once; only a 1-frame overlay-direction flicker at
  restore. Intentional; revisit (serialize the flag + bump
  `ENGINE_VERSION`) only if it ever bothers.
- Not armed on death/timeout exits (`gamemixin.cpp:420-432` →
  `restartLevel()`/`MODE_GAMEOVER`) — those still cut; they get the
  reveal window on their way back.

### HW rendering

`EngineState` gains one field `bool m_fxClosing` (internal per-frame
snapshot, `engine.h:100-108`; extend the brace-init at
`runtime.cpp:173-183`; pack `m_pendingSwitch != PENDING_NONE`). In
`EngineHW::drawScreen()`, after every per-level decoration pass (viewport,
flash, status HUD, scroll/sugar, event text, hearts/keys, timeout) and
before the game menu, when `screenFx() != FX_NONE &&
m_state.m_countdown > 0`: `elapsed = screenFxTicks(closing) -
m_state.m_countdown` — mirrors the splash pattern (`engine_hw.cpp:1283`).
Smoke finding (2026-12-05): drawing after only the viewport left thin
white HUD elements (hearts row, status text) floating over the black
cover, so the overlay is painted last over the whole decorated scene; a
fully-covered window is a plain black screen. Menus still draw on top.

- **FX_SHUTTER:** `slatH = viewH / slats`; closing: painted slat height
  `= progress * slatH`; opening: `(1 - progress) * slatH`.
  `slats = 1` = spec-sanctioned plain wipe. Cover color black.
- **FX_DISSOLVE:** salt-and-pepper scatter, never a wipe. Closing:
  cover passes then churn hold; opening: reveal passes. Per frame
  recompute the ≤ rows×cols (≤ 880) covered bitmap from per-row column
  permutations: closing covers `coverPerm[row][0..p]`, opening uncovers
  `revealPerm[row][0..p]` from full. Pattern = per-row Fisher–Yates
  permutations, generated by a pure static
  `Engine::buildFxPermutations(rows, cols, seed, cover, reveal)` (unit-
  testable without a renderer); `rows/cols` from `calcViewGeometry`;
  seeded from level number with a dedicated `Random` member — **never
  `g_randomz`** (`randomz.h`), so gameplay RNG/replay is untouched.
  Churn = full cover with hatch offset `m_ticks & 7` (animated cover-tile
  stand-in). One pass per tick; pass counts *are* the pacing knob (spec
  2–3 s band).

### SW deferral (known interim asymmetry)

`EngineSW` untouched: both freeze windows run on the SW backend with no
overlay — a static screen holding input. Tolerable only because the
default is `none`; SW renderer is a follow-up plan.

## Step 1 — Engine: tri-state, knobs, phase math, permutations — proposed

- `engine.h`/`engine.cpp` additions per Design.
- Verify (`t_screenfx`): phase totals per direction; permutation
  properties — full cover exactly once after `cols` passes, reveal
  likewise, pass-1 columns not all equal (scatter, not a wipe);
  unknown kind → `FX_NONE`.

## Step 2 — Mixin: reveal arm, hide arm, pending switch — proposed

- Edits per Design (expiry `:176-180`, decision points `:436-461`,
  PLAY gate `:211-213`, expiry-pending line in `mainLoop`).
- Verify (`t_screenfx`, live-game harness from `t_gamemixin`):
  - fx off → byte-identical to HEAD (all existing suites green);
  - reveal: at expiry `mode == MODE_PLAY`, `m_countdown ==
    screenFxTicks(true)`; per tick player pos / `S_TIME` / animator
    frozen while `m_ticks` advances; play resumes at 0;
  - hide: at the summary decision point mode stays `MODE_PLAY`, level
    not advanced until countdown 0, then `initLevelSummary()` +
    `MODE_LEVEL_SUMMARY` run; chute path ends in `MODE_CHUTE` exactly as
    today;
  - save/restore mid-reveal resumes; save/restore mid-hide replays the
    hide once and still summarizes (self-heal test);
  - death path: no hide, reveal present after restart.

## Step 3 — EngineState direction flag + HW shutter overlay — proposed

- `m_fxClosing` snapshot field + runtime pack; shutter overlay both
  directions in `EngineHW::drawScreen()`.
- Verify: manual smoke (HW has no pixel-oracle harness, 0% coverage per
  `docs/compliance/src-coverage.md`): closing ends fully covered (plain
  black screen; HUD included — see smoke finding under HW rendering) at
  the swap, opening
  ends clear exactly when input unlocks; F-keys during windows don't
  reach gameplay. Math stays covered by Step 1 tests.

## Step 4 — HW dissolve overlay + churn — proposed

- Covered-bitmap pass loop per Design; permutations built lazily per
  window (rebuild on view-geometry change — `ponytail:` comment at the
  rebuild site).
- Verify: manual smoke: cover-in scattered not wiped, churn hold plain
  black (shimmer only with `dissolve_churn_anim=true`),
  reveal sparkles cave in; window wall-clock in spec band at defaults.

## Step 5 — Config knobs — proposed

`data/game.cfg` `[config]` via `CRuntime::parseConfig`
(`runtime.cpp:1640-1652`), pushed once to the `Engine` statics:

| key | default | meaning |
|---|---|---|
| `transition` | `none` | `none` \| `shutter` \| `dissolve` (tri-state, drives both windows) |
| `shutter_open` / `shutter_close` | `8` / `8` | ticks per window (spec 0.3–0.5 s ≈ 7–12 @ 24 Hz) |
| `shutter_slats` | `6` | `1` = plain wipe |
| `dissolve_reveal` | `69` | reveal passes = window ticks |
| `dissolve_cover` / `dissolve_churn` | `40` / `24` | hide window = cover passes + churn hold |
| `dissolve_churn_anim` | `false` | scrolling dark-row cover-tile stand-in during the churn hold (off: plain black hold) |

Implemented divergence: the runtime grid is `viewCols`-wide (~20, not 40)
and ticks run at 24 Hz, so window length and pass count were decoupled —
scatter progress maps the window ticks linearly onto the `cols` discrete
permutation steps. Shipped defaults: `shutter_open/close` 8/8, `slats` 6,
`dissolve_reveal` 20, `dissolve_cover` 20, `dissolve_churn` 12.

Spec 50 Hz frame counts converted once here, never at runtime.
- Verify: `t_screenfx` knob test (altered knob changes
  `screenFxTicks()`/boundaries; absent/invalid keys → defaults, garbage
  `transition` → `FX_NONE` + `LOGW`).

## Step 6 — Tests, compliance — proposed

- New suite `tests/unit/t_screenfx.{cpp,h}`; regenerate
  `tests/CMakeLists.txt` via `python bin/refresh.py` (auto-`add_test`,
  github-ci picks it up).
- Recorder/determinism harness suites
  (`docs/plans/determinism_harness.md`) with fx forced on, to prove the
  frozen windows keep replay streams deterministic.
- Valgrind pass; then flip spec checklist items (shutter close/swap/open
  sequence with input frozen — satisfied via hide/swap-behind-text/
  reveal; scatter-not-wipe; calibration knobs) — "multi-screen dungeons"
  stays open; regenerate `docs/compliance/*`
  (`itools/gen_compliance.py` / `gen_coverage.py`), hashes last.

## Deliberately skipped

- `EngineSW` renderer (maintainer deferral) — follow-up plan.
- Serialize `m_pendingSwitch` (self-heal instead; no `ENGINE_VERSION`
  churn for one cosmetic frame).
- Hide transition on death/timeout/game-over exits.
- Gauntlet walk-off (spec §5), collect-flash retarget and bonus-life
  sparkle (spec §4), scroll-step knob (spec §3), per-effect sound/churn
  noise SFX, live-toggle hotkey, more than one dissolve pass per tick.

## Done criteria

- Steps 1–5 as separate commits; `ctest` green throughout; default
  `transition=none` behavior-identical to HEAD.
- Zero changes to `CActor`/`CMap`/`CLayer`, savegame layout, recorder
  wire; no `ENGINE_VERSION` bump.
- `t_screenfx` registered; compliance hashes after final
  rebuild+retest+valgrind (hash last).
- Move this file to `docs/plans/archive/` when landed.
