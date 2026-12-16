# Exploration 

> **DEPRECATED 2026-12-15 (maintainer ruling).** P-1 through P5 all landed
> (git `014d83e` → `c168cbf`). Findings F1–F8 remain valid; some of the
> goals explored here have been implemented in other plans (renderer split
> → [`renderer_split_plan.md`](archive/renderer_split_plan.md); player-state
> enumeration →
> [`archive/identity_reconciliation_p5_player_states.md`](archive/identity_reconciliation_p5_player_states.md)),
> while others are not a priority at the moment (C8b turn sequencer —
> design retained here; 8-aim; sub-pixel storage). The document is
> retained as the historical record and is no longer maintained. The
> go-forward behavior gate is [`determinism_harness.md`](determinism_harness.md)
> (H2 closed 2026-12-15: tile-trace bit-identical across the epoch).

only explore this problem space. never take action without user authorization.

only use one agent at a time to probing due to server limitations.

## facts
game uses a 2D 16px grid for primary (main) and secondary layers.

players and actors are bound to this main 16px pixel grid (tile grid).

game uses a 24 ticks per second clock.

every time metrics in the game scale with tick units. for example, sprite speed 3 means one move every  1/3 of 24 ticks (8 ticks). animation, respawn, delays all follow the same pattern. eveb game ui like menus and transition screens. everything is calculated in ticks units.

bosss live in separate system on half tile units. bosses can mvoe 1/2 tile (8px) at a time. they are constrained to be sized in multiple of 8px. boss have their own animation subsystem and collision handled through hitbox collisions. implemented CBoss class.

mobs monster, barrels, bullets, environmental hazzars, objects are all bound to the 16px grid (tile).  they rely on ticks and can only move 1 wholle tile at a time. they can occupy only one tile. early sfx use this same system. their core implementer is CActor. early monsters used a wall hugging algorithm for movements.

both CBoss and CActor share a common ancestor in absctract class ISprite. all ISprite derivative can use 14 different movement algortythm as supplements.

new fx are bound to an half-tile boundary and are implement through a completly different system. 

## proposal unified system

key notes

- keep the 16px tile grid for map data storage. 

- explore Player and Actor moving on an half-tile grid. possibly smaller granual

- confine monsters/actors to moving from tile to tile (16 pixel matrice). no intermediate directional swtich

- explore the implication of half-tile movement on tick subsystem.

- develop strategy to preserve speed scaling 

- unify old and new sfx/fx system 

- combine actor, player and boss. same animation system. same drawing code. actor no longer bound to 16px

- CActor m_x and m_y would be uint16_t to accommodate the extra coordinates space.

## finding

Code probe of 2026-11-27 (read-only; file refs are current HEAD).

### F1. Coordinate reality — three spaces, no sub-tile anything

| Entity | Storage | Unit | Granular factor |
|---|---|---|---|
| CActor (mobs **and** player) | `uint8_t m_x,m_y` (actor.h) | full tile | `ACTOR_GRANULAR_FACTOR = 1` |
| CBoss | `int16_t m_x,m_y` (boss.h) | half tile | `BOSS_GRANULAR_FACTOR = 2` |
| fx_t (new FX) | world pixels (gamesfx.h) | px | n/a |
| legacy sfx_t | `int16_t` tile coords | tile | 1 |
| camera `m_cx/m_cy` | half-tile space | half tile | 2 |

- `ISprite::x()/y()/pos()/getGranularFactor()` are per-implementation scales —
  the same interface silently means tiles for actors, half-tiles for bosses.
- `CActor::move(int16_t,int16_t)` clamps to `UINT8_MAX`: sub-tile actor
  positions are structurally impossible today, and maps >255 tiles are too.
- Nothing interpolates. FX entities are the only pixel-granular objects and
  never participate in pathfinding.

### F2. Actor identity lives IN the map, not in the actor

`CActor::move()` (actor.cpp ~L262) is a **tile-cell rotation**: the actor's
visual identity is the map cell it occupies (`map.at(m_x,m_y)` tile travels
with the entity; vacated cell gets the carried ground tile). Consequences:

- `gatherSprites` draws a mob by reading `map->at(monster.x(), monster.y())`.
- The player is drawn by a `TILES_ANNIE2` tile stamp; canonical player lookup
  is `m_map.findFirst(TILES_ANNIE2)` (game.cpp).
- Monster occupancy is `m_monsterGrid`, keyed by full-tile `toKey()`.
- `followPath` has a guard to never swap the player's stamped cell
  (ai_path.cpp ~L1722).

**This is the single biggest obstacle to sub-tile movement.** The invariant
"exactly one map cell *is* the entity" breaks the moment an entity sits
between cells. It touches serialization (uint8_t wire fields → ENGINE_VERSION
bump per AGENTS.md), the recorder, the monster grid, and map save format.

### F3. The tick model is uniform — this part already agrees with itself

- One clock: `TICK_RATE = 24` (duplicated in engine.h and gamemixin.h),
  counter `m_ticks` in CGameMixin.
- Every speed is an integer **ticks-per-step divisor** (`ticks % N == 0`,
  lower = faster): player (`FAST=2`/`DEFAULT=3`), mobs (`TileSpeed` enum →
  `speeds[]` modulo table in game_ai.cpp), bosses (`ticks % boss.speed()`),
  bullets (`ticks % def.rate`), animation (`ticks % speed_anime`, tiles and
  player frame on `% 3`).
- Camera speed is *derived*: `cameraSpeed() = max(playerSpeed()-1, 1)`.
- The new FX system runs a **second free-running clock** `m_fxTick`
  (game.cpp), deliberately not the gameplay tick, not serialized.
- There is no accumulator, no fractional speed, no px/tick quantity anywhere.
  Halving step size at equal tile/speed = halving the divisor, or moving every
  other step twice per gate. Boss factor-2 space is effectively a working
  proof-of-concept of that doubling, but even bosses have no fractional
  positions — factor 3+ (the "possibly smaller granual" idea) is a different
  beast: it needs a real position accumulator.

### F4. Pathfinding is already granularity-agnostic

`TilePath` enum has 14 values; `ai_path.h` implements 13 algorithms. All of
them scale the search grid by `sprite.getGranularFactor()` (pattern repeats
~14× in ai_path.cpp), so boss and mob already share identical search code at
different scales. `CPath::followPath` is the single commit point and branches
only on `isBoss()` (boss moves directly; actors go through
`shadowActorMove` to maintain `m_monsterGrid`). **This is the existing
unification seam — widen it, don't reinvent it.**

Non-AI movement is fully tile-quantized though: wall-hugging `findNextDir`
(16-entry aim table), patrol posts, TileAI sticky/round/focus flags.

### F5. Collision is two systems, split exactly along the actor/boss line

- Actor/player: tile lookup — `CGame::translate` + `scanPos` (layer flags
  Solid/Water/Deadly/Sticky + quarter-corner granular bits) + TileDef type
  switch. Player and mobs share this path 100%.
- Boss: rect-vs-tiles — half-tile `hitbox_t` rects, newly-covered-tile scan
  via `m_solidCheck` fn-pointer, `testHitbox1` converts half-tile rects to
  tile ranges. MAIN hitbox doubles as the draw anchor.

Actors moving to half-tiles would need the boss-style rect check (a half-tile
entity spans up to 4 cells) or a granularity-aware `scanPos`. The boss path is
the more general one.

### F6. FX/SFX: two systems sharing literally nothing

- Legacy `sfx_t`: tile coords, timeout countdown, drawn as **fake tiles**
  injected into the sprite gather loop; Sfx IDs ≥ 0xf0 share the tile-ID
  number space and the animz frame tables.
- New `fx_t`/`fxData_t`: pixel anchors, static `g_fxData` table, own sheet
  (`m_fxSheet`), own clock, front/back layers, telegraph system, px hitboxes
  relative to center anchor.

No shared spawn call, clock, coordinate space, frame source, or draw path.
Unification is a port of sfx_t onto fx_t (the newer system already accepts
tile args via `spawnFx` and converts), plus freeing fx from `m_fxTick` onto
`m_ticks` if tick-based speed scaling must apply to FX too.

### F7. Drawing: four paths, one duplicated

1. Base tiles: 16×16 grid loops with half-tile scroll compensation
   (`m_cx & 1` offset hacks).
2. Player: not a sprite at all — special-cased inside `tile2Frame` for
   `TILES_ANNIE2`, and **re-implemented** in `EngineHW::getMainLayerTile`
   (engine_hw.cpp is a copy-paste fork of this logic).
3. Mobs + legacy sfx: aim-indexed 16×16 animz frames via `gatherSprites` /
   `calcSpecialFrame`, tile-culled.
4. Bosses: `drawBossses`, own 8px-grid (`GRID_SIZE = 8`) pixel rect math,
   aims-mirroring frame math, hitbox-as-anchor, health bars.
5. FX: `drawFx`, pixel anchors, arbitrary frame sizes, own clipping,
   interleaved back/front around the sprite pass.

Player animation state is `m_playerFrameOffset` (engine-side, serialized),
NOT `CActor::m_frame` (used only for egg hatching). Three animation state
owners: engine, CActor, CBoss.

### F8. Implications for the proposal bullets

- *Keep 16px map storage*: safe; map/layer untouched by anything except the
  identity-in-map coupling (F2) and sfx tile-ID namespace overlap (F6).
- *Player/Actor on half-tile grid*: the cost is F2 (de-couple identity from
  the map cell — actor must own its tileID, map must stop stamping
  TILES_ANNIE2/monster cells), serialization bump, and m_monsterGrid
  half-tile keys. Pathfinding (F4) absorbs granularity for free.
- *Monsters tile→tile only*: falls out naturally — keep their divisor gates
  and factor 1; only their collision must tolerate sub-tile players/bullets
  (use boss-style range checks at the shared seam).
- *Tick subsystem implications*: speed constants are all divisors (F3).
  A half-tile player at the same px/s moves every `playerSpeed()/2` ticks —
  divisor 1.5 is not representable, so either the tick domain doubles
  (48 sub-ticks) or speed semantics change to a step accumulator. Camera's
  `playerSpeed()-1` derivation must be re-derivable at the new scale.
- *Preserve speed scaling*: all constants live in TileDef/bossData/player
  enums (generated tilesdata.cpp + bossdata.h); a factor-2 change is a data
  migration + AI recalibration (distance_chase/attack thresholds are in
  tiles and assume the current step rhythm).
- *Unify sfx/fx*: port legacy onto fx_t (F6); small once sfx stops being
  fake tiles.
- *Combine actor/player/boss render+anim*: possible, but must retire the
  TILES_ANNIE2 stamp path in **both** gamemixin and engine_hw, move player
  frames into the actor, and adopt one anchor convention (boss MAIN-hitbox
  anchor vs tile-center vs fx-center are three different anchors today).

## conclusion

Drafted 2026-11-27. Exploration only — no implementation authorized.

**Verdict: the unification is viable, and cheaper than it looks, because
three of its pillars already exist** (shared `ISprite` pathfinding that is
granularity-agnostic, a shared actor/player collision path, and a working
half-tile precedent in CBoss). The one true redesign is detaching entity
identity from map cells (F2). Everything else is migration.

### C1. Granularity decision: half-tile (factor 2). Factor >2 is rejected for now.

Half-tile is the only lattice that is *already spoken* by three subsystems:
bosses, camera, and the new FX boundary rule. Pathfinding scales by
`getGranularFactor()` and absorbs it for free. Anything finer (factor 3+)
needs fractional positions and a position accumulator, which no subsystem
has, and which would break the 8px/16px alignment the draw and hitbox math
assumes. Revisit finer granularity only when a concrete need (e.g. smooth
aiming offsets) appears.

### C2. CActor positions widen to uint16_t half-tile coords (maintainer ruling).

Required, not optional: a half-tile axis spans `2 * width`, exceeding
`uint8_t` for maps >127 tiles, and today's `UINT8_MAX` clamp becomes a
correctness bug the moment the unit halves. Aligns CActor with CBoss's
`int16_t` scale. This is serialized-state: wire fields, `m_monsterGrid`
keys, recorder, `ENGINE_VERSION` + mirrored `EXPECTED_VERSION`
(tests/t_game.cpp) all bump together (AGENTS.md BUG-H12 rule).
Version ruling: the unified change set bumps `ENGINE_VERSION` from the
current `(0x0200 << 16) + 0x0012` (0x02000012) to **0x02010000** — a
feature-level bump signalling the sub-tile actor record, one bump covering
C2/C3/C5 together. The mismatch check in `CGame` (game.cpp ~L1346) rejects
old saves as written, so no actor-record compat branch is required; map
files keep their own independent versioning and are unaffected.

### C3. Phase 0 (the enabler): identity moves into CActor via `m_tileID`; stamps stripped at import (maintainer rulings).

> Probe 2026-12-01 (HEAD `1b2c829`): P0.1 landed (`m_tileID` exists,
> wire-mirrored, `ENGINE_VERSION` 0x02000013). Full identity-mutation
> audit and the ISprite/CBoss/Fx/sfx class-model reconciliation:
> [`identity_reconciliation.md`](identity_reconciliation.md).

- **CActor gains `m_tileID`** — the exact type variant, today read back from
  `map->at(m_x,m_y)` at draw time.
- **The `m_pu` member is removed; `getPU()` survives as a derived
  accessor returning up to 4 tileIDs.** `m_pu` is the *under tile* carried
  by the cell rotation solely so the vacated map cell could be restored —
  the carry exists only because identity lived in the map. Once stamps are
  stripped and the rotation is retired, under tiles never move: `getPU()`
  computes its answer from the map at call time, never from stored state.
  On the half-tile lattice a full-tile entity straddles **2 under tiles on
  one offset axis, up to 4 when offset on both**, so the contract is an
  array view of up to 4 tileIDs. Callers that today assume one tile pick
  their rule: dominant (containing the center cell) for single-answer uses
  like swamp, ANY for hazards (water/deadly/sticky); movement support
  stays with the existing `scanPos` quarter-corner GranularUL/UR/DL/DR
  bits, which already sample sub-tile points.
  Dropping the member is a CActor data-structure change → rides the same
  serialization/`ENGINE_VERSION` bump as C2 (AGENTS.md BUG-H12 rule).
- **Map format unchanged**: actors stay authored as tiles. `spawnMonsters()`
  already imports them from the main layer at load; the ruling extends the
  import-and-strip pattern bosses/crushers/automators already use to
  monsters and the `TILES_ANNIE2` player stamp. Runtime layers are working
  copies; the serialized format keeps its stamps — old and new saves load
  through the same reader, no format migration needed.
- **Consequences of runtime stamp removal:**
  - `canMove`'s occupancy-via-`def.type` map test (actor.cpp L196-200)
    goes away — occupancy becomes purely the grid cache (C5).
  - `gatherSprites` iterates the actor list reading `m_tileID`, not
    `map->at(x,y)`; the `TILES_ANNIE2` branch in `tile2Frame` *and* its
    `engine_hw.cpp` fork lose their data source;
    `findFirst(TILES_ANNIE2)` dies in favor of `m_player`.
  - Stage re-entry respawns for free (re-import from pristine map data).
  - Saving/exporting **re-stamps survivors onto the main layer** so level
    files round-trip in the existing unmodified format (savegames
    themselves restore the actor list directly — see verified note below).
- **Verified 2026-11-28 (code probe):** savegames serialize the actor list
  directly (game.cpp L1435/L1584), so save correctness does not depend on
  stamps; the re-stamp above exists for **level-file export round-trips**
  (mcxz-authored maps keep seeing actor stamps).
- `m_monsterGrid` re-keyed to the movement lattice (C5).

### C4. Tick model: keep 24 Hz; gate sub-tile movers on a derived 48 half-tick.

The divisor representability wall (F8, odd `playerSpeed` at half-steps) is
dissolved by defining the canonical rule as **"one sub-step every N
half-ticks"**, where the half-tick domain is derived (`m_ticks * 2 +
phase`) — no new clock, deterministic, serializable from `m_ticks` alone.

- Player/actor speed constants **carry over unchanged** and produce the same
  tiles/sec (verified: N old ticks = 2N half-ticks = 2 half-steps).
- **Concrete gate (D22).** Speed domain is the named `[speeds]` table in
  the mcxz source `data.ini` (EXTRAFAST=1 … EXTRASLOW=7). A speed-`N`
  half-tile mover takes a half-step on integer tick `t` when
  `(2*t) % N < 2` — stateless, pure function of `m_ticks`, same modulo
  idiom as the `speeds[]` table. Even `N` (NORMAL=4, VERYSLOW=6, bullet
  `rate=16`) collapses to the plain `t % (N/2) == 0` gate; odd `N`
  (FAST=3, SLOW=5, EXTRASLOW=7) distributes two half-steps per `N`-tick
  window (speed 3 → `H·H | H·H`). `N = 1` stays full-tile.
- **Rounding normalization rejected (D22).** "One half-step every
  `round(N/2)` ticks" (1.5 → 1) is not speed-preserving: every odd
  speed inflates (speed 3: 8 → 12 tiles/s, +50%; 5 → +25%; 7 → +17%)
  and player normal speed 3 would collapse onto FAST_PLAYER_SPEED 2,
  silently deleting the EXTRA_SPEED power-up. The exact gate costs one
  modulo and keeps every constant honest.
- `cameraSpeed() = playerSpeed()-1` re-derived in the same domain.
- **Bosses: clock unchanged (maintainer ruling).** They already step
  half-tiles on the 24 Hz domain, so their `speed`/`speed_anime` data is
  already calibrated in half-step units — no migration, no constant
  halving. The canonical half-tick rule governs newly-migrated sub-tile
  movers (player/actors); bosses simply keep the gate they have. Net
  semantics: constant N = N old-ticks per *full* step (mobs), N
  half-ticks per *half* step (player), N old-ticks per *half* step
  (bosses) — boss data's existing half-speed-per-unit calibration is
  intentional and preserved.
- Monster divisor gates, bullet `rate`, `speeds[]` table, and
  animation `% 3` gates stay on 24 Hz — monsters remain tile-paced (C5).

### C5. Collision: expand the actor-cache grid; boss rect path stays boss-only (maintainer ruling).

Actor-vs-actor collision stays tile-cache style. `m_monsterGrid` +
`findMonsterAt` remain the single occupancy interface, re-keyed to the
movement lattice: a full-tile monster occupies its 4 half-tile keys (or the
key encodes footprint), a half-tile mover checks the 1 key it enters. O(1)
per query, one container to change, no rect-vs-tile machinery for actors.
**Keys hold buckets, not single indices (D26)** — multiple CActors may
reside at one location; today's one-index-per-key overwrite bug (masked
only by `canMove`'s def.type occupancy enforcement, which P0 removes) is
fixed by the same upgrade. Adjacent full-tile mobs never share a key even
at factor 2 (a tile is exactly 2×2 half-keys), so exclusivity between mobs
becomes a rule at the call sites, not a grid invariant.
The boss `testHitbox1` rect scan stays reserved for hitbox creatures with
arbitrary footprints. `followPath`'s player-cell guard and `canMove`'s
occupancy-via-`def.type` test both die with C3's stamp strip; `m_pu`-based
ground queries become the 4-way under-tile accessor (C3). Tiles and bullets
on the 24 Hz grid never see a rect scan.

### C6. FX/SFX: legacy sfx_t ports onto fx_t; the tile-ID fake-tile path dies.

fx_t already accepts tile args and converts, so migration is call-site
replacement plus deleting the `≥0xf0` tile-ID namespace overload and the
animz-overlay render hack. **Corrected fact (probe 2026-11-28):**
`m_fxTick` is not a second clock — it increments once per gameplay tick
(game.cpp L617) and has exactly one consumer, the poison-aura loop frame
phase (L2103); FX lifecycles already run on gameplay ticks via the
per-instance serialized `fx_t.timer`. The open decision (Q1) is only
whether that one cosmetic phase counter retires onto `m_ticks` or stays
as a vestigial member.

### C7. One animation/draw path last, not first.

Merging player/mob/boss/fx rendering into one pixel-anchored sprite pass
requires: retiring the `TILES_ANNIE2` special case in **both**
`gamemixin.cpp` and `engine_hw.cpp`, moving `m_playerFrameOffset` into the
shared animator, and applying the anchor ruling (**top-left for CActor
sprites, custom box lists for new sprites — D20**; an earlier draft of
this section recommended the fx-style center anchor, superseded). This is
mechanical once C3 exists; attempting it before C3 means fighting the
map-stamp model in four places at once.

### C8. Root cause named: CActor wraps a tile — the reconciled record is `fxData_t` generalized.

Bullets are CActors, and CActor identity/movement/drawing all hang off the
tile (F2/F3), so everything in CActor's body — including projectiles that
have no business being tiles — is full-tile-bound. Lifting that limitation
is exactly what reconciling CBoss/CActor/sfx/fx achieves.

The unified per-type record already has a working shape: `fxData_t`
(gamesfx.h) — `sheet`, per-layer sequence `{base, count}`, `speed` (ticks
per frame, same unit as boss `speed_anime`), ONESHOT/REPEATABLE flags,
`ttl`, extents, `onEnd` callback. Extend it with **repetitions** (absent
today; boss seqs carry the concept) and it describes every animated
entity in the game:

| Today | Animation state described by | Becomes |
|---|---|---|
| fx | `g_fxData` | the record, as-is |
| boss | `bossData_t::sheet` + 5 `boss_seq_t` seqs + `speed_anime` | record + seq list |
| mob | `TileDef` + animz aim-indexed 16px tables + `speeds[]` | generated record (aim rows → seq list) |
| player | `m_users`, `aim * PLAYER_FRAMES + m_playerFrameOffset` | record with 8 aim seqs **× state axis (D17)**; `m_playerFrameOffset` becomes per-actor frame timer |
| legacy sfx (≥0xf0) | fake tiles in animz tables | records (C6 port) |

- **Derivation chain**: `m_tileID` → `TileDef` → sprite-record id. `m_tileID`
  stops being *just* "which 16px tile am I" and becomes "which sprite-class
  record do I render and animate from".
- Static table data, never serialized (same rule as `fxData_t`); only the
  per-instance frame timer lives on the actor — rides the C2 save bump.
- **Bullets: promoted to half-tile/half-tick in P3 (ruled 2026-11-28).**
  Once C8 frees bullet definitions from tile identity, projectiles ride
  the same half-tick gating as the player with `def.rate` carried over
  unchanged (same speed as today), and `RaycastBullet` pathfinding
  already scales by `getGranularFactor()`. Fight geometry stays honest:
  half-tile sources aim at half-tile targets.

#### C8a. CActor animation matrices the record must cover

Inventory of `g_animzSeq` (animator.cpp, 36 rows of
`{srcTile, startSeq, count, specialID}`) plus player/boss/egg paths
reduces to four families:

1. **Simple frame loops** — `base..base+count-1` modulo wrap, one shared
   step clock (`animate()` every 3 ticks). Mobs idle, tiles, looping sfx
   (`ANIMZ_DIAMOND`, `ANIMZ_FIRE`, `ANIMZ_HEART` 2-frame pulse).
   Record feature: `{base, count, speed, loop}` — the `fxData_t`
   REPEATABLE pattern, already designed.
2. **N-way aim matrices** ("2-ways" and up) — one block of frames
   partitioned into aim rows; the table encodes row count by
   `LEN/2`/`LEN/4` division (`ANIMZ_WLTEWORM`, `ANIMZ_ETURTLE` 2 rows;
   `ANIMZ_ZOMBIE` 0x20/4 = 4×16; `ANIMZ_SKELETON`/`ANIMZ_BABYDRAGON` 4×)
   and marks aimable mobs via `specialID != NO_SPECIAL_ID`; `DN/LF/RG`
   enum suffixes are the rows, with LF⇄RG available as mirror
   (`CBoss` `aims`/`mirror` is the same concept with explicit data).
   Record feature: seq list selectable by aim + a per-row mirror bit.
3. **Animated once** — clamp at last frame / end at `count*speed`
   (`fxFrameIndex` spec I4). `ANIMZ_EGG_HATCH` hatches via per-instance
   `m_frame` because the shared animator can't do once-per-actor —
   proof actors need per-instance seq state, not just the global step.
   Record feature: ONESHOT + end behavior (clamp | remove | `onEnd`
   callback) — already in `fxData_t`.
4. **Special-case animations** — everything today outside the seq model:
   zombie-style multi-state row blocks (beyond pure aim rows), player
   `m_playerFrameOffset` + hurt/frozen/god/rage/poison color masks,
   two-layer back/front explosions, automators (manual `animeSpeed`
   step), fx telegraphs.
   Record features: **state → seq selection** (not just aim —
   `boss_seq_t`'s 5 sequences are this shape already), color-mask
   modifiers as a renderer-level overlay of the same seq (never extra
   seqs), back/front layer slots (in `fxData_t`), and per-instance
   timers (in the actor, serialized).

Design consequence: **one record = sheet + seq list addressed by
{state, aim} + per-seq {base, count, speed, loop-mode, mirror}**; the
four families are data combinations, not code paths. Families 1-3 are
covered by `fxData_t` plus repetitions; family 4 needs the state key and
masks added before any path from today's four anim systems can be
deleted.

**Source data.** TileDefs and the animz build lists are authored in
`/home/cfrankb/toolkit/gcc/private_tools/mcxz/data.ini` (mcxz
generator). The aim matrices already exist there as per-direction
zip/png sets sharing one `.name` (insect1 / mushroom / skeleton /
babydragon `up|dn|lf|rg` entries) — the unified record is that
convention made data, and a generated record table would be a new
output of the same tool (feeds the deferred Q6a record-home decision).
Player state art for D17 is at least partly upstream already:
`users/annie-idle.zip` and `users/annie-boat.png` sit in the
`[out/users]` sheet list.

**Pipeline ruling (D23, 2026-11-28):** the hardcoded `g_animzSeq` rows
in `animator.cpp` (and successors like the generated record table) are
pushed out of code — the unified animation system is managed by
**config files auto-generated from `data.ini`** by mcxz, with engine
constants (animz/tile/speed enums) derived from the same source instead
of hand-mirrored headers. `bossdata.cpp`'s runtime text parsing is the
existing precedent for the loader side; the generated enums follow the
`tilesdata.cpp` generation pattern. The generated tables feed
`names.cpp`: a `kAnimz[]` table + `resolveAnimz()` join the existing
`kColors/kSounds/kPaths/kTiles/kFlags` resolvers (extend
`gen_names_tables.py` to cover the `animzdata.h` enum), so seq configs
and level data can name `ANIMZ_XXXX` symbols instead of magic numbers —
same convention as `.speed=NORMAL` and `.path=PATH_ASTAR` in `data.ini`.

#### C8b. Logical directional turns (maintainer ruling)

**Status 2026-11-28: explored, deferred to a later plan.** The design
below stands; no turn sequencer ships in P0-P5, so today's aim snaps
remain the shipped behavior throughout this plan.

A sprite may never jump between opposite aims — a turn must step through
adjacent aims: `L→U→R`, `L→D→R`, `U→R→D`, `U→L→D`. On the 4-aim cross
this is exactly "move one ring step toward the target, one intermediate
stop per turn". Current code violates it everywhere: boss facing is a
direct `setAim(facing)` snap (game_ai.cpp L404-415), mobs set aim from
the `g_dirs`/wall-hug tables with no turn model at all.

Consequences:

- Aim switching becomes a **turn sequencer** owned by the sprite record
  consumer (actor/boss instance): {current aim, target aim}, advancing
  one ring step per animation opportunity. `setAim()` callers request a
  target; only the sequencer commits an aim change.
- The N-way aim rows of C8a are the turn's visual payload: each ring
  stop renders its own row (or mirrored row), so the turn is *seen*,
  which is the point of the rule.
- On 180° reversals the rule allows two paths (via U or via D):
  **ruled 2026-11-28** — turn via the axis last moved on (recently moved
  up → via U, down → via D); no vertical history: grounded types via D
  (turn along the ground), flyers via U. Deterministic, no data field.
- **Turn cost deferred (ruled 2026-11-28):** turns are visual-only for
  now — movement proceeds at the mover's gate while the aim rows rotate
  through the ring stop. A turn-cost knob (gates consumed per ring stop,
  per-record) is parked for a later stage; do not build the field or
  code path until a creature actually wants weight.
- Interacts with half-tile movement (C4): sub-tile steps make aim
  changes more frequent; the turn sequencer is the throttle that keeps
  that visually coherent instead of flickering.
- **Aim model is 4-aim (maintainer ruling, D25):** UP/DOWN/LEFT/RIGHT.
  The `JoyAim` diagonal enum values and 16-entry `g_aims` tables are
  dormant surface, not a supported 8-aim model — moving to 8 aims needs
  new assets (aim-row frame sets for diagonal facings) and is deferred
  until then. The ring rule is exactly the 4-aim cross above.

### Sequencing

See **Overview** (P0-P5) — the dependency-ordered plan now lives there,
reflecting all ledger rulings.

### Ruled decisions ledger

This table is the **canonical ledger**: every ruling lands here, and
supersessions are tagged **Superseded** in the row being retired — read
any row standalone and you see its current force. Ruling details live
where the "Where" column points.

| # | Decision | Where |
|---|---|---|
| D1 | Half-tile lattice (factor 2); factor >2 deferred until a concrete need. **Superseded for actors by D30** (px storage, full-tile logical lattice); boss/camera factor-2 survives via D8 | C1 |
| D2 | `CActor::m_x/m_y` → `uint16_t` half-tile coords. **Superseded (unit) by D30 R2** — now `uint16_t` px; width/bump ruling stands, D3 unchanged | C2 |
| D3 | `ENGINE_VERSION` → **0x02010000**; old saves hard-rejected, no compat branch; `EXPECTED_VERSION` mirrors in same change | C2 |
| D4 | `CActor` gains `m_tileID` (exact type variant, actor-owned) | C3 |
| D5 | Map format unchanged; import-and-strip stamps at load; runtime layers are working copies; save re-stamps survivors | C3 |
| D6 | `m_pu` member removed; `getPU()` = derived accessor, up to 4 tileIDs | C3 |
| D7 | Expanded cache grid is the canonical actor collision; boss rect path stays boss-only; grid keys must widen to `uint32_t`. **Superseded (re-key/uint32 widening) by D30** — grid keeps tile keys, uint16 packing unchanged; boss-only-rect clause survives | C5 |
| D8 | Bosses: clock and data unchanged — already half-tile steppers at 24 Hz | C4 |
| D9 | Canonical rule for sub-tile movers: one sub-step per N half-ticks, domain derived from `m_ticks`; player constants carry over unchanged. **Superseded for actors by D30** (Bresenham px transit); after D30 the only sub-tile steppers left are bosses, covered by D8 | C4 |
| D10 | Logical directional turns: aim changes step one ring stop, never 180° snaps. **Implementation deferred to a later plan (2026-11-28)**; design retained in C8b | C8b |
| D11 | Monsters stay factor 1, tile→tile, 24 Hz divisor rhythm. Stands under D30 as the **logical** rhythm; px transit is presentation only | proposal + C4/C5 |
| D12 | Bullets promoted to half-tile/half-tick in P3; `def.rate` carries over unchanged. **Superseded (lattice) by D30/P3** — bullets px-transit, `def.rate` = ticks-per-tile carries over unchanged | C8, ruled 2026-11-28 |
| D13 | Push = full-tile transaction: `pushChain` unchanged, invoked only when the player's tile coord (x/2, y/2 — post-D30 px anchor: `x >> 4`) crosses into a pushable's tile | C5, ruled 2026-11-28 |
| D14 | Turn semantics for the deferred sequencer: visual-only turns (turn-cost knob parked); 180° reversal path = last vertical movement, archetype default grounded-via-D / flyer-via-U | C8b, ruled 2026-11-28 |
| D15 | "2 ways" = aim-row matrices only; no ping-pong playback mode until content wants a pendulum | C8a, ruled 2026-11-28 |
| D16 | Sheets: keep three sources (tileset / boss sheets / `sfx.png`), records carry a sheet id; atlas consolidation deferred | Q6b, ruled 2026-11-28 |
| D17 | Player record gets a **state axis** in P5 (not aim-only); state set to be defined; masks stay renderer overlays. P5 player migration is *not* required to be visual-neutral | Q7, ruled 2026-11-28 |
| D18 | Global tile animator is permanent: tile anim rows stay on the 3-tick shared-phase remap; only mob/sfx rows migrate to records. Per D23 its rows move from `g_animzSeq` code into the generated config | Q8, ruled 2026-11-28 |
| D19 | Mob loop anim phase stays global (`m_ticks`-derived, lockstep preserved); per-instance timers only for ONESHOT/hatch sequences | Q9, ruled 2026-11-28 |
| D20 | Anchor: **top-left** for CActor sprites; legacy hitbox = full 16×16 cell; sprite records may carry custom CBoss-style box lists for new sprites. FX keeps its center anchor as-is | Q10, ruled 2026-11-28 |
| D21 | Player stays out of the cache grid: special-case queries read `m_player` directly; grid remains monsters-only | Q11, ruled 2026-11-28 |
| D22 | Concrete half-tick gate `(2*t) % N < 2` (even N collapses to N/2; N=1 stays full-tile); rounding normalization (1.5→1) rejected — inflates odd speeds, merges player speed 3 into FAST 2. Speed domain 1–7 from mcxz `data.ini`. **Superseded (for actors) by D30** — gate machinery gone for actors (Bresenham px distribution); speed domain 1–7 stands | C4, ruled 2026-11-28 |
| D23 | CAnimator seq tables are pushed out of code: the unified animation system is **managed by config files**, auto-generated by mcxz from `data.ini`; engine-side constants (animz/tile/speed enums) are derived/auto-generated from the same source, never hand-mirrored. `names.cpp` gains `kAnimz[]`/`resolveAnimz()` so configs resolve `ANIMZ_XXXX` by name | ruled 2026-11-28 |
| D24 | The "fx" domain is exactly two families — legacy tile-based sfx (animz/CAnimator-driven) and new `fx_t` effects — both unified under one umbrella: the same seq-record/config model (D23) feeds both; `fx_t` stays the runtime instance container. Family split is data, not code paths | ruled 2026-11-28 |
| D25 | Aim model is 4-aim (U/D/L/R); `JoyAim` diagonals/16-entry tables are dormant. 8-aim deferred — requires new diagonal-facing assets | C8b, ruled 2026-11-28 |
| D26 | Monster grid becomes **multi-occupant**: each key holds a bucket of actor indices; multiple CActors may reside at one location. `findMonsterAt` gains plural/iteration accessors; single-index overwrite (game.cpp L2355/L2375 — displaced actors go invisible) is replaced by add/remove bucket ops | ruled 2026-11-28 |
| D27 | **Static viewport mode removed; dynamic camera is the only mode.** Delete `drawViewPortStatic` in both renderers, `CAMERA_MODE_STATIC` from both enums (engine.h, gamemixin.h), the config `viewport=static` handling (graceful: warn + run dynamic) and the menu toggle. Bonus: kills a full-tile camera assumption (`centerCamera()` is tile-space) that would otherwise collide with P3's sub-tile player | ruled 2026-11-28 |
| D28 | **Software (gamemixin) and hardware (engine_hw) renderers are permanent shipping targets.** P5 "consolidation" means shared record→frame pass logic feeding both backends — never deleting `engine_hw.cpp` | ruled 2026-11-28 |
| D29 | Consolidation mechanism: `engine.h` declares the **renderer interface**; a new `engine_sw` implements it, housing the software rendering code moved out of `gamemixin.cpp`; `engine_hw` re-implements the same interface. Viewport/sprite-gather/frame-lookup logic hoists above the interface into shared code; the backends keep only blit/texture/surface ops. Collapses the copy-paste fork and the duplicated `TICK_RATE`/`CAMERA_MODE` constants into single definitions | ruled 2026-11-28 |
| D30 | **Pixel-transit movement.** Draw only from the actor list (no tile draws a moving part); import converts tile coords → px; `CActor` anchors `uint16_t` px; movement = committed tile→tile transitions animated in 1-px increments (Bresenham, speed N = N ticks/tile unchanged); logic reads committed tiles (`>> 4`). **Supersedes** D1-for-actors, the D2 half-tile unit, D9/D22 actor half-tick gating, D12 lattice, and the C5/D7 grid re-key (grid keeps tile keys; D26 buckets stay). Bosses/camera factor 2 unchanged (D8). Full analysis + open items: [`identity_reconciliation.md`](identity_reconciliation.md) §3 | ruled 2026-12-01 |
| D31 | **Player-spawn resolution: three scenarios, stamp never written.** Chain order kept: chute target (invalid → scenario 3, as today) → `POS_ORIGIN` startpos → authored `TILES_ANNIE2` stamp. `TILES_ANNIE2` is expected only in scenario 3, where it is removed and the player spawns at its cell; in scenarios 1–2 a coincident `TILES_ANNIE2` on the spawn cell is removed, otherwise the cell is left untouched — resolution never stamps/relocates (the `loadLevel` relocate writes could clobber authored content and fed only the draw special-case). Stamps regenerate solely on the map-export path | ruled 2026-12-01 |
| — | Verified (code probe): savegames serialize actor records directly; half-tile save precision safe; re-stamp affects level export only | probe 2026-11-28 |

### Open questions

Rulings needed before the phase that consumes them (see Overview deps):

1. **FX clock** (C6, gates P4) — *scope corrected 2026-11-28:* not a
   dual-clock problem. `m_fxTick` is a per-gameplay-tick counter feeding
   only the poison-aura frame phase; retire it onto `m_ticks` (two-line
   delete) or keep it as a documented cosmetic vestige.
2. ~~Bullet lattice~~ — **Ruled 2026-11-28 (D12):** bullets promoted to
   half-tile/half-tick in P3, `def.rate` unchanged.
3. ~~Push rules~~ — **Ruled 2026-11-28 (D13):** tile-boundary
   transaction; `pushChain` untouched.
4. ~~Turn sequencer semantics~~ — **Ruled 2026-11-28 (D14):** visual-only
   (cost knob deferred); reversal via last vertical movement + archetype
   default.
5. ~~"2 ways" semantics~~ — **Ruled 2026-11-28 (D15):** aim-row matrices
   only; ping-pong playback deferred until content asks.
6. **Record home** (C8, gates P5) — **narrowed by D23 (2026-11-28):**
   seqs live in generated config files, never hardcoded C++ tables;
   constants auto-derived from `data.ini`. Still open: one merged
   config schema for all entity kinds vs per-kind configs exposing the
   shared struct. ~~Sheet strategy~~ **ruled (D16):** keep three
   sources, per-record sheet id.
7. ~~Player state set~~ — **Ruled 2026-11-28 (D17):** player record gets
   a state axis in P5. Sub-task before P5: enumerate the state set
   (idle/run/? ) and map it onto the 8×8 aim block in `m_users` or new
   art. **Enumeration done 2026-12-02:**
   `identity_reconciliation_p5_player_states.md` (5 states + 2 clock
   gates; four open rulings).
8. ~~Tile vs actor seq split~~ — **Ruled 2026-11-28 (D18):** global tile
   animator permanent; split `g_animzSeq`, migrate mob/sfx rows only.
9. ~~Mob anim desync~~ — **Ruled 2026-11-28 (D19):** global-derived loop
   phase (lockstep kept); per-instance timers only for once-anims.
10. ~~Anchor convention~~ — **Ruled 2026-11-28 (D20):** top-left anchor,
    full-cell 16×16 hitbox for legacy CActors; custom CBoss-style boxes
    for new sprites; fx center anchor unchanged.
11. ~~Player occupancy for A\*~~ — **Ruled 2026-11-28 (D21):** special-case
    query on `m_player`; grid stays monsters-only.
12. ~~Recorder/replay versioning~~ — **Verified 2026-11-28:** the recorder
    serializes only input byte streams (4 bytes/entry), never actor wire
    records, and carries its own `VERSION = 0` enum with a hard-reject
    check (recorder.cpp L78) independent of `ENGINE_VERSION`. Widening
    actor coords touches it only if the input format itself changes —
    then bump that enum by hand.
13. ~~In-transit hit resolution~~ — **Ruled at P3 landing (2026-12-02,
    `29232c2`):** commit-time; all hit/hazard/PU logic reads committed
    tiles (D30 §3.4.1, identity_reconciliation_p3_notes).
14. ~~Snap movers~~ — **Ruled at P3 landing:** all movers interpolate,
    none snap; no knob built (D30 §3.4.3 — "a family opts out later via
    one record flag bit" remains the standing option).
15. ~~Stray `TILES_ANNIE2` at import~~ — **Ruled at P0 landing:** every
    Annie tile is blanked once spawn resolution picks its cell
    (`replaceTile(TILES_ANNIE2, TILES_BLANK)`, game.cpp:540 — stray
    stamps draw nothing post-D30 R1).

### Top risks (unchanged from findings)

- Underestimating C3: it touches serialization, monster grid and (input
  streams only — recorder verified out of actor-data scope) versioning,
  ai_path guard, both render paths, and the save re-stamp path (a missed
  re-stamp silently deletes actors on save/reload).
- Silent AI rebalance if any speed constant changes units without
  recalibrating `distance_chase/attack` thresholds (tile-denominated).
- engine_hw.cpp is a copy-paste fork — every pre-P-1 draw-path change
  is two edits; P-1's interface split (D29) is the consolidation, so no
  planned phase after it pays the tax. Draw code that never went through
  the fork (menus, transitions) migrates opportunistically, not as a
  gate.

## overview

**Status 2026-12-03: P-1 through P5 all landed** (git `014d83e` P0 →
`c168cbf` P5c; HEAD `a31b6da` archived
`identity_reconciliation.md`). The phase sections below are retained
as the design record; the ledger above stays the canonical ruling
index. The go-forward behavior gate is the trace harness:
[`determinism_harness.md`](determinism_harness.md).

High-level implementation plan derived from the rulings. **P-1 starts the
plan** (renderer split, behavior-neutral); P0-P3 are then
strictly sequential; P4 may run parallel to P1-P3; P5 needs P0 + P4.

> Phases below are aligned with **D30 (pixel-transit movement,
> 2026-12-01)**; full analysis in
> [`identity_reconciliation.md`](identity_reconciliation.md) §3.

Every phase exits on `cmake -B build && cmake --build build` +
`ctest --test-dir build` green before the next starts.

### P-1 — Renderer interface split (D29 + D27; behavior-neutral, mechanical)

**Split out into its own plan:
[`docs/plans/archive/renderer_split_plan.md`](archive/renderer_split_plan.md)** (active,
starts first). Summary: `engine.h` interface; SW scene draw code moves
from `gamemixin.cpp` into `engine_sw`; `engine_hw` re-implements the same
interface; static viewport deleted (D27); duplicate constants collapsed;
`t_gamemixin` pixel assertions are the oracle. Exit bar: pixel-identical
output on both backends — after it, every later phase's draw changes are
ONE edit, not two.

### P0 — Identity detach (D4/D5/D6; everything gates on this)

Status: **P0.1 landed** (`m_tileID` field, populated at spawn,
wire-mirrored, ENGINE_VERSION 0x02000013); bullets below are the
remainder.

- Import strips monster stamps from the working-copy layers (capture
  first, per D31 below); `TILES_ANNIE2` is handled solely by spawn
  resolution, never by a blanket strip. Fix `queueRespawn` to capture
  `actor.tileID()` instead of `m_map.at(...)` — the only identity
  stamp-read left on the respawn path (identity_reconciliation §1).
- Retire the cell-rotation `move()`; positions set directly. Remove
  `m_pu`; `getPU()` becomes the derived up-to-4 tileID accessor.
- Draw follows identity: player and mobs render by iterating the actor
  list via `m_tileID` in the shared draw path (post P-1: one pass, not
  the `gamemixin.cpp`/`engine_hw.cpp` twins; frames still sourced from
  today's animz/users tables — smallest possible delta; this replaces
  the `tile2Frame` special cases, which lose their data the moment
  stamps are stripped).
- Player-spawn resolution keeps the three distinct scenarios and their
  current order (`TILES_ANNIE2` is expected **only** in scenario 3):
  1. **Chute** — spawn `CActor` player at `m_chuteTarget`. If a
     `TILES_ANNIE2` happens to sit on that cell, remove it; otherwise
     do not write to the cell. Invalid target falls back to
     scenario 3, as today.
  2. **Startpos** — spawn `CActor` player at the `POS_ORIGIN` cell.
     If a `TILES_ANNIE2` happens to sit on that cell, remove it;
     otherwise **do not overwrite the cell** — today's blind
     `set(pos, TILES_ANNIE2)` (L534) is deleted, not mirrored.
  3. **Stamp** — `findFirst(TILES_ANNIE2)`: **remove the tile**, spawn
     the `CActor` player at its location.
  Resolution never stamps or relocates `TILES_ANNIE2` (or any actor
  stamp); the L527/528/534 relocate writes existed only to feed the
  draw special-case and can clobber authored content at the destination
  cell — the actor-list draw (D30 R1) removes the need, so they are
  deleted. A `TILES_ANNIE2` is removed **only when it coincides with
  the resolved spawn cell**; **stray `TILES_ANNIE2` tiles elsewhere are
  an OPEN QUESTION** (their draw consumer dies with D30 R1; whether to
  strip, blank, or leave them at import awaits a maintainer ruling).
  Delete the `followPath` player-cell guard and `canMove`'s
  occupancy-by-`def.type` test (occupancy = grid, as today's keys).
  Stamps regenerate only on the map-export path (round-trip; savegames
  carry the actor list directly — probe note).
- Exit bar: pixel-identical behavior; t_game/recorder green; save/load
  round-trip of a populated level verified.

### P1 — Coordinates and wire (D30/D3; supersedes D2's half-tile unit)

- `m_x/m_y` → `uint16_t` **pixel** units (maps are `uint8`-keyed ⇒
  ≤255 tiles ⇒ ≤4080 px, zero range loss); import multiplies stamp
  coords by 16, export regeneration divides by 16 (D31: stamps are
  written only on the export path).
- Actor `getGranularFactor()` stays **1** — logical lattice is the full
  tile; px is storage/draw truth only (D30 R4). Add derived tile
  accessors (`tileX() = x() >> 4` etc.) and migrate every tile-space
  consumer to them; the compiler enumerates the seam list
  (`game_ai.cpp` L71, L133–134 (`×2` → `>> 3`), L209, L585, L603, L819,
  L935; `scanPos` callers game.cpp L253/L867 + actor.cpp L187; grid
  keys). Boss/camera factor 2 untouched (D8).
- Wire records widened; `ENGINE_VERSION` → 0x02010000 and
  `EXPECTED_VERSION` (tests/t_game.cpp) in the same commit. Recorder is
  out of scope (Q12 verified: input bytes only, self-versioned enum).
- Exit bar: tile-space logic bit-identical; px anchors are exact ×16
  multiples everywhere at end of P1 (no transit yet).

### P2 — Cache-grid buckets (D26; D7 re-key superseded by D30)

- `m_monsterGrid` **keeps tile keys** over committed positions; key
  packing unchanged. Multi-occupant buckets (D26): key → list of actor
  indices, add/remove instead of overwrite; `findMonsterAt` callers
  (9 sites in game_ai.cpp/game.cpp: blast victim, ice-cube push,
  spawn-block, chase targeting…) move to bucket semantics —
  victim/chain rules per site listed as P2 open sub-item.
- Full-tile mobs keep inserting 1 key (the old 4-key insert dies with
  the re-key).
- Exit bar: all AI/path suites unchanged — same results, bucketed keys.

### P3 — Pixel-transit movement (D30; first visual change, zero logic change)

- Pre-gate: confirm the two §3.4 feel rulings (hit resolution at
  commit = status-quo byte-identical; all movers interpolate, no snap
  knob).
- Commit-first step state machine: a move is `{dest tile, elapsed}`;
  px position advances Bresenham `(elapsed×16)/N` − previous; speed `N`
  keeps its meaning (N ticks per full tile); move completes exactly on
  the destination boundary. No half-tick gate for actors (D9/D22
  superseded for actors; bosses untouched, D8).
- Bullets px-transit at unchanged `def.rate` (D12 superseded lattice
  ruling; rate semantics carried over).
- Transition state `{dest, elapsed}` joins the actor save record with
  its **own** `ENGINE_VERSION` bump + `EXPECTED_VERSION` mirror in the
  same commit (AGENTS/BUG-H12 rule; P1's 0x02010000 epoch is not
  reusable for a later field add).
- Push rule per D13; player A* occupancy per D21. Turn sequencer
  (D10/C8b) stays deferred — strengthened by D30 R3: aim changes are
  only requestable at commit points.
- Exit bar: player/monster/boss **logic** bit-identical (recorder, AI,
  path suites); px offsets are the only visible delta; mid-transition
  save/load round-trips.

### P4 — sfx→fx port (C6; parallel track; families per D24)

- Legacy `sfx_t` spawns → `spawnFx` records; delete fake-tile render
  path, `≥0xf0` tile-ID namespace overlap, animz sfx rows; FX clock per
  Q1. Sfx records land on the fx **front** layer only (`back.count` 0):
  today `gatherSprites` appends sfx after the monster list, so sfx
  already draws above every actor, and front is the layer-preserving
  home (maintainer note 2026-12-02). In-pass ordering of ported sfx vs.
  native fx-front entries is a P4 open sub-item (today sfx sits *under*
  fx-front). Legacy tile-based sfx and `fx_t` effects are then the two D24
  families of one fx umbrella — one effect container, two data shapes.
- Exit bar: one effect container; legacy sfx enum gone.

### P5 — Sprite records + one draw/anim path (C8/C8a; needs P0+P4)

- Generate the seq configs from `data.ini` (D23; schema home per Q6);
  extend `fxData_t` with repetitions/state key; split `g_animzSeq` (D18)
  so mob/sfx rows become config records and tile rows move to config on
  the global animator; hardcoded seq tables deleted.
- Migrate mob, player (state axis per D17; `m_playerFrameOffset` →
  per-instance timer, serialized), boss (seqs → records; sheets/clock
  untouched), sfx (P4 records) onto it; anchor per D20; mob clock
  semantics per D19.
- One pixel-anchored sprite pass replaces `gatherSprites`/
  `calcSpecialFrame`/`drawBossses`/`drawFx` internals, hoisted above the
  renderer interface into shared code (interface landed in P-1);
  `engine_sw` and `engine_hw` shrink to blit-level implementations
  (D29). Both backends keep shipping (D28).
- Exit bar: four legacy anim/draw paths deleted; per-kind visual output
  diffed against pre-P5.

### Never in scope (per rulings)

- Map/layer format changes, CMap/CLayer version branch removal. Sub-px
  storage and sub-16px logical stepping (D30 closes the "possibly
  finer granularity" question: storage is already px, the logical
  lattice stays the full tile).
- 8-aim movement/animation (D25) until diagonal-facing assets exist; the
  turn rule and record schema stay 4-aim-shaped meanwhile.
- Removing either renderer backend (D28); `engine_hw.cpp`'s duplicated
  *logic* collapses in P5, the HW *renderer* ships forever.





