# P4 (C6): sfx→fx port — landing notes (2026-12-02)

Deletes the classic `sfx_t` dialect: the struct, the `Sfx`/`SfxTimeout`
enums, `m_sfx`/`getSfx`/`purgeSfx`, the sfx save section, the sfx loops in
both `gatherSprites` copies, the `>= TILES_TOTAL_COUNT` draw branches in
both backends, and the seven `SFX_*` rows of `g_animzSeq` (SEQ_COUNT
36→29). One dialect down; §2.1's thesis proven on the "static + ttl"
corner.

## Where the seven effects went

`g_fxData` gains ids `FX_SFX_SPARKLE .. FX_SFX_FLAME` (`enum FxSfx`,
appended past the sheet-generated `MAX_FX` — `sfx_public.h` stays
generated-only). Each record: `sheet = FX_SHEET_ANIMZ` (new `FxSheet`
enum), `front = {ANIMZ_*, ANIMZ_*_LEN}` (same table rows the animator
carried), `speed = 3`, `flags = FX_REPEATABLE | FX_GLOBAL_PHASE`,
`w = h = 16`, `ttl` = the retired `SfxTimeout` value.

## Phase identity (the load-bearing part)

Legacy sfx drew in pass B via `calcSpecialFrame` →
`getSpecialInfo(tileID)`: frame `animz[base + m_offset % frames]`
(`saim = 0`, the `tileID < TILES_TOTAL_COUNT` guard never let the sfx
`AIM_NONE` (0xff) into the row math). The new `FX_GLOBAL_PHASE` flag in
`fxFrameIndex` returns `base + globalOffset % count`, and
`getFxToDraw` passes `CAnimator::offset()` — the same `m_offset` read at
the same point in the tick. Bit-identical frames, and all instances of a
kind stay in lockstep, exactly as the global animator made them. Per
instance timers (per-spawn phase restart) would have re-animated every
explosion differently — that corner stays closed until the P5 core says
otherwise.

## Lifetime identity

`purgeSfx` decremented per gameplay tick and erased at 0; `tickFx`
counts up and erases at `timer >= ttl` with `ttl = timeout`. Same tick
block, same order after `manage*` spawns, so a T-tick effect draws on
exactly the same ticks in both worlds (`testLegacyFxTtl` in `t_game.cpp`
pins the boundary; `t_fx.cpp` round-trips a restored host through the
same gate).

## Anchor identity

`spawnFx` centers the 16px anchor in the tile; `drawFx` anchors at frame
center; animz frames are 16px → top-left = tile origin, the same pixel
pass B blitted.

## Accepted micro-diffs

1. **Layer order**: sfx drew inside pass B (gather order, interleaved
   with special-case mobs); their hosts now draw in the fx-front pass,
   i.e. always above pass-B mobs. Overlaps of an explosion with a
   special-case mob at the same pixel are the only visible case.
2. **Culling edge**: legacy culled by tile-cell window in gather; fx
   cull by px center inside the view inflated by w/2,h/2. Differs only
   for effects on cells straddling the exact viewport margin.
3. **Save-resume phase**: `m_offset` is not serialized; both old and new
   schemes resume animation from the live counter, so no regression, but
   restored sfx were never phase-persistent and still aren't.

## Wire

`ENGINE_VERSION` `0x02010000` → `0x02010001` (sfx save section deleted);
`EXPECTED_VERSION` mirrored in `tests/unit/t_game.cpp`. `fx_t` itself
unchanged; hosts ride the existing 12-byte fx records.

## Spec

`docs/spec/gamespec/extended-fx.md`: superseded-by-port banner at the
top; N2 and C1 flagged inline (they explicitly froze the deleted
dialect). No compliance module hash-tracks this file.

## Still open (not P4's job)

- Per-instance-phase sfx variants (D19 global vs instance) stay global;
  revisit when P5's `advance`/`resolveFrame` core exists.
- P3 pixel-transit remains blocked on the §3.4 rulings; the barrel-flame
  host above a moving barrel will want the anchor in px when movers
  transit.
