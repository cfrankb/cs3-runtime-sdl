# Mr. Demon hurt animation not triggering on ice cube hit (OPEN)

Bug report 2026-12-23: "Mr Demon hurt animation not triggering when it is
hit with ice cube."

## Symptom

When an ice cube (TYPE_ICECUBE) hits Mr. Demon (boss type 0xb0, the only
boss carrying `BOSS_FLAG_ICE_DAMAGE`), the boss does not play its hurt
animation sequence.

## Expected

Per `docs/spec/bosses/bosses.ini` `[Mr. Demon]`: `flags BOSS_FLAG_ICE_DAMAGE`
and `hurt 4` (4-frame hurt sequence, base frame 12). An ice cube impact
should deal `ID_ICE_CUBE_DAMAGE` (valstore default 16) and put the boss into
`CBoss::BossState::Hurt` for the length of the hurt sequence, same as any
other damage source.

## Actual

The hurt animation does not trigger on ice cube impact.

## Repro

In game: get Mr. Demon to overlap an ice cube's slide path (push/throw an
ice cube into him). Observe the boss — no hurt flinch/animation.

## Investigation (2026-12-23)

### Verdict

The hurt animation **does trigger** in the current tree. The full chain
damage → `Hurt` state → flinch frames → recovery was verified by code trace
and two new passing repro scenarios. No code defect found; the report stays
OPEN pending reporter input (see *Remaining hypotheses*).

### What was verified

1. **Repro scenarios** — added to `tests/unit/t_game_ai.cpp` (registered in
   the `scenarios[]` table):
   - `testIceCubeBossHurt`: stationary cube on world tile (6,6), under
     Demon's MAIN hitbox. Asserts hp drop == `ID_ICE_CUBE_DAMAGE` (16),
     `BossState::Hurt` entered, cube melted (grid empty). **Passes.**
   - `testIceCubeSlideBossHurt`: real tick order (`manageMonsters(t)` →
     `manageBosses(t)`, matching `CGameMixin::stepGamePlay`,
     `src/gamemixin.cpp:452-453`); cube slides right from (3,6) into the
     boss tile, boss pinned in Attack. Asserts damage amount, Hurt seen,
     exact `ID_ICE_CUBE_DAMAGE`, and the white flash frame showing (see
     addendum below). **Passes.**

2. **Damage chain** (code trace):
   - `CGame::manageBosses` (`src/game_ai.cpp:451`): per-boss order is
     `animate()` (gated by `speed_anime`; Demon = 3) →
     `handleBossHitboxContact` (every tick, ahead of the speed gate at
     `:525`) → speed gate → state machine.
   - ICE_DAMAGE block (`src/game_ai.cpp:407-437`): gated by
     `BOSS_FLAG_ICE_DAMAGE` (Demon has it, `data/bosses/bosses.ini:20`).
     `testHitbox1` scans the boxes for `TYPE_ICECUBE` actors; any
     non-SPECIAL1 hit calls `sustainDamage(getValStore(ID_ICE_CUBE_DAMAGE))`;
     the cube always melts (splash + `FX_SFX_EXPLOSION6`).
   - `CBoss::sustainDamage` (`src/boss.cpp:626-661`): hp > 0 →
     `setState(Hurt)` + `hurt_sound` (`SOUND_BOSS_HURT`, ini:33) on first
     entry. Only a dead boss is skipped (Death/Corpse/Hidden@0hp — the
     2026-12-13 post-death gate).
   - `setState` (`src/boss.cpp:593-600`) resets `m_framePtr = 0` and only
     diverts to Hidden when the sequence length is 0 — Demon's `hurt 4`
     (ini:45) is non-zero.

3. **Flinch playback and recovery**:
   - `animate()` (`src/boss.cpp:405-448`) advances the hurt sequence every
     3 ticks; after 4 frames the boss returns to Patrol. Window = 4 × 3 =
     12 ticks = **0.5 s** at the 24 Hz sim rate (`EngineConst::TICK_RATE =
     24`, `src/engine.h:53`).
   - The state machine (`src/game_ai.cpp:528-541`) only branches on
     Patrol/Chase — **Hurt cannot be overwritten** by patrol/chase logic;
     the flinch always plays out.

4. **Frame data** — `data/pixels/sheet0.obl` (PNG 496×464) carries a private
   `obLT` chunk: version 2, **65 tile rects**. `handleSeq`
   (`src/bossdata.cpp:1210-1284`) allocates Demon's sequence bases
   cumulatively in ini line order (the `frame` counter resets only at
   `>>>sheet`, `:1057`): moving base 0 (frames 0-3), attack base 4 (4-11),
   **hurt base 12 (frames 12-15)**, death base 16 (16-21). The hurt rects
   (80,256), (160,256), (240,256), (320,256) — all 80×64 — are present and
   inside the sheet. `currentFrame()` = base 12 + framePtr (aims = 1, so
   `aimSlot` is always 0) → exactly frames 12-15 during Hurt.

5. **Renderers** — both are state-driven via `getCurrentSeq()` (Hurt →
   `m_bossData->hurt`, `src/boss.cpp:391-392`):
   - HW (`src/engine_hw.cpp:1400-1403`): `getTile(currentFrame())`;
     `TileSet::getTile` (`src/tileset_tex.h:62-66`) returns nullptr only
     past the end (id ≥ 65) — frames 12-15 draw fine.
   - SW (`src/engine_sw.cpp:1177-1189`): picks `m_sheet0->frames()` for
     `sheet == 0` — the same 65-frame vector.

6. **Geometry** — Demon's MAIN box is `{m_x, m_y, 4, 2}` half-tiles
   (`src/boss.cpp:96-100`; the ini `hitbox 2, 6, 4, 2` line contributes
   only width/height to the box — its x/y (2, 6) are sprite-placement
   offsets per `docs/briefs/boss-hitboxes.md`). Demon has no JSON hitbox
   file, so MAIN is his only box. At half-tile (12,12) it covers world
   tiles (6,6) + (7,6). Bosses are not in the monster grid and
   `CActor::canMove`/`pushChain` never check bosses — a sliding cube always
   passes over the boss tile (confirmed by the slide repro).

7. **History** — no recent regression: the commits touching
   `src/game_ai.cpp`, `src/boss.cpp`, `src/bossdata.cpp` are bomb/other-boss
   work; nothing touches the ice-damage path.

8. **Suite** — full `ctest --test-dir build`: **151/151 passed**, including
   both new scenarios.

### Addendum: the white flash frame (reporter cue)

Reporter cue: "the hurt animation has a distinctive white frame, encoded in
the sprite sheet itself." Confirmed — it is sheet art, and the engine shows
it:

- **Art**: decoding the obLT rects of `data/pixels/sheet0.obl`, frame 13
  (HURT1 = `hurt.base + 1`) is **100% white pixels** (avg RGB 255,255,255
  over Demon's silhouette, ~38% opaque coverage), while frames 12/14/15 and
  every other Demon frame are the normal dark red (~RGB 86,38,35). A
  classic hit-flash frame baked into the sheet.
- **No engine-side flash for bosses**: `COLOR_ALL_WHITE`/`HurtFlash` is
  player-only (`S_PLAYER_HURT` → `m_tileset_users` mask;
  `src/engine_hw.cpp:707-756`, `src/engine_sw.cpp:553`). The boss blit
  passes no color mask (`src/engine_hw.cpp:1400-1403`) — the white frame
  comes purely from the art, as designed.
- **On-screen time**: on the hit tick `setState(Hurt)` resets
  `framePtr = 0` (frame 12 draws; `animate()` already ran ahead of the
  contact scan that tick). Each `animate()` interval (3 ticks at 24 Hz)
  advances one frame, so the white frame 13 stays on screen for **exactly
  one interval ≈ 3 ticks ≈ 0.125 s** per hit, then 14, 15, and recovery to
  Patrol.
- **Pinned by test**: `testIceCubeSlideBossHurt` now asserts
  `currentFrame() == hurt.base + 1` is observed during the Hurt window —
  the sim provably displays the white flash frame, not just the state.

### Remaining hypotheses for the field report

Most likely first:

1. **The cue is brief.** The full flinch lasts 12 ticks (0.5 s), but the
   distinctive white flash is on screen for only ~3 ticks (≈0.125 s) per
   hit, alongside the melt FX (splash + explosion) and the hurt voice. If
   the reporter confirms melt + HP drop but never saw the white flash, that
   is a genuine discrepancy — get a screen capture of the impact moment.
2. **Level geometry.** MAIN covers only the boss tile + the tile to its
   right. A cube sliding through an adjacent row/column passes without
   overlap — no damage, no melt. (Ask: did the cube visibly melt on
   impact?)
3. **Stale build.** Behaviour differs if tested before Demon carried
   `BOSS_FLAG_ICE_DAMAGE` or before the ice-cube actor refactor.
4. **Dead-boss gate.** A cube hitting an already-dying/dead boss correctly
   does nothing (2026-12-13 gate, `src/boss.cpp:634`).

### Information needed from the reporter

- Which level, and which build (commit/date)?
- Did the ice cube visibly melt on impact (splash + explosion FX)?
- Did the boss HP bar visibly drop?
- If still reproducible: the cube's approach direction/row relative to the
  boss, and a screen capture of the impact moment.

If the reporter confirms melt + damage but no visible flinch, reopen on the
render side with the capture; the regression coverage above stays in the
tree either way.
