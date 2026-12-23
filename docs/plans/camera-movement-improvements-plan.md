# Camera Movement Improvement Plan

Created 2026-11-29. Status: **Steps 1–3 landed 2026-11-30; Step 4 toggle
landed (default-off); Step 5 deferred.** R-list re-verified 2026-12-23:
R-2/R-3/R-4/R-6 checked, R-5 outstanding.

Camera state is `m_cx`/`m_cy` on `CGameMixin` in half-tile units
(`mx = cx / 2`, `ox = cx & 1`, see `Engine::calcViewGeometry`,
`src/engine.cpp:714`). `moveCamera` (`src/gamemixin.cpp:250`) steps
±1 (= 8 px) per `cameraSpeed()` ticks; `centerCamera` (`:101`) teleports
on level start with even parity. Driver gate: the MODE_PLAY sim tick
(`gamemixin.cpp:439-441`, moved verbatim out of `manageGamePlay`;
header cites refreshed 2026-12-23).

## Hard constraint (gates every step)

The recorder replays `joyState` streams and the camera is a pure
function of input + tick gate + map size. **Any change to camera
*motion* desyncs every existing recording/replay.** Behavior steps (4, 5)
need a maintainer ruling on faithfulness and possibly a gate; refactor
steps (1–3) must be provably motion-identical and need nothing.

> Maintainer ruling 2026-11-30: **the recording data format is still in
> flux — backward compatibility with existing recordings is explicitly
> not a constraint.** No recorder version gates are needed for any
> camera change. The pure-function-of-ticks property itself is still
> worth keeping (it is what makes the camera testable and replays
> deterministic going forward), but desync of old files is accepted.

## Step 1 — Pin moveCamera with tests (enables everything) — **landed 2026-11-30**

> Landed note: the dead-zone/precedence/single-axis cases were already
> pinned by the `moveCamera` case table inside
> `test_gamemixin_savegame`; the new `test_gamemixin_camera` covers the
> gaps only — lower/upper clamps (odd-parity step into the 12 clamp,
> then hold), `centerCamera` even parity, and the Step 4 toggle both
> ways. Deviation: the Step 4 flag was adopted early as
> `Engine::setCameraSimulDiagonal()` (static, default off); with the
> toggle off the existing staircase oracle passes unchanged.

Add `test_gamemixin_camera` to `tests/unit/t_gamemixin.cpp` (harness
already exposes `camX()/camY()`, `centerCamera()`; add a `moveCamera()`
wrapper if missing). Sequence-oracle asserts on a 10×10 fixture map,
4×4-tile view:

- player inside dead zone → `moveCamera()` leaves `m_cx/m_cy` unchanged;
- player past top/bottom/left/right dead-zone edges → exactly one
  half-tile step (±1) per call;
- **axis precedence**: player in a corner of the dead zone → Y steps,
  X stays (current `if/else if` chain is Y-priority);
- clamps: `m_cy` never < 0, never > `(map.height() - g.rows) * 2`
  (same for X) when walking off the map edge;
- `centerCamera` parity: result is always even (`cx & 1 == 0`).

Verify: new test green before and after Steps 2–3 (that is the proof of
motion-identity).

## Step 2 — DRY the camera clamp — **landed 2026-11-30**

> Landed note: landed as the two-line pair `Engine::cameraMaxPos()` +
> `Engine::clampCamera()` (header-inline, next to the camera toggle)
> because `moveCamera` needs only the upper bound; `centerCamera` is
> now two `clampCamera` calls and the four max/min/temp lines are gone.
> R-1 verified mechanically: the `centerCamera` clamp=12 oracle,
> `test_gamemixin_camera` clamp/hold cases, the `moveCamera` case table
> and the parity test all pass unmodified.

`centerCamera` (`gamemixin.cpp:152-157`) and `moveCamera` (`:291-300`)
each hand-roll the same `[0, (dim - viewTiles) * 2]` clamp with
different-looking expressions (`std::max/std::min` vs guard conditions).

- Add a static companion next to `calcViewGeometry` in `engine.h`:
  `static int clampCamera(const int pos, const int dimTiles, const int viewTiles)`
  returning `pos` clamped to `[0, (dimTiles - viewTiles) * 2]`
  (lower clamp first; negative window clamps to 0, matching today).
- `centerCamera`: `m_cx = clampCamera((px - g.cols / 2) * 2, map->width(), g.cols);`
  likewise Y — note `(x - c/2)*2` is only equal to today's
  `max(0, x - c/2)*2 + min-clamp` when the inner max fires first; keep
  the exact current composition inside the helper, do not "simplify"
  the double-clamp order.
- `moveCamera`: keep the guard *conditions* as-is (they read clearer
  than clamp calls); only the bound expressions call the helper.

Verify: Step 1 test unchanged and green; full `ctest`; compliance
hashes for `engine.h`, `engine.cpp`, `gamemixin.cpp`.

## Step 3 — Name the half-tile scale — **landed 2026-11-30**

> Landed note: `CAMERA_SCALE = 2` added to the `EngineConst` enum
> (unscoped, re-exported via `using EngineConst::CAMERA_SCALE;`);
> `gamemixin.cpp` reads it through the namespace directly because the
> re-export block is protected. Deviation: it lives in the enum, not a
> separate `static constexpr` — matches how `TILE_SIZE` is consumed.
> The `cx & 1` parity bit stays literal (it is the low bit of the
> scale, not a scale use).

The `* 2` / `cx / 2` / `cx & 1` idiom is the half-tile camera scale and
trips every first-time reader.

- Add to `EngineConst` (`engine.h:48`, next to `TILE_SIZE`):
  `CAMERA_SCALE = 2` and, if used, keep `halfOffset = TILE_SIZE / 2`
  as-is in `viewGeometry_t`.
- Replace the bare literals in `calcViewGeometry`, `centerCamera`,
  `moveCamera` only. Do **not** widen to a `toCamUnits()` helper — one
  named constant, no new vocabulary.

Verify: compiles, `ctest` green, hashes.

## Step 4 — Simultaneous diagonal scroll — **toggle landed 2026-11-30; enabling still gated**

> Landed note (early adoption per maintainer): `Engine::
> setCameraSimulDiagonal(bool)` / `cameraSimulDiagonal()`, static since
> `CGameMixin` is a sibling of `Engine` (both mixed into `CRuntime`),
> default `false` = byte-identical staircase. `moveCamera` gates the X
> block on `!movedY || cameraSimulDiagonal()`. Pinned both ways by
> `test_gamemixin_camera`. Outstanding: choosing the default, wiring a
> user/config switch, and the recorder-faithfulness decision below.

Current `if / else if` chain (`gamemixin.cpp:291-300`) moves one axis
per call, Y-priority: diagonal player movement staircases the camera.

- The change is literally dropping two `else`s so X and Y step
  independently.
- GATE: confirm what the original game does. If the source engine
  staircases, that is a feel-authenticity choice the maintainer still
  owns. If adopted, the Step 1 precedence test is rewritten to pin the
  new simultaneous behavior. ~~recorder desync~~ resolved by the
  2026-11-30 ruling: recordings in flux, no version gate needed —
  landing the toggle-on default is now purely the playtest call.

## Step 5 — Decouple `cameraSpeed` from `playerSpeed` — **deferred 2026-11-30**

> Deferred by maintainer until Steps 1–4 (incl. the simul-diagonal
> toggle) have been tested in real play.

`cameraSpeed()` = `max(playerSpeed - 1, 1)` (`gamemixin.cpp:1022`, gated
at `:439`) couples scroll rate to a player stat.

- Lazy version: a config key overriding the default formula. One member,
  one read — but per R-4 the read cannot live in `CGameMixin` (config is
  a `CRuntime` member); it is a public setter on `CGameMixin` (or an
  `Engine` static like the Step 4 toggle) pushed from `CRuntime`, which
  already reads `m_config` (pattern: `runtime.cpp:1994`).
- Skipped deliberately: velocity-proportional scrolling, smoothing,
  sub-pixel easing. Half-tile 8 px steps are the renderer's native
  granularity (`ox/oy` parity model); smoothing cannot show below it
  without a render-coordinate rewrite. Add a real feature only when
  someone complains the feel is wrong, not before.

### Step 5b — hybrid pacing/tracking split (maintainer note 2026-11-30)

Step 5 as written is not viable as a scalar: one `cameraSpeed` gate
value cannot be decoupled from `playerSpeed` *and* keep both regimes it
currently serves (0.75× trailing at ps=3, 1:1 at ps=2 under ExtraSpeed).
Per the maintainer: **Step 5 requires a hybrid camera.**

Shape: split the two jobs the `m_ticks % cameraSpeed()` gate currently
does alone —

- **pacing** — a fixed scroll-rate component (the tunable, "decoupled"
  half);
- **tracking** — a player-follow component that resolves to today's
  1:1 ExtraSpeed keep-up for free (a faster player simply hits the gate
  more often); `moveCamera`'s dead-zone rule already implements this
  half.

Caveats: camera position gains a tick-phase dependence on player
motion; per the 2026-11-30 ruling, desyncing existing recordings is
accepted, so the only remaining costs are design (getting the
base/tracking blend right) and the test re-pin. No new camera class is
needed; the split happens inside the existing gate + `moveCamera`.

## Review items

- [x] R-1 Step 2: confirmed — helper composed from the current code
  (tile-delta × scale, then [0, hi] clamp) and proven by the Step 1
  tests plus the pre-existing centerCamera/moveCamera oracles passing
  unmodified.
- [x] R-2 Step 2: HW path reads a snapshot (`m_state.m_cx`,
  `engine_hw.cpp:1020` — cite refreshed 2026-12-23, was `:909`; second
  read site `:1141` `drawBossses` not previously listed) fed from the
  mixin each frame (`runtime.cpp:179-184`). **Verified 2026-12-23:** the
  mixin is the single writer (only `centerCamera`/`moveCamera` write
  `m_cx/m_cy`); `calcViewGeometry` (`engine.cpp:714-734`) is pure
  geometry — clamping lives only in the mixin via `clampCamera`.
- [x] R-3 Step 4: recorder/demos inventory — **verified 2026-12-23:
  empty.** `tests/scripts/` does not exist and the repo holds zero
  `*.ql` files (the layout named here — and in AGENTS.md's "Script
  suites" bullet — was never created); the only recording is
  `tests/in/test.rec`, used solely as a generic file-read fixture
  (`t_assetman.cpp:55`); `t_recorder.cpp` is a pure encode/decode
  round-trip with no camera or pixel assertions; no suite replays input
  and asserts camera-derived pixels. Step 4 enabling cannot silently
  break CI.
- [x] R-4 Step 5: **verified 2026-12-23 — plumbing does not reach, so
  setter.** `m_config` is a `CRuntime` member (`runtime.h:151`) and
  `CRuntime : public CGameMixin` (`runtime.h:48`): a derived-class
  member invisible to base-class code, and no back-pointer exists. The
  lazy version is a public setter on `CGameMixin` (or an `Engine`
  static like the Step 4 toggle), pushed from `CRuntime` where config is
  read — precedent `runtime.cpp:1994`
  (`Engine::setScreenFxChurnAnim(isTrue(m_config["dissolve_churn_anim"]))`).
- [ ] R-5 Cross-compiler + format: same as always — MSVC/mingw/zig/
  clang clean, clang-format sweep, no pedantic warnings. (Outstanding —
  needs cross builds; not covered by the 2026-12-23 read-only pass.)
- [x] R-6 No `ENGINE_VERSION` bump for Steps 1–3 (no serialized-state
  change) — **verified 2026-12-23:** the Step 1–4 commits (`ab8c5a0`,
  `1b2c829`) touched only engine/gamemixin/engine_hw/tests/docs; camera
  state is not serialized (zero `m_cx/m_cy` in `game.cpp`) and the
  recorder stores input bytes, not pixels. `ENGINE_VERSION =
  0x0201000b` (`game.cpp:82`) is in sync with mirrored
  `EXPECTED_VERSION` (`t_game.cpp:54`). Step 4's toggle is a static
  bool, not serialized → **no bump needed even on default-enable**
  (behavior-only; recording desync waived by the 2026-11-30 ruling).

## Verification ritual (per step)

`cmake -B build && cmake --build build` → `ctest --test-dir build` →
clang-format → refresh `docs/compliance/src-checklist.md` hashes
(test first, then hash). When all adopted steps land, move this file to
`docs/plans/archive/`.
