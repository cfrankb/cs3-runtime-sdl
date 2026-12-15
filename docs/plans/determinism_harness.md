# Determinism + trace-hash harness plan

Date: 2026-12-03. Companion gate to [`exploration_plan.md`](exploration_plan.md)
(ledger + phases; P-1–P5 all landed as of HEAD `a31b6da`).

> **Status 2026-12-03: H1 LANDED.** Seam
> `CGameMixin::stepGamePlay(const uint8_t *joyState)` extracted
> verbatim from `manageGamePlay()` (`src/gamemixin.cpp`); driver
> `tests/unit/t_trace.cpp` (CTest `test_trace_levels1`, 0.3 s).
> Golden: `tests/in/refs/trace_levels1_L12_tickhash.txt` (840 lines,
> one chained FNV-1a hex per tick). Level 12 of `levels1.mapz` chosen
> by `TRACE_SCAN=1` triage (33 actors, 992 distinct actor states,
> survives the window; L0 is a boxed-in near-static pocket). Input is
> a deterministic hash-of-tick masher, not zero-input — zero-input
> left L0 world completely still. Test-the-test passed two ways:
> corrupt golden line → FAIL names tick 3; `manageMonsters` speeds[]
> gate phase-shifted by one tick (`game_ai.cpp:444`) → FAIL at tick 3,
> revert → PASS. Env knobs: `TRACE_REGEN=1` (rewrite golden +
> tile-trace under `tests/out/`), `TRACE_SCAN=1` (per-level activity
> report, writes nothing), `TRACE_LEVEL=n`. H2 closed 2026-12-15 (§4.1);
> H3 still open.

## 1. Why

The exploration plan's phase exit bars ("tile rhythm bit-identical",
"behavior-neutral") were enforced by intent, not by a machine check.
P0–P5 landed before any trace harness existed, and the ledger's
open items plus the post-epoch option space (D30 §3.5 hitboxes/
footprints, the deferred D10 turn sequencer,
`ai-projectile-trajectories.md`, `arachine-hurtbox-walkbox-plan.md`,
any future sub-tile broad-phase ruling) are exactly the kind of
changes whose implications nobody can fully foresee. The answer to
unforeseeability is not more design — it is **detection**: a golden
per-tick behavior trace that turns every unintended behavior change
into a failing test naming the exact tick it broke at.

Two products from one harness:

- **H1 (gate, permanent):** same-revision regression pin. Any future
  refactor that silently changes gameplay turns `ctest` red.
- **H2 (one-time audit):** cross-revision check that the landed P0–P5
  actually held their "tile rhythm unchanged" exit bars, by replaying
  the same level at pre-epoch and post-epoch revisions and diffing the
  semantic trace.

## 2. Determinism contract (verified facts, HEAD `a31b6da`)

The game is deterministic today; the harness must not break that:

- No `rand()`/`random()`/`time()` in gameplay. `srand(time)` at
  `src/main.cpp:301` seeds libc rand that gameplay never consumes.
- All randomness is `Random g_randomz(12345, 0)` (`src/game.cpp:72`,
  `src/randomz.h`) — fixed seed, callers `setTick(ticks)` before
  `range()` (e.g. `src/game_ai.cpp:243`). Same tick sequence ⇒ same
  numbers, across processes and builds. Boss wander/attack draw from
  the same object (`src/boss.cpp:439`, `src/game_ai.cpp:312`).
- Consequences the harness must honor:
  1. `g_randomz` is process-global → the trace suite runs in its own
     executable (already the `tests/unit/` one-execute-per-area rule).
  2. `m_monsterGrid` (`src/game.h:276`, D26 buckets) is queried, never
     iterated; bucket order is insertion order (`std::vector<int>`).
  3. Transients outside the save blob (`m_pendingFx`, `m_fxTick`) must
     stay outside; if a future change makes serialized state depend on
     them, that IS the regression the trace catches.
  4. No floating point may enter gameplay paths that feed serialized
     state (contract, not current violation — Bresenham transit is
     integer `(e*16)/N`).

## 3. H1 — the gate (v0)

### 3.1 Seam: extract `CGameMixin::stepGameplay`

The per-tick gameplay sequence lives inline in
`CGameMixin::manageGamePlay()` (`src/gamemixin.cpp:302`–`:400+`):
input merge, recorder hooks, `manageCurrentEvent`, `manageTimer`,
`decTimers`, speed-gated `managePlayer`, camera step,
`advancePlayerPhase`, then (ungated by `S_TIME_FREEZE_TIMER`)
`animate()` at `%3`, `manageMonsters`, `manageBosses`, `manageSpawns`,
`tickFx`, `stepActorTransits`. No unit test drives it today (all call
`manageMonsters` etc. directly).

Extract the MODE_PLAY body (minus menu/prompt/pause early-returns and
recorder file plumbing, which the caller keeps) into

```cpp
void CGameMixin::stepGamePlay(const uint8_t *joyState);
```

`manageGamePlay()` calls it; the harness calls the same function.
Behavior-neutral move of existing lines only — the harness must not
test a duplicated call order that can drift from the live loop.
Expose via the `TestRuntime` pattern (`tests/unit/t_gamemixin.cpp:54`).

### 3.2 Driver: `tests/unit/t_trace.cpp` (new CTest target)

1. World: `CGame::getGame()` + `loadLevel()` (`src/game.h:112`) on
   `tests/in/levels1.mapz` — the real import funnel (spawnMonsters,
   player setup, grid rebuild), not a synthetic world.
2. Loop N = 840 ticks (existing synthetic-tick magnitude, cf.
   `tests/unit/t_game_ai.cpp:45`), feeding a scripted
   `uint8_t joyState[JOY_AIMS]` (`src/joyaim.h`). Landed deviation:
   v0 all-ZERO input left level 0 entirely still (idle monsters never
   wake), so input is a deterministic hash-of-tick direction masher
   instead.
3. Per tick, two outputs from the same state dump:
   - **blob hash** — serialize full state with the existing
     `CGame::write(IFile&)` (`src/game.cpp:1560`) into a `CFileMem`,
     FNV-1a 64 over the bytes, chained into a running trace hash.
     `CGameStats` is in the blob, so damage/pickup counters are
     covered; `m_ticks` is hashed separately per tick (the mixin
     owns it). This is the same-revision pin: any serialized-state
     delta at any tick flips the hash.
   - **tile-trace line** (sidecar, human-readable) — per living actor
     and player: `tick idx tileX tileY aim ttl` straight from
     `x()/y()` (landed note: CActor coordinates are ALREADY tiles —
     an added `>> 4` made the world look frozen at (1,1)). This unit-free
     form is the cross-revision pin (§4) — px anchors may legitimately
     differ across the epoch; committed tile columns may not.
4. Golden (landed): per-level file
   `tests/in/refs/trace_levels1_L<idx>_tickhash.txt`, one chained hash
   hex per line; on mismatch the first divergent tick is named and the
   run's tile-trace is dumped to `<tiles>.actual` for triage. (No
   hash literal in source — the file is the golden.)
5. Regen mode (landed: env `TRACE_REGEN=1`, since run_suite reserves
   argv for test names): rewrite golden + tile-trace under
   `tests/out/`. An intentional behavior change updates the trace
   golden in the same commit, with the diff explained in the message.
   `TRACE_SCAN=1` reports per-level activity for golden-level triage.

### 3.3 Third-mirror consequence (AGENTS/BUG-H12 rule)

The blob hash is coupled to the save format: every `ENGINE_VERSION`
bump changes `CGame::write` bytes and therefore the golden. The trace
golden becomes the third mirror to update alongside `ENGINE_VERSION`
(`src/game.cpp:65`) and `EXPECTED_VERSION` (`tests/unit/t_game.cpp:51`)
— in the same commit. This is a feature: the harness detects
serializer changes for free, even ones the version bump "forgot".

### 3.4 Test the test

Before trusting H1: rebuild with one deliberately perturbed constant
(e.g. a speed-table entry), confirm `t_trace` goes red with a sane
first-divergent-tick, revert. Exit bar for H1.

## 4. H2 — cross-revision audit (one-time)

Build the H1 harness at HEAD (gate mode, golden recorded) and,
out-of-source, cherry-pick the two harness files (`stepGameplay`
extraction + `t_trace.cpp`) onto the last pre-epoch build
(`1b2c829`) and regenerate its tile-trace golden. Diff the committed
tile-traces (levels1, 840 ticks, zero input):

- **Expected equal everywhere:** actor count over time, committed
  tile columns, aim, ttl, death/spawn ticks, stats counters.
- **Allowed to differ:** nothing in the tile-trace (it is unit-free by
  construction). Any diff is a finding: file a `docs/bugs/` entry, or
  if the divergence is provably intended, record the tick range and
  ruling here.

Blob-hash comparison across the epoch is meaningless (record layout
changed twice); the tile-trace is the only cross-revision currency.

### 4.1 Result — CLOSED 2026-12-15: tile-trace bit-identical

Executed in two throwaway worktrees: `h2-pre` @ `1b2c829` with the seam
backported by hand (same split point before `manageCurrentEvent()`;
diffstat identical to `97d5a39`: cpp `12 +-`, h `1 +`), and `h2-post` @
`97d5a39` with the harness native. Both built green on the current
toolchain (submodule pins identical to HEAD's; the vendored SDL3
cmake-compat patch reapplied in both trees). The `97d5a39` driver
compiled against the pre-epoch API with zero adaptation.

Two baseline refinements made the run well-defined:

- **Currency is the tile-trace, not the tickhash.** The golden is FNV
  over `CGame::write` blobs and the wire layout changed twice across
  the epoch (P1 `0x02010000`, P3 `0x02010002`): pre-final
  `2bbbe4d0466564de` vs post-final `747b35492dd0a46a` — the hashes
  differ exactly as this section predicts, and are not compared.
- **Post baseline is `97d5a39`, not HEAD.** Eight feature commits since
  (`0720458` feedback-cues through `255f274` actor freeze) regen'd
  HEAD's golden with feature-driven changes, each recorded with its own
  `ENGINE_VERSION` bump. Those sit outside H2's epoch question.

Validation gates: `levels1.mapz` bit-identical across the epoch (blob
`4654d9c3`, zero commits touching it in between), so the diff is pure
behavior; the pre-side gate re-run was clean (harness self-consistent
at `1b2c829`); the post-side gate run reproduced the committed golden
(`747b35492dd0a46a`), validating the build environment.

**Result: T_pre == T_post byte-identical** — 28,560 lines / 840 ticks,
sha256 `1062a3b56fb07edd888f5084f8cc0997640443027300b72ec1518178f60b084a`
on both sides. Zero divergence: the P0–P5 exit bars (tile rhythm
bit-identical, behavior-neutral) held at tile-trace granularity. No
findings filed. Scope stayed at levels1 L12 per §4; `TRACE_SCAN=1`
remains available for wider sweeps.

## 5. H3 — scripted input (later, small)

Replace zero input with a `.rec`-driven run: `CRecorder::start(file,
read=false)` feeding the same 4-byte frames `manageGamePlay` consumes
(`src/gamemixin.cpp:312–321`). First record a short session
manually, commit the `.rec` to `tests/in/`, pin its trace. Optional
`tests/scripts/`-style mini-format (tick,aim lines) if `.rec` RLE
proves awkward for hand-authored cases. No new deps.

## 6. Explicitly out of scope

- SDL init, rendering, input devices (harness never opens a window;
  `CRuntime`/`CGame` are headless-constructible, cf.
  `tests/unit/t_runtime.cpp:41`).
- Per-pixel or per-frame golden (renderer has its own oracle:
  `t_gamemixin` pixel assertions, P-1 exit bar).
- Physics middleware, spatial-partition tuning, anything §3.5 option
  space needs later — the harness gates those changes, it does not
  pre-build them.
- Recorder/replay versioning changes (Q12: input streams only).

## 7. Cost

`stepGameplay`: one function extraction (line move). `t_trace.cpp`:
~200 lines. Golden: one refs file + one literal. Standard CTest
registration per `tests/CMakeLists.txt` convention. No new
dependencies, no new directories beyond `tests/in/refs/` (exists).
