# Plans README — status tracker for all active plans

Living tracker: why every plan in `docs/plans/` is not archived, and the
current blocker/decision state of each. For later review — decide which
open decisions to rule on, which plans to archive, which drafts to
execute. Verification against `src/`, `tests/`, and `.github/workflows/`
was performed on 2026-12-15.

**Hash convention:** each section pins its plan file's git blob hash
(`git hash-object docs/plans/<file>.md`) plus the repo HEAD the status
was verified against. If a plan file's blob hash no longer matches the
line under its heading, the status here may be stale — re-verify that
section and refresh the hash (procedure below).

## How to update the tracking hashes

One section per plan file, numbered `## N.`; numbers are never reused or
renumbered. Every section carries a blob line directly under its heading.
Refresh it in these three cases (all hashes:
`git hash-object docs/plans/<file>.md`):

- **Plan added:** create the file, append a new section with the next
  unused number, one status paragraph + one `- **Action:**` line naming
  what unblocks it, and the blob line. If it is blocked on a maintainer
  decision, add the decision to the queue at the bottom.
- **Plan modified:** re-verify the section's claims against `src/`,
  `tests/`, and `.github/workflows/` *first*, correct the body, then
  refresh that section's blob hash and snapshot date to match the new
  content. Never bump a hash before the re-verification (same rule as
  compliance SHA256s: the hash detects change, the test proves it).
- **Plan archived (fully implemented):** `git mv` the file to
  `docs/plans/archive/`, replace its section body with a one-line
  tombstone — `ARCHIVED <date>, now at archive/<file>.md` — keep the
  final blob line (recomputed at the archive path) so the record stays
  verifiable, and drop it from the archive-candidates list and decision
  queue at the bottom.

Bulk drift check (prints every stale section; re-verify before editing):

```sh
python3 - <<'EOF'
import re, subprocess, pathlib
d = pathlib.Path("docs/plans")
txt = (d/"README.md").read_text()
for m in re.finditer(r"## \d+\. `([^`]+\.md)`\n- blob `([0-9a-f]{12})`", txt):
    f = d / m.group(1)
    if not f.exists():
        print("MISSING:", f); continue
    h = subprocess.run(["git","hash-object",str(f)],
                       capture_output=True, text=True).stdout[:12]
    if h != m.group(2):
        print("STALE:", m.group(1), m.group(2), "!=", h)
EOF
```

## 1. `additional-feedback-cues-exploration-plan.md`
- blob `aa03da26ffef` @ HEAD `1986a69` (2026-12-15 snapshot)
Live exploration/decision log. Implementation spun off to
`combat-cues-implementation-plan.md`.
- Step-0 matrix: combat axis DONE; level-end / player-death / pickup axis open.
- Open for ruling: **N1** poison silence (by design or oversight?), **N6**
  milestone cues, **N7** hazard idle ambiences, **N8** weapon-fire audio.
- N5 parked pending stable-slot HUD. Engine probes (§3) not all delivered.
- **Action:** rule or explicitly park N1/N6/N7/N8, then freeze as a log.

## 2. `ai-enemy-movement.md`
- blob `cd94f4dee848` @ HEAD `1986a69` (2026-12-15 snapshot)
Draft. Only Task 4 (AI_PATROL) landed 2026-11-27.
- Task 1 (behavior-tier table): not landed; ruled 2026-12-15 — `tileDefs`
  is owned by external tool **mcxz**, so tile `path=` wiring is done there
  (docs tier table + external content only, no engine work).
- Task 2 (wounded retreat): ruled 2026-12-15 — `FLEE` is runtime-assigned
  only (static Option A rejected); switch rides serialized `CActor::m_algo`
  (no wire change). Remaining open: the trigger (derivable condition vs
  new "touched" flag + `ENGINE_VERSION` bump) and the flee return-to-algo
  design (re-derive `def.path` per tick vs `m_prevAlgo` member + bump) —
  noted 2026-12-15, no action taken.
- Task 3 (ORBIT): blocked on ORBIT algo from the projectile plan (verified
  absent from `src/`).
- **Action:** pick the retreat trigger; decide whether to execute the draft.

## 3. `ai-projectile-trajectories.md`
- blob `b78c424b0571` @ HEAD `1986a69` (2026-12-15 snapshot)
Unexecuted draft — all four tasks unimplemented (verified none of
`m_prevPlayerPos`/`LEAD_MAX`, fan `count=`, `Path::ORBIT`, `m_bounces` exist
in `src/`). Each task stated independently shippable; Task 4 needs the
`ENGINE_VERSION`/`EXPECTED_VERSION` mirror procedure.
- **Action:** decide execute vs park.

## 4. `arachine-hurtbox-walkbox-plan.md`
- blob `da7af80df1cb` @ HEAD `1986a69` (2026-12-15 snapshot, §2 refresh)
Partially implemented: §1, §3, §4 in tree (2026-12-11); **§2 landed
2026-12-15** — D1 ruled, `MAX_HITBOX_PER_FRAME` 4 → 8, 9-box clamp
fixture, ctest 138/138 green. Remaining blockers:
- **§5** the payoff: atomic Arachine data rewrite in external
  `cs3-data-private` (bosses.ini + ARACHINE JSON) — blocked on maintainer
  confirmation. D3 text conflict to reconcile first: plan header says D3
  answered by the live ini (`walkbox 2, 2, 14, 10` → static mode), §6
  still lists it open.
- Verification: HW smoke of legs-in-wall repro; spec/compliance hash
  refresh unmarked.
- **Action:** confirm/schedule the external data change; reconcile D3.

## 5. `boss-hitbox-addendum.md`
- blob `2ca10df3b45a` @ HEAD `1986a69` (2026-12-15 snapshot)
Raw maintainer brief, no status tracking. Its demands (walkbox-only Arachine
with `hitbox 0,0,0,0`, anchor-box mirror flips, anchored `canMove`) were
realized via plan #4 and the maintainer ruling recorded there. Stale input
doc, not open work.
- **Action:** archive (substance folded into #4 / resolved bug docs).

## 6. `bullet-retire-followups-plan.md`
- blob `f5005d8d9152` @ HEAD `1986a69` (2026-12-15 snapshot)
Self-declared parked backlog: "nothing here is load-bearing until a driver
appears." No item struck.
- F1 per-skill `damage=` — has a blocking question (bullets carry no
  per-actor damage channel).
- F2 spec-mirror ini migration — open decide: port mirror harness vs freeze
  as legacy oracle.
- F3 flag mirror — "only build when a second consumer appears."
- F4 `docs/shared-surface.md` row for `bulletSpec_t`.
- **Action:** file's own rule is "archive when all resolved or rejected" —
  formally reject the dead ones.

## 7. `camera-movement-improvements-plan.md`
- blob `65f09c943972` @ HEAD `1986a69` (2026-12-15 snapshot)
Steps 1–3 landed 2026-11-30; Step 4 toggle landed but default-off; Step 5
deferred.
- Step 4 remainder: choosing the default, wiring a user/config switch, the
  recorder-faithfulness decision — "purely the playtest call."
- Step 5 deferred until Steps 1–4 tested in real play; 5b needs a hybrid
  camera design + test re-pin.
- Review items R-2…R-6 unchecked (`- [ ]`): HW single-writer check,
  recorder/demo inventory for camera-derived pixels, `m_config` plumbing,
  cross-compiler/format sweep, version-bump decision.
- **Action:** playtest call on Step 4 default; work the R-list.

## 8. `combat-cues-implementation-plan.md`
- blob `dd5e48278975` @ HEAD `1986a69` (2026-12-15 snapshot)
Tracks A, B shipped; Track V first slice (target-mark) shipped; boss voices
COMPLETE; 2026-12-13 requirement addendum landed and test-pinned. Explicit
"Remaining work (checked 2026-12-11)" section:
1. 10 proposed species attack rows — gated on maintainer ear
   (`g_monsterVoices` is confirmed-picks-only).
2. Arachine b4 hurt/death provisionally on harpy files; insect-scuttle swap
   welcome.
3–7. Track V bakes: meteor/lightning strike hitbox windows (8→26 / 6→18,
   maintainer eye-test gate), death-poof tiers, `status/poisoned` (unblocks
   suppressed `FX_POISON_AURA`), `nature/sprout-burst`, telegraph art.
8. Compliance open-item flips + SHA256 checkpoint — `2aa4948` checkpoint only
   covers through the Track V target-mark commit.
- Mob pain/hurt ids deferred (no incremental damage exists yet).
- **Action:** file's rule: "once 3–7 ship or are explicitly parked this plan
  is archive-eligible."

## 9. `coverage-round2-test-plan.md`
- blob `7f88b15273ca` @ HEAD `9fcce13` (2026-12-15 Phase G gen_coverage completion)
Phases A–E all landed with results (42.2% → 60.7% coverage).
- Phase F executed 2026-12-15: `t_sdl_smoke` suite (5 ctest entries,
  143/143 suite-wide green) covers parseConfig / window path / event
  dispatch + arbitration / paint / takeScreenshot under dummy drivers;
  `drawMenu` unreached (menu-dependent Engine paths). Delta measured by
  the 2026-12-15 coverage run: total 66.4% → 70.4%; `runtime.cpp`
  5.8% → 29.8%, `engine_hw.cpp` 0.0% → 5.1%. Four findings logged in the
  plan (setWorkspace slash drop, AssetMan directory read, EngineHW font
  throw without `data/`, GAMEPAD_REMOVED nullptr deref); authoring traps
  live in `docs/briefs/sdl-smoke-tests.md`.
- Phase G: all three items DONE — CI job (`.github/workflows/linux-tests.yml`,
  ctest on every push + dispatch), checklist hygiene (deferred-file reasons
  in `src-checklist.md`), and gen_coverage per-function output (top-40
  "Worst uncovered functions" table via `gcov -j` JSON — gcc 16's `-f`
  text carries no file attribution; traps in `docs/briefs/gcov-per-function.md`).
- Exit criteria: **all met 2026-12-15** (≥55%: 70.4% total; CI job;
  deferred-file reasons; module list; Phase F delta recorded).
- **Action:** none — archive decision only (move to `docs/plans/archive/`
  + in-place tombstone; pending maintainer sign-off).

## 10. `determinism_harness.md`
- blob `5630ae9aaba1` @ HEAD `1986a69` (2026-12-15 snapshot)
H1 LANDED 2026-12-03: `stepGamePlay(const uint8_t *joyState)` seam, `t_trace`
driver, golden committed (`tests/in/refs/trace_levels1_L12_tickhash.txt`
verified), test-the-test passed.
- **H2** open: one-time cross-revision audit — cherry-pick harness onto
  pre-epoch `1b2c829`, regenerate and diff tile-traces. No result recorded.
- **H3** open: `.rec`-driven scripted input ("later, small").
- **Action:** run the H2 audit — it was the plan's own check that the P0–P5
  exit bars held.

## 11. `dynamic-viewport-improvements-plan.md`
- blob `9fcd66b2e18a` @ HEAD `1986a69` (2026-12-15 snapshot)
Steps 1–4 all landed 2026-11-29; optional Step 5 deferred by maintainer
request (ponytail: no measured perf problem).
- Only residue is administrative: confirm compliance-hash refresh for
  `gamemixin.cpp`/`engine_sw.cpp`/`engine_hw.cpp`/`runtime.cpp`, then the
  file's own "move to archive when landed" step.
- **Action:** **archive candidate** after the hash check.

## 12. `environmental-feedback-cues-plan.md`
- blob `c7d10ffca9ef` @ HEAD `1986a69` (2026-12-15 snapshot)
IMPLEMENTED 2026-12-06/07 — all three phases and both sfx.png sheet passes
shipped. Decision log A1–G3 all closed; "Open questions: None outstanding."
- Single archival gate: "Archive this + both ledgers when the §6 playtest lap
  passes" — that lap (tracked in skip-notes) has open rows.
- Survivors tracked in skip-notes §4: crusher sound ruling, `drawKeys()`
  HUD-slot pulse, C1 pre-drop telegraph.
- **Action:** blocked on the shared playtest lap, not on this plan.

## 13. `exploration_plan.md`
- blob `ca290589f00b` @ HEAD `1986a69` (2026-12-15 snapshot)
P-1 through P5 all landed (git `014d83e` → `c168cbf`). Kept live deliberately
as the canonical rulings ledger ("the ledger above stays the canonical ruling
index").
- Residual open items: **Q1** FX clock retire-or-keep (gated P4, never marked
  ruled), **Q6** "Record home" — merged config schema vs per-kind configs;
  D10 turn sequencer deferred to a later plan; player state enumeration doc
  lists four open rulings.
- **Action:** rule/close Q1 + Q6, then freeze or archive as record.

## 14. `feedback-cues-asset-notes.md`
- blob `d47b264dd6cd` @ HEAD `1986a69` (2026-12-15 snapshot)
ASSET BACKLOG. fx side DONE; most sounds supplied/CC0-cleared.
- Outstanding assets: `SND_crusher_warn` and `SND_crusher_impact` — both
  candidates ruled wrong (crusher reversal is shake-only), no accepted
  replacement.
- Open ideas: `drawKeys()` HUD-slot pulse; gigapack "!" alert symbol trial
  for C1/F1 telegraph.
- **Action:** blocked on the crusher ruling; then archive.

## 15. `feedback-cues-skip-notes.md`
- blob `142d68802d1c` @ HEAD `1986a69` (2026-12-15 snapshot)
IMPLEMENTATION COMPLETE 2026-12-07 (15 cues confirmed 2026-12-07/08); HW/SW
parity CLOSED SHIPPED 2026-12-10. This ledger holds the whole feedback-cues
cluster (#12/#14/#15) open.
- §6 unchecked: crusher/boulder playtest row; phase-3 fire/chute/bell row;
  B2 cadence-retune playtest; **valgrind pass blocked on maintainer** (needs
  `glibc-debug` from debug repos); scripted replay-diff determinism check
  never run; manual dual-backend playtest remains with maintainer.
- §4 open design calls: crusher stroke-end sound, C1 pre-drop telegraph
  (build or close), boulder-slam shake (hook or close), `drawKeys()` pulse.
- §5 registered-but-unwired ids: `SOUND_CRUSHER_IMPACT`, `SOUND_WATER_TICK`
  (WEIRD_04/05 audition pending).
- **Action:** maintainer playtest lap + §4 rulings + `glibc-debug`.

## 16. `level-transition-fx-plan.md`
- blob `0703a264ac75` @ HEAD `1986a69` (2026-12-15 snapshot)
Implemented per its header (Steps 1–6; `t_screenfx` green; full ctest green
under default `transition=none`) — note body step-headings still say
"proposed" (stale).
- Pending: manual HW overlay smoke; valgrind pass; spec-compliance hash flips
  ("multi-screen dungeons" item stays open). SW renderer explicitly deferred
  to a follow-up plan (known asymmetry).
- **Action:** HW smoke + hashes, then **archive candidate**.

## 17. `no-weapon-attack-trio-plan.md`
- blob `162a82a70a5e` @ HEAD `1986a69` (2026-12-15 snapshot)
PROPOSED — awaiting maintainer verdict (v3, 2026-12-15). Nothing implemented;
no feature identifiers in `src/`.
- 9 open questions (verdicts on the three attacks, A→D phase ordering,
  CBoss-freeze ruling, freeze-window damage rule, trail-loop disposition,
  mirror/boss assignment, jar bundling, homing-bullet deflection, attr.txt
  spec fix).
- Phase A blocked even on art: no in-house mirror art; hunt results recorded,
  nothing ingested. Phase D design-only.
- **Action:** maintainer verdict.

## 18. `pressure-point-exploration-plan.md`
- blob `2a4740d5a606` @ HEAD `1986a69` (2026-12-15 snapshot)
Labeled EXPLORATION ONLY, but the decision log shows it effectively
implemented: PRESSURE_PAD per §3 with §5 leans as defaults, FLIP_FLOP
pairing, `is_reverse_origin` landed with `ENGINE_VERSION` 0x02010008.
- §5 rulings R1–R3 stand on *leans*, not explicit rulings ("Flip R1–R3 only
  by explicit ruling").
- §6 manual step unperformed: author one plate on a test level + playtest
  cadence/speed (trace goldens unmoved — nothing authored yet). §7 spin-off
  sketch open.
- **Action:** ratify R1–R3 + author a test plate; then archive.

## 19. `renderer_split_cdlgtest_notes.md`
- blob `ce088c2512f8` @ HEAD `1986a69` (2026-12-15 snapshot)
Implementation notes, pre-execution, for the sibling `cs3-map-edit` repo;
facts verified 2026-11-28.
- All remaining work (re-vendor, `.pro` edits, `dlgtest.h/.cpp` edits, §6 A/B
  pixel gate) belongs to the editor maintainer. Prerequisite (engine Steps
  1–5+7+8 merged) has since landed; the notes were never updated to say so.
- **Action:** status check with editor repo; possibly stale rather than open.

## 20. `renderer_split_plan.md`
- blob `781c7e708404` @ HEAD `1986a69` (2026-12-15 snapshot)
Active, largely landed: Steps 1–5, 7, 8 landed 2026-11-28/29, 112/112 ctest.
- Only **Step 6** remains — `CDlgTest` migration in `cs3-map-edit` plus the
  pixel-identity gate; "execution belongs to the editor maintainer."
  Step 6.8 (forwarder deletion) withdrawn, no longer gates.
- **Action:** external cross-repo step; engine side is done.

## 21. `round_up_scattered_settings.md`
- blob `896b080deecd` @ HEAD `1986a69` (2026-12-15 snapshot)
No formal status header; work done in substance — settings table populated
(24 IDs), "VERDICT 2026-12-13: all 12 transferred to the valstore, build
clean, ctest green."
- No checklist, no blockers; table doubles as a living valstore-ID registry.
- **Action:** **archive candidate** (or keep as living registry doc by
  ruling).

## 22. `screen-transition-effects-plan.md`
- blob `e6cb8a296121` @ HEAD `1986a69` (2026-12-15 snapshot)
SUPERSEDED by `level-transition-fx-plan.md` (maintainer ruling). All steps
still "proposed"; none executed under this plan — landing moved to the
successor.
- Zero active work owned here.
- **Action:** **archive now** — safe, the successor carries the tail work.

## 23. `special1-lunge-telegraph-plan.md`
- blob `a231434cf995` @ HEAD `1986a69` (2026-12-15 snapshot, M2 refresh)
Implementation COMPLETE: M1 shipped 2026-12-10; **M2 shipped 2026-12-15** —
S3 state guard in `handleBossHitboxContact` (SPECIAL1 contact lands only
from `Attack`) + §3.2 Chase-whiff case in the contact-gate `cases[]`;
ctest 138/138 green. Stale notes refreshed via a new plan §6 addendum
(YELLOW tell per 2026-12-13 addendum, serialized `m_bossLungeDue` since
boss-phases M2 `e7e39ef`, phase masks on both gates).
- Remaining: §4 recorder/HW smoke (playtest-gated) — tell visible before
  each lunge, ray sound on the strike, no damage without a tell.
- **Action:** HW smoke, then **archive candidate**.

## 24. `steam_shim_followup.md`
- blob `e174685f9e7a` @ HEAD `1986a69` (2026-12-15 snapshot)
Post-bridge followup; Linux path verified live, Wine expected-fail.
- P0: needs a physical Windows box with Steam (cannot be done in-repo).
- P1: official AppID + Steamworks backend config, blocked externally.
  Stale checkbox: "commit the change set" is done — `external/steam_shim/`
  tracked in `7c63e4a`.
- P2: engine consumers (achievements/cloud/rich presence/`run_callbacks`)
  deliberately deferred — verified zero references in `src/`.
- P3: CI job not added — `steam-linux.yml` has no `steam_shim` job. P4
  speculative.
- **Action:** check off P1.1; the rest is hardware/account-blocked.

## 25. `telegraph-art-task.md`
- blob `d87f9eed1f9b` @ HEAD `1986a69` (2026-12-15 snapshot)
Art task deferred at step 6 of fx-boss-skills §5; 2026-12-10 update notes
pvfx `status/target-mark` as candidate replacement.
- Verified undone: all six `telegraphFx` rows in `src/bossdata.cpp` still
  `-1` (L1328–1404); placeholder red-tint path active.
- Needs: ground-marker art authoring + `FX_*` registration + `g_fxData` row +
  per-row `telegraphFx`, plus a decision on reusing `FX_TARGET_MARK` (exists,
  wired in both renderers).
- **Action:** asset creation + reuse decision.

## 26. `test-coverage-todo.md`
- blob `ca5148ea9dfb` @ HEAD `9fcce13` (2026-12-15 Tier 7 completion)
**Tiers 1–7 all complete (2026-12-15).** Tier 6: `t_sdl_smoke` (5 entries —
dummy drivers, skip guards; findings in coverage plan §Phase F, recipe in
`docs/briefs/sdl-smoke-tests.md`; delta measured in #9). Tier 7: CI job
(`linux-tests.yml`) + gen_coverage per-function output (top-40 worst-
functions table in `src-coverage.md`; traps in
`docs/briefs/gcov-per-function.md`). State of play tracked in
`../compliance/src-checklist.md` (86/124 verified).
- Shares the same gate as #9 (same work seen from two docs).
- **Action:** none — archive, or migrate to a live tracking doc in
  compliance (maintainer's call).

## 27. `traps-ini-plan.md`
- blob `4cb5eebcd3ca` @ HEAD `1986a69` (2026-12-15 snapshot)
PROPOSED (v8, 2026-11-26), maintainer rulings encoded, 3-phase rollout.
- Verified zero implementation: no `src/trap.{h,cpp}`, no `trapdata`, no
  `ATTR_TRAPSPAWN`, no `traps.ini`, no `tests/unit/t_trap*.cpp`, no
  `docs/spec/traps/`.
- **Action:** go/no-go decision.

## Decision queue (everything blocked on maintainer)

1. ~~Arachine **D1**~~ ruled + landed 2026-12-15 (cap 8). Residue: D3
   text conflict in #4 (header: answered by live ini static mode; §6:
   open) — reconcile before the §5 data rewrite.
2. Arachine §5 atomic external data change confirmation — gates #4 payoff.
3. Wounded-retreat trigger (derivable condition vs new touched-flag +
   version bump) and flee return-to-algo design (re-derive `def.path`
   per tick vs `m_prevAlgo` member + bump) — dynamic-only ruled
   2026-12-15; gates #2 Task 2.
4. N1 poison silence + N6/N7/N8 cue scope — gates #1 freeze.
5. No-weapon trio verdict (9 questions) — gates #17 entirely.
6. Pressure-point R1–R3 ratification — gates #18 archive.
7. Camera Step 4 default (playtest) + recorder-faithfulness — gates #7.
8. Combat-cues species voice picks + Track V eye-tests — gates #8.
9. Crusher sound ruling + §4 feedback-cues design calls; `glibc-debug`
   install for the valgrind pass — gates #12/#14/#15 cluster.
10. traps-ini go/no-go — gates #27.
11. FX_TARGET_MARK reuse vs new telegraph art — gates #25.
12. exploration_plan Q1 (FX clock) + Q6 (config schema) — gates #13 freeze.

## Immediate archive candidates (no pending mandatory work)

- `boss-hitbox-addendum.md` — superseded input doc (#5).
- `screen-transition-effects-plan.md` — superseded stub (#22).
- `dynamic-viewport-improvements-plan.md` — all mandatory steps landed (#11);
  confirm compliance hashes first.
- `round_up_scattered_settings.md` — verdict logged, nothing open (#21);
  keep only if ruled a living registry doc.
- `level-transition-fx-plan.md` (#16) — after the manual HW smoke.
- `feedback-cues-*` + `environmental-feedback-cues-plan.md` (#12/#14/#15) —
  as a cluster, after the shared §6 playtest lap.
