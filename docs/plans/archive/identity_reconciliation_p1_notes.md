# Identity reconciliation — P1 landing notes (coordinate widening, D30 R2)

Landed 2026-12-02. Maintainer ruling 2026-12-02: **additive px anchor**
(variant of §3.4.4). `CActor::x()/y()/pos()` deliberately stay tile-space
(ISprite/physics space, `getGranularFactor() == 1`); the px anchor is a
new member, not a redefinition of `x()`. The literal "px-native x()"
wording of §3.4.4 was rejected at implementation time because it silently
breaks `AStar::findPath` (map bounds and probe steps are derived from
`pos()/getGranularFactor()`, so a px-native override with factor 1 makes
A* treat px as tiles) while the compiler enumerates nothing.

## What landed

- `CActor` gains `uint16_t m_px, m_py` — the px anchor, kept in lockstep
  with the committed tile by the private funnel `setTileAnchor()` (the
  single mutation point behind ctor, `setPos`, `move(aim)`,
  `move(x, y)`, `move(Pos)`).
- Accessors `pxX()`, `pxY()`, `pxPos()`. Until P3 pixel transit the
  anchor is exactly `tile << 4`; `t_actor` asserts that invariant.
- Wire record: the first two fields (uint8 tile x, y) become **uint16 px
  x, y** (+2 bytes). `readCommon` derives the committed tile via
  `px >> 4`. Level "export re-stamps by dividing" is the same `>> 4`.
- `ENGINE_VERSION` `(0x0200<<16)+0x0014` → **`0x02010000`** (exploration
  plan D3 epoch); `EXPECTED_VERSION` in `tests/unit/t_game.cpp` mirrored
  in the same change. Old saves hard-rejected, no compat branch.
- `tests/unit/t_actor.cpp`: forged-aim record offset moved 3 → 5 (new
  layout x.px(2), y.px(2), type, aim), px round-trip + tile<<4 checks.
- Recorder out of scope (Q12: input bytes only), unchanged.

## Untouched by design (the additive seam's payoff)

Every tile-space consumer — `ai_path` (factor 1, probe teleports),
`canMove`/`scanPos`, the monster grid keys, `game_ai` AI/aim checks, the
boss seam (`boss.cpp` reads `actor.m_x` tiles), camera, both draw
backends and all test fixtures — compiles and behaves exactly as before;
tile-space logic is bit-identical per the P1 exit bar.

## For P3

The anchor is the field P3 advances ahead of the tile during a
transition (destination tile commits, px chases over N ticks); draw
sites switch from `tile * TILE_SIZE` to `pxX()/pxY()`. The §3.4 items 1
and 3 rulings (commit-time hit resolution; interpolate-all movers) still
await maintainer confirmation before P3 starts.
