# Plan — entity draw order & depth

Status: **RULED (design) — implementation future** (recorded 2026-12-18,
splintered off as its own plan by maintainer ruling out of the hostiles
fold discussion). No depth sorting exists today (zero sort calls in
`src/`); this plan records the ruled draw order for when depth is wanted,
plus the constraints the `CEntity` fold must honour now so depth later
ships as a sort call at the gather seam — not a renderer rewrite.

Maintainer rulings encoded:

1. **Draw order (when depth is shown):** floor tiles are drawn first;
   then other tiles, actors, player; **boss and hostile ordered by their
   incremental absolute higher bound Y (`y + height`)** — bottom edge;
   painter's algorithm (smaller bottom edge = higher on screen = drawn
   first; larger = lower, nearer the viewer = drawn last).
2. **Composite structures** — arch, statues, other structures using 2 or
   more tiles — are the next consideration (§3): how they take part in
   the depth order.

## 0. Ground (verified 2026-12-18 @ `74c5e47`; cites refreshed 2026-12-23 @ `b3b9706`)

> Cite drift: uniform +47 in `engine_hw.cpp` / +2 in `engine_sw.cpp`, all
> from the bomb-Phase-4 `f4ac6fc` HUD insertion; structure
> byte-identical, 1:1 shift.

- **No depth sorting today.** Zero `std::sort` / `std::stable_sort` /
  `std::partial_sort` / `qsort` calls anywhere in `src/`. Z is pure call
  order. (Re-grepped 2026-12-23: still zero.)
- **Render sequence** (`EngineHW::drawScreen` `src/engine_hw.cpp:341` →
  `drawViewPortDynamic` :1014–1165, one function):

  ```
  map layers, top→bottom, step TILE_SIZE    :1033-1056 (drawViewPortInner, call :1051)
  gatherActors → sprite_t vector            :1065 (def engine.cpp:742; SW twin engine_sw.cpp:1052)
  player discrete slot                      :1068-1085 ("old tile-pass
                                            slot below fx-back", :1061-1062)
  gathered actors loop (non-special-case)   :1087-1110
  special-case mobs + fx-back               (below, per :1062 comment)
  drawFx                                    :1135 (back pass :1115)
  overlay tiles                             :1137-1138
  drawBossses — boss pass                   :1141 (def :1360)
  ```

  Bosses draw last inside `drawViewPortDynamic`, so a boss always
  overlaps actors/player/overlays regardless of position. Hostiles join
  via a new `drawHostiles()` beside each `drawBossses` (hostiles plan §3
  item 4, `traps-ini-plan.md:460`) — they become granule-mover family
  members in this order.
- **SW twin** mirrors: `EngineSW::drawScreen` `src/engine_sw.cpp:542`
  (drift-free), `drawBossses` call :1132 / def :1153 (+2, `f4ac6fc`).
- **Pixel draw positions already exist.** The player draws via
  `pxDrawX()/pxDrawY()` (:1073-1074 cull, :1080 `spritePxOrigin`) —
  pixel space, transit-aware (P3: transit may trail the committed cell
  one tile, same rule as gatherActors, :1069-1070); view cull is
  `>> 4` (÷16 → tile). Bosses render on the 8-px grid (`GRID_SIZE = 8`
  :1369; "bosses are drawn on a 8x8 grid overlayed on top of the regular
  16x16 grid" :1371), factor-aware (:1441-1445).
- **No `CEntity` family exists in `src/` yet** (re-verified 2026-12-23):
  `CBoss : public ISprite` (`boss.h:45`), `CActor : public ISprite`
  (`actor.h:29`), and the player is a `CActor` (`engine_hw.cpp:1068`).
  `pxDrawX/pxDrawY` exist only on `CActor` (`actor.h:95-106`); `CBoss`
  has no equivalents yet — that gap is exactly what §2's first
  constraint targets. The family named below is the ruled future fold
  (`ISprite → CActor | CEntity → {CBoss, CPlayer, CHostile}`), not
  current code.

## 1. The ruled draw order (future)

Verbatim: *floor tiles are drawn first; then other tiles, actors, player;
boss and hostile ordered by their incremental absolute higher bound Y
(y + height).*

1. **Floor tiles** first (background).
2. **Other tiles, actors, player** next.
3. **Boss and hostile** sorted by bottom edge (`y + height`).

The depth key is the bottom edge in a **common space**. The renderer
already computes that space: pixel-Y (`pxDrawY()` + height), which
bridges the fold's two coordinate spaces — `CActor` is tile-space
(×16 px, `ACTOR_GRANULAR_FACTOR = 1`, `src/actor.h:319`), the `CEntity`
family (`CBoss`/`CPlayer`/`CHostile`) is granule-space (×8 px). Granule
resolution (8 px) sorts finer than tile (16 px) — an asset, not a
liability.

Two places today's order differs from the ruling: overlays stamp after
actors (:1137), and the player holds a discrete slot instead of sharing
a sort. Both converge when depth ships (§2).

## 2. Constraints the CEntity fold must honour (now)

- **Uniform draw positions.** `CEntity` members expose
  `pxDrawX()/pxDrawY()`-equivalents exactly as `CActor` does, so the
  depth key needs no per-family special-case. The shared `CEntity` base
  (fold ruling: `ISprite → CActor | CEntity → {CBoss, CPlayer,
  CHostile}`) is the right home.
- **One gathered+sorted list.** `gatherActors` (:1065) is the seam a
  sort slots into; the player's discrete slot (:1068-1085) and the boss
  pass (:1141/:1360) merge into the single gathered list when depth
  ships.
- **Common key across spaces.** Tile-space and granule-space positions
  normalise to pixel-Y (bottom edge) before sorting.
- **Layer occlusion is a separate z notion.** "Entity behind a foreground
  tile" is layer ordering, not y-sort; the two compose but are distinct.
- **Granular tiles stay collision-only.** Visual depth of partial
  (granule) tiles is a separate renderer extension, outside this plan's
  draw order.

## 3. Next consideration — composite structures

Arch, statues and other composite structures using 2 or more tiles: how
they take part in the depth order. Open design (not ruled):

- Do they sort by their own bottom edge like a granule mover, or hold a
  fixed layer slot (a statue is scenery, not an actor)?
- A multi-tile structure spanning depth bands — one sort key (its
  bottom edge) or per-tile contribution?
- Do they occlude entities behind them (layer z) or interleave by y
  (painter)?

## 4. Open questions

- **Actor/player sort participation.** The ruling names boss + hostile
  as bottom-edge-sorted; actors and player come "next" after other
  tiles. Do actors/player also y-sort, or hold fixed slots relative to
  the sorted boss/hostile band? (Ruling needed when depth ships.)
- **SW renderer parity.** The `EngineSW` twin must mirror the order;
  the double-render convention (hostiles plan §3 item 4) applies.
- **When depth ships.** Future plan — does not block hostiles phases
  1–2 (loader + trap kind) or the fold's collision work. Record the
  constraint now; implement on demand.

## 5. Relationships

- **Hostiles plan** (`traps-ini-plan.md`): the `CEntity` fold ruling
  (hierarchy, shared quadrant collision) comes from that discussion;
  this plan depends on it for uniform draw positions. Hostile rendering
  (§3 item 4, `drawHostiles`) slots into this order.
- **CActor** is unchanged (tile mover); keeps tile-space draw, depth key
  normalises.
- **CBoss**: boss adoption into CEntity (fold ruling) rides the same
  workstream; boss factor-aware 8-px rendering (:1441-1445) is the
  precedent for granule-space draw keys.
