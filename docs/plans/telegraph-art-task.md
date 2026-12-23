# Telegraph art task (plan fx-boss-skills §5, deferred at step 6)

> Update 2026-12-10: combat-cues Track V baked pvfx `status/target-mark`
> into the fx sheet as `FX_TARGET_MARK` (RED + YELLOW hue-rotate rows) for
> the scheduled-tell marker. It is a candidate ground-marker for the still
> `-1` `telegraphFx` rows in `bossdata.cpp` (sized 68 px vs the ~32x16
> sketched below) — re-evaluate before authoring new art.

> Update 2026-12-23 (verification pass): Track V (`8878794`) made that
> candidate the **live** telegraph visual — the claims below are stale in
> parts. `FX_TARGET_MARK` is fully wired end-to-end: enum
> (`sfx_public.h:26`), sheet baseids (`sfx_private.h:47-50`: RED 135..150,
> YELLOW 151..166, 68x68@16, baked into `data/pixels/sfx.png`; metadata
> `data/pixels/sfx.idx`), alignment-pinned `g_fxData` row
> (`gamesfx.cpp:75`, documented never-spawned — the row exists only to
> keep `g_fxData` parallel with the generated `Fx` ids). The hint path
> (`CGame::getFxToDraw`, `game.cpp:2626-2640`) emits a marker-only draw
> entry for every pending RED telegraph and both renderers blit the 68px
> frame centered on the target tile (`engine_hw.cpp:1311-1343`,
> `engine_sw.cpp:795-813`); the 25% red tint survives only as fallback
> for sheets predating the bake (`engine_sw.cpp:704-710`; stale comment
> `game.cpp:2622`). All six `telegraphFx = -1` rows
> (`bossdata.cpp:1345,1356,1371,1389,1399,1421` — LIGHTNING_STRIKE,
> METEOR, ICE_SPIKE, METEOR_SHOWER, ICE_STORM, FIREWALL) already pulse
> the marker: each tells RED (damage ≥ `TELEGRAPH_RED_DAMAGE`,
> `gamesfx.h:175-180`) with `telegraphTtl` > 0, and the marker is
> tile-generic (player cast tile, MULTI scatter, FIREWALL line), not
> player-only. Consequences for the decision: **reuse = zero code** —
> `-1` just means "no extra spawned instance", and wiring
> `FX_TARGET_MARK` per row would **stack two overlapping markers**
> (spawned + hint-path), the exact stacking the bottom of this file
> warns about; the suggested "gate the tint pass on `telegraphFx < 0`"
> would now gate off the marker itself. **New art** costs a new `Fx`
> enum id shifting the serialized `m_fx`/`m_pendingFx` →
> `ENGINE_VERSION` bump + trace-golden regen + renderer rework
> (baseids hardcoded) + an anti-stacking gate. What remains genuinely
> open is the eye-test: is the 68px pulse acceptable on 16px tiles
> (`engine.h:66`), or is a distinct/smaller marker wanted?

Boss skill casts are implemented (§7) but strike without a visual warning:
`bossSkillDef_t::telegraphFx` is `-1` for every row because no ground-marker
art exists on the fx sheet (`sfx_private.h` / `data/pixels/sfx.idx`).
**(Stale 2026-12-23: marker art exists and the hint path renders it —
see update above; `-1` now only suppresses an extra spawned instance.)**

To enable, per telegraphed skill (six rows as of 2026-12-23:
`LIGHTNING_STRIKE`, `METEOR`, `ICE_SPIKE`, `METEOR_SHOWER`, `ICE_STORM`,
`FIREWALL`):

1. Author a small ground-marker strip (target ~32x16, a few frames) into the
   fx sheet assets, register a new `FX_*_BASEID`/`FRAMES` pair in
   `src/sfx_private.h` and sheet metadata (`data/pixels/sfx.idx`).
2. Add a `g_fxData` row in `src/gamesfx.cpp`: `FX_REPEATABLE`, short `ttl`
   (the marker should outlive nothing — it warns, never damages; no
   `data/fx` JSON), `align = FX_ALIGN_CENTER`.
3. Set `telegraphFx` (and a `telegraphTtl`) on the registry row in
   `src/bossdata.cpp`. The cast trigger already spawns the marker alongside
   the damaging fx when `telegraphFx >= 0`.

No code changes needed beyond the tables; the §7 cast path and §4 collision
are wired for it (telegraph fx without hitboxes never damages).

Placeholder meanwhile (2026-11-21; **superseded as the primary path by
Track V 2026-12-10 — the tint is now fallback-only for pre-bake sheets,
see the 2026-12-23 update**): a scheduled skill strike
(`CGame::scheduleFx`, warning window = the row's `telegraphTtl`; authored
rows use 6 ticks = 1/4 s) tints its target tile 25% red until the fx spawns
(`fxDraw_t::telegraph` from
`CGame::getFxToDraw`; `CGameMixin::tintTelegraphTile` + the telegraph
branch in `EngineHW::drawFx`). When the real marker is enabled per row,
remove that red-tint pass (or gate it on `telegraphFx < 0`) so the two
hints don't stack. **(2026-12-23: do not gate on `telegraphFx < 0` — the
hint pass IS the marker now; gating would remove the live visual.)**
