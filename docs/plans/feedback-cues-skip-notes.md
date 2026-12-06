# Feedback Cues — Skip / Deferral Ledger (Phases 1–2)

Status: **OPEN — maintainer action list**
Companions: [environmental-feedback-cues-plan.md](environmental-feedback-cues-plan.md)
(decisions), [feedback-cues-asset-notes.md](feedback-cues-asset-notes.md)
(asset supply recipes/sources), archived
[phase 1](archive/feedback-cues-phase1-plan.md) /
[phase 2](archive/feedback-cues-phase2-plan.md) plans.
Date: 2026-12-06

Every deliberate stand-in in code carries a `TODO (ponytail: feedback`
marker and every in-house placeholder wav a `TODO` at its registration and
call site — `grep -rn "TODO" src/ data/game.cfg` lands on each swap site
(`grep -rln "ponytail: feedback" src/` for the stand-ins only).

## 1. Code stand-ins — swap when the real asset is supplied

| Event (call site) | Ships today | Real asset when supplied | Prerequisite |
|---|---|---|---|
| A3 lever pull — `CGame::move()` `TYPE_SWITCH` branch | `SOUND_POW` + `FX_SMOKE_BOMB` | `SND_lever_pull` + `FX_DUST_PUFF` | sound per asset-notes; fx per §2 sheet pass |
| C1 crusher slam — `CGame::handleCrusher()` reversal block | `SOUND_CRUSHER_IMPACT` (in-house, §3) + `FX_SMOKE_BOMB` | + `FX_DUST_PUFF` | sheet pass |
| C2 plain trap — `CGame::manageTrigger()` `ATTR_TRAP` | `SOUND_POUF` + smoke | `SND_trap_snap` (fx is per-design reuse) | asset-notes |
| C2 freeze trap — `manageTrigger()` `ATTR_FREEZE_TRAP` | `SOUND_SPLASH01` + `FX_ICE_SPIKES` | `SND_freeze_shatter` (fx per-design) | asset-notes |
| C3 water entry — `CGame::move()` success path | `SOUND_SPLASH01` only | `SND_water_tick` (lighter per-step) + `FX_WATER_SPLASH` / `FX_WATER_BUBBLES` | sheet pass + asset-notes |
| D1 boulder/ice push — `CGame::move()` `pushChain` branch | `SOUND_POW` (double-use with A3) | `SND_push_grind` — only if the POW double-read is confusing in playtest | asset-notes |
| F1 idle wake — `CGame::manageMonsters()` idle branch | `SOUND_DINOSAUR3` + `FX_SMOKE_BOMB` | + `FX_WAKE_PUFF` | sheet pass |
| A1 door unlock — `CGame::move()` success path | `SOUND_DOOR_UNLOCK` (in-house, §3) + `FX_SFX_SPARKLE` (per-design) | royalty-free swap only | §3 |

## 2. `sfx.png` sheet pass (blocks half of §1)

No new frames shipped in any phase. `FX_DUST_PUFF`, `FX_WATER_SPLASH`,
`FX_WATER_BUBBLES`, `FX_IMPACT_RING` (also gates the phase-3 C4/D2
stand-ins), `FX_KEY_GLOW`, `FX_WHIRLPOOL`, `FX_TIME_STOP` (also gates the
F3 wave), `FX_WAKE_PUFF` all await the external sheet rebuild:
author frames via `private_tools/sheet` (`config/sfx.txt` +
`bin/copy-sfx.sh`) → generated `sfx.png` / `.idx` / `src/sfx_private.h`;
new `FxID`s append after `MAX_FX_ALL` **never renumber** (serialized in
`fx_t`). Descriptions/counts: parent proposal §"Proposed new fx frames".

## 3. In-house synth placeholders to replace (royalty-free hunt)

`door_bump.wav`, `door_unlock.wav`, `crusher_impact.wav` — synthesized
(ffmpeg), GPL in-house, logged in `docs/ASSET_LICENSES.md`. Sourced CC0
candidates and license-recheck rules: asset-notes. Replace in place
(same filename = zero code churn; otherwise new `[sounds]` line appended,
old uid retired append-only-style).

## 4. Features deferred — design/scope calls

- **C1 pre-drop lane telegraph** — crusher oscillates visibly and the
  slam already shakes + thumps; a strike-lane red telegraph needs path
  lookahead. Marker-art pattern to follow:
  [telegraph-art-task.md](telegraph-art-task.md). Decide: build or close.
- **A2 `drawKeys()` matching-slot pulse** — phase-1 skip; add when
  playtesting shows players miss the key↔door link.
- **Boulder slam shake** — phase 1 deferred it to phase 2; phase 2 shipped
  the push grind (D1) but a boulder *stop* event (aim-clear paths in
  `handleIceCube`-style moves) still has no shake/puff. Decide: hook the
  aim-clear edge or close.
- **`SOUND_SHOOT3`** — bullet-fire audio comes from the
  `bulletData_t.sound` game-data table, not code; wiring = data edit +
  maintainer taste on which bullets.
- **`SOUND_BONUS`** — no unambiguous event left after A3/C2/D1/F1 took
  `POW`/`POUF`/`SPLASH01`/`DINOSAUR3`. Candidates: sugar-rush level-up,
  secret-find. Needs a call.
- **Phase 3 — IMPLEMENTED 2026-12-06** (B1 ripple, C4 vine lash =
  `TYPE_VAMPLANT`, C5 fire pop, D2 ice-cube arrest slam, E1 chute whoosh,
  F2 was already shipped in `manageSpawns`, F3 bell toll + grey-out,
  F4 urgent beep cadence + red timeout flash; all with existing assets,
  no new ids, no serialized-state change — the F4 half-beat slot is a
  runtime-only mixin bool). Caveats: the engine stops an ice cube on a
  monster instead of crush-killing, so the D2 cue marks the impact-stop
  edge; F3's grey-out tints only the player sprite (the freeze colormap
  infra is per-sprite), wave fx awaits `FX_TIME_STOP`.

## 5. Asset ids registered but unwired (kept for §1/§4 swaps)

None beyond §4's `SHOOT3`/`BONUS`: no `SoundFx` ids or `[sounds]` lines
were added ahead of their code. New `FxID`s from the parent's proposal
table likewise not reserved — append them in the sheet pass itself.

## 6. Verification still pending (not automatable in this environment)

- [ ] Manual playtest: locked-door bump+thump, door unlock chime+sparkle,
      lever pow+puff, crusher slam (shake+thump+smoke), plain/freeze trap
      fx, swamp splash (silent with boat), idle-wake growl, boulder grind,
      barrel/crusher HUD stable; editor (SW) pixel-identical.
- [ ] Manual playtest (phase 3): passage/secret sparkle ripples outward
      from the player, vamplant lash toots once per hit (not per tick),
      fire-step flame pop, ice cube into monster thud+puff (cube survives),
      chute whoosh, bell toll + player greys out while time is frozen and
      returns on resume, timeout under 5 s double-beeps and flashes red;
      timeout still decrements exactly one per second.
- [ ] Valgrind pass (tool not installed on the dev box).
- [ ] Scripted replay diff as the determinism spot-check (shake is
      `S_TIME_TAKEN`-parity, cues are event-driven — ctest green, but the
      one-diff check was never actually run).

## Closed by ruling — no action

- `hasKeyDoorAt()` wrapper — YAGNI; `CGame::doorKeyTile()` is the single
  shared door↔key expression (phase-1 plan §3 note).
- SW/EngineSW cue parity — maintainer ruling 2026-12-08: SW renderer is
  map-editor-only.
- B2 secret-proximity shimmer — dropped 2026-12-08.
