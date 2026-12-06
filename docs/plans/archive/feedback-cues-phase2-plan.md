# Implementation Plan — Phase 2: Doors, Levers, Crushers, Traps, Water (+G2)

Status: **IMPLEMENTED 2026-12-06** (A1, A3, C1 impact, C2, C3, D1, F1-lite,
G2 wiring; g++ build clean, ctest 119/119; placeholders
`door_unlock.wav`/`crusher_impact.wav` synthesized in-house). Manual
playtest pending maintainer.
Previously: **PROPOSED — awaiting maintainer approval** (all §0 scope
rulings were taken as proposed).
Parent proposal: [environmental-feedback-cues-plan.md](../environmental-feedback-cues-plan.md)
Predecessor: [feedback-cues-phase1-plan.md](feedback-cues-phase1-plan.md) (G1 shake + A2 bump shipped)
Date: 2026-12-06

Implements the parent proposal's **recommended starter set** minus G1
(shipped): **A1** door unlock, **A3** lever pull, **C1** crusher impact,
**C2** trap fx+sound, **C3** water entry, **D1** boulder grind (the shake
deferred from phase 1), **F1-lite** idle-wake growl (the G2 `DINOSAUR3`
wire-up) and **G2** sound wiring. No new `sfx.png` frames: existing
`FX_SMOKE_BOMB` / `FX_SFX_SPARKLE` / `FX_ICE_SPIKES` stand in; new sheet
art (`FX_DUST_PUFF` etc.) deferred until a cs3-data-private sheet pass.

## 0. Scope rulings to confirm

| Item | Phase 2 decision | Rationale |
|------|------------------|-----------|
| C1 pre-drop lane telegraph | **deferred** | crushers are visible oscillators; the reversal already shakes (phase 1). A strike-lane telegraph needs path lookahead; revisit if playtesting shows crusher deaths feel unfair |
| New fx-sheet frames | **deferred** | require the external `sfx.png` + `sfx.idx` rebuild toolchain; existing frames cover every cue at 80 % fidelity |
| `SOUND_SHOOT3` (G2) | **not wired** | bullet fire sounds come from `bulletData_t.sound` game data, not code — changing them is a data edit outside this plan |
| `SOUND_BONUS` (G2) | **not wired** | no unambiguous event left after A3/C2/D1/F1 take POW/POUF/SPLASH/DINOSAUR3; needs a design call (candidate: sugar-rush level-up) |

## 1. New placeholder sounds (2 only)

Same pattern as phase 1 `door_bump.wav`: ffmpeg-synthesized in-house,
recorded in `docs/ASSET_LICENSES.md`, appended to `enum SoundFx`
(`src/sounds.h`, before `SOUND_COUNT`) **and** `[sounds]` in
`data/game.cfg` in matching order (uid = index+1, append-only).

| id | file | recipe |
|----|------|--------|
| `SOUND_DOOR_UNLOCK` | `door_unlock.wav` | `ffmpeg -f lavfi -i "aevalsrc=(sin(2*PI*(700+3000*t)*t)*exp(-40*t)+0.4*random(0)*exp(-15*t)*(t>0.05)):d=0.35:s=44100" -ac 1 -c:a pcm_s16le ...` click transient + rising chirp ("latch + creak" hint) |
| `SOUND_CRUSHER_IMPACT` | `crusher_impact.wav` | `ffmpeg -f lavfi -i "aevalsrc=(sin(2*PI*60*t)+0.6*(random(0)-0.5))*exp(-12*t):d=0.5:s=44100" -ac 1 -c:a pcm_s16le ...` 60 Hz thump + grit tail, lower/punchier than `explosion1.ogg` |

Everything else reuses registered sounds: `SOUND_POW` (A3 lever),
`SOUND_POUF` (C2 trap), `SOUND_SPLASH01` (C2 freeze + C3 water),
`SOUND_DINOSAUR3` (F1 growl), `SOUND_POW`-family `SOUND_POW` reuse for D1
push grind (POW doubles as stone grind; a dedicated `push_grind` only if
playtesting finds the double-use confusing).

## 2. A1 — key unlocks door

`src/game.cpp`, `CGame::move()` success path:

```cpp
if (m_player.canMove(aim))
{
    // A1: entering a door cell with the key (canMove already gated it)
    if (getTileDef(m_player.tileAt(aim)).type == TYPE_DOOR)
    {
        playSound(SOUND_DOOR_UNLOCK);
        spawnFx(FX_SFX_SPARKLE, dest.x, dest.y); // dest = translate(pos, aim)
    }
    playerMove(aim);
    ...
```

Trigger is player-only (monster pathfinding never calls `move()`), so no
jingle from AI probing. Re-entering the door re-fires — acceptable, like a
creaking door. No state, no dedupe set.

## 3. A3 — lever/switch pull

`src/game.cpp` `move()` `TYPE_SWITCH` branch (~:240, already flips the
tile visual via `switchTile + 1` and calls `manageTrigger`): append

```cpp
playSound(SOUND_POW);
spawnFx(FX_SMOKE_BOMB, pos.x, pos.y); // dust stand-in until FX_DUST_PUFF exists
```

Note (implemented 2026-12-06): the parent's `lever_pull` synth recipe was
dropped — `SOUND_POW` alone covers the pull (§1); add the dedicated sound
only if playtesting says the push/pull double-use is confusing.

## 4. C1 — crusher impact (reversal slam)

`src/game_ai.cpp` `handleCrusher()`: inside the phase-1 `if (aim !=
oldAim)` reversal block (which already sets `S_SHAKE_*`), append

```cpp
playSound(SOUND_CRUSHER_IMPACT);
spawnFx(FX_SMOKE_BOMB, actor.x(), actor.y());
```

Fires once per slam end (reversal edge), not per speed-gated tick.
Deterministic (event-driven, no RNG).

## 5. C2 — trap / freeze-trap fx + sound

`src/game.cpp` `manageTrigger()` (has x, y):

- `ATTR_FREEZE_TRAP` branch: `playSound(SOUND_SPLASH01); spawnFx(FX_ICE_SPIKES, x, y);`
- `ATTR_TRAP` branch: `playSound(SOUND_POUF); spawnFx(FX_SMOKE_BOMB, x, y);`

(`ATTR_POISON_TRAP` keeps its existing tint + `FX_POISON_AURA` — not
silent, untouched.)

## 6. C3 — water/swamp entry splash

`src/game.cpp` `move()` success path, next to the A1 check (entry, not
per-tick: swamp damage lands per step in `consume()`, so one splash per
step in is already one per damage event):

```cpp
if (!m_gameStats->get(S_BOAT) && scanPos(pos, aim).isWater)
    playSound(SOUND_SPLASH01);
```

`pos` here is the already-computed destination. No fx frame (bubbles
deferred with the sheet pass).

## 7. D1 — boulder/ice push feedback

`src/game.cpp` `move()`, the `if (pushChain(pos.x, pos.y, aim))` success
branch (~:220): `playSound(SOUND_POW);` — one grind per committed push,
chain pushes share the single outer call so a 3-boulder chain is one
sound, not three.

## 8. F1-lite — idle monster wake (wires `SOUND_DINOSAUR3`)

`src/game_ai.cpp` `manageMonsters()` idle branch (~:455, where
`distance <= range` clears the attr): that `setAttr(pos, 0)` is the wake
edge — append

```cpp
playSound(SOUND_DINOSAUR3);
spawnFx(FX_SMOKE_BOMB, pos.x, pos.y); // wake-puff stand-in
```

Growl-only variant: no `FX_WAKE_PUFF` (sheet pass).

## 9. Files touched

| File | Change |
|------|--------|
| `src/sounds.h` | `SOUND_DOOR_UNLOCK`, `SOUND_CRUSHER_IMPACT` (append) |
| `data/game.cfg` | `door_unlock.wav`, `crusher_impact.wav` (append) |
| `data/sounds/*.wav` | 2 new ffmpeg placeholders |
| `src/game.cpp` | `move()`: A1 + C3 + D1 cues; `manageTrigger()`: C2 cues |
| `src/game_ai.cpp` | `handleCrusher()` C1 impact; `manageMonsters()` F1-lite |
| `docs/ASSET_LICENSES.md` | 2 placeholder attributions |
| this doc + parent decision log | status rows |

**No serialized-state changes:** no new `GameStat` ids, no new fx ids, no
`CActor`/`CMap`/`CLayer` member changes → no `ENGINE_VERSION` bump
(`t_game` `EXPECTED_VERSION` untouched). All cues are event-driven with no
RNG — recorder/replay determinism preserved.

## 10. Verification

1. `python bin/refresh.py` (no new sources — no-op), `cmake -B build &&
   cmake --build build` clean under `-Wall -Wextra`.
2. `ctest --test-dir build` full pass.
3. Manual map: door+key (chime+sparkle, no jingle from monsters), lever
   (pow+puff), crusher slam (impact thump + smoke + phase-1 shake), plain
   and freeze traps (fx + sound on trigger), swamp entry splash (silent
   with boat), idle monster wake growl, boulder push grind.
4. SW/editor path pixel-identical (all cues are sound/fx; no render
   changes in this phase).

## 11. Follow-ups (phase 3 backlog)

B1 passage ripple, C4 vine, C5 fire tick, D2 ice-squash, E1 chute, F2
spawn sparkle, F3 bell tint+wave, F4 timeout cadence, `SOUND_BONUS`
placement, fx-sheet pass (`FX_DUST_PUFF`, `FX_WATER_SPLASH/BUBBLES`,
`FX_IMPACT_RING`, …) replacing the stand-ins, royalty-free replacements
for all placeholders.
