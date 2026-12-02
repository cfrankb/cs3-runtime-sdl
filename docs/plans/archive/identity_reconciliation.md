# Identity mutation audit + ISprite/CBoss/Fx/sfx reconciliation

Companion probe to `exploration_plan.md` (P0/C3/C8). Code probe of
2026-12-01 at HEAD `1b2c829` (read-only; no implementation authorized).

## 1. The real m_tileID problem

P0.1 landed `CActor::m_tileID` (wire-mirrored, `ENGINE_VERSION`
0x02000013), but identity today is **still carried by the map stamp**:
`CActor::move(aim)` (actor.cpp L266) is cell rotation, and draw reads
`map->at(x, y)`. `m_tileID` is only a *mirror* of the cell. The mirror is
not maintained at every cell mutation, so it already diverges or will
diverge at strip time. Inventory:

### Sites that SET identity (mirror maintained)

| Site | Ref |
|---|---|
| level import `spawnMonsters()` | game.cpp L759, crushers L773 |
| respawn import | game_ai.cpp L87 |
| `spawnBullet()` | game_ai.cpp L113 |
| vamp conversion | game_ai.cpp L688, L703 |
| egg hatch | game_ai.cpp L903 |
| player setup | game.cpp L543 |
| wire read/write | actor.cpp L519/L582 |
| move ctor / move assign | actor.cpp L94/L123 (steal semantics — fine) |

### Sites that MUTATE the identity cell without touching m_tileID

1. **`queueRespawn` reads identity FROM THE MAP** — game_ai.cpp L1053:
   `spawn.tileID = m_map.at(actor.x(), actor.y())` instead of
   `actor.tileID()`. Correct today only by call-order luck
   (`handleBarrel` L921 queues *before* its L922 restamp to
   `TILES_BARREL2EX`). Post-strip it captures the **ground** tile and
   respawns dirt as a monster. Fix at strip: `actor.tileID()`.
2. **`CActor::move(aim)` cell rotation** — the carrier itself. Any future
   `setTileID` without a matching `map.set` (or vice versa) silently
   diverges the two copies. Retiring rotation (P0) is what makes
   `m_tileID` canonical.
3. **Automator advance — map-side identity rewrite.** animator.cpp
   L152–162 reads the *current* cell (`layer->at`), advances
   `g_layerdata[cell].nextTile`, and `layer->set()`s the result on any
   layer incl. MAIN. If the current cell is an actor stamp (e.g. player
   standing on an active automator cell), the actor's identity tile
   advances from the map side; `m_tileID` goes stale; worse,
   `g_layerdata[TILES_ANNIE2]` is interpreted as automator data.
4. **`clearAttr`** (passage/secret/automator triggers, game.cpp ~L1022)
   blanks every attr-tagged cell with no actor check — can blank a
   stamped monster/player cell (invisible actor today, divergent mirror
   tomorrow).
5. **Kill sites** — game_ai.cpp L847/L854/L922/L961/L986/L1009 set the
   cell to PU/BLANK/restamp while the actor dies. Safe *only* because
   deletion happens in the same `manageMonsters` loop; the invariant is
   unstated and load-bearing.
6. **`CActor::move(x,y)` / `move(Pos)`** (actor.cpp L628) — map-inert
   teleport. Used as *transient probes* in `ai_path.cpp` (~14 probe +
   `move(originalPos)` undo pairs); identity untouched, but any early
   exit between probe and undo leaves position detached from the stamp.

### Sites that still READ identity from the stamp (must migrate before strip)

- `gatherSprites` ×2: engine.cpp L389 (HW path) and gamemixin.cpp L109
  (SW path via `EngineSW` forwarder).
- `CActor::tileAt` / `isPlayerThere` — player presence is a stamped
  `TYPE_PLAYER` map lookup (actor.cpp L378).
- `m_map.findFirst(TILES_ANNIE2)` — game.cpp L523/L538.
- `canMove` occupancy-via-`def.type` (actor.cpp ~L196; already slated
  to die with C3).
- `handleVampPlant` adjacent-monster detection reads cell *types*
  (game_ai.cpp L677–693).
- `tile2Frame` `TILES_ANNIE2` special case — **both** backends
  (engine_sw.cpp L734, engine_hw.cpp L605).
- Crusher import comment “identity is its cell stamp” (game.cpp L772).

### Reconciliation ruling to make

**Do not sprinkle `setTileID()` calls at the mutation sites.** The fix
for class 2–5 is the C3 strip itself: once stamps are stripped at import
and rotation is retired, those sites mutate *ground only* and become
structurally incapable of touching identity. Required code changes at
strip time:

1. `queueRespawn` → capture `actor.tileID()`.
2. Retire `move(aim)` rotation → `setPos` + `shadowActorMove` grid sync
   (the seam already exists, game.cpp L2327).
3. Migrate every stamp-reader in the list above to `m_tileID` /
   `m_player` / the grid.
4. State the invariant in `actor.h`: *identity changes only via
   `setTileID` (import, conversion, hatch, wire-load); map cells are
   ground.* Then `m_pu` removal (D6) follows: ground never travels.

**End state (maintainer ruling 2026-12-01): actors do not exist in the
map at all.** The runtime actors live exclusively in `m_monsters` plus
the `m_monsterGrid` cache; gameplay never writes actor identity into
map cells and nothing may read it back. Stamps survive only as an
*authored-file* concern — consumed at import, regenerated at level
export (C3/D5). No oracle, assert, or interim code may treat
`map.at(x, y)` as an actor-identity source: every such read is a site
on the migration list, and the migration list shrinking is the only
progress metric. (This supersedes the interim mirror-assert idea.)

## 2. ISprite (CActor, CBoss) / sfx+CAnimator / Fx — the reconciliation

(The user's "CBoxx" = `CBoss`; no such class exists.)

### 2.1 The thesis

The three concepts are not three kinds of thing. Each is the **same
pair of concepts spoken in a different dialect**:

```
STATIC RECORD   "what I look like"     instance template: frames + speed + loop + lifetime + end
LIFETIME INSTANCE "one occurrence"     anchor + record id + animation phase + remaining life
```

Nothing more. Movement, collision, AI, HP and save membership are
**capabilities bolted onto the instance**, not part of the shared shape.
The proof is that the dialects are already field-for-field isomorphic
(verified against HEAD `1b2c829`):

| shared slot | Fx (`fx_t`/`fxData_t`) | sfx (`sfx_t` + `CAnimator`) | CBoss (`CBoss`/`bossData_t`) | CActor mob (`CActor`/`TileDef` + animz) |
|---|---|---|---|---|
| anchor | `x,y` world px (half-tile-bound) | `x,y` tile | `x,y` half-tile | `x,y` tile |
| record id | `effectID → g_fxData` | `sfxID ≥ 0xf0` | `bossData_t*` | `m_tileID → TileDef → animz row` |
| sequence | `fx_layer_t {base, count}` ×2 (back/front) | animz row `{startSeq, count}` | `boss_seq_t {base, lenght}` ×5 | animz row `{startSeq, count}` |
| ticks/frame | `fxData_t::speed` | implicit global `%3` | `speed_anime` | implicit global `%3` |
| loop vs once | `FX_REPEATABLE` / `FX_ONESHOT` | loop (implicit) | per-seq + death end | loop; once only via per-instance `m_frame` (eggs) |
| lifetime | `ttl` (loops) / `frames*speed` (once) | `timeout` countdown | hp (gameplay only) | `m_ttl` countdown (bullets/barrels) |
| anim phase | `fx_t::timer` counts up | global `m_offset` | own `m_framePtr` | global `m_offset`; `m_frame` (eggs only) |
| selector axes | back/front layer | none | 5 state seqs + aim + `mirror` | aim rows via `specialID` |
| anchor convention | center (+`align`) | tile cell | MAIN hitbox | tile cell |
| end behavior | `onEnd` callback | silent erase | death seq | silent erase / respawn queue |

`sfx_t` *is* `fx_t` minus `ox/oy` with the timer inverted (countdown vs
count-up). `boss_seq_t` *is* `fx_layer_t` (`{base, count}` with a typo).
The animz row *is* `fx_layer_t` plus a selector. C8's claim —
`fxData_t` generalized describes every animated entity — holds here at
the field level too.

### 2.2 The resolved shape

Because the dialects are isomorphic, reconciliation is **not a god
class and not a shared base**. It is adopting the most evolved dialect
as canonical and mapping the others onto it, leaving one shared
mechanism instead of three:

```
SpriteRecord (static; generated config, D23)
  = fxData_t + {state, aim}-addressed seq list + {loop|once, mirror,
    repeats, anchor/align, extents, back/front, end behavior}
  ← generalises: g_fxData, bossData_t seqs, g_animzSeq rows, sfx defs
  (fx_hitbox_t and sprite_hitbox_t collapse into one per-frame box list)

AnimInstance (per occurrence; the generalised fx_t)
  {x, y,          // half-tile lattice (D1/D2); px = ×8 at draw
   aim, state,    // record selector axes
   phase,         // animation phase, always counts up
   ttl,           // remaining life, always counts down; NoTTL = forever
   recId}         // the identity: which record to render/animate from
  // fx_t becomes this POD verbatim (D24: fx_t stays the container)

CActor  = AnimInstance slots (m_tileID→recId, m_frame→phase, m_ttl→ttl,
          m_aim/m_x/m_y) + mover capability (path, gate, grid occupancy,
          TileDef gameplay: type/attr/origin/PU-until-D6)
CBoss   = same slots (m_framePtr→phase, aim; hp stays gameplay)
          + mover capability (half-step gate D8, hitbox collision)
          + bossData → record (seqs migrate, data/clock untouched per D8)
fx_t    = AnimInstance, verbatim
sfx_t   = deleted; spawnFx with a generated sfx record (C6/P4)
```

The shared mechanism is three functions, replacing `calcSpecialFrame`,
`tile2Frame` animz logic, `drawBossses` frame math, `drawFx` frame math,
and the animator's sfx/mob rows:

1. `advance(instance, record, m_ticks)` — phase per record mode:
   `PHASE_GLOBAL` derived (`(m_ticks / speed) % count`, D19 lockstep)
   or `PHASE_INSTANCE` (per-instance, ONESHOT/hatch/fx); ttl decrement;
   end behavior dispatch (`onEnd` generalized: erase | clamp | respawn
   | callback).
2. `resolveFrame(record, state, aim, phase)` — seq select + mirror +
   modulo/clamp → sheet frame id. Pure.
3. `gather(instance, record, camera)` — anchor math (D20) + extents
   cull → `sprite_t` into the one pixel-anchored pass feeding both
   backends (D28/D29).

`ISprite` stays exactly the **mover contract** (pos/aim/
`getGranularFactor`/step gate) implemented by CActor and CBoss — it is
what movers *add on top of* the AnimInstance core. It is not the
unification point and must not absorb animation state, because the
other two concepts never implement it: fx/sfx are occurrences of the
core with no movement, and map-tile animation (CAnimator's permanent
half, D18) has no instances at all — it is a pure `PHASE_GLOBAL`
consumer of `resolveFrame` over map cells.

Class merge answer: **CBoss does not merge into CActor.** After the
core is extracted, both hold identical anim/identity slots, and the
remaining difference is the mover capability (footprint + collider
style + gate domain), which D8 rules stays separate. Two mover classes
over one core beats one class with a collider switch.

### 2.3 Hard cases checked

- **Player state masks** (hurt/frozen/god/rage/poison) → renderer
  overlay of the resolved frame, never extra seqs (C8a family 4, D17);
  `m_playerFrameOffset` → instance `phase`.
- **Boss per-frame hitboxes** (`sprite_hitbox_t`) and **fx reserved
  hitboxes** (`fx_hitbox_t`) are the same struct → one record-level box
  list (D20 custom boxes).
- **Two-layer draw**: fx back/front is the general form; mob/boss/
  player are the degenerate single-seq case (back unused).
- **Phase direction**: core fixes phase count-up, ttl count-down;
  `sfx_t::timeout`'s fused countdown splits into the two fields at
  trivial cost; `m_fxTick` retires per Q1.
- **Save membership is registration, not shape**: actor wire records
  and the 12-byte `fx_t` POD serialize; sfx never did — unchanged by
  the port.
- **`type()`**: actors keep a gameplay type for AI/switches; it is
  *not* the render identity (C8 derivation chain makes recId that).

### 2.4 What dies

`sfx_t` + `Sfx` enum + `≥0xf0` tile-ID overload (P4); `g_animzSeq`
**sfx** rows (D18/D23); `drawFx`/`tile2Frame` frame-math internals;
`m_fxTick` (Q1); per-system spawn/erase/tick loops. What survives
untouched: `CAnimator` as global tile animator (D18), both renderer
backends (D28), boss data + clock (D8), actor gameplay capability
fields. **Struck by the mcxz boundary ruling 2026-12-02 (Ordering
item 4):** `calcSpecialFrame` and the `g_animzSeq` mob rows — the
CAnimator mob dialect is mcxz territory and stays. Boss frame-math
was never a deletion target in practice: it had already consolidated
into `CBoss::currentFrame()` before P5 (aims3-mirror plan).

### Ordering

1. **P0 remainder** (identity detach, §1 items 1–4) — recId gains a
   single mutable home. **LANDED 2026-12-02** — see
   `identity_reconciliation_p0_notes.md` for the accepted micro-diffs.
2. P1 coordinate widening (§3): actor anchors become px. **LANDED
   2026-12-02** (additive px anchor ruling) — see
   `identity_reconciliation_p1_notes.md`.
2b. Cache-grid buckets (exploration plan P2, D26): grid keys hold
    occupant lists; add/remove replace the single-index overwrite.
    **LANDED 2026-12-02** — see `identity_reconciliation_p2_notes.md`.
    Per-site multi-occupant victim/chain rules stay open until P3
    creates shared cells.
3. C6/P4 sfx→fx port: deletes one dialect entirely; proves the core
   covers the "static + ttl" corner cheapest. **LANDED 2026-12-02** —
   see `identity_reconciliation_p4_notes.md`.
3b. P3 pixel-transit movement (D30 R3): presentation-only slide over
    the commit funnel; all movers interpolate, none snap. **LANDED
    2026-12-02** (`ENGINE_VERSION` 0x02010002) — see
    `identity_reconciliation_p3_notes.md`.
4. P5: generate records (D23); extract the three functions; migrate
   mob, player, boss instances onto the core; delete §2.4. D17
   pre-sub-task (player state enumeration) **done 2026-12-02** — see
   `identity_reconciliation_p5_player_states.md`.
   **Maintainer ruling 2026-12-02 (mcxz boundary):** mcxz owns the
   `TILES_*`/`ANIMZ_*` constants, the `tiles.obl`/`animz.obl` sheets,
   and the CAnimator-driven mob/mound animation path
   (`getSpecialInfo` → `calcSpecialFrame` slot math). That zone does
   not change — mob migration is off the table and the §2.4 kill-list
   loses `calcSpecialFrame` and the `g_animzSeq` mob rows (they
   survive as the mcxz-side dialect). `CAnimator` itself is not
   out-of-bounds; only the constants are immutable. The core
   legitimately serves the mcxz-free families only: player, `fx_t`,
   `CBoss`.
   4a. **Player half LANDED 2026-12-02** (hand-authored records):
       `resolveFrame` extracted as `Engine::resolvePlayerFrame` +
       `Engine::playerAnimState` (both backends' branch chains replaced;
       game passed in — `EngineSW` shadows `Engine::m_game` with a
       reference to the mixin's pointer, the base copy only tracks HW).
       `advance()` named as `CGameMixin::advancePlayerPhase` (pure move,
       STAND/FROZEN/closure gates). The four player rulings were applied
       as bit-exact defaults — see the end of the enumeration doc; no
       wire change (phase stays the mirrored `m_playerFrameOffset`, no
       `ENGINE_VERSION` bump). `gather()` extraction deferred to the
       boss migration where several record families consume it.
   4b. **Boss half LANDED 2026-12-02.** Boss `resolveFrame` was already
       single-homed pre-P5 in `CBoss::currentFrame()`/
       `getCurrentSeq()` (state → `boss_seq_t` select, aim-slot, phase;
       the aims3-mirror refactor consolidated what §2.2 described as
       "drawBossses frame-math"), so nothing moved there. The §2.2
       `gather()` boss dialect landed: `Engine::planBossDraw` — aims-3
       mirror anchor, world/screen/healthbar rects, overlap cull —
       replaces the identical math the SW/HW `drawBossses` twins
       duplicated (pinned by `test_engine_boss_draw_plan`). Sheet-store
       lookup, frame-bounds handling and the per-backend hpRatio guard
       stay backend-specific. No wire change, no `ENGINE_VERSION` bump.
   Remaining P5 inputs: the generic `gather()` merge of the two
   `gatherSprites` copies (now that player+boss have both been through
   the core); the shrunk §2.4 deletions (`drawFx`/`tile2Frame`
   frame-math internals; `m_fxTick`, per-system loops). mcxz/D23
   shrinks from a design dependency to a table-data refresh.
   4c. **Gather merge LANDED 2026-12-02 — P5 CLOSED.**
       `Engine::gatherActors` (public static, like `calcViewGeometry` —
       `CGameMixin` is not a derived class) is now the one
       monster-gather body; the `CGameMixin::gatherSprites` and
       `Engine::gatherSprites` twins and the `EngineSW` delegate are
       deleted, and `CGameMixin::sprite_t`/`cameraContext_t` became
       using-aliases of the Engine types (the "mirrors" comment is
       gone). Callers pass their own `viewGeometry` bounds (mixin
       `m_cx/m_cy` on SW, mirrored `m_state` on HW). No wire change.
       §2.4 closeout audit: every remaining kill-list name is either
       deleted, ruled out by the mcxz boundary, or load-bearing and
       stays — `tile2Frame`/`getMainLayerTile` are pure ground-tile
       routing since P0 stripped the `TILES_ANNIE2` stamp branch (no
       frame-math left to migrate), and `m_fxTick` still drives the
       in-code `drawFx` poison-aura layer (game.cpp), which no
       external-tool input governs. P5 exit is therefore the
       migration's completion, not further deletions.

## 3. Maintainer ruling 2026-12-01: pixel-transit movement (D30)

Supersedes the half-tile actor model (exploration plan C1/D1, the
half-tick gate C4/D9/D22, the C2 half-tile unit, the C5 grid re-key).
The original proposal line "explore Player and Actor moving on an
half-tile grid" is answered: **not a half-tile lattice — px-stepped
transitions between committed tiles.**

The ruling, four parts:

- **R1 — Draw only from the actor list.** No map tile ever draws a
  moving part. `gatherSprites` (both copies), the `tile2Frame`/
  `engine_hw` `TILES_ANNIE2` branches and every stamp-reader from §1
  are deleted, not migrated. This formalizes the §1 end state and the
  P0 draw clause.
- **R2 — Import converts tiles → px.** `spawnMonsters`/`setPlayer`/
  `spawnBullet` multiply authored tile coords by 16; `CActor` anchors
  are `uint16_t` px (maps are `uint8`-keyed, ≤255 tiles = ≤4080 px,
  fits `uint16_t` with zero range loss — same wire width as the old
  half-tile ruling, same single `ENGINE_VERSION` epoch). Level export
  re-stamps by dividing.
- **R3 — Movement is a committed tile→tile transition animated in
  1-px increments.** A move starts on a tile boundary, ends on a tile
  boundary; no direction change or new move mid-transition ("commit
  to tile to tile"). The 16px tile remains the logical grid.
- **R4 — Logic keeps reading committed tiles.** Pathfinding,
  `canMove`, push, occupancy grid, aim/adjacency AI all operate on
  tile coords (`x >> 4`, `y >> 4`). Pixel position is the draw/hit
  truth, not the logic truth.

### 3.1 The step model (speed scaling preserved by construction)

`TileDef` speed `N` keeps its current meaning: **N ticks per full
tile**. The transition distributes 16 px over N ticks Bresenham-style:

```
pxAt(elapsed e) = (e * 16) / N        // integer division
step at tick e   = pxAt(e+1) - pxAt(e)  // 1..3 px, pure function of e
move complete    when e == N            // lands exactly on the boundary
```

No accumulator, no half-tick domain, no fractional speed — the same
"pure function of `m_ticks`" idiom as the `speeds[]` table. Tiles/sec
are unchanged for every N (16 px in N ticks), so F8's divisor-
representability wall dissolves without the C4 `(2t) % N < 2` gate;
D22's gate machinery is **superseded for actors** (bosses untouched,
D8 stands). Odd-N sub-steps (e.g. N=3 → 5,6,5 px) are strictly
smoother than today's single 16px jump at the same rhythm.

Per-instance transition state: `{dest tile, elapsed}` (plus derived px
offset); `elapsed` serializes. Whether px position itself is stored
canonical or derived per tick from `{origin commit, dest, elapsed}` is
an implementation choice; storing px (advanced by the step function
each tick) is recommended — it is the draw truth and survives save/
load without a commit-tick field.

### 3.2 What this simplifies (regressions avoided)

- **F5/C5: actors never need the boss-style rect scan.** Because logic
  is commit-first on full tiles, no actor ever *logically* straddles
  cells mid-move; the argument that sub-tile actors force granularity-
  aware `scanPos` or rect collision is void. `scanPos` survives as
  the actor/player collision path; the boss `testHitbox1` path stays
  boss-only (C5 affirmed, not merely tolerated).
- **C5/P2 shrinks:** `m_monsterGrid` is **not** re-keyed to a half-tile
  lattice — it keeps tile keys over committed positions (uint16 key
  packing unchanged). Only the D26 multi-occupant bucket upgrade
  remains from old P2.
- **F4/ai_path: unchanged for actors.** Search stays tile-space,
  actor `getGranularFactor()` stays 1; factor 2 remains boss+camera
  only. The unit confusion F1 names is fixed by rule, not by unit
  merger: px = storage/draw, tile = logic, one documented `>> 4`.
- **The "possibly smaller granual" question (C1) closes:** px *is* the
  fine lattice, already representable; factor 3–16 never needs a
  serialization epoch because storage is already px. Draw-time
  smoothing beyond 24 Hz (interpolation) is available later at zero
  save cost.

### 3.3 What changes in the ledger / phases

> The canonical ledger is
> [`exploration_plan.md`](exploration_plan.md) §Ruled decisions ledger;
> the supersessions below are mirrored there as in-row **Superseded**
> tags (2026-12-01). This file records the ruling; the ledger tracks
> status — do not maintain both lists.

| Superseded | Now |
|---|---|
| D1 (half-tile lattice for actors; factor >2 deferred) | px storage; logical lattice = full tile; boss/camera factor 2 unaffected (D8 kept) |
| D2 (`uint16_t` half-tile coords) | `uint16_t` **px** coords; bump ruling D3 unchanged |
| D9/D22 (half-tick gate `(2t)%N<2`; rounding rejected) | Bresenham 16-px-over-N-ticks distribution; gate machinery gone for actors |
| D12 (bullets half-tile/half-tick) | bullets px-transit, `def.rate` = ticks per tile carried over unchanged |
| C5/D7 grid re-key | grid keeps tile keys; D26 bucket upgrade stays |
| P2 (grid re-key phase) | demotes to "D26 buckets only" |
| P3 (sub-tile movement) | becomes "transit movement": commit-first step state machine + px distribution; exit bar: monsters bit-identical tile rhythm (AI/path results unchanged), px offsets are the only new visual |

Unchanged by the ruling: ENGINE_VERSION epoch plan (0x02010000 window,
P1 carries the coord+identity record bump), save re-stamp (D5,
divides by 16 now), player-out-of-grid (D21), turn sequencer deferral
(D10/C8b — but note R3's no-mid-transition-turn rule *strengthens*
the aim-snap status quo: aim changes can only be requested at commit
points, which is exactly where the deferred sequencer would hook).

### 3.4 Open items this ruling creates (reviewed 2026-12-01)

1. **In-transit hit resolution — confirmed by maintainer go-ahead
   2026-12-02 (P3 landing): commit-time.** The code already decides
   this: hazard checks run at the
   *top* of `managePlayer` (game.cpp L867–872) and in `consume()`
   (L253) via `scanPos(m_player.pos())`, i.e. on the first tick whose
   **logical tile** is the hazard tile. Today logical and visual tile
   change on the same gate tick, so "commit-time" *is* today's
   arrival-time — damage at commit is byte-identical behavior.
   Damage at visual arrival would shift every hazard/bullet/mob
   interaction by up to N−1 ticks: a behavior change, not a feel
   choice. The sprite-still-walking-into-lava gap is ≤ N−1 ticks
   (N ≤ 7 in the speed table, ≈0.25 s at 24 Hz) — the same class of
   mismatch the 24 Hz originals always had. Rule: **px transit is
   presentation only; all hit/hazard/PU logic reads committed tiles.**
2. **Occupancy during transition — resolved: commit-first, zero diff.**
   Verified: `shadowActorMove` (game.cpp ~L2327) already inserts the
   grid at the *post-move* position in the same tick it commits, and
   `canMove` pre-validates against the grid, so "destination taken at
   commit, origin released at commit" is the status quo. Swap-conflicts
   are already prevented by sequential grid updates in the
   `manageMonsters` loop. No both-tiles-occupied state; D26 buckets
   stay scoped to spawn overlap.
3. **Snap movers — confirmed by maintainer go-ahead 2026-12-02 (P3
   landing): interpolate everything, no knob.** Crushers,
   boulders, ice cubes move through the same `shadowActorMove` path as
   mobs — no separate machinery exists to preserve. If field feedback
   says a family must keep the chunky snap, it lands as one flag bit
   on the record that clamps the px offset to 0-or-16 at draw; not
   built until a family opts out.
4. **Boss–actor coord dialogue — resolved: bosses stay factor-2; fix
   F1 by accessor discipline, not unit merger.** The full seam list
   (all tile-space consumers that today read `m_player.pos()`/`x()`):
   `game_ai.cpp` L71 (respawn spawn-tile eq), L133–134
   (`×BOSS_GRANULAR_FACTOR` → becomes `px >> 3`), L209/L585/L603/L935
   (bullet/actor `startPath`/`followPath` targets), L819 (blast-victim
   tile eq); plus `scanPos` callers (game.cpp L253/L867,
   actor.cpp L187) and grid keys. Mechanism: `CActor` gains derived
   tile accessors (`tileX() = x() >> 4` etc.) alongside the px-native
   `x()/y()/pos()`; `CBoss` keeps half-tile accessors. Every listed
   site switches to the tile accessor and the compiler enumerates the
   migration — F1's unit ambiguity dies at the type level. Do **not**
   convert boss storage to px: hitbox tables (authored in 8px units),
   `GRID_SIZE = 8` draw, camera `& 1` parity and half-step gates are
   all factor-2-native; the merger would rewrite every boss computation
   to save ~6 seam lines. D8 stands.

### 3.5 >16px actors: the option space purchased (addendum 2026-12-01)

The phases' "bit-identical" exit bars are a migration safety net, not
the ceiling. The return on the coordinate/record epoch is what becomes
representable for actors drawn larger than one tile as *behavior*
changes on stable records, without a second serialization migration:

1. **Real hitboxes replace anchor-cell equality.** Today a 32px mob is
   hittable only on its single grid key (`findMonsterAt`, game.cpp
   L848); the overhanging body is intangible. Both sibling dialects
   already speak hitboxes (`fx_hitbox_t` px anchors; boss
   `sprite_hitbox_t` rects in 8px units). A per-frame
   `hitbox {dx,dy,w,h px}` on the `SpriteRecord` makes
   entity-vs-entity collision px-rect overlap on transit anchors while
   `scanPos` terrain logic stays tile-based. Boss multi-part hitboxes
   become the same mechanism, not a dialect.
2. **Px distance queries.** Aggro radii, bullet lead/intercept, the
   projectile-trajectories plan degrade to tile-distance proxies under
   tile storage; px anchors make true px ranges and intercept points
   representable at zero storage cost.
3. **Footprint-true occupancy, with a transition story.** The D26
   bucket grid is the structure where a 2×2 mob inserts W×H tile keys
   and `findMonsterAt` still queries 1; pixel transit adds per-cell
   handoff — footprint cells change as the anchor crosses boundaries
   instead of a 4-cell atomic teleport. The dead P2 "insert 4 keys"
   line survives here, in tile space, with the right structure.
4. **Pixel-centered anchors.** Oversized art (e.g. 24×28) can be
   px-centered under its logical cell via a record offset — not
   representable in tile-unit storage.
5. **Smoothness where jank is most visible.** Jank scales with sprite
   size; a 32px mob hopping one tile per gate tick is the worst in the
   game, fixed by the same P3 state machine.

None of 1–5 land in P0–P3. They are why the one `ENGINE_VERSION`
epoch is taken now.
