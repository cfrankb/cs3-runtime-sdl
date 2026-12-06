# Implementation Plan — Phase 1: Screen Shake (HW) + Locked-Door Bump

Status: **IMPLEMENTED 2026-12-06** (G1 + A2 + `door_bump`; g++ build clean,
ctest 119/119). Manual playtest/valgrind pending maintainer.
Previously: **APPROVED for implementation** (maintainer 2026-12-08: A2 door
bump yes; G1 HW-only — SW renderer is map-editor-only; B2 dropped —
secret walls already use distinct tiles).
Parent proposal: [environmental-feedback-cues-plan.md](environmental-feedback-cues-plan.md)
Date: 2026-12-08

Implements options **G1** (HW screen shake) and **A2** (locked-door bump
feedback) plus the new `door_bump` placeholder sound. No fx-sheet
changes in this phase (red-tint rect, no sprite needed).

## 1. Shared transient state — new GameStats

`src/gamestats.h`, append at end of `enum GameStat` (never renumber;
`CGameStats` is a keyed `unordered_map<uint16_t,int32_t>` serialized as
key/value pairs, so old saves default missing keys to 0 — additive, no
`ENGINE_VERSION` bump):

```cpp
S_SHAKE_TIMER,      // ticks of viewport shake remaining
S_SHAKE_MAGNITUDE,  // amplitude in game px (1 unit = SCALE/2 screen px)
S_BUMP_X,           // locked-door bump feedback cell
S_BUMP_Y,
S_BUMP_TIMER,       // ticks of bump flash remaining
```

`src/game.cpp`:
- `decTimers()` (~:617): add `S_SHAKE_TIMER` and `S_BUMP_TIMER` to the
  dec list (follows the `S_FLASH` precedent).
- `resetStats()` (~:648): add all five to the clear list.

## 2. G1 — Screen shake (HW renderer only; SW untouched)

### Trigger sites (`src/game_ai.cpp`)

- `handleBarrel()` (~:947, where `S_FLASH` is set):
  `set(S_SHAKE_TIMER, 4); set(S_SHAKE_MAGNITUDE, 2);`
- `handleCrusher()` (~:732): in each direction-reversal branch
  (`else if (aim == AIM_LEFT) aim = AIM_RIGHT;` etc.), set
  `S_SHAKE_TIMER = 3`, `S_SHAKE_MAGNITUDE = 1` — small thump on every
  slam end. (Boulder slam shake deferred; boulders stop via
  `handleIceCube`-style aim clear, revisit in phase 2 with `SFX_DUST_PUFF`.)

### Render (`src/engine_hw.cpp`, `EngineHW::drawViewPortDynamic()` ~:895)

After `calcViewGeometry(...)` compute a **deterministic** offset (no
RNG — preserves recorder/ctest determinism), derived from camera-clock
parity, following the SW `shiftLEFT` precedent:

```cpp
int sx = 0, sy = 0;
if (const int mag = game.statsConst().at(S_SHAKE_MAGNITUDE),
                   t  = game.statsConst().at(S_SHAKE_TIMER); t && mag)
{
    const int clock = game.statsConst().at(S_TIME_TAKEN);
    sx = mag * ((clock & 1) ? 1 : -1);
    sy = mag * ((clock & 2) ? 1 : -1);
}
```

Apply `sx/sy` at every viewport-content draw call inside the function
(HUD in `drawScreen()` is untouched):

| Pass | Line (approx) | Change |
|------|---------------|--------|
| layer grid loop | ~:917–925 | seed `px = ... + sx`, `py = ... + sy` (covers `drawViewPortInner` overlays collected from these coords) |
| player `spritePxOrigin` | ~:952 | `px += sx; py += sy;` after call |
| plain-actor sprite loop | ~:968 | same |
| `drawFx(false/true, g.fxLeft, g.fxTop)` | ~:974, :990 | pass `g.fxLeft - sx`, `g.fxTop - sy` (origin is subtracted in `drawFx`, so content shifts by `+s`; covers scheduled red-tile telegraph ~:1117) |
| special-case sprite loop | ~:984 | same as actor loop |
| overlay drain | ~:991 | `overlay.x + sx`, `overlay.y + sy` |
| `drawBossses()` | ~:995 | store `sx/sy` in a short-lived member (`m_viewShakeX/Y`, set/cleared around `drawViewPortDynamic`) and add to the boss `drawTile` call site ~:1199 |

No new members in serialized classes (render-local only). No SW change
(maintainer: SW is map-editor-only).

## 3. A2 — Locked-door bump

### Trigger (`src/game.cpp`, `CGame::move(aim)` ~:190)

`canMove` is a const query (used by AI too — keep it side-effect free).
The player-only denial path is the failed branch of `move()`: after the
`pos == m_player.pos()` guard, before the push/bell/switch chain:

```cpp
const TileDef &def = getTileDef(tileID); // already computed
if (def.type == TYPE_DOOR && !hasKeyDoorAt(pos))
{
    m_gameStats->set(S_BUMP_X, pos.x);
    m_gameStats->set(S_BUMP_Y, pos.y);
    m_gameStats->set(S_BUMP_TIMER, 6); // ~3 visible paints; see S_FLASH 2-tick comment in handleBarrel
    playSound(SOUND_DOOR_BUMP);
}
```

Add small helper `bool CGame::hasKeyDoorAt(const Pos&) const`: derive the
door number from the tile exactly as `CActor::canMove` does
(`src/actor.cpp:244–246`: `tile - TILES_DOOR01` → `hasKey(n + 1)`).
Factor the shared door-number expression into one place so `canMove` and
this check cannot drift.
(Implemented 2026-12-06 as `CGame::doorKeyTile(tileID)` — the single shared
expression; the `hasKeyDoorAt` wrapper was skipped, the only caller already
holds the tile def and id (YAGNI).)

### Render (`src/engine_hw.cpp`, end of `drawViewPortDynamic`)

After the boss pass, if `S_BUMP_TIMER` and odd-parity tick (`& 1`, gives
a 3-cycle blink) and the cell lies in `[g.mx, g.mx+g.viewCols) ×
[g.my, g.my+g.viewRows)`:

```cpp
const int px = (bx - g.mx) * TILE_SIZE + (g.ox ? -g.halfOffset : 0) + sx;
const int py = (by - g.my) * TILE_SIZE + (g.oy ? -g.halfOffset : 0) + sy;
const SDL_FRect cell{px * SCALEF, py * SCALEF, TILE_SIZE * SCALEF, TILE_SIZE * SCALEF};
drawRect(m_renderer, cell, SColor::RED_BUMP /* alpha ~120 */, true);
```

Uses existing `drawRect(SDL_Renderer*, SDL_FRect, SDL_Color, bool)`
(~:580). Alpha via `SDL_Color.a`; verify blend mode is alpha (the
sugar-cube rects ~:543 already rely on it). Shakes with the viewport
(`+ sx/sy`) — feedback stays glued to the door.

Skipped (defer): `drawKeys()` matching-slot pulse — flash+sound carry
the signal; add when playtesting shows players miss the key↔door link.

### Sound asset

- `src/sounds.h`: `SOUND_DOOR_BUMP` appended before `SOUND_COUNT`.
- `data/game.cfg` `[sounds]`: append `door_bump.wav  # locked door bump`
  (uid = index+1 in `initSounds()` — append-only).
- Placeholder generated locally (original work, no third-party license;
  record in `docs/ASSET_LICENSES.md` as synthesized in-house):

```sh
ffmpeg -f lavfi -i \
 "aevalsrc=sin(2*PI*(110-250*t)*t)*exp(-25*t):d=0.18:s=44100" \
 -ac 1 -c:a pcm_s16le data/sounds/door_bump.wav
```

  0.18 s low 110→70 Hz thump with fast exponential decay — reads
  "blocked wood", clearly distinct from `beep` (timeout) and `ouchfast`
  (damage). Replace with a royalty-free wood-knock later if desired.

## 4. Files touched

| File | Change |
|------|--------|
| `src/gamestats.h` | +5 GameStat ids (append) |
| `src/game.cpp` | dec/reset lists; `move()` bump trigger; door-number helper |
| `src/actor.cpp` | use shared door-number helper in `canMove` |
| `src/game_ai.cpp` | shake sets in `handleBarrel`, `handleCrusher` |
| `src/sounds.h` | `SOUND_DOOR_BUMP` (append) |
| `data/game.cfg` | `door_bump.wav` entry (append) |
| `data/sounds/door_bump.wav` | new (ffmpeg placeholder) |
| `src/engine_hw.{h,cpp}` | shake offset in `drawViewPortDynamic`/`drawBossses`; bump flash rect |
| `docs/ASSET_LICENSES.md` | door_bump attribution |
| this doc + parent proposal decision log | status rows |

## 5. Verification

1. `python bin/refresh.py` (no new source files — likely no-op), then
   `cmake -B build && cmake --build build` — clean under `-Wall -Wextra`
   (g++/clang; no new cross-compiler surface).
2. `ctest --test-dir build` — full pass; confirm `t_game`
   `EXPECTED_VERSION` untouched (keyed GameStats are additive).
3. Determinism: shake uses `S_TIME_TAKEN` parity, not RNG — no
   recorder/replay drift; one scripted replay diff as spot check.
4. Manual: map with locked door + barrels + crushers — door blink+thump,
   barrel blast 4-tick shake, crusher end-thump, HUD stable, editor (SW)
   pixel-identical.
5. Valgrind pass per repo rules.

## 6. Follow-ups (phase 2 backlog, from parent proposal)

A1, A3, C1 telegraph polish, C2–C5, D1–D2, E1, F1–F4, G2 unused-sound
wiring; new fx-sheet frames (`FX_DUST_PUFF`, `FX_WATER_SPLASH`, …);
royalty-free sound hunt per the descriptions table.
