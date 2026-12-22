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
- blob `137304ef737e` @ HEAD `fbaf64a` (2026-12-16 snapshot, crusher impact wired)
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
- blob `5e39b65607e0` @ HEAD `74c5e47` (2026-12-18 snapshot, splintered
  off the hostiles-fold discussion as its own plan)
Splintered 2026-12-18 by maintainer ruling: entity draw order / depth is
its own plan. **RULED (design) — implementation future.** No depth
sorting exists today (zero sort calls in `src/`; Z is pure call order —
`drawViewPortDynamic` `engine_hw.cpp:967`, player discrete slot
:1021-1038, boss pass `drawBossses` :1094/def :1313 last). Ruled draw
order when depth ships: floor tiles first → other tiles, actors, player
→ **boss + hostile sorted by incremental absolute higher bound Y
(`y + height`)**, bottom-edge painter's key. Pixel draw positions
(`pxDrawX/pxDrawY`) already exist as the common space bridging tile-space
`CActor` (×16) and granule-space `CEntity` family (×8). Next
consideration: composite structures (arch, statues, 2+ tiles).
- **Action:** none blocking — future plan. Its §2 constraints (uniform
  `CEntity` draw positions, `gatherActors` sort seam, common pixel-Y
  key) apply to the CEntity-fold implementation now. When depth work
  starts: rule composite-structure participation + actor/player sort.

## 29. `new_feature_bomb.md`
- blob `888d2856e355` @ HEAD `f4ac6fc` (2026-12-21 Phase-5-complete snapshot; phase 5 uncommitted in working tree)
Analysis pass 2026-12-21 per the file's instructions: facts completed
against `src/` (tile def, barrel template, fx/sound assets, counter
precedents, input reality), flaws + 10 questions, phased implementation
steps and a ~3-4 dev-day estimate added. No code (plan forbids it pending
approval). **Doctrine gate cleared 2026-12-21** (rulings R1-R7).
**Round 2 (2026-12-21): Q1-Q10 all answered** — rulings R8-R16 recorded
in the plan (portable-barrel principle; cap denies entry; use = throw,
direction + action key, born armed; `S_BOMB_COUNT` on the GameStat
shelf; tileDef score fixed + placeholder pickup sound; fuse/damage as
valstore constants, 60 ticks / 20 dmg proposed; HUD icon + count next
to the sugar meter in BOTH renderers; level placement + respawn via
the existing spawn queue, ground-restore variant needed).
**Round 3 (2026-12-21): Q2a answered** — R17: throw travels like an
ice slide in the throw direction, stopped by the first solid obstacle
(`canMove` probe — monsters stop it too), range a valstore constant
`ID_BOMB_THROW_RANGE` (3-5 tiles, default 4 proposed).
**Round 4 (2026-12-21): confirmations closed** — R18: wild
`TILES_BOMB` tiles chain-arm via blast like barrels (tile → armed
entity at the cell; respawn queued as for pickups); stat name settled
as **`S_BOMB`** (mirrors `S_SUGAR` — bare-noun convention; improved
from the `S_BOMB_COUNT` candidate on the maintainer's open
invitation). No open questions.
**Fact fixes (2026-12-21, maintainer):** `mapzutil` runs only in
github-ci, `mapzutil -r` checks mapz files, and **the agent must not
run it** — Phase 6 is maintainer + CI territory; the agent side ends
at a ships-ready engine + playtest notes.
**Round 5 (2026-12-21, maintainer directives):** every new game
constant lives in `data/valstore.json` (runtime-tweakable, no
rebuild); fuse timer matched to the `FX_BOMB_FUSE_LIT` animation —
`frames × speed` = 66 ticks ≈ 2.75 s @ 24 Hz (`src/game.cpp:2393`;
corrects an earlier wrong ≈1.8 s estimate); flaw #7 closed.
**Phase 1 landed 2026-12-21** (maintainer: "implement first
milestone"): 4 valstore constants (`ID_BOMB_CAP` 9, `ID_BOMB_FUSE_TICKS`
66, `ID_BOMB_DAMAGE` −20 trap-convention, `ID_BOMB_THROW_RANGE` 4) +
JSON ledger + mirror tests; `S_BOMB` stat + `bombs()` getter;
`consume()` pickup branch (score 66, cell blank, counter up,
ground-restore respawn queued — the `manageSpawns` tile branch came
along, Phase 3 keeps chain-arm queueing + sparkle fx); cap denial in
`move()` (locked-door bump pattern); death reset; `testBombPickup`
(+ `resetWorld` harness fix: player stamped `TYPE_PLAYER` like
`loadLevel` does). `ENGINE_VERSION` untouched; 151/151 ctest green.
 **Phase 2 landed 2026-12-21** (per-spec, no new rulings): `TYPE_BOMB =
 0x19` appended (enum append only — no struct change, `ENGINE_VERSION`
 untouched); `CGame::throwBomb(dir)` (canMove probe, max
 `ID_BOMB_THROW_RANGE`, zero-step refusal keeps the counter, born armed
 TTL 66 + `FX_BOMB_FUSE_LIT`, placeholder throw sound `SOUND_SHOOT3` —
 TBD); mixin input hook (release-gated `Key_Space`/`BUTTON_B`, held-aim
 dir with faced-aim fallback — throws unrecorded during recording,
 playback-gated; wire v0 has no free bit, v1 = `ENGINE_VERSION`-class,
 rejected); `handleBomb` (explosion + dust + flash/shake, `blastRadius`
 −20 center-inclusive, no residue); `blastRadius` TYPE_BOMB no-op branch
 + map-side `TILES_BOMB` chain-arm (R18a/R18, armed entities flushed
 after the dispatch loop via a threaded `newMonsters` vector — no
 iterator invalidation); `isPushable(TYPE_BOMB)` stays false. Tests
 `testBombThrow`/`testBombFuse`/`testBombBlast` (chain-arm + barrel
 chain-light + full-damage splash). 151/151 ctest green. Open flag:
 `burnTile` fire columns don't interact with bombs (design question,
 R2 addendum).
 **Phase 3 landed 2026-12-21** (per-spec, no new rulings): pickup-cell
 `FX_SFX_SPARKLE` in the `consume()` bomb branch (matches the F2
 respawn cue; `consume()` is the last fx spawner of a successful move);
 R18b chain-armed cells queue the R16 ground-restore respawn —
 `blastRadius` pushes the `spawn_t` beside the armed entity, and the
 existing free-cell gating holds the delay while the entity occupies
 the cell, so the tile returns after its explosion. Tests:
 `testBombPickup` sparkle check + `testBombChainRespawn` (arm → hold →
 explode → restore). 151/151 ctest green.
 **Phase 4 landed 2026-12-21** (per-spec; two documented deviations —
 source-local 8×8 bitmask icon instead of a `bomb.png` glyph, which
 is `.obl`-packed at TILE_SIZE with no cheap HUD path, and
 `drawBombMeter` naming to match `drawSugarMeter`): bomb meter in
 **both** engines right after the sugar cubes in the `Y_STATUS`
 band — HW pixel loop + `m_font.drawText`, SW heart-style bit loop +
 `drawFont` (with a `bitmap.at` bounds guard; REC! shifts the SW
 chain right); pickup shimmer via new `bombShimmer` cue (increase
 direction, like lives) + `rBombs` in both `visualStates_t` structs.
 No renderer-draw tests exist to extend (t_engine.cpp is a dispatch
 stub) — verified by build (0 warnings) + 151/151 ctest; manual
 smoke suggested to the maintainer.
 **Phase 5 landed 2026-12-21** (per-spec): `testBombSaveLoad` in
 t_game.cpp — a lit bomb (TYPE_BOMB + TTL + tileID) + S_BOMB counter
 round-trip through `CGame::write/read` with the live state clobbered
 between write and read; rides the unchanged 0x0201000b wire (CActor
 carries type+TTL, CGameStats the key/value map — no `ENGINE_VERSION`
 bump, `EXPECTED_VERSION` pin untouched). The Phase-5 bomb-suite
 bullets had already landed across Phases 1-3 in t_game_ai.cpp (the
 AI harness home). Compliance regenerated; 151/151 ctest green.
- **Action:** none in-repo — engine phases 1-5 complete; phase 6
  (content placement) is maintainer + CI territory, and the plan is an
  archive candidate once content lands. Open flags: `SOUND_SHOOT3`
  audition, recorder wire v0 cannot carry throws, `burnTile`/bomb
  interaction.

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
11. FX_TARGET_MARK reuse vs new telegraph art — gates #25.
12. ~~exploration_plan Q1 (FX clock) + Q6 (config schema)~~ — superseded by
    the plan's DEPRECATED ruling 2026-12-15 (both gated P4/P5, which
    landed); re-raise as a fresh finding if residue ever matters.
13. ~~bullet-retire F1–F4 formal reject/keep~~ — all resolved
    2026-12-16 (F1 parked, F2 ignored, F3 ruled + landed, F4 row added);
    file moved to `docs/plans/archive/`.
14. Bomb feature: doctrine gate cleared 2026-12-21 (R1-R7); rulings
    R8-R18 landed 2026-12-21 (rounds 2-4 — Q1-Q10 + Q2a answered,
    confirmations closed, no open questions) — remaining: maintainer
    approval of the plan — gates #29.

## Immediate archive candidates (no pending mandatory work)

- `level-transition-fx-plan.md` (#16) — after the manual HW smoke.
- `feedback-cues-*` + `environmental-feedback-cues-plan.md` (#12/#14/#15) —
  as a cluster, after the shared §6 playtest lap.
