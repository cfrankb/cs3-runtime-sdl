# Non-combat design doctrine (player mechanics)

Status: accepted design principle, 2026-12-14. Parent doc for all
player-mechanic and boss-fight pitches.

## The rule

The ban on guns/bullets/arrows/melee is not a ban-list of props. It steers
attention away from the conventional combat trope. The real rule:

> **The player never brings damage into a room. The player redirects
> damage that was already there.**

Provenance test for any candidate mechanic: *before the player entered,
was the thing that killed the monster part of the level?*

- Yes -> allowed. Crusher (`d0-d7` pistons), vines, water, traps (`ea`/`eb`),
  barrels, the boss's own bullets. The kill is authored into the level; the
  player authors only *when and where*.
- No -> rejected. Guns, arrows, melee, and bombs all fail the same way:
  they import damage the player carried in. A bomb is a pistol with a
  thrown trajectory. Barrels pass because the damage pre-exists in the
  room; the player adds only timing (fuse) and placement.

Borderline calls resolved by the test:

- Mirror/prism reflect: passes. Ammunition belongs to the boss; the
  player supplies geometry, never projectiles.
- Monster-shove: passes. Imparts motion, never damage. Same verb class as
  the ice cube push.
- Bait / decoy / charm: passes. The player edits the monster's
  *attention*; the world delivers the *consequence*.

## Player verb vocabulary

Closed set, grid-native: **move, push, tap** (trigger adjacent object),
**hold** (stand on pad), **drop** (place an item on a cell, e.g. bait).
"Lure" is not a spell, it is a noun: a dropped bait tile is a
pathfinding goal like any other, and the player's own tile lures chasers
for free. Every new mechanic must be expressible as tile/actor state +
these verbs. Difficulty and pace change come from the movement substrate
(foot / slick-floor coast / conveyor / water depth) and room state.

## Diegetic test

Every mechanic must be a noun that plausibly sits in the game world:
meat, pipe, rope, mirror, keg, ice spike. Meters, auras and bare timers
("aggro timer", "oil meter") fail - no such object would be lying in the
dungeon. The provenance test says *where the damage comes from*; this
test says *what performs the verb*. Grid compatibility alone is not
sufficient.

Diegetic reductions of candidate systems:

- **Bait**: dropped item = alternate pathfinding goal; eater pauses K
  ticks. Bait on a pressure pad lets a monster trigger auto-walls.
- **Charm**: consumable (mushroom/fruit family); nearby mobs' goal
  becomes the cell behind the player - following instead of pouncing.
  One goal-offset flag on the existing chase.
- **Pulley**: link id between two actors; a push on A steps B one cell
  along its rail. Same pairing the pad -> auto-wall linkage already
  uses, with push as trigger.

## Corollaries

- A boss fight is a puzzle that attacks you. The boss's bullet patterns
  are the puzzle's moving parts; the player health bar is a positioning
  meter. Boss damage must come from the boss's own aggression (charge
  into a piston lane, own bullet off a mirror, drown in a pinned-open
  flood).
- Kill conditions should be spatial, not HP: the pit, the piston, the
  vine. "Finisher = location" is the doctrinally correct ending.
- Level design follows: monsters are hazards to be *routed*, and every
  combat encounter is a puzzle with a countdown.
- Perspective note: all verbs are plane-native (top-down). "Crushers" in
  this project are reciprocating floor-plane piston blocks
  (`CGame::handleCrusher`, `src/game_ai.cpp`), not ceilings.

## Accepted mechanics so far

Ice cube push, exploding barrels, pressure pads + auto walls (shipped).
Bombs: rejected by the provenance test; fuse-chains over barrels are the
doctrinal replacement.

## Ruling addendum (2026-12-21)

Maintainer ruling on `docs/plans/archive/new_feature_bomb.md`: the carried-weapon
objection (guns/arrows/melee, and the bomb line above) targets damage the
player **imports**; a bomb taken from a level-placed pickup tile is
trap-family — the damage pre-exists in the room, the player adds only
timing (fuse) and placement, exactly the barrel logic. Placed-bomb
mechanics are therefore **admitted**, subject to the rulings recorded in
the plan (center-tile blast, blocking cell, actor-based armed bomb).
The "Bombs: rejected" line above stands for carried/stocked bombs only.
