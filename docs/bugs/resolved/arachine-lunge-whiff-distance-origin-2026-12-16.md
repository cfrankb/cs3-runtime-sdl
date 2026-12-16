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