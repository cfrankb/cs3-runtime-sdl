# HW→SW cue parity — Mirror Plan

Status: **IMPLEMENTED 2026-12-10** (gaps 1–5; gap 6 shipped earlier
2026-12-09). The 2026-12-09 ledger ruling "backend-divergence is the
point" was reversed the next day and this plan executed as scoped; the
ledger entry now records the shipped state. Date: 2026-12-08. Scope: port
the gameplay render deltas that the feedback-cues family and its
neighbours added to `EngineHW` only, so `EngineSW` renders the same cues.

## 1. Baseline — SW is already mostly at parity

The cue system lives game-side (`CGame::spawnFx` / `m_fx` /
`fxDraw_t`), so SW picks it up for free through its existing
`drawFx` (engine_sw.cpp:677). Already mirrored: `S_FLASH`,
`visualCues_t` shimmer + hurt border, `drawKeys`/hearts, the
`player2Frame` colour-mask chain incl. the F3 `COLOR_GRAYSCALE`
grey-out (engine_sw.cpp:785), the `S_SUGAR` border, the `m_ticks >> 3`
orange low-timeout blink. The F1/F2 wake/sleep growls, the B2 shimmer
spawner and the treasure/hit/water sounds are game-side too — SW
already gets them.

So the work is exactly the five gaps in §2 — all inside `EngineSW`.
No new fx ids, no new sounds, no `CGame`/`CGameMixin` changes, no
`ENGINE_VERSION` bump. Cues stay out of the save stream and the trace
goldens.

## 2. Gaps (verified 2026-12-08; result column filled at implementation 2026-12-10)

| # | Cue | HW site | SW today |
|---|-----|---------|----------|
| 1 | G1 screen shake (`S_SHAKE_MAGNITUDE`/`S_SHAKE_TIMER`, camera-clock parity, no RNG) | engine_hw.cpp:931-943 (`calcViewGeometry` then `sx/sy`), offsets applied to tiles/fx/bosses via `m_viewShakeX/Y` (hw.cpp:1043-1044, 1271) | **SHIPPED** — formula hoisted to `Engine::calcShake` (engine.h, next to `calcViewGeometry`) as the single home; HW refactored to call it; SW tiles (rect-clamped spill), `drawActorSprite` both loops, `drawFx` anchors, glow blits and `drawBossses` (via `m_viewShakeX/Y`) all offset; `test_engine_shake_math` |
| 2 | F4 urgent timeout (≤5 s → RED blink `(m_ticks>>2)&1`, on top of the orange blink both backends have) | engine_hw.cpp:780-787 | **SHIPPED** — mirrored in `EngineSW::drawTimeout` |
| 3 | C5 fire-tile flame pop (`FX_SFX_FLAME` on the player each hurt stage) | engine_hw.cpp:671 area (fire tile + F3 freeze comment in the `player2Frame` colour chain) | **FREE PARITY** — locate disproved the premise: the pop is game-side `CGame::player2Frame` TYPE_FIRE branch (game.cpp:354), already shared. The real SW gap was the adjacent F3 `S_TIME_FREEZE_TIMER` grey-out half of the condition, now added |
| 4 | Low-health red screen breath (≤ ¼ `maxHealth()`, god-mode/death opt-out, wall-clock ~1 Hz, alpha 25↔55) | engine_hw.cpp:342+ block in `drawScreen` | **SHIPPED** — `tintTelegraphTile` generalised into `EngineSW::blendTint(frame, x, y, w, h, tint, num, den)` (kept pixel-identical for the telegraphs); breath block added in `drawScreen` between the flash fade and the letterbox, Qt-host fallback `m_ticks >> 5`; `test_gamemixin_blend_tint` |
| 5 | Locked-door deny red-cell blink | engine_hw.cpp `drawViewPortDynamic` tail (`S_BUMP_TIMER`/`S_BUMP_X/Y`, RED at 120/255, `(m_ticks & 1)`) | **SHIPPED** — located at the HW viewport tail (not tile-based via `doorKeyTile`), mirrored via `blendTint` |
| 6 | Charge-glow additive re-blit on casters (combat-cues B3: tile tells pulse the shooter sprite, boss skill/bullet casts glow, ttl-accelerating blink, `EngineHW::drawGlowBlit`) | engine_hw.cpp `drawViewPortDynamic` sprite loops + `drawBossses` | **SHIPPED 2026-12-10** — `EngineSW::addGlowBlit` (saturating per-pixel add; yellow keeps R+G, red keeps R + ~1/4 G/B per hw colour mods; same `m_ticks / max(ttl,1)` blink ramp; flip-respecting); same `glowAtTile`/`glowForBoss` scans + boss-list-index loop in both SW loops and `drawBossses`; `test_gamemixin_glow_blit` pins the arithmetic |

## 3. Method per gap

### 3.1 Screen shake — reuse the precedent, do not clone the block

HW's formula is 12 lines reading `statsConst()` (deterministic; the
comment at hw.cpp:931-933 explicitly says it "follows the SW shiftLEFT
precedent"). First locate where the S_SHAKE pair is set and where the
SW `shiftLEFT` loop lives — the precedent may already provide the
hook. Lazy port: copy the parity computation into
`EngineSW::drawViewPortDynamic` (same `sx/sy` locals), offset
`viewLeft/viewTop` and the `drawFx` geometry by it, and zero the
offsets around the boss pass like hw.cpp:1269-1271. If the formula
wants a third home later, hoist it then (one implementation, not two).

### 3.2 Urgent timeout — two lines

Mirror hw.cpp:780-787 into `EngineSW::drawTimeout`: add
`urgent = timeout <= 5` and the `RED` override on `(m_ticks>>2)&1`.

### 3.3 Fire pop + low-health breath — one shared blend helper

- Fire pop: add the fire-tile branch + `spawnFx(FX_SFX_FLAME, px, py)`
  in the `player2Frame` hurt-stage chain, matching HW's trigger point
  exactly (per hurt stage, not per tick).
- Low-health breath: extend `tintTelegraphTile` (engine_sw.cpp:641)
  into a shared `blendRed(CFrame &, x, y, w, h, alphaNum, alphaDen)`
  loop — telegraph call becomes `(x,y,TILE_SIZE,TILE_SIZE,1,4)`, the
  breath call is full-frame with the oscillating alpha
  (`SDL_GetTicks()/500` parity, 25↔55 over 255), painted after the
  viewport and before the status row, matching HW's layering. Skip
  the tint under god mode and at health 0, same opt-outs.

## 4. Locked-door red-cell blink — locate before porting

Not yet pinned in HW (grep of game.cpp/engine_hw.cpp for the deny-red
cell found nothing obvious; the A2 cue's red blink may be tile-based
via `doorKeyTile()` in the viewport pass). Step: grep the phase-1
plan (`archive/feedback-cues-phase1-plan.md`) + `doorKeyTile` call
sites, find the HW draw site, mirror the red-cell overlay into the SW
viewport pass with the same timing source. If it turns out the blink
is already fx/stat-driven, it's free parity — verify and close.

## 5. Verification

1. `cmake -B build && cmake --build build && ctest --test-dir build`
   — expect 119/119 with zero code-side ripple.
2. `t_screenfx` suite (screen-fx knobs are engine-level statics shared
   by both backends) must pass untouched.
3. Trace goldens: `ctest -R trace` untouched; any movement means a
   cue leaked game-side (wrong) → fix, don't regen.
4. New checks: extend `tests/unit/t_engine.cpp` with (a) shake math —
   same `statsConst` inputs → same `sx/sy` both backends; (b) the
   `blendRed` helper pixel maths. Both pure functions, no display
   needed.
5. Manual (replaces the retired §6 pixel-identity row, which becomes
   a cue-parity row): run the same level in both backends; shake
   amplitude/phase, timeout red cadence, fire pops, low-health breath
   cadence and door-deny blink match; HUD stays still during shake.
6. Docs: flip the §6 batch row and the "Closed by ruling" entry in
   `feedback-cues-skip-notes.md` to "superseded by this plan"; update
   `docs/shared-surface.md` if the shake/blend maths get a shared
   home; archive this plan when §5 passes.

## 6. Out of scope

`drawScreenFx()` (level-transition overlay) parity, `fazeScreen` bit
parity, the C1 pre-drop telegraph build call (§4 ledger), and the
`drawKeys()` HUD-slot pulse (§4 ledger) — mirror those only after
they ship/settle in HW.

## 7. Cross-compiler notes

Touch only `src/engine_sw.*` and `tests/unit/t_engine.cpp`; no new
includes beyond what engine_sw.cpp already has (`SDL_GetTicks` is
already used HW-side and SDL3 is linked everywhere). No Qt/emscripten
surface touched; clang-format baselines apply (check both files'
violation counts before/after).

Deviations at implementation: `SDL_GetTicks` was NOT already used
SW-side, so the breath clock sits under `#ifdef ENGINE_SW_SDL` with a
`m_ticks >> 5` fallback for the Qt host build; `t_engine.cpp` gained
`test_engine_shake_math` and `t_gamemixin.cpp` gained
`test_gamemixin_blend_tint`; `src/engine.h` gained the shared
`Engine::calcShake` (not in `bin/utils/sync.sh`'s editor sync list, so
no editor mirror needed) and `EngineSW::drawActorSprite` gained two
defaulted shake-offset params.

## 8. Results (implemented 2026-12-10)

- Build clean (`cmake -B build && cmake --build build`), zero new
  warnings; `ctest --test-dir build` 128/128 passed (suite count grew
  past the plan's 119 since gap 6 + t_screenfx landed). The two new
  tests pass; trace goldens and `t_screenfx` untouched.
- clang-format violation counts identical to HEAD baselines for all
  touched files.
- Gap 3's premise was wrong (fire pop already game-side); the located
  real gap (F3 freeze-clock grey-out) was fixed as part of it.
- Gap 5's HW site was pinned at the `drawViewPortDynamic` tail
  (`S_BUMP_TIMER` red-cell blink), not `doorKeyTile`-based as §4
  guessed.
- Boss pass: the boss sprite and glow blit shake; the HP bar and name
  caption stay stable, matching HW's HUD-extras-zero decision.
- Open: manual dual-backend playtest (fire breath, door bump, boss-cam
  shake vs stable bars) — the one step ctest cannot do.
