# Offense by proxy (offensive mechanics + boss challenge)

Status: design proposal, 2026-12-14. Child of
[noncombat-design-doctrine.md](noncombat-design-doctrine.md).

## Rule

The player's offensive verb is always someone else's damage with new
aim. Three provenance-clean channels: **redirect** (boss's own bullets),
**borrow** (boss aggression powers room machinery), **assemble**
(ammunition is the level's props). Any offensive mechanic must exit one
of the three; verbs stay {move, push, tap, hold, drop}.

## Mechanics

- **Mirror tile** - deflects boss bullets 90 degrees in their row/col.
  Mirrors are pushable, so aiming = Sokoban under fire; bullets shatter
  mirrors = finite, visible ammo.
- **Jar** - placed prop that *catches* a bullet on hit; carryable; tap
  to shatter and resume the bullet's travel from the drop cell. Boss
  shots become pickups.
- **Flywheel/windmill** - room machine that winds up from the boss's
  own actions (bullet hits, charge arm snaps, stomps). Tap to release:
  piston slam / boulder launch / wall raise. Positioning so the boss
  feeds the machine is the fight; release timing is the aim.
- **Catapult** - push a prop into a frame, tap to fire it coasting down
  the row (coast-on-tap). Ammo = room inventory.
- **Contested supply** - barrel cart rolls new kegs per N ticks; ice
  maker = water + freeze tile. Bosses counter-target the *supply*, not
  the player. Difficulty = defending production while composing shots.
- **Feint** - the player's own tile lures charges; stand in the lane,
  sidestep, boss momentum hits the piston/pit/wall. Cost of aiming =
  standing where you will be charged.

## Boss challenge axes (hardest first)

1. Counter the player's mechanic itself (teleport off mirror lines, eat
   bait, detonate the cart).
2. Space decay (flood, collapse, destructible furniture).
3. Scarcity (N kegs, breakable mirrors).
4. Cadence (piston period vs mob/boss step rate).
5. Phase inversion (the verb that worked stops working at 50%).

HP/speed scaling alone is a stat check; a boss that answers the player's
specific channel is a fight. See [boss-verb-curve.md](boss-verb-curve.md)
for the per-boss assignment.
