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
        f = d / "archive" / m.group(1)  # tombstoned sections live at the archive path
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
- blob `3d438b418e85` @ HEAD `db6e2fd` (2026-12-16: staging ruling
  recorded — two-algo machinery landed unlinked)
Draft. Only Task 4 (AI_PATROL) landed 2026-11-27.
- Task 1 (behavior-tier table): not landed; ruled 2026-12-15 — `tileDefs`
  is owned by external tool **mcxz**, so tile `path=` wiring is done there
  (docs tier table + external content only, no engine work).
- Task 2 (wounded retreat): ruled 2026-12-15 — `FLEE` is runtime-assigned
  only (static Option A rejected); switch rides serialized `CActor::m_algo`.
  Return-to-algo ruled 2026-12-16 — **`m_mainAlgo` member + version
  bump** (two-algo model valid only when a runtime-new algo like `FLEE`
  is needed; per-tick re-derive rejected). Staged 2026-12-16: FLEE-as-use
  is hypothetical — machinery **landed unlinked** (member + wire +
  `0x0201000b` bump + `test_main_algo_wire` pin); hook/seeding/restore
  await a trigger ruling + real content need. Remaining open: the trigger
  (derivable condition vs new "touched" flag — the latter another wire
  change).
- Task 3 (ORBIT): blocked on ORBIT algo from the projectile plan (verified
  absent from `src/`).
- **Action:** pick the retreat trigger; decide when to link the hook
  (machinery landed unlinked 2026-12-16).

## 3. `ai-projectile-trajectories.md`
- blob `b78c424b0571` @ HEAD `1986a69` (2026-12-15 snapshot)
Unexecuted draft — all four tasks unimplemented (verified none of
`m_prevPlayerPos`/`LEAD_MAX`, fan `count=`, `Path::ORBIT`, `m_bounces` exist
in `src/`). Each task stated independently shippable; Task 4 needs the
`ENGINE_VERSION`/`EXPECTED_VERSION` mirror procedure.
- **Action:** decide execute vs park.

## 4. `arachine-hurtbox-walkbox-plan.md`
- blob `4d32b12208ac` @ HEAD `172bc43` (2026-12-16 snapshot, re-hash
  after b0dc8f6 frameWalkBox note)
Partially implemented: §1, §3, §4 in tree (2026-12-11); **§2 landed
2026-12-15** — D1 ruled, `MAX_HITBOX_PER_FRAME` 4 → 8, 9-box clamp
fixture, ctest 138/138 green. **D3 text conflict reconciled
2026-12-15:** §6 D3 marked answered — `static` (live ini
`walkbox 2, 2, 14, 10`, per the plan header); §5's stale
`custom`/`combined`/`normal` recommendations superseded. Remaining
blockers:
- **§5** the payoff: atomic Arachine data rewrite in external
  `cs3-data-private` (bosses.ini + ARACHINE JSON) — blocked on maintainer
  confirmation.
- Verification: HW smoke of legs-in-wall repro; spec/compliance hash
  refresh unmarked.
- **Action:** confirm/schedule the external data change.

## 5. `boss-hitbox-addendum.md`
- blob `2ca10df3b45a` @ HEAD `1986a69` (2026-12-15 snapshot)
ARCHIVED 2026-12-15, now at archive/boss-hitbox-addendum.md — raw maintainer
brief; substance folded into #4 + the resolved walkbox-anchor bug doc before
the move.

## 6. `bullet-retire-followups-plan.md`
- blob `dd10cb38b628` @ HEAD `172bc43` (2026-12-16 snapshot, final)
ARCHIVED 2026-12-16, now at archive/bullet-retire-followups-plan.md — all
items resolved: F1 parked (premise wrong), F2 ignored (out of scope), F3
ruled + landed (flag ≡ slot lunge gate), F4 shared-surface row added.

## 7. `camera-movement-improvements-plan.md`
- blob `a0e9669b3bb0` @ HEAD `b3b9706` (2026-12-23 snapshot, R-list
  verification + cite refresh)
Steps 1–3 landed 2026-11-30; Step 4 toggle landed but default-off; Step 5
deferred.
- Step 4 remainder: choosing the default, wiring a user/config switch, the
  recorder-faithfulness decision — "purely the playtest call." R-6 verified
  2026-12-23: the toggle is a non-serialized static bool — **no
  `ENGINE_VERSION` bump needed even on default-enable** (camera state is
  not saved; recorder stores input bytes).
- Step 5 deferred until Steps 1–4 tested in real play; 5b needs a hybrid
  camera design + test re-pin. R-4 verified 2026-12-23: `m_config` is a
  `CRuntime` member, invisible to base `CGameMixin` — the config key is a
  public setter pushed from runtime (precedent `runtime.cpp:1994`), not
  plumbing.
- R-list verified 2026-12-23: R-2 (HW reads the snapshot, mixin single
  writer, no clamp in `calcViewGeometry`), R-3 (recorder/demos inventory
  **empty** — `tests/scripts/*.ql` never existed; no suite asserts
  camera-derived pixels after replay), R-4, R-6 checked in the plan;
  **R-5 (cross-compiler/format sweep) stays unchecked** — needs cross
  builds. Header cites refreshed (`engine.cpp:714`, `gamemixin.cpp:250`
  /`:101`/`:439-441`, `:1022`).
- **Action:** playtest call on Step 4 default; R-5 sweep.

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
ARCHIVED 2026-12-15, now at archive/coverage-round2-test-plan.md — all exit
criteria met (total 70.4%; CI job; Phase F delta recorded; gen_coverage landed).

## 10. `determinism_harness.md`
- blob `ef4550d0a3e8` @ HEAD `977e2c3` (2026-12-15 snapshot)
H1 LANDED 2026-12-03: `stepGamePlay(const uint8_t *joyState)` seam, `t_trace`
driver, golden committed (`tests/in/refs/trace_levels1_L12_tickhash.txt`
verified), test-the-test passed.
- **H2** CLOSED 2026-12-15: cross-revision audit executed — `1b2c829`
  (hand-backported seam) vs `97d5a39` (native harness); both built green
  on the current toolchain. Tile-traces **byte-identical** (28,560 lines /
  840 ticks, sha256 `1062a3b5…` both sides) → P0–P5 exit bars held, no
  findings. Method + baseline refinements in plan §4.1.
- **H3** open: `.rec`-driven scripted input ("later, small").
- **Action:** none in-repo for H2 (done); H3 stays "later, small".

## 11. `dynamic-viewport-improvements-plan.md`
- blob `9fcd66b2e18a` @ HEAD `1986a69` (2026-12-15 snapshot)
ARCHIVED 2026-12-15, now at archive/dynamic-viewport-improvements-plan.md —
Steps 1–4 landed 2026-11-29 (Step 5 deferred by maintainer); the hash check
passed first (checklist hashes for gamemixin/engine_sw/engine_hw/runtime all
match current src).

## 12. `environmental-feedback-cues-plan.md`
- blob `c7d10ffca9ef` @ HEAD `1986a69` (2026-12-15 snapshot)
IMPLEMENTED 2026-12-06/07 — all three phases and both sfx.png sheet passes
shipped. Decision log A1–G3 all closed; "Open questions: None outstanding."
- Single archival gate: "Archive this + both ledgers when the §6 playtest lap
  passes" — that lap (tracked in skip-notes) has open rows.
- Survivors tracked in skip-notes §4: `drawKeys()` HUD-slot pulse,
  C1 pre-drop telegraph. Crusher impact sound resolved 2026-12-16
  (deferred → fresh search → maintainer audition picked SFXMint
  `rock-break-07`; wired same day, ctest 144/144).
- **Action:** blocked on the shared playtest lap, not on this plan.

## 13. `exploration_plan.md`
- blob `93f1993739cc` @ HEAD `ea9854c` (2026-12-15 snapshot, link fixes)
**DEPRECATED 2026-12-15 (maintainer ruling)** — banner at file top.
Rationale (maintainer): findings F1–F8 remain valid; some explored goals
were implemented in other plans (renderer split, player-state enumeration),
others are not a priority at the moment.
P-1 through P5 all landed (git `014d83e` → `c168cbf`); kept in-repo as the
historical record (findings F1–F8, rulings ledger, phase design record),
superseding the prior "kept live deliberately as the canonical rulings
ledger" status.
- Residual **Q1** (FX clock; gated P4 — landed) and **Q6** (record home;
  gated P5 — landed) die with the deprecation; re-raise as a fresh finding
  if residue ever matters. The player-state enumeration's four open rulings
  live in `identity_reconciliation_p5_player_states.md` and are unaffected.
- **Action:** none — deprecated. File staged into git (resolves the
  untracked-yet-blob-tracked mismatch).

## 14. `feedback-cues-asset-notes.md`
- blob `46076e0a0df7` @ HEAD `fbaf64a` (2026-12-16 snapshot, crusher impact supplied + wired)
ASSET BACKLOG. fx side DONE; most sounds supplied/CC0-cleared.
- Outstanding assets: `SND_crusher_warn` only — candidate ruled wrong,
  telegraph stays a deferred design call (skip-notes §4).
  **Crusher impact SUPPLIED + WIRED 2026-12-16:** fresh search ran the
  day of the deferral; maintainer's audition picked SFXMint
  `rock-break-07` from their own CC0 collection; ritual executed
  (trim/mono/peak-normalize into `data/sounds/`, cfg line swap, call
  uncommented, ASSET_LICENSES entry), build + ctest 144/144.
- Open ideas: `drawKeys()` HUD-slot pulse; gigapack "!" alert symbol trial
  for C1/F1 telegraph.
- **Action:** blocked on the shared playtest lap (crusher audition
  resolved 2026-12-16); then archive.

## 15. `feedback-cues-skip-notes.md`
- blob `0ea5dfffbefb` @ HEAD `28f337b` (2026-12-18 snapshot; blob line
  refreshed 2026-12-23 — body already described the mute, the pin lagged)
IMPLEMENTATION COMPLETE 2026-12-07 (15 cues confirmed 2026-12-07/08); HW/SW
parity CLOSED SHIPPED 2026-12-10. This ledger holds the whole feedback-cues
cluster (#12/#14/#15) open.
- §6 unchecked: crusher/boulder playtest row; phase-3 fire/chute/bell row;
  B2 cadence-retune playtest; **valgrind pass blocked on maintainer** (needs
  `glibc-debug` from debug repos); scripted replay-diff determinism check
  never run; manual dual-backend playtest remains with maintainer.
- §4 open design calls: C1 pre-drop telegraph (build or close),
  boulder-slam shake (hook or close), `drawKeys()` pulse. Crusher
  stroke-end sound supplied + wired 2026-12-16, **muted again
  2026-12-18** on playtest feedback (reversal knock reads
  distracting; shake stays, full arc in §4).
- §5 registered-but-unwired ids: `SOUND_WATER_TICK` (WEIRD_04/05
  audition pending). `SOUND_CRUSHER_IMPACT` muted 2026-12-18
  (append-only history kept in §5).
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
- blob `822685c8d67a` @ HEAD `cde6adb` (2026-12-16 snapshot, weight-class ruling)
Labeled EXPLORATION ONLY, but the decision log shows it effectively
implemented: PRESSURE_PAD per §3, FLIP_FLOP pairing, `is_reverse_origin`
landed with `ENGINE_VERSION` 0x02010008; status header corrected 2026-12-16.
- §5 **ruled 2026-12-16**: R1 flipped — pads answer to all CActors with the
  sole exception of bullets (`spriteAt` skips `isBulletType`; pinned in
  `test_animator_pressure_pad`); R4 ratified (uniform occupancy); R2/R3
  defaults stand. No wire change, goldens unmoved.
- §6 manual step unperformed: author one plate on a test level + playtest
  cadence/speed (trace goldens unmoved — nothing authored yet);
  author/defer/waive pending. §7 spin-off sketch open.
- **Action:** author (or waive) the test plate; then archive.

## 19. `renderer_split_cdlgtest_notes.md`
- blob `b11256eb936d` @ HEAD `ea9854c` (2026-12-15 snapshot, link fix)
Implementation notes, pre-execution, for the sibling `cs3-map-edit` repo;
facts verified 2026-11-28. **Confirmed stale 2026-12-15** (direct scan
of the editor repo): the work they describe landed — `CDlgTest`
migration committed 2026-12-08, re-vendor synced + `.pro` dropped
2026-12-15. Kept as historical reference for the Qt-hostable entry
points `EngineSW` grew for the editor.
- **Action:** none — residue lives in #20.

## 20. `renderer_split_plan.md`
- blob `0f7e80ad7c8e` @ HEAD `ea9854c` (2026-12-15 snapshot, residue-cleared scan)
ARCHIVED 2026-12-15, now at archive/renderer_split_plan.md — Steps 1–5/7/8
+ Step 6 (editor-side, `2e4fce6`) landed; residue cleared same day: dead
`dlgtest.cpp:48` comment + `statedata copy.h`/`anniedata.h` deleted,
`ISound.h` kept (old "stale" claim wrong — live both sides), `sn_sdl.*`
kept editor-side (mirrors engine-built `implementers_lib`), A/B pixel gate
waived (D27 acceptance ⇒ pixel-identity never achievable). Editor build
green post-deletion; `recorder.cpp` vendor sync done, editor commit pending.

## 21. `round_up_scattered_settings.md`
- blob `896b080deecd` @ HEAD `1986a69` (2026-12-15 snapshot)
ARCHIVED 2026-12-15, now at archive/round_up_scattered_settings.md — verdict
2026-12-13 logged, nothing open; the "living registry" keep-option never got
its ruling — `git mv` back if the registry role is re-ruled.

## 22. `screen-transition-effects-plan.md`
- blob `1331c9832e9a` @ HEAD `1986a69` (2026-12-15 snapshot, link fixes)
ARCHIVED 2026-12-15, now at archive/screen-transition-effects-plan.md —
superseded stub (maintainer ruling); successor #16 carries the tail work
(HW overlay smoke, engine_sw deferral).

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
- blob `39ba91756395` @ HEAD `1986a69` (2026-12-15 snapshot, P1.1 check-off)
Post-bridge followup; Linux path verified live, Wine expected-fail.
- P0: needs a physical Windows box with Steam (cannot be done in-repo).
- P1: official AppID + Steamworks backend config, blocked externally.
  P1.1 checked off 2026-12-15 — `7c63e4a` verified file-by-file (shim +
  build glue + docs all tracked).
- P2: engine consumers (achievements/cloud/rich presence/`run_callbacks`)
  deliberately deferred — verified zero references in `src/`.
- P3: CI job not added — `steam-linux.yml` has no `steam_shim` job. P4
  speculative.
- **Action:** none in-repo — P1.2/P1.3 need the official AppID; P0 needs
  hardware.

## 25. `telegraph-art-task.md`
- blob `434e737c4429` @ HEAD `b3b9706` (2026-12-23 snapshot, verification
  pass — Track V marker is the live visual)
Art task deferred at step 6 of fx-boss-skills §5; 2026-12-10 update notes
pvfx `status/target-mark` as candidate replacement.
- **Verified 2026-12-23: the candidate is the live visual.** Track V
  (`8878794`) baked `FX_TARGET_MARK` into `sfx.png` and the hint path
  (`CGame::getFxToDraw`) blits it in both renderers — all six RED
  `telegraphFx = -1` rows (`bossdata.cpp:1345-1421`, not the stale
  L1328-1404 range) already pulse the 68px marker; the 25% tint is
  fallback-only for pre-bake sheets. Plan steps 1-3 (art authoring,
  registration, `g_fxData` row) are satisfied by reuse.
- Per-row `telegraphFx` wiring would **stack two markers** (spawned +
  hint-path); new art costs an `Fx` enum-id shift → serialized
  `m_fx`/`m_pendingFx` → `ENGINE_VERSION` bump + trace-golden regen +
  renderer rework (baseids hardcoded) + anti-stacking gate.
- **Action:** maintainer eye-test — is the 68px pulse acceptable on 16px
  tiles? Reuse → close with doc fixes; new art → pay the bump/rework
  cost.

## 26. `test-coverage-todo.md`
- blob `3b4cbb91cb05` @ HEAD `9fcce13` (2026-12-15 Tier 7 completion)
ARCHIVED 2026-12-15, now at archive/test-coverage-todo.md — Tiers 1–7 all
complete; live state tracking belongs to the compliance docs (#9 shares this move).

## 27. `traps-ini-plan.md`
- blob `7dcc964914d7` @ HEAD `74c5e47` (2026-12-16 snapshot, v11
  monster vitals + Q1 CPath caveat + §8 CEntity rejection)
Reopened 2026-12-16: scope enlarged traps → **hostiles** — a family
covering bullet | trap | monster kinds (`kind` key in `hostiles.ini`),
one ini/sheet/class; all geometry integer half-tiles (multiples of
8 px, `TILE_SIZE=16`), motion in half-tile increments (`CBoss::move`
pattern). v10: `type` widened to `uint16_t`, ID space split by
residency — map residents `0x80-0xff` (pinned band `0xd8-0xdf`,
ruling 7), non-residents `>= 0x100` (runtime-only, collision-free
with the `uint8_t` map attr by construction); every live hostile
serialized with the savegame (wire record 17 bytes, type u16,
`MIN_HOSTILE_RECORD` + version bump). v11: monster-kind vitals
ruled (ruling 15) — `hp`/`score` keys (monster-kind only),
`sustainDamage` mirroring `CBoss`, damage through the existing
`burnTile`/`blastRadius` pathways, `addPoints` payout on death;
wire record 19 bytes (hp u16).
v8's projectile deferral superseded; firing mechanism, monster
brain and occupancy stay open (plan §7 Q1–Q3).
Filename keeps its traps-ini heritage.
- Re-verified zero implementation 2026-12-16: no `src/hostile*`, no
  `src/trap*`, no `ATTR_HOSTILE`/`ATTR_TRAPSPAWN`, no `hostiles.ini`,
  no `tests/unit/t_hostile*`, no `docs/spec/hostiles/`.
- **Action:** go/no-go on v11 scope. Phases 1–2 (loader + trap kind)
  are unblocked; phases 3–4 await the Q1/Q2 rulings (phase 4's
  vitals are ruled and ship regardless).

## 28. `draw-order-plan.md`
- blob `c1e2dc765a33` @ HEAD `b3b9706` (2026-12-23 snapshot, cite refresh;
  splintered off the hostiles-fold discussion as its own plan
  2026-12-18)
Splintered 2026-12-18 by maintainer ruling: entity draw order / depth is
its own plan. **RULED (design) — implementation future.** No depth
sorting exists today (zero sort calls in `src/`, re-grepped 2026-12-23;
Z is pure call order — `drawViewPortDynamic` `engine_hw.cpp:1014`, player
discrete slot :1068-1085, boss pass `drawBossses` :1141/def :1360 last).
Ruled draw order when depth ships: floor tiles first → other tiles,
actors, player → **boss + hostile sorted by incremental absolute higher
bound Y (`y + height`)**, bottom-edge painter's key. Pixel draw positions
(`pxDrawX/pxDrawY`) already exist as the common space bridging tile-space
`CActor` (×16) and granule-space `CEntity` family (×8) — the family does
not exist in `src/` yet (`CBoss`/`CActor` derive straight from `ISprite`;
the fold is future). Next consideration: composite structures (arch,
statues, 2+ tiles).
- Re-verified 2026-12-23: every current-code claim holds; plan cites
  refreshed (+47 `engine_hw.cpp` / +2 `engine_sw.cpp`, entirely from
  `f4ac6fc`).
- **Action:** none blocking — future plan. Its §2 constraints (uniform
  `CEntity` draw positions, `gatherActors` sort seam, common pixel-Y
  key) apply to the CEntity-fold implementation now. When depth work
  starts: rule composite-structure participation + actor/player sort.

## 29. `new_feature_bomb.md`
- blob `8c56863cfd78` @ HEAD `b6e4749` (2026-12-23 blob recompute at the
  archive path; post-archive addenda — chain-arm fuse cue `1babfa6`,
  R16 respawn-gate ruling `b6e4749` — recorded in the file 2026-12-22)
ARCHIVED 2026-12-21, now at archive/new_feature_bomb.md — all phases
landed: engine 1-5 implemented + verified (151/151 ctest), Phase 6
content in data/levels.mapz map 32 (maintainer; read-only byte scan
confirmed, CI mapzutil authoritative).

## 30. `egg-wake-tell-plan.md`
- blob `7fc62680903f` @ HEAD `b139539` (2026-12-24 blob recompute at
  the archive path; pre-archive snapshot `54c8950e3340` @ `2cc6239`)
ARCHIVED 2026-12-24, now at archive/egg-wake-tell-plan.md — landed
per maintainer ruling (M2 row #1 egg half): TELEGRAPH_YELLOW
Stellar-Blade tell on the egg tile at the wake edge, 6 ticks (1/4 s),
once per egg (re-arm clause moot — the wake edge consumes the wait
attr). One call site in `game_ai.cpp`'s wake block + file-local
`EGG_WAKE_TELL_TICKS`; zero renderer diff, no serialized state, no
ENGINE_VERSION. Pins in `t_game_ai::testEggWakeTell` (far / wake /
no-repeat / egg-only-control), mutation-checked (duration 6→5 red,
call deleted red). Build clean, ctest 155/155, `t_trace` goldens
neutral, compliance regen post-test. Row #1's monster aggro-tell
half remains unruled.

## 31. `new_powerup.md`
- blob `32914e19f05f` (2026-12-26 worktree snapshot on top of
  `e8629d7`; hash refreshed after the piles-proposal grounding was
  recorded — maintainer draft text uncommitted in the same worktree)
RULED 2026-12-24; Q2 REVISED 2026-12-25 (reward-card trading) —
design-only elaboration of the draft power-up/currency brief (currency
candidates, tiered %-heal, mob HP, bonuses, perk trading, VFX/UI asset
hunt). Nothing implemented; no code written, per the brief.
- All seven questions ruled by the maintainer 2026-12-24 and recorded
  in-file ("questions & rulings"): Q1 wallet + per-category tallies
  (diamonds/fruit excluded); Q2 map-report shop — revised 2026-12-25:
  reward-card system (tier-gated hand dealt between maps in the
  post-reveal slot, pick one or wait, gradation unlocks better/dearer
  perks; no new mode/tile/mcxz dep; follow-ups Q8 wait-semantics + Q9
  gating metric pending); Q3 %-heal keyed to
  TILES ids via an engine-side id→tier table (supersedes the flag-bit
  option A); Q4 defer mob HP to ruling 15, death-poof tiers only; Q5 all
  four bonus ideas mini-planned; Q6 free-first assets; Q7 max-HP-up split
  into its own plan.
- Grounded in `src/` 2026-12-24: currency tiles exist (flowers 0x4f/0x50,
  chest 0x35, diamond 0x5c, orb 0x5e, fruit `FLAG_FRUIT` ×7); healing is
  flat `TileDef.health` (int8_t cap 127 — no % mechanic); mobs one-hit
  (`burnTile`/`blastRadius` kill branches); mushroom/boat/shield/bomb
  bonuses exist; max-HP-up, currency counters and shop/perk trading do
  not (zero shop hits in `src/`). Diamond + fruit flagged
  load-bearing (closure logic / sugar rush) — excluded from the wallet.
- Mob-HP section adopts traps-ini v11 ruling 15 wholesale (#27) — no
  duplication; only the currency payout on death is new here.
- Asset hunt recorded in-file 2026-12-24 (CC0/PD + free itch packs,
  paid Gridwright/CraftPix links + licence terms); local-first per
  `docs/briefs/vfx_sources.md`; ingestion ritual per
  `docs/ASSET_LICENSES.md` (crusher precedent).
- Gamedev-market sweep recorded in-file 2026-12-25 (Q2-revision
  follow-up): card-frame candidates (Ivalpe free sample — licence to
  verify before ingestion; IndigoLay $4.99 paid fallback), free currency /
  perk icon packs (GDM Ellielza pack, OGA CC0 32×32), three free heal-VFX
  sources (MIT / open-source); Q6 free-first stands.
- "Changes from draft" table appended 2026-12-24 — the draft was never
  committed, so that table is the only baseline for the delta.
- **Piles proposal received 2026-12-26 (maintainer draft, in-file §
  bonuses):** 3 persistent randomly-generated card piles, per-pile
  starting cost, cost escalation per pick, rarity-weighted bonuses +
  5 new candidates (arcane of second chance, alchemy, shield,
  antidote, warm heart). Grounded + reconciled in-file ("Piles
  proposal — grounding & reconciliation", cites verified 2026-12-26):
  all 5 candidates are per-run stat flags/modifiers on existing
  systems (no tiles/mcxz/renderer); arcane overlaps Q5 second-wind;
  piles imply serialized in-run state (escalation only observable
  across deals) → Phase 1 tolerance/bump rule; Q8 structurally
  answered (sticky per-pile), Q9 interaction open → **Q10 raised**.
- **Action:** Q8/Q9/**Q10** rulings (Q10 = piles-vs-hand deal model,
  sub-decisions: escalation curve + rarity weights → valstore,
  second-wind merge, alchemy knob); phase go-ahead (phases 1–5);
  draft the four bonus mini-plans (Q5) + the max-HP-up plan (Q7).

## 32. `professional-ui-ux-plan.md`
- blob `21211ce648b8` (2026-12-26 worktree snapshot on top of
  `e8629d7`; re-hashed after the Q7 no-direct-attack clarification —
  maintainer: player never lands kicks/punches, damage is environmental
  only)
IN PROGRESS — Q1-Q6 ruled 2026-12-25; **P1 LANDED same day**: theme.h
HUD stat tokens (F12), sugar cubes + `Lvl` hidden at zero (Q2; R1
placement stands), bomb dim-at-0 / bright-on-gain (F4); mirrored
HW+SW; `t_gamemixin` gained the `bombMeter_` harness + Q2/F4 pixel
asserts. **P2 LANDED same day**: "CLICK TO START" + `>>3` blink +
Space parity in `doInput()` (digest §3; relabel dropped per ruling
2026-12-25); caret blink
(HW-only — SW `drawMenu` is a stub); trait line + controls footer
(Q1, display-only — the §5 wiring sketch is deferred, flagged);
F4 → `MENUID_GAMEMENU` via the Esc path (Q4; pause draw branches kept
per never-remove); prompt panels in both renderers (F8,
`PANEL_COLOR_FILL` + `Engine::drawPanel()`); "LEVEL SELECT: %.2d"
(Q6). Patterns written up in `../briefs/ui-chrome-patterns.md`.
Re-verified: full ctest 154/155 — the sole red suite `test_game_ai`
(bomb pickup) fails identically on clean HEAD; pre-existing,
unrelated, untouched. Q3 recorded as "do NOT touch font logic"
(interpretation flagged; one-line flip stays available). Stale
`data/text/help.txt:17` "F4 Pause Game" flagged (data/ leave-alone).
**P3-A LANDED 2026-12-25 (`30d9333`):** pickup pops — `POP_FX = 6`
GAIN-color countdown on the shimmer edges (no scale pop: fixed-width
packing), `drawGameStatus` state machine HW+SW, fields in **both**
`visualStates_t` structs; `t_gamemixin` arm/hold/decay asserts.
**Start-prompt ruling:** maintainer 2026-12-25 keeps "CLICK TO START"
(digest §3 relabel dropped; the `t_engine` golden realigned to the
14-glyph label). Re-verified: ctest 154/155 (sole red `test_game_ai`,
pre-existing).
**P3-B LANDED 2026-12-25 (`33af052`):** damage vignette (Q8) —
`drawHurtVignette()` both renderers: 2 px red border frame, blend
`stage * 40 / 255` (Faz 40 → Inv 80 → Flash 120) on the existing
`S_PLAYER_HURT` decay (~375 ms), sides inset so corners blend once,
called after the low-health breath; zero new state; `t_gamemixin`
exact-pixel asserts.
**Tint-hue fix (landed bundled with P3-B in `33af052`):** the SW
`blendTint` call sites carried ARGB-convention hex (breath/door-deny
"red", telegraph "yellow") on `0xAABBGGRR` pixels — corrected to
ABGR, helper locals renamed `bb/gg/rr`, blend asserts re-computed
(`../bugs/resolved/sw-tint-hue-abgr-2026-12-25.md`).
**P3-C LANDED 2026-12-25 (committed `e8629d7`):** boss-bar
phase-break flash (F10) — gauge outline blinks yellow/white on a
combat-phase rise: `bossPhase[]`/`bossPhaseFx[]` per boss-list index
(`BOSS_FX_MAX = 8` cap) in **both** `visualStates_t` structs,
`PHASE_FX = 7` sugarFx-style countdown, edge-detect + decay pre-pass
atop `drawBossses` in both renderers (gated/hidden bosses still
snapshot; the 0 not-seen sentinel keeps first sight silent). Shipped
data arms Mr. Demon (50%) + Beholder (50%/25%) — live, not dormant.
`t_gamemixin` synthesized two-threshold boss pixel asserts.
Re-verified: ctest 154/155 (sole red `test_game_ai`, pre-existing).
**Fact-check 2026-12-26 (maintainer correction):** display numbers
are `level() + 1` (`engine.cpp:255`), so displayed LEVEL 13 =
internal index 12. Shipped `data/levels.mapz` (32 levels) spawns
bosses at indices 3/6/12/25/27/28 — Mr. Demon, Ghost ×2, Harpy,
**Beholder at index 12** (the P3-C flash target), Arachine; the
trace fixture `tests/in/levels1.mapz` (15 levels) is a different
file with **0 bosses at any level**, so Q7's golden-invisibility
trap is fixture-wide, not level-specific. Plan §6/§8 wording
corrected; facts written up as brief recipe #10
(`../briefs/ui-chrome-patterns.md`).
- **Action:** A (`30d9333`) + B/tint-hue (`33af052`) + C (`e8629d7`)
  committed; Q7 hit-stop on hold. Uncommitted: the 2026-12-26
  fact-check rewording (plan §6/§8 + this section + brief recipe #10)
  — docs-only; suggested commit
  `docs(ui): fact-check boss-level claims — display = index+1, trace
  fixture has no bosses`.

## 33. `next_level_modifier.md`
- blob `26c4667452d5` @ HEAD `5415c6f` (2026-12-26 snapshot, final)
ARCHIVED 2026-12-26, now at archive/next_level_modifier.md — implemented
the same day: `levelIndexForUUID()` + uuid branch in `nextLevel()`
(`src/game.cpp`), `NEXT_LEVEL_UUID`/`CHUTE_LEVEL_UUID` DEF rows, and
`testNextLevelUUID` (7 cases pinning D1–D4 defaults) in t_game; full ctest
155/155 green. Incidental fix rode along: `CActor::canMove` re-admits
TYPE_BOMB ground cells — 63045f8's retype had silently dropped bombs from
the walkability gate and reddened t_game_ai testBombPickup (separate commit
by concern).

## 34. `boss_skill_beserk.md`
- blob `a56055e0a7f4` @ HEAD `bacb208` (2026-12-26 snapshot, final)
ARCHIVED 2026-12-26, now at archive/boss_skill_beserk.md — implemented on
the plan defaults (Q1 `beserk` lowercase token — renamed `BERSERK` by
maintainer ruling 2026-12-28, strict uppercase like every other skill;
engine + tests only, full
ctest 158/158 + ASAN/UBSAN clean). Shipped `bosses.ini` deliberately
untouched (no boss named — Q2 content + Q3 v2 asset-pull deferred until a
boss is named / the audition fails, per bosses-ini-key step 7).

## 35. `new_boss_hp_bar_style.md`
- blob `2f7cd1fa865e` @ HEAD `79c7f4e` (2026-12-27 snapshot, post-landing)
IMPLEMENTED 2026-12-27 (commits `cee2501` + `79c7f4e`) — per-boss
`hp_bar_style default|static` ini toggle. static = screen-fixed 192px
bar top-center (+4px off the top-pin floor), `:: Name ::` template +
2px name gap, first-sight latch (`visualStates_t::bossSeen`,
display-only — no `ENGINE_VERSION` bump), one static bar at a time
(collection-order ownership, mirrored backend loops; LOGW on a second
static boss at `spawnMonsters`), BLACK +2/+2 name shadow in both
styles, name-shadow → name → gauge draw order; unknown token → LOGW +
default fallback. Shipped `bosses.ini` untouched (feature ships dark;
no boss named). Build clean, clang-format clean, full ctest 159/159,
compliance regenerated post-test.
- Open: manual in-game eyeball (HW static bar, shadow/template/gap/
  draw order — no headless HW pixel oracle) + spawnMonsters warning
  smoke (a two-static-boss map fixture is not cheap).
- **Action:** manual eyeball + smoke, then **archive candidate**.

## 36. `hunter-traits-plan.md`
- blob `fd0869ea596f` @ HEAD `8711cf3` (2026-12-27 snapshot, post-implementation)
IMPLEMENTED 2026-12-27 (commit pending) — wires the display-only
select-screen trait line (professional-ui-ux-plan §5 P2 landing) to real
seeds: one `hunterTrait()` table in `game.cpp` feeding both the seeds
and `drawUserMenu()` (kills the stale Lisa "+50%" display row); lives
delta in `restartGame()` + SELECT_USER re-seed (menu new game runs
`restartGame()` **before** `setUserID()` — ordering trap documented in
§2); `seedHunterLoadout()` at the tail of `resetStatsUponDeath()` +
SELECT_USER (sugar/shields/bombs); Alana revive seed (maintainer ruling
2026-12-27, not a cap raise); Paul per-level bomb top-up in
`loadLevel()`. No serializer/stat-key change → no `ENGINE_VERSION` bump.
§6 tests landed as `t_game.cpp:testHunterTraits` (Annie delta + hardcore,
Lisa/Alana/Paul revive seeds, no-refund, unknown id, stale-user
overwrite, real-archive loadLevel floor); full ctest 159/159 green
post-impl; clang-format clean; no compliance module tracks these
mechanics (only the src-coverage.md gcov dump keyword-matched).
- Open: manual in-game eyeball (select-screen trait lines, Lisa HUD
"Lvl 3", Alana revive shield %, Paul bomb floor, Annie 6 / hardcore 2
lives).
- **Action:** manual eyeball, then **archive candidate**.

## 37. `esc-back-ui-plan.md`
- blob `d8948611826e` @ HEAD `effd5bb` (2026-12-27 snapshot, final)
ARCHIVED 2026-12-27, now at archive/esc-back-ui-plan.md — landed per the
Q1–Q3 rulings: `escBack()` + three call sites in `CRuntime`, skill
highlight preserved via `m_skillCursorSaved`, `test_gamemixin_esc_back`
(10 pins) green, full suite 160/160. Raw brief `esc_back_ui..md` kept
in place.

## 38. `teleport _tile.md`
- blob `3660dbba471c` @ HEAD `c32d788` (2026-12-29 snapshot, draft)
DRAFT created 2026-12-29 — teleport tiles: find a 16×16 teleport-tile
candidate (public/CC0 and paid), wire `TYPE_TELEPORT` to a teleport
operation, pair source↔destination via a common attribute (reserved
range TBA), and find a teleport sound (same candidate split). Not
implemented: no `TYPE_TELEPORT` in `tilesdefs.h`/`tilesdata.h`, no
teleport brief. The plan's own instruction section gates the work:
ingest → gather asset links → record findings in-plan → discuss with
maintainer → **no code until the go-ahead**.
- **Action:** gather + record asset candidates in the plan file;
  maintainer rulings on asset picks and the reserved attribute range
  (queue 19), then code go-ahead.

## Decision queue (everything blocked on maintainer)

1. ~~Arachine **D1**~~ ruled + landed 2026-12-15 (cap 8). ~~Residue: D3
   text conflict in #4~~ reconciled 2026-12-15 — §6 D3 marked answered
   (`static`, live ini `walkbox 2, 2, 14, 10`); §5's stale
   recommendations superseded.
2. Arachine §5 atomic external data change confirmation — gates #4 payoff.
3. Wounded-retreat trigger (derivable condition vs new touched-flag) +
   link decision — return-to-algo ruled 2026-12-16 (`m_mainAlgo` member
   + bump; two-algo model valid only for runtime-new algos like `FLEE`);
   machinery landed **unlinked** 2026-12-16 (FLEE-as-use hypothetical);
   dynamic-only ruled 2026-12-15; gates #2 Task 2 hook.
4. N1 poison silence + N6/N7/N8 cue scope — gates #1 freeze.
5. No-weapon trio verdict (9 questions) — gates #17 entirely.
6. ~~Pressure-point R1–R3 ratification~~ R1 ruled 2026-12-16 (pads answer
   to all CActors except bullets; R4 ratified; R2/R3 stand) — remaining:
   §6 manual plate (author/defer/waive) gates #18 archive.
7. Camera Step 4 default (playtest) + recorder-faithfulness — gates #7.
8. Combat-cues species voice picks + Track V eye-tests — gates #8.
9. ~~Crusher sound ruling~~ ruled 2026-12-16: deferred → fresh search →
   maintainer audition picked **SFXMint `rock-break-07`** (their own CC0
   collection); **supplied + wired same day** (asset-notes
   `SND_crusher_impact`, skip-notes §4/§5). Remaining: §4 feedback-cues
   design calls (C1 pre-drop telegraph, boulder-slam shake, `drawKeys()`
   pulse) + `glibc-debug` install for the valgrind pass — gates
   #12/#14/#15 cluster.
10. hostiles v11 go/no-go + plan §7 Q1–Q3 rulings (monster brain,
    bullet source, occupancy) — gates #27.
11. FX_TARGET_MARK reuse vs new telegraph art — gates #25. Narrowed by
    the 2026-12-23 verification: the marker is already live on all six
    RED rows via the hint path (both renderers); reuse = zero code, new
    art = enum shift + `ENGINE_VERSION` bump + renderer rework. Only the
    68px-vs-~32x16 eye-test remains.
12. ~~exploration_plan Q1 (FX clock) + Q6 (config schema)~~ — superseded by
    the plan's DEPRECATED ruling 2026-12-15 (both gated P4/P5, which
    landed); re-raise as a fresh finding if residue ever matters.
13. ~~bullet-retire F1–F4 formal reject/keep~~ — all resolved
    2026-12-16 (F1 parked, F2 ignored, F3 ruled + landed, F4 row added);
    file moved to `docs/plans/archive/`.
14. ~~Bomb feature: doctrine gate cleared 2026-12-21 (R1-R7); rulings
    R8-R18 landed 2026-12-21 (rounds 2-4)~~ — all phases landed
    2026-12-21 (engine 1-5 verified; Phase 6 content in levels.mapz
    map 32); file moved to `docs/plans/archive/`.
15. ~~New-power-up rulings Q1–Q7~~ ruled 2026-12-24 (wallet + tallies;
    %-heal keyed to TILES ids; defer to ruling 15 + poof tiers; all four
    bonuses mini-planned; free-first assets; max-HP-up own plan); Q2
    revised 2026-12-25 → reward-card system (tier-gated hand, pick one
    or wait; gradation) — follow-ups Q8 (wait semantics) + Q9 (gating
    metric) pending; **2026-12-26 piles proposal (persistent piles +
    escalation + rarity + 5 bonus candidates) grounded in-file, Q10
    raised** — remaining gate for #31: Q8/Q9/Q10 rulings + phase
    go-ahead + mini-plan drafts.
16. ~~Professional UI/UX plan (#32) — Q1-Q6~~ all ruled 2026-12-25
    (traits strengths-only; sugar meter hides at zero; Q3 read as "do
    NOT touch font logic" — flagged; F4 routes into `MENUID_GAMEMENU`;
    phases 1→2→3; `LEVEL SELECT` label). P1–P3 all landed 2026-12-25
    (P3-C `e8629d7`, §32); Q7 hit-stop on hold — nothing else
    pending on the maintainer.
17. ~~beserk plan (#34)~~ Q1–Q3 ruled on plan defaults 2026-12-26 +
   implemented same day (§34, archived): Q1 `beserk` lowercase token
   (registry match is case-sensitive; renamed `BERSERK` 2026-12-28,
   maintainer ruling); Q2 shipped ini untouched until a
   boss is named (bosses-ini-key step 7); Q3 v2 asset-pull deferred —
   v1 cues 100 % existing vocabulary.

18. ~~Hunter traits plan (#36) — D1/D3/D4/D5~~ all closed 2026-12-27:
    D1 internal `S_SUGAR_LEVEL` 2 (HUD "Lvl 3"); D3 top-up
    `max(S_BOMB, 3)`; D4 delta lives + D5 hardcoded table adopted
    unopposed; Alana CLOSED (revive seed, not cap) — #36 unblocked,
    ready to implement.

19. Teleport plan (#38) — (a) asset candidates: 16×16 teleport tile +
    teleport sound (public/CC0 vs paid) to be gathered and recorded
    in-plan, then maintainer picks; (b) reserved attribute range for
    source↔destination pairing (plan says "TBA"). Plan instruction:
    no code until the go-ahead.

## Immediate archive candidates (no pending mandatory work)

- `level-transition-fx-plan.md` (#16) — after the manual HW smoke.
- `feedback-cues-*` + `environmental-feedback-cues-plan.md` (#12/#14/#15) —
  as a cluster, after the shared §6 playtest lap.
- `new_boss_hp_bar_style.md` (#35) — after the manual in-game eyeball +
  spawnMonsters warning smoke.
