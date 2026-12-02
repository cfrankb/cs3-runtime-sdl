# P3 landing notes — pixel-transit movement (D30 R3)

Landed 2026-12-02. `ENGINE_VERSION` 0x02010002 (CActor wire record
gains the transit fields; `tests/unit/t_game.cpp` `EXPECTED_VERSION`
mirrored). 113/113 ctest, warning-free build.

## Model — derived draw offset, not anchor lead

§3.1 sketched the anchor (`m_px/m_py`) stepping forward while the
committed tile waits. P3 landed the dual instead: the anchor keeps the
P1 invariant (`px == committed tile << 4`, wire truth unchanged) and
the **draw position is derived** from a per-actor transit state
`{N, e, dx, dy}`:

```
pxDraw*() = committedPx - dir * (16 - (e * 16) / N)
```

`e` advances once per tick (`stepTransit()`); at `e >= N` the transit
clears and `pxDraw*()` returns the anchor verbatim — the Bresenham
spread `pxAt(e) = (e * 16) / N` (plan §3.1) lands **exactly** on the
committed tile on tick N of the slide.

Why not anchor-lead: the A* search **probes live actors** with
`sprite.move(...)` + restore (ai_path.cpp ~L210). Anchor-mutating
transit would be shredded by those probes (mid-transition anchor
teleports, frequent on path re-searches). With the derived model the
probes only move anchor/committed in lockstep — restore is exact and
the transit fields are untouched. Bonus: no logic path can ever observe
transit; `m_x/m_y`, `pos()`, grid keys and `pxPos()` are byte-identical
to P1/P2, so the §3.4-1 "logic reads committed tiles" rule holds by
construction, not by discipline.

## Commit funnel — where slides start

- `CGame::shadowActorMove` (game.cpp): after `actor.move(aim)` and the
  grid insert, `n = transitN(actor)`; `n > 1` starts the slide with the
  committed step delta as direction. Covers mobs (MONSTER/V3/GHOST/
  DRONE/VAMPLANT), crushers, pushed boulders, ice slides, bullets, and
  the `CPath::followPath` commit (ai_path.cpp ~L1728) — every mob-family
  commit already funnels here.
- `CGame::playerMove` (new, game.cpp): replaces the two
  `m_player.move(aim)` sites in `CGame::move`; N = `playerSpeed()`
  (3, sugar-rush 2). Player interpolates too — §3.4-3 "no knob".
- `CGame::transitN` (defined in game_ai.cpp next to the gates it
  mirrors): crusher family → type speed bits `(type & 3) +
  SPEED_VERYFAST` (2..5); moveable/bullet → 1 (they commit at player or
  per-tick pace — snap stays snap); otherwise `TileDef::speed` clamped
  to [2,8], else 1. N ≤ 1 commits never enter transit: today's frame
  exactly.
- `setTileAnchor` (the single position funnel) clears `m_transitN`:
  teleports, respawns, level load and the `read` clamp win over a
  pending slide.

## Tick plumbing

`CGame::stepActorTransits()` (player + every monster) runs in the
`!timeFrozen` block of `CGameMixin::mainLoop` right after `tickFx()`,
i.e. after the manage* commits — a tick-T commit draws `pxAt(1)` in
tick T, so no mover lags its commit and `N=1` movers are pixel-
identical to before. Frozen time freezes steps with the monsters.

## Wire

`{m_transitN, m_transitE, m_transitDX, m_transitDY}` appended after
`m_tileID` in `readCommon`/`writeCommon`. Load sanitizes
(`n > 8 || e > n || |d| > 1` → snapped, LOGW) — a corrupt field can
only mis-animate, so it degrades instead of rejecting the save. A save
taken mid-slide resumes mid-slide.

## Draw switch (both backends)

- `sprite_t.x/y` become **world px** (`CActor::pxDraw*()`), not tile
  indices (both parallel structs: `Engine::sprite_t`,
  `CGameMixin::sprite_t`; the frame resolvers never read x/y).
- Both `gatherSprites` copies gather the px position and cull on
  committed cell **or** draw cell (a slide can reach the view from one
  cell outside; same rule for the player's draw gate).
- Placement: `Engine::spritePxOrigin` reproduces the old half-tile
  parity rule per the sprite's *current* cell, so a non-transiting
  actor's pixels are **identical** to the old cell path.
- SW: `EngineSW::drawActorSprite` generalizes the old
  `viewportEdgeRect` edge handling to a full viewport clip (transit can
  hang 15 px past the old clip cases). HW: GPU scissor, origin swap only.

## Accepted micro-diffs

1. Mid-transit entry into the first visible cell at odd camera parity
   shifts by the parity half-tile once, like any tile-locked sprite
   always did.
2. A re-commit before the previous slide lands (e.g. crusher reversal
   or A* step committed at a gate faster than N) restarts the slide 16
   px behind the new target: the sprite hops back to the previous
   commit cell and slides again. Presentation only; logic rhythm
   unchanged.
3. Hit/hazard/PU resolution happens at commit while the sprite may
   trail ≤ N−1 ticks — §3.4-1 ruling, this is the ruling's visual.

## Pins added

- `t_actor.cpp`: N=4 slide sequence {64,68,72,76,80} exact-landing;
  `pxDraw*()` == anchor outside transit; `setPos` clears a pending
  transit; mid-transit state round-trips on the wire (`pxDrawX/Y`
  clone checks).
- `t_game.cpp`: `EXPECTED_VERSION` 0x02010002.
- `t_engine.cpp` / `t_gamemixin.cpp`: gather expects world-px sprite
  coords (`tile * 16` for idle actors).

## Still open

- P2's per-site multi-occupant victim/chain rules: P3 kept transit
  presentation-only, so no shared *logic* cells were created — that
  item stays open (it belongs to whoever first needs two occupants in
  one cell's logic).
- P5 (records + 3-function core): unchanged, blocked on the mcxz
  record file (D23) and the four player rulings.
