# Boss verb curve

Status: design proposal, 2026-12-14. Child of
[noncombat-design-doctrine.md](noncombat-design-doctrine.md).

## Principle

Each boss is the exam of a *different* player verb (push, place, hold,
lever, lure, reflect, freeze-time). Repeating a verb is only allowed as
deliberate setup that a later boss subverts. Adding hazards to an old verb
(teleport, spike patterns) raises difficulty but is not a change of pace;
a verb switch is.

## Current curve

| Level | Boss | Verb tested | Rhythm |
|---|---|---|---|
| L4 | Ghost | place/tap (exploding barrel) | reactive timing |
| L7 | Mr. Demon | push (ice cube) | spatial |
| L13 | Beholder | place/tap (again) | reactive timing + avoidance tax |

L13 repeats L4's verb; its teleport and `ICE_SPIKE` patterns are an
avoidance tax, not a rhythm change. Fix below.

The game is a grid action puzzler (Sokoban/Bomberman physics). The verb
set is permanently {move, push, tap}; "lure" is not an item, it is the
player's own tile, since chasers and teleporters target the player
position. Change of pace therefore comes from **movement substrate**
(foot / slick-floor coast / conveyor / rising water) and **room state**,
not from new verbs.

## L13 redesign: positioning is aiming

Beholder teleports; make the landing tile a function of the player's
tile (e.g. adjacent on the player's side). The boss then always lands
where the player *stands*, so the fight is a where-do-I-stand decision:
the player's position aims the boss into the barrel line, the piston
stroke, or away from the exit. No new actors; one teleport-target rule.

- **Phase 1 (100-50%):** the current fight. Tap when adjacent.
- **Phase 2 (50-0%):** its `ICE_SPIKE` now freezes floor tiles it lands
  near, and they stay frozen. Same tap verb, new movement substrate:
  the arena turns into an ice rink where player, barrels and slides
  coast until they hit a wall. Tap a barrel and it coasts into the boss
  across the room; so do you, whether you meant to or not.

Change of pace = terrain state change under a constant verb set.

Engine cost: teleport-target preference (one rule) + ice-spiked floor
tiles reusing the ice-cube coast physics.

## Target curve

All bosses share {move, push, tap}; the curve is substrate escalation:
L4 tap on foot -> L7 push on foot -> L13 tap+push on coasting ice ->
future bosses add conveyor rooms, rising water, piston cadence. Each
re-examines the same verbs under a different movement substrate.
