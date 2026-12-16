# Arachine walkbox-only anchor regressions (resolved 2026-12-11)

Follow-ups to plan `docs/plans/arachine-hurtbox-walkbox-plan.md` §4, all
three symptoms of treating the walkbox-only anchor (the static walkbox
line, `anchorBox()` fallback) like a centred hitbox anchor. Authoritative
model: `docs/briefs/boss-hitboxes.md` §3.

## 1. Mirror swing (fixed earlier same day)

Aims-3 flips reflected about the anchor origin, so per-frame art padding
moved the sprite. Ruling: reflect about the anchor-box **centre**
(`boss.x + width/2`); Arachine's 144 px frames and both candidate anchors
share centre cell 9, so the flip is in place. Pinned in `t_engine`
(draw plan) and `t_boss` (aims3/types).

## 2. Early wall stop while walking

Symptom: Arachine stopped ~32 px short of walls with "room for 4
half-tile" moves left.

Cause: `CBoss::canMove` WALKBOX_STATIC added `walkbox.x/y` on top of
`m_x/m_y`, but the loader stores those as `v - hitbox.xy` and the
walkbox-only anchor already sits at the authored rect's origin (that is
where `planBossDraw` puts the cell). The probe box ran 16 px down-right
of the drawn box.

Fix: skip the shift when the hitbox line is zero-size (exact complement
of the `anchorBox()` fallback). Pinned: `boss walkbox modes` in
`t_game_ai.cpp` — Arachine numbers (`hitbox 0,0,0,0`,
`walkbox 2,2,14,10`) take exactly 4 down-steps before a wall two tiles
under the rect bottom.

## 3. Proximity lunge aimed away from an adjacent player

Symptom: player beside the sprite's left edge, Arachine turned DOWN to
attack and whiffed.

Cause: the lunge quadrant test in `CGame` boss handling ran off
`worldPos()` = the anchor **corner**; for the corner-anchored walkbox-only
rect the sprite centre sits ~3.5 tiles below-right of it, so a left-edge
player read as below.

Fix: `CBoss::facingTo` (`src/boss.h`) computes the cardinal aim from the
anchor-box centre — same centre semantics as the §1 mirror axis. Pinned:
`test_boss_facing` in `tests/unit/t_boss.cpp`.

## Debug aid added

Per-boss `draw_walkbox true` (bosses.ini) outlines the exact `canMove`
probe rect in green on both backends (`bossDraw_t::wbRect`, see
`docs/briefs/boss-hitboxes.md` §3). Used to separate authored-box edges
from sprite edges (Arachine's box bottom sits 16 px above the art bottom
by authoring).

Known remaining (as of 2026-12-11): `CBoss::distance()` and the chase
fallback still measure from the corner `worldPos()`; not in these bugs'
paths. — fixed 2026-12-16, see
`arachine-lunge-whiff-distance-origin-2026-12-16.md`.
