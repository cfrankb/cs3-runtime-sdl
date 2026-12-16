# Arachine lunge whiff: corner-origin range gate (resolved 2026-12-16)

Symptom: a player standing just above Arachine (one tile past the raised
leg tips) triggered the Attack state and the UP attack animation, but
took no damage — a 100% whiff that looped tell → lunge → whiff forever.

Cause: one attack, two origins. `CBoss::distance()` measured the
int-truncated Euclidean distance from the walkbox **corner**
`(m_x/2, m_y/2)`. With `distance_attack=2`, players on dead diagonal
tiles (√5/√8 truncate to 2) stayed lunge-eligible, but Arachine's
UP-facing attack boxes only reach the raised leg-tip row (MY−1): a
player one tile above the leg tips (row MY−2) was covered by zero
boxes. The attack data is internally consistent (the type-1 boxes align
with the leg art); the mismatch was the range gate's origin versus the
boxes' reach. `facingTo()` had already moved to the anchor-box centre
(2026-12-11), while `distance()` stayed corner-based — logged as
"Known remaining" in `arachine-walkbox-anchor-2026-12-11.md`.

Fix: `CBoss::distance()` (`src/boss.cpp`) measures from the anchor-box
centre — the same origin `facingTo()` aims from — so range and facing
share one origin and the lunge only arms when the player is genuinely
near the body. Genuinely-far players (the old row MY−2 dead zone) now
fall outside `distance_attack` and the boss chases instead of lunging
at empty air. Scope: all bosses — chase/pursuit/lunge ranges became
body-centred (≤1-tile shift for the small hitboxes in the roster;
Arachine's 7×4-tile walkbox skewed (3,2) tiles). Pinned:
`test_boss_distance` in `tests/unit/t_boss.cpp`.

Verification: full `ctest` green (148 tests). The `t_game_ai.cpp`
lunge tell/lead pins are unchanged: every candidate fixture boss keeps
`d=2` at the pinned geometry under the centre origin.

Related: `docs/briefs/boss-hitboxes.md` §3 (centre-origin range
recipe); `docs/plans/arachine-pivot-anchor-plan.md` §6 item 5
(revisited — bullet-spawn shift still open).

## Phase 2: park deadlock + drift whiff (resolved 2026-12-16, uncommitted)

Follow-up report at the same healthbar position: the boss became a
passive statue — cycling walk frames, no movement, no attack, no damage.
Headless diag traced two independent defects.

1. **Park deadlock.** A chasing boss's corner could come to rest *on*
   the player tile. Once there, the path AI's standing-on-goal rule
   (2026-11-18) returns `NoValidPath` every tick and greedy finds zero
   legal directions — a frozen statue. Fix: `CBoss::
   wouldEnterPlayerTile()` (`src/boss.h`) mirrors the CActor
   `isPlayerThere` ruling (2026-12-05) for the boss branch, guarded at
   the `followPath` site (`src/ai_path.cpp`) and all four greedy steps
   (`src/game_ai.cpp`). Changes no gate/radius semantics.

2. **Drift whiff.** Patrol/chase half-tile movement leaves `m` parity
   arbitrary. Arachine's anchor half-width (7 tiles) makes an odd-x
   drift shift the truncated centre a whole tile right: guard-adjacent
   `d` goes 4→5 (radius gate fails) and `facingTo` flips UP→LEFT
   (|dx|=4 > |dy|=3), whose box family cannot cover the corner's
   directly-above tile — every lunge whiffs even when armed.

   A first fix (parity settle at guard-block time) was implemented and
   **rejected by its own pin**: when the player approaches from below,
   the blocked cross-step originates at odd `m`, the settle floors to
   even, and the next tick's legal same-tile nudge re-odds it — a
   half-tile jitter oscillation that makes the gate read a random
   parity phase. Do not re-add settle-at-block.

   Shipped fix: **drift-invariant reads**. `CBoss::tileAlignedPos()`
   (`src/boss.h`) floors `m` to its tile-snapped phase; `distance()`
   and `facingTo()` read the centre from there. Rationale: the authored
   geometry (anchor centre, gate radius, facing tie-break) is
   tile-snapped and the half-tile phase is a movement artifact. Zero
   movement change beyond the guard; stances are stable (nudge→block→
   stay); damage boxes keep raw `m` (physical placement; the ±1-tile
   far edge is the harmless pre-existing spread). Pinned:
   `test_boss_park_guard` + drift cases in `test_boss_distance` /
   `test_boss_facing` (`tests/unit/t_boss.cpp`); `testBossNoPark`
   (`tests/unit/t_game_ai.cpp`) pins guard convergence end-to-end.

Verification: `ctest` 149/149 green. Headless diag (not committed) at
the reported position: `park=0` in every scenario; with a
`distance_attack=4` override the boss settles adjacent (corner (10,10),
`d=4`), runs tell + 5 lunge cycles, and lands damage (player health
200→180).

Data retune (maintainer-approved 2026-12-16): private `bosses.ini`
`[Arachine] distance ... attack=2 -> 4` — the guard-adjacent stance
reads `d=4` under the projected centre, so engagement at the reported
position now works with shipped data. Headless diag with **no
override**: `park=0 attack=Y tell=Y dmg=Y` (player health 200→180) at
both (10,9) and (10,7). Note the radius retune alone was never
sufficient: phase 1 (centre origin) plus the drift-invariant read are
what make `d=4` deterministic there.

## Scoping fix: `distance_marker` ini toggle (2026-12-16, same day)

The global rollout of phases 1+2 broke the other bosses: their
chase/pursuit/lunge gating is tuned against the legacy reads
(`distance()` from the raw corner, `facingTo()` off the raw-m centre,
parking allowed), and the guard changed their movement. Maintainer
ruling: scope the new behaviour per-boss through data, not a type
gate. New ini key `distance_marker` (`bossData_t::distanceMarker`,
parsed with the garbage-data convention — unknown value logs a
warning and falls back to `corner`; whitelisted scalar key):

- `corner` (**default**, absent key) — legacy behaviour:
  `distance()` from the raw corner origin (the pre-phase-1 formula),
  `facingTo()` centre off raw `m` (`dcd4b5f`), no park guard.
- `anchor` — the tile-aligned package: centre reads off the floored
  body phase (`tileAlignedPos`, drift-invariant) plus the player-tile
  park guard.

Shipped ini: only `[Arachine]` declares `distance_marker anchor`;
the other bosses keep the default (no data changes). The field is
static-loaded ini data, never serialized → no `ENGINE_VERSION` bump.

Tests: the `test_boss_facing` / `test_boss_distance` /
`test_boss_park_guard` fixtures opt into `anchor` and each gained a
legacy `corner` pin (raw drifted aim LEFT / tie-UP, corner-origin
reads 0/3, guard off). `testBossNoPark` (registered `boss park
toggle`) opts the end-to-end scenario into `anchor` and adds a
`corner` half (the chase parks on the player tile (4,6)).
`t_bossdata` pins the shipped data: Arachine loads `anchor`, Beholder
keeps the `corner` default (absent key), garbage falls back to
`corner`.

Verification: ctest 149/149. Headless diag with the shipped ini (no
override): `park=0 attack=Y tell=Y dmg=Y`, hp 200→180, `d=4` at both
(10,9) and (10,7) — the (10,7) run ends on an odd-x drift
`m=(21,16)`, where only the drift-invariant anchor read holds `d=4`
(the raw centre would read 5). Compliance `src-checklist.md`
regenerated after the green run (hashes bumped: boss.cpp/.h,
bossdata.cpp/.h, game_ai.cpp, ai_path.cpp).