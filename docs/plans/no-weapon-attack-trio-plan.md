# Plan — no-weapon attack trio (trail loop / stolen trap / mirror block)

Status: **PROPOSED — awaiting maintainer verdict** (v3, 2026-12-15; v2
saves the engine-survey findings and the consolidated conclusions; v3
cross-references the other mechanic lists in `docs/`).
Source: [../feedback/new_mechanic_suggestions.md](../feedback/new_mechanic_suggestions.md).
Gates: [../briefs/noncombat-design-doctrine.md](../briefs/noncombat-design-doctrine.md)
(provenance + diegetic tests, closed verb set),
[../briefs/offense-by-proxy.md](../briefs/offense-by-proxy.md) (channel rule),
[../briefs/boss-verb-curve.md](../briefs/boss-verb-curve.md) (verb per boss).

## Verdict summary

| Idea | Doctrine | Engine feasibility | Recommend |
|---|---|---|---|
| Mirror block | passes both tests; already specified | high — two existing hook points | **Phase 1** |
| Stolen trap | passes both tests | medium — needs the `drop` verb + boss freeze, 4 new subsystems | **Phase 2** |
| Trail loop | **fails provenance + diegetic tests** | medium | reformulate first, then revisit |

## Conclusions

1. **Mirror block: adopt.** It is the offense-by-proxy mirror tile
   re-pitched independently — the second pitch confirms demand for the
   open **reflect** verb slot. Smallest diff in the catalog (whitelist +
   one `handleBullet` case + one `sustainDamage` call site); no new
   subsystem.
2. **Stolen trap: adopt, phased.** Doctrinally ideal (blessed `ea` trap
   provenance, diegetic noun, promised `drop` verb) and the catalog's
   keystone: the `drop` verb finally gets two customers (trap + jar),
   the boss-freeze work doubles as the L13 freeze-time groundwork, and
   "freeze = damage window" needs no new damage channel if the existing
   three channels land on a frozen boss. Pay the cost in phases B/C, not
   as one lump.
3. **Trail loop: reject as pitched.** The engine part is cheap (grid
   ring buffer + flood fill, §0/§3) but it is the first pitch to fail
   both doctrine tests simultaneously — imported damage (melee shape)
   wearing an aura (named failure class). Its legitimate desire is
   already served, for free, by the feint in the lure slot; the only
   legal path to "draw a shape as a weapon" is the powder-trail/drawn-
   fuse reformulation (§3).
4. Nothing here was implemented or planned before; the three verdicts
   above and the A→D ordering in the action plan await maintainer
   sign-off on the open questions below.

## 0. Engine-survey findings (2026-12-15, code read — the facts §1-§4 rest on)

Movement and geometry:

- Player motion is **discrete tile steps**; pixel transit is draw-only
  ("Logic never reads these fields", `src/actor.h:59-106`). Pipeline:
  `stepGamePlay` (`src/gamemixin.cpp:394`) → `managePlayer`
  (`src/game.cpp:1097`) → `move`/`playerMove` (`src/game.cpp:183/2832`).
- Actor tiles are 16x16 px (`px = tile << 4`, `src/actor.h:249-262`);
  bosses live on a half-tile grid (`BOSS_GRANULAR_FACTOR = 2`,
  `src/boss.h:134`). The `GRID_SIZE = 8` in `engine*.cpp` is only the
  8-px hitbox overlay — there is no single global grid constant.
- **No position history/trail exists anywhere**; closest artifacts are
  the input recorder (stores per-tick 4-way `joyState` only,
  `src/recorder.h:32`) and the determinism trace
  (`docs/plans/determinism_harness.md`). A trail mechanic = new ring
  buffer; nothing else consumes it (YAGNI until a mechanic asks).
- **No point-in-polygon or interior-region utility exists.** Grid region
  logic lives in the 14 pathfinders (`src/ai_path.cpp`); `FlowField`
  (reverse BFS over the grid, `src/ai_path.cpp:1219`) is the closest
  flood-fill tool. On a discrete grid, loop interior = outside-flood-fill;
  no polygon math needed.

Traps and freezing:

- `ATTR_FREEZE_TRAP`/`ATTR_TRAP`/`ATTR_POISON_TRAP` are one-shot attr
  bytes 0xea/0xeb/0xec (`src/attr.h:41-43`), erased by `manageTrigger`
  (`src/game.cpp:434-436`), triggered **only** from player paths
  (`consume`, `src/game.cpp:413-417`; a player-pulled TYPE_SWITCH,
  `src/game.cpp:274`).
- Freeze = `CActor::m_freezeTimer` (`src/actor.h:209-244`), set via
  `freezePlayer`/`freezeActor`; `freezeActor` type-gates to mobs and
  early-returns for bosses/bullets/hazards/eggs
  (`src/game_ai.cpp:1201-1206`). `PLAYER_STATE_TRAPPED`
  (`src/engine.h:482`) is a player draw-frame state, not general.
- Boss-freeze was already an approved-but-deferred direction
  (`docs/plans/archive/actor_freeze_concept.md` §160-175); no boss has
  freeze today. `bossSkillDef_t::freeze_on_hit` re-runs the *player*
  freeze trap on ICE_SPIKE connects (`src/bossdata.cpp:1347-1360`).
- `docs/plans/traps-ini-plan.md` (PROPOSED `CTrap`) explicitly scopes out
  attr-step traps — this plan and that one do not overlap.

Bullets, pushables, boss damage:

- Boss bullets are `CActor`s appended to `m_monsters`
  (`TYPE_FIREBALL`/`TYPE_LIGHTNING_BOLT`, spawned `handleBossBullet`,
  `src/game_ai.cpp:221-266`); update/collision in `handleBullet`
  (`src/game_ai.cpp:1407-1482`): one tile per tick, detonates on block,
  TTL or contact. A bullet that cannot advance just dies.
- **No deflect/reflect/bounce logic exists** (grep confirms; all
  "mirror" hits in `src/` are sprite draw-flips).
- Sokoban push is generic-by-type: `isPushable` =
  `TYPE_BOULDER|TYPE_ICECUBE` (`src/game.cpp:1484`), recursive
  `pushChain` (`src/game_ai.cpp:1489-1516`); a new pushable = one
  whitelist entry + a `handleXxx` case.
- Boss damage has exactly three call sites into
  `CBoss::sustainDamage` (`src/boss.cpp:489-524`): ice-cube contact
  (flag-gated, `src/game_ai.cpp:391`), barrel blast splash
  (`src/game_ai.cpp:1354`), fire column (`src/game_ai.cpp:1189`).
  Crushers/pistons hurt only the player (`src/game_ai.cpp:1054-1059`).
  No bullet-vs-boss channel.

Docs history: mirror tile pre-specified (`offense-by-proxy.md` 16-18);
no prior plan anywhere mentions trail-loop attack or trap stealing;
`boss-verb-curve.md` leaves hold/lever/lure/reflect/freeze-time unowned.

## 1. Mirror block — cheapest, already designed

Shot-bouncing pushable block. `offense-by-proxy.md` lines 16-18 already
specify it ("deflects boss bullets 90 degrees in their row/col ...
aiming = Sokoban under fire; bullets shatter mirrors = finite, visible
ammo") and `boss-verb-curve.md` line 8 reserves **reflect** as a per-boss
verb. Doctrine rulings are on record: mirror/prism passes the provenance
test (`noncombat-design-doctrine.md` 27-29) and "mirror" is a named
diegetic noun (line 50).

Existing hooks (nothing new has to be invented):

- Pushable set: `CGame::isPushable` (`src/game.cpp:1484`) is a type
  whitelist; recursive `pushChain` (`src/game_ai.cpp:1489`) and the
  player-blocked-path push (`src/game.cpp:233`) come free for a new
  `TYPE_MIRROR` actor (pattern: `TYPE_BOULDER`/`TYPE_ICECUBE`,
  `src/sprtypes.h`).
- Deflect: `CGame::handleBullet` (`src/game_ai.cpp:1407-1482`) moves the
  bullet one tile per tick and detonates on block — the 90-degree reroll
  is one case there, keyed on the mirror actor found via `findMonsterAt`.
- Shatter: barrel-style `health` + `blastRadius`-adjacent damage path.
- Gap: **no direct bullet-vs-boss damage exists** (only ice-cube contact,
  barrel splash, fire column reach `CBoss::sustainDamage`,
  `src/game_ai.cpp:391/1354/1189`). The redirect only bites once a bullet
  hit on a boss hitbox test (reuse the `blastRadius` hitbox pattern,
  `src/game_ai.cpp:1335-1355`) is added — one new `sustainDamage` call
  site, gated by a new `BOSS_FLAG_*` knob like the `BOSS_FLAG_ICE_DAMAGE`
  precedent (`src/bossdata.h:64`).

Skipped by design: per-angle reflection, laser/beam anything. Row/col
90-degree rule only, per the brief.

## 2. Stolen trap — right idea, four new subsystems

Grab an armed freeze trap off the floor, drop it in the boss's path; the
frozen window is the damage window. Doctrinally ideal: traps are exactly
the authored-level provenance the doctrine blesses (`ea`/`eb`,
`noncombat-design-doctrine.md` 17), a trap is a diegetic noun, and
grab/drop is the already-promised verb set (line 12/37: "drop (place an
item on a cell)").

Engine reality — each of these is real work, and none exists yet:

1. **Traps are tile attrs, not objects.** `ATTR_FREEZE_TRAP` (0xea) is an
   attr byte erased on step: `consume` → `manageTrigger` →
   `m_map.setAttr(x,y,0)` (`src/game.cpp:413-436`). "Grab" = convert the
   attr into a temporary carry state and clear the byte.
2. **Nothing carries anything.** No inventory, no pick-and-carry anywhere
   in `src/` (TYPE_PICKUP is consumed instantly, `src/game.cpp:291`).
   The `drop` verb must be implemented from scratch; the stolen trap is
   its first user. Carried state on `CActor` = serialized-state change →
   `ENGINE_VERSION` bump + `EXPECTED_VERSION` in `tests/t_game.cpp`
   (AGENTS.md BUG-H12 ritual).
3. **Only the player triggers traps.** `manageTrigger` has exactly two
   callers, both player paths. Monsters stepping traps is a new hook;
   bosses are a third: `CBoss` is not a `CActor`, moves on its half-tile
   grid (`BOSS_GRANULAR_FACTOR`, `src/boss.h:134`), and its step routine
   (`src/boss.cpp:67-83`) never consults attr effects.
4. **Bosses cannot be frozen and a freeze window buys nothing today.**
   `freezeActor` type-gates bosses out (`src/game_ai.cpp:1201-1206`); the
   approved-but-deferred sketch is `docs/plans/archive/actor_freeze_concept.md`
   §160-175 (mirror the Phase-1 pattern into `CBoss`, per-boss
   immunity flag, shortened stagger). And "frozen ⇒ takes damage" needs a
   new damage channel — simplest: while frozen, the existing three
   channels (ice/barrel/fire) land freely, i.e. the freeze *is* the
   window, which is exactly the suggestion's promise.

Note: do **not** fold this into `traps-ini-plan.md` (`CTrap` = large
moving traps, attr band 0xd8-0xdf, explicitly scopes out attr-step traps,
and rules "do not modify `CBoss`" for *its* scope). Boss freezing needs
its own maintainer ruling since it touches `CBoss`.

## 3. Trail loop — blocked by doctrine, not by engine

Technically it is cheap as the suggestion guesses: player movement is
discrete tile steps (`CGame::move`/`playerMove`, `src/game.cpp:183/2832`),
so a loop is a small ring buffer of visited cells, loop-close is "step on
a cell already in the ring", and the interior is an outside-flood-fill on
the tile grid (the `FlowField` machinery in `src/ai_path.cpp` is the
closest existing tool; no point-in-polygon utility exists, and on a grid
none is needed).

But it fails the two accepted doctrine tests:

- **Provenance** (`noncombat-design-doctrine.md` 12-21): the damage that
  kills inside the loop is imported by the player's own body-path.
  Nothing in the room pre-contained it. This is the same failure shape as
  melee — the player *is* the weapon.
- **Diegetic** (lines 44-51): a "fading trail that damages" is an aura.
  Meters, auras and bare timers are the named failure class; there is no
  noun that plausibly lies in the dungeon.
- Verb-set rule (line 40): "trace a loop" is a new offensive verb, not
  {move, push, tap, hold, drop}.

Engine cost aside, shipping it would be the first mechanic to break a
rule the two parent briefs were written to hold. Do not implement as
pitched. Reformulation that could pass: the trail must *route*
pre-existing damage, not *be* the damage — e.g. spilled powder/ oil from
a room source that ignites when the loop closes near the room's fire
column, or a water trail linking the flood gate to the boss cell. Then it
is a Feint-family lure mechanic (offense-by-proxy line 31) with extra
parts, and the loop becomes positioning, which the doctrine likes.

## 4. Against the briefs' existing menu

Scored vs. the catalog in `offense-by-proxy.md` (mirror tile, jar,
flywheel, catapult, contested supply, feint),
`noncombat-design-doctrine.md` reductions (bait, charm, pulley) and the
unassigned verb-curve slots (**hold, lever, lure, reflect, freeze-time**).

| Mechanic (source) | Verb slot | Engine cost | Status |
|---|---|---|---|
| ice cube / barrel / pads+auto-wall | push / place-tap / hold | — | shipped |
| mirror tile (offense-by-proxy) ≈ *mirror block* | reflect (open) | small | same idea twice — merge |
| feint (offense-by-proxy) ≈ trail loop's promise | lure (open) | small | supersedes trail loop |
| bait / charm (doctrine) | drop / lure | small-med | need the `drop` verb |
| pulley (doctrine) | lever (open) | medium | unclaimed |
| catapult / flywheel (offense-by-proxy) | place-tap variants | medium | no new subsystem |
| jar (offense-by-proxy) ≈ *stolen trap*'s twin | drop | med-large | shares carry infra |
| **stolen trap** (this feedback) | freeze-time (open) | large | 2 of 4 subsystems shared with jar + L13 ice |
| contested supply (offense-by-proxy) | scarcity layer | large (boss counter-target AI) | biggest in catalog |
| **trail loop** (this feedback) | none — invents "trace" | medium | bomb redux; rejected precedent |

Key comparisons:

- **Mirror block is not a new mechanic.** It *is* the offense-by-proxy
  mirror tile (lines 16-18), independently re-pitched. Nothing to merge
  in code; the feedback's only delta is "shots bounce off it", which the
  90-degree row/col rule already covers. Treat the second pitch as
  demand confirmation for the unassigned **reflect** slot.
- **Stolen trap is the catalog's missing keystone.** The doctrine
  promised the `drop` verb (line 12/37) but no proposed mechanic had a
  customer for it; the trap pitch and the jar pitch are two customers
  for one carry/drop subsystem. It also independently fills the open
  **freeze-time** slot and reuses both the deferred boss-freeze sketch
  (`actor_freeze_concept.md` §160-175) and the L13 frozen-floor plan
  (`boss-verb-curve.md` 41-46). Highest shared-infra payoff in the whole
  catalog — the large cost is mostly infrastructure later mechanics need
  anyway.
- **Trail loop is feint with extra parts, and the extras are the
  illegal part.** Its selling point — "dodging and attacking become the
  same move" — is exactly what the feint (offense-by-proxy line 31-33)
  delivers via "the player's own tile lures charges", which the doctrine
  calls free (line 32: lure = pathfinding goal). Trail loop's delta over
  feint is self-imported area damage = the same rejection shape as bombs
  (`noncombat-design-doctrine.md` 82-83). If the maintainers want the
  loop's *feel*, adopt feint into the lure slot; keep the powder-trail
  reformulation (§3) as the only legal route to "draw a shape as a
  weapon", and note it is diegetically a *drawn fuse* — the doctrine's
  own named bomb-replacement family (fuse-chains over barrels).
- Cost ranking among the three: mirror < trap < trail in raw engine
  cost, but mirror < trap << trail in cost-adjusted doctrinal value,
  since trail's cost buys a rule break.

## 5. Cross-reference with the other mechanic lists in `docs/`

Beyond the briefs (§4), these lists in `docs/` register mechanics and
constrain the three pitches:

### `spec/gamespec/mechanics.txt` — the game-mechanic overview registry

The shipped world vocabulary (consumables, diamonds, chute, ice cubes,
exploding barrels, water/swamp, boat, boulder, dragon egg, keys/doors,
monsters, vine, mushrooms, fruits, scrolls, treasures, stop,
enter/exit). **None of mirror block, pickable trap, or trail is
registered** — adoption means a new row here (world noun + verb line).
Non-obvious adjacencies:

- **`stop` ("deny monster access")** — the mirror block is *mobile
  `stop`*: same deny-access semantics, pushable. Monster routing is
  already first-class doctrine ("monsters are hazards to be routed",
  `noncombat-design-doctrine.md` 74), so a mirror earns its keep even
  in rooms with no boss bullets. No new mechanic needed for this half;
  it comes free with the actor being solid.
- **`vine` ("damage player, can swallow other monsters")** — the only
  registered world object that already damages things on its own. If a
  freeze-window damage rule wants a fourth channel that is diegetically
  in the room, vine-vs-boss is the one already in the registry
  (see open question 3). Also the natural burn-target for the
  powder-trail reformulation (§3).

### `spec/gamespec/attr.txt` — attribute byte table

Registers `ea` freeze trap / `eb` trap / crushers `d0-d7` / boss spawn
`b0-b7` / `e0-e9` idle-until-contact / `f0-ff` messages. Notes:

- **Drift found:** `ec` poison trap (`src/attr.h:43`, shipped per
  `archive/poison-damage-plan.md`) is missing from `attr.txt`. Flagged
  for the spec owner; not amended here (compliance-hash rule — verify
  before touching spec modules).
- `traps-ini-plan.md` reserves `d8-df`; a pickable-trap variant should
  either reuse `ea` with an actor-side flag or take a *new* band — not
  widen `ea` semantics mid-byte (AGENTS.md version-branch rule spirit).
- The mirror needs **no attr band**: boulders/ice cubes/barrels are
  `tileDefs`-driven actors (`src/tilesdata.cpp:261`), so a mirror tile
  id follows the boulder pattern.

### `spec/gamespec/tile-table-limits.md` — table caps

A mirror tile id lands under `TILES_TOTAL_COUNT = 0xa5` (main-layer
`tileDefs`) — room exists, but adoption appends to that table (and both
asset trees, per `boss-skill-recipe.md` §2 shipping rule). New `TYPE_*`
sprite ids must be **appended** in `src/sprtypes.h`, never inserted:
actor `type u8` is in the save wire record (same shift-hazard lesson as
`enum Fx`, `boss-phase-landscape.md` §Fx).

### `plans/ai-projectile-trajectories.md` + `archive/generic-bullet-trajectories-spec.md`,
`archive/skill-bullet-payload-plan.md`, `archive/raycast-bullet-plan.md`

The bullet line of development. Ground truth it pins: straight bullets
"step along their `aim`", homing bullets run `followPath` with the
`bulletSpec_t::algo` — and "there is no velocity vector ... anywhere in
src/" (confirms §0: trail loop and mirror-deflect both start from zero
shared state with bullets). Consequences:

- The mirror's 90-degree reroll is literally *rewriting the bullet's
  `aim`* — trivial for straight bullets, and the pending trajectories
  plan must be told mirrors mutate `aim` before it grows velocity-style
  motion, or the two plans diverge.
- **Homing bullets need a ruling** (new open question 8): re-run
  `followPath` from the mirror cell, or declare mirrors deflect
  straight shots only (recommended: straight-only v1, mirrors do not
  exist to nerf homers).

### `plans/pressure-point-exploration-plan.md` + `briefs/automators.md`

The automator/pressure-pad machinery. Two uses here:

- Its **`m_monsterGrid` O(1) per-cell occupancy lookup**
  (`src/game.cpp:957`, cited at that plan's §2) is exactly the hook
  "monster steps on trap cell" needs — Phase C item 3 reuses shipped
  lookup infrastructure, it does not invent one.
- Pressure point itself fills the doctrine's open **hold** verb slot;
  no conflict with any of the three pitches.

### `spec/gamespec/boss-skills.md`, `boss-verb-curve.md` L13,
`archive/new_boss_skill_ice_spike.md`

`ICE_SPIKE`/`freeze_on_hit` already make the L13 Beholder the freeze
themed boss. The stolen trap's "boss freezes itself" exam belongs to
that line (verb curve phase 2 already turns L13 into an ice arena) —
Phase C should be scheduled against L13, not a new boss.

### `plans/exploration_plan.md` (open exploration, no action)

The unified half-tile movement proposal. If it ever lands, trail ring
buffers and trap step-hooks get finer grids under them — none of
Phases A-C depend on the 16px-step guarantee in a way that can't be
re-checked then, but Phase B (carry on `CActor`) should not start while
that exploration is being acted on without a re-read of `CActor`.

Net: `mechanics.txt`/`attr.txt` show none of the three was ever
registered; `tile-table-limits.md` and the `sprtypes` append rule give
the phase-A versioning chores; the projectile plans need one interaction
ruling (open question 8); the automator plans hand Phase C a free
occupancy lookup and confirm nothing collides with pressure point.

## Sequenced action plan (pending verdict)

1. **Phase A — mirror block** (small): `TYPE_MIRROR` actor + `isPushable`
   entry + deflect case in `handleBullet` + shatter health + bullet-vs-boss
   `sustainDamage` gate + valstore constants (per
   [../briefs/valstore-settings.md](../briefs/valstore-settings.md)).
   Assign it to a boss as the **reflect** verb exam per the verb curve.
   One small test suite.
   **Art finding (2026-12-15):** no mirror art exists in the 165-tile
   set (`enum Tiles`, `src/tilesdata.h`) or the private data repo
   (montage of closest in-repo candidates reviewed: `TILES_ICECUBE`
   0x75 / `TILES_BOULDER` 0x41 silhouettes; `TILES_SHARD1-5` 0x7c-0x80
   free stand-ins for the shatter remains). Maintainer ruling
   2026-12-15: no in-house mirror art; online acquisition is the path.
   **Online hunt results** (assets downloaded to
   `/tmp/opencode/mirrorhunt/`, verified by eye + license page):
   - **OGA `magic-mirrorportal-pixel-sprite` — CC0.** `MagicMirror.png`
     256x256, 8-frame arced-oval mirror/portal animation, dark rim +
     glowing face. Frames are ~32x32; halve to 16x16 and recolor.
     Closest read of "mirror" + CC0 + remix-free. Top candidate.
   - **OGA `496-pixel-art-icons-for-medievalfantasy-rpg` — CC0.**
     contains `I_Mirror.png` (34x34 padded, ~16x16 hand mirror).
     Reads as a *held* mirror, not a floor block — usable as the
     carried-item icon when the jar/trap phases want an inventory glyph.
   - **OGA `loyalty-lies-items-town-props` — CC-BY** (Heather Harvey /
     cind_rella). Beautiful arched gold-frame mirror, but it is a
     multi-cell prop (~2x2.5 tiles), needs a true 16x16 rework.
   - **OGA `wall-with-mirror` — CC-BY.** Wall décor, ~35px tiles; wrong
     size/role. Pass.
   - itch.io furniture packs with mirrors (ertylerex `16px Furniture
     Set` CC-BY-SA — SA contaminates the GPL asset tree, avoid;
     `kepx Interior Assets RPG`, `antarcticbees`, `michelclauwaert
     Cozy Interiors`, Biruk Okami — all forbid redistributing raw
     assets, which a repo/installer data tree does, avoid; michel-
     clauwaert is also AI-generated).
   Ritual per the `UnlockDoor.ogg` precedent: record URL, license,
   hash and (for CC-BY) attribution in `docs/ASSET_LICENSES.md` at
   ingest; ship into BOTH asset trees (setup/data + private data repo),
   per `boss-skill-recipe.md` §2. Placeholder fallback if the hunt
   stalls: boulder/icecube frame + `ponytail:` marker.
2. **Phase B — drop verb** (medium, reusable): minimal carry/drop on
   `CActor` (1 held slot, draw = piggyback sprite), `ENGINE_VERSION` +
   `t_game.cpp` bump. This lands the doctrine's promised verb even if the
   trap idea later stalls.
3. **Phase C — stolen trap** (medium): pickable `ATTR_FREEZE_TRAP`
   variant, monster + boss step-trigger hooks, boss freeze state per the
   `actor_freeze_concept` sketch, freeze-window damage rule. Needs the
   `CBoss`-touch ruling first.
4. **Phase D — trail loop**: design-only until a diegetic, provenance-
   clean reformulation is accepted. No code.

## Open questions for the maintainer

1. Verdict on each idea (adopt / adopt-revised / reject) and on the A→D
   ordering.
2. Phase C touches `CBoss`; `traps-ini-plan.md` ruling 1 ("do not modify
   `CBoss`") was scoped to `CTrap` — confirm boss freezing may proceed on
   the `actor_freeze_concept` §160-175 pattern.
3. Freeze-window damage rule: frozen boss takes the existing
   ice/barrel/fire channels freely, or a dedicated new channel?
4. Trail loop: reject outright, or keep a reformulation ticket open
   (powder-trail-to-fire-column sketch above)?
5. Which boss owns the mirror exam (verb curve currently has
   place/push/place; reflect is unassigned)?
6. Trail loop alternative: adopt the briefs' existing **feint** into the
   open lure slot instead of reformulating the trail?
7. Bundle the **jar** into Phase B as the second customer of the carry/
   drop verb, or keep Phase B trap-only until the trap ships?
8. Mirror vs **homing bullets** (`ai-projectile-trajectories.md`): re-run
   `followPath` from the mirror cell, or deflect straight-aim shots only
   (recommended: straight-only v1)?
9. `spec/gamespec/attr.txt` is missing `ec` poison trap — fix the spec
   table in this cycle (with compliance-hash update), separately, or
   leave to the spec owner?
