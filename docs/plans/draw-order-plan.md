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

## 0. Ground (verified 2026-12-18 @ `74c5e47`)

- **No depth sorting today.** Zero `std::sort` / `std::stable_sort` /
  `std::partial_sort` / `qsort` calls anywhere in `src/`. Z is pure call
  order.
- **Render sequence** (`EngineHW::drawScreen` `src/engine_hw.cpp:341` →
  `drawViewPortDynamic` :967–1118, one function):

  ```
  map layers, top→bottom, step TILE_SIZE    :988-1009 (drawViewPortInner)
  gatherActors → sprite_t vector            :1018
  player discrete slot                      :1021-1038 ("old tile-pass
                                            slot below fx-back", :1014)
  gathered actors loop (non-special-case)   :1040+
  special-case mobs + fx-back               (below, per :1015 comment)
  drawFx                                    :1088
  overlay tiles                             :1090-1091
  drawBossses — boss pass                   :1094 (def :1313)
  ```

  Bosses draw last inside `drawViewPortDynamic`, so a boss always
  overlaps actors/player/overlays regardless of position. Hostiles join
  via a new `drawHostiles()` beside each `drawBossses` (hostiles plan §3
  item 4, `traps-ini-plan.md:460`) — they become granule-mover family
  members in this order.
- **SW twin** mirrors: `EngineSW::drawScreen` `src/engine_sw.cpp:542`,
  `drawBossses` call :1130 / def :1151.
- **Pixel draw positions already exist.** The player draws via
  `pxDrawX()/pxDrawY()` (:1026-1027 cull, :1033 `spritePxOrigin`) —
  pixel space, transit-aware (P3: transit may trail the committed cell
  one tile, same rule as gatherActors, :1022-1023); view cull is
  `>> 4` (÷16 → tile). Bosses render on the 8-px grid (`GRID_SIZE = 8`
  :1322; "bosses are drawn on a 8x8 grid overlayed on top of the regular
  16x16 grid" :1324), factor-aware (:1394-1398).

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
actors (:1090), and the player holds a discrete slot instead of sharing
a sort. Both converge when depth ships (§2).

## 2. Constraints the CEntity fold must honour (now)

- **Uniform draw positions.** `CEntity` members expose
  `pxDrawX()/pxDrawY()`-equivalents exactly as `CActor` does, so the
  depth key needs no per-family special-case. The shared `CEntity` base
  (fold ruling: `ISprite → CActor | CEntity → {CBoss, CPlayer,
  CHostile}`) is the right home.
- **One gathered+sorted list.** `gatherActors` (:1018) is the seam a
  sort slots into; the player's discrete slot (:1021-1038) and the boss
  pass (:1094/:1313) merge into the single gathered list when depth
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
  workstream; boss factor-aware 8-px rendering (:1394-1398) is the
  precedent for granule-space draw keys.
