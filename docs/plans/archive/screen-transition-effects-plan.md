# Screen transition effects plan (shutter + cover/reveal dissolve)

Date: 2026-12-05. Status: **superseded** by
[level-transition-fx-plan.md](../level-transition-fx-plan.md)
(maintainer ruling: reveal/hide two-window flow around play, HW-only).
Spec: [docs/spec/external/retro_screen_effects.md](../../spec/external/retro_screen_effects.md)
§1 (Maniac Mansion viewport shutter) and §2 (Boulder Dash cave
cover/reveal dissolve). Compliance open items 1, 2 and 4 of that spec's
checklist are turned on by this plan; item 3 (scroll step knob) is out of
scope (see camera plan Step 5, deferred).

Rules that bind every step: no `CActor`/`CMap`/`CLayer` data change and no
savegame/recorder wire change, so **no `ENGINE_VERSION` bump** — all new
state is runtime/render-local (`EngineState` is a per-frame snapshot
struct, not serialized). All timing knobs default such that
`transition=none` (the default) reproduces today's behavior exactly, so
all existing suites stay green untouched. Compat layers untouched.
MS-style clang-format. Build/test each step:
`cmake -B build && cmake --build build && ctest --test-dir build`.

## Design (shared by both effects)

Both effects are one state machine: **cover → swap → reveal** over the
play viewport, run inside the existing level-intro window so the spec's
"input frozen during transition" invariant comes free —
`CGameMixin::mainLoop()` (`gamemixin.cpp:111`) already returns early while
`m_countdown > 0` for the intro modes, and `stepGamePlay()` is the only
`joyState` consumer.

Current flow to change: `nextLevel()` / `restartLevel()` / `restartGame()`
all funnel into `CGameMixin::beginLevelIntro(mode)`
(`gamemixin.cpp:1234`), which calls `m_game->loadLevel(mode)`
**immediately** and starts a 3 s static-text intro
(`Engine::drawLevelIntro`, paint dispatch
`runtime.cpp:186-196`). The spec requires the swap to happen at the
fully-closed frame, with the *old* scene visible while closing and the
*new* scene while opening.

New flow (when the effect is enabled):

1. `beginLevelIntro(mode)` stores `mode` as a pending load, sets the fx
   kind on `Engine`, sizes the grid from `viewGeometry()`, and starts
   `startCountdown(total_ticks)` instead of loading.
2. Per tick (before the `if (m_countdown) return;` early-outs, in the
   same place the countdown is decremented) `Engine::stepScreenFx()`
   advances the phase; on the frame it reports `FX_SWAP` the mixin takes
   `m_mutex`, runs the old body of `beginLevelIntro` (`loadLevel`,
   `centerCamera`, `clearVisualStates`) — exactly once, at the closed
   frame.
3. `CRuntime::paint()` intro-mode case: when fx active →
   `m_engine->drawScreen()` + overlay pass (old level before swap, new
   level after); otherwise unchanged `drawLevelIntro()` path. Paint runs
   every other tick (paint parity, see
   `docs/bugs/resolved/barrel-flash-paint-parity-2026-12-05.md`), so all
   phase math happens at 24 Hz on the tick side; paint only renders the
   phase it finds.
4. Countdown expiry → `MODE_PLAY` as today (`gamemixin.cpp:176-180`).
   While a transition runs, the static "LEVEL nn" intro screen is
   replaced by the animation (config default `none` keeps it).

The fx state machine (kind, phase, per-phase tick counters, scatter
permutations) lives on `Engine` (base class) so both twins render from one
source; `CGameMixin` only drives ticks and owns the deferred load. Random
source: a dedicated `Random` (`src/randomz.h`) member on `Engine` seeded
from the level number — **never `g_randomz`**, so the gameplay RNG /
replay determinism is untouched.

## Step 1 — Deferred-swap state machine (gamemixin) — proposed

- `CGameMixin`: add `CGame::GameMode m_pendingLoad` (or `-1` sentinel) and
  a check in the intro-mode countdown block (`gamemixin.cpp:116-121`
  region): after `m_engine->stepScreenFx()` reports `FX_SWAP`, perform the
  swap under `m_mutex` (the body currently at `gamemixin.cpp:1237-1249`).
- `beginLevelIntro(mode)`: if `Engine::screenFx() == FX_NONE` run today's
  body verbatim; else set pending mode, `Engine::beginScreenFx(kind,
  rows, cols, seed)`, `startCountdown(close+churn+open ticks)`.
- Input freeze needs no new code (mode gate). Add
  `clearButtonStates()`/`clearJoyStates()` at swap time, mirroring
  `gamemixin.cpp:438-439`.
- Verify: new `test_transition_swap` — with fx on, level N is still
  loaded at intro tick 1 and level N+1 exactly at the closed frame; with
  fx off, behavior byte-identical to today (existing camera/intro suites
  green).

## Step 2 — `Engine` fx state machine + scatter pattern — proposed

- `engine.h`: `enum ScreenFx { FX_NONE, FX_SHUTTER, FX_DISSOLVE };`
  members `m_fx`, phase (`FXPHASE_CLOSE/CHURN/OPEN`), phase-elapsed tick
  counter, per-row cover/reveal column permutations
  (`std::vector<uint8_t>`, rows×cols ≤ 880, built with the fx-local
  `Random` via Fisher–Yates).
- `beginScreenFx(kind, rows, cols, seed)` / `stepScreenFx()` returning
  `FX_SWAP` on the fully-closed frame / `screenFxPhase(frac_out)` for the
  renderers. Phases are driven by tick counts, not wall time.
- Per-row permutations (not pure random picks): guarantees the
  "after N passes fully covered, each cell exactly once" property the
  spec's finalize step needs, and keeps scatter testable. Pass counts
  default to the spec numbers: cover N=48, reveal M=69, churn ~24 ticks
  (all knobs, Step 5; passes beyond `cols` are clamped to `cols` since a
  permutation is exhausted — ponytail: spec's 48>40 implies duplicate
  repaints the original tolerated; revisit with replacement-pick mode if
  the feel differs).
- `EngineState` snapshot: add fx kind + phase + normalized progress so
  `EngineHW` (which renders off the snapshot) stays in step; no wire
  format involved.
- Verify: `test_transition_phases` — phase sequence and swap frame for
  both kinds; permutation property (union of one pass per row = full
  cover, no cell twice, pass-1 columns not all equal → scatter, not a
  wipe).

## Step 3 — Shutter renderer (both twins) — proposed

- HW (`engine_hw.cpp`): after `drawScreen()`'s viewport pass, fill the
  play-viewport rect (same extent `drawViewPortDynamic` clips to) with
  horizontal slats: `slatH = viewH / slatCount`, painted height =
  `progress * slatH` per slat on close, `(1-progress) * slatH` on open.
  Plain top-to-bottom wipe is the spec-sanctioned fallback
  (`slatCount = 1`).
- SW (`engine_sw.cpp`): same rect fills into `CFrame` (reuse the existing
  SW fill primitive; add a 5-line `fillRect` only if none exists).
- Cover color: `BLACK` (matches today's intro screen background).
- Verify: SW pixel oracle via the live `EngineSW` injection pattern from
  `tests/unit/t_gamemixin.cpp` — closed frame is all-black over the
  viewport, half-close shows alternating bands, HUD/status bar never
  covered.

## Step 4 — Dissolve renderer + churn (both twins) — proposed

- Cover phase: for pass `p = elapsed` (cap passes/frame so total pacing
  stays 2–3 s as the spec asks), paint cover cells `(row, coverPerm[row][p])`
  black; reveal phase: un-paint `(row, revealPerm[row][p])` by re-blitting
  those world cells — lazy model: render the full scene, then paint the
  still-covered cells black on top (covered-set = cover passes minus
  reveal passes; O(rows) lookups per frame, trivial at our sizes).
- Churn phase: full cover with a 1-px-row-scrolling hatch pattern
  (pattern offset = `m_ticks & 7`) — stand-in for the animated cover tile;
  sound hook skipped (skipped list).
- Verify: `test_transition_dissolve_pixels` — frame after pass 1 has
  exactly `rows` covered cells scattered (SW oracle, paint-parity safe);
  mid-reveal frame's covered count decreases per permutation; churn frame
  is full-cover.

## Step 5 — Config knobs — proposed

`data/game.cfg` `[config]` (parsed by `CRuntime::parseConfig`), read in
`CRuntime` and pushed once to `Engine` in `initOptions`-time (fixes the
"config never reaches Engine/mixin" note, camera plan R-4, for this
narrow case only):

| key | default | meaning |
|---|---|---|
| `transition` | `none` | `none` \| `shutter` \| `dissolve` |
| `transition_screens` | `0` | reserved: restrict to certain modes (0 = all level entries) — ponytail: parse-only, wire when a per-mode need exists |
| `shutter_close` / `shutter_open` | `8` / `8` | ticks each way (spec 0.3–0.5 s ≈ 7–12 @ 24 Hz) |
| `shutter_slats` | `6` | 1 = plain wipe |
| `dissolve_cover` / `dissolve_reveal` | `40` / `69` | passes |
| `dissolve_churn` | `24` | ticks of churn |

All durations are ticks of `TICK_RATE = 24`; spec frame counts at 50 Hz
are converted once here, not at runtime.
- Verify: `test_transition_knobs` — `shutter_close=2` etc. changes the
  swap frame and total countdown; absent keys reproduce defaults.

## Step 6 — Tests, scripts, compliance — proposed

- New suite `tests/unit/t_screenfx.{cpp,h}` (`t_screenfx`), tests from
  Steps 1–5; regenerate `tests/CMakeLists.txt` with `python
  bin/refresh.py`; suites are auto-registered with `add_test`.
- Manual smoke both backends + both res modes: F-keys during transition
  must not reach gameplay; no HUD bleed-through of the overlay.
- After final rebuild + full `ctest` + valgrind pass: flip the three
  spec checklist items (shutter seq, scatter-not-wipe, knobs) in
  `docs/spec/external/retro_screen_effects.md`, regenerate
  `docs/compliance/*` via `itools/gen_compliance.py` /
  `itools/gen_coverage.py` (hash last, per AGENTS.md).

## Deliberately skipped

- C64-era tricks (sprite masks, charset cycling) — spec forbids porting.
- Churn/cave-load **sound** and the random-pitch noise SFX — no asset,
  no fx-sound slot fits; add with a `gamesfx` entry when one exists.
- Gauntlet walk-off/interstitial and multi-dungeon continuity (spec §5),
  collect-flash retarget and bonus-life sparkle (spec §4), scroll-step
  decoupling (spec §3) — separate plans.
- Per-frame partial-row dissolve pacing control beyond a
  passes-per-frame cap.

## Done criteria

- Steps 1–5 each land as their own commit, `ctest` green throughout;
  default config (`transition=none`) is behavior-identical to HEAD.
- Zero changes to `CActor`/`CMap`/`CLayer` data, savegame, recorder;
  no `ENGINE_VERSION` bump.
- `t_screenfx` registered and wired in github-ci (via refresh.py
  generation); compliance hashes updated last.
- Move this file to `docs/plans/archive/` when landed.
