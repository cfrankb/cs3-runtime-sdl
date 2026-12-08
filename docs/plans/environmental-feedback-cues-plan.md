# Environmental Feedback Cues — Proposal

Status: **IMPLEMENTED 2026-12-06/07 — all three phases and both sfx.png
sheet passes shipped.** Maintainer feedback 2026-12-08 (round 2):
A2 door bump approved, G1 approved HW-only (SW renderer is
map-editor-only), B2 dropped — then REOPENED and SHIPPED 2026-12-07
(in-phase `FX_KEY_GLOW` per attr group, ledger §1). Post-proposal
addition 2026-12-07: low-health red screen breath (ledger §1). Phase 1
(G1 + A2) **implemented**:
[archive/feedback-cues-phase1-plan.md](archive/feedback-cues-phase1-plan.md). Phase 2
(starter set: A1, A3, C1 impact, C2, C3, D1, F1-lite, G2) **implemented**:
[archive/feedback-cues-phase2-plan.md](archive/feedback-cues-phase2-plan.md). Phase 3
+ the fx sheet pass (9 frames incl. `FX_VINE_LASH` and `FX_KEY_GLOW`)
shipped 2026-12-06/07. Survivors live as design calls and the crusher
sound ruling in §4 of the ledger:
[feedback-cues-skip-notes.md](feedback-cues-skip-notes.md). Playtest lap
running 2026-12-07/08: fifteen cues confirmed (impact ring, door bump,
door unlock chime, vamplant-vs-player lash, vamplant monster capture,
B2 shimmer, treasure
sound, low-health breath,
passage sparkle ripple, ice slam, timeout cadence, lever puff, trap fx,
swamp splash/bubbles, idle-wake growl+puff — ledger §6). Archive this
+ both ledgers when the §6 playtest lap passes.
Date: 2026-12-08
Scope: visual and audio cues for environmental events in the 2D maze
action-puzzler (collect diamonds, avoid hazards, open passages, find
secrets). Reference: `cs3-map-edit/map-edit.md` game mechanics table.

## Motivation

Current feedback matrix (audited against `CGame::consume()`,
`CGame::manageTrigger()`, `CGame::playSound()`, `CGame::spawnFx()`):

| Event | Audio today | Visual today |
|-------|-------------|--------------|
| Key unlocks door | key jingle at *pickup*, not door | none |
| Lever / switch | none | none |
| Locked-door bump | none | none |
| Passage / secret opens | `SOUND_0009` | text banner only |
| Crusher (attr D0–D7) | none | none |
| Trap (EB) / freeze trap (EA) | none | text banner only |
| Poison trap (EC) | none | tint + `FX_POISON_AURA` |
| Swamp entry / water tick | none | none |
| Vine damage | none | none |
| Boulder / ice-cube push | none | none |
| Chute drop | none | none |
| Idle monster wakes (E0–E9) | none | none |
| Respawn spawn (C0–CF) | none | none |
| Bell stops time | `SOUND_BELLS1` (exit only) | none |
| Timeout ≤15 s | `SOUND_BEEP` | `drawTimeout()` |
| Pickups (diamond/fruit/key) | sound only | shimmer cues |
| Powerups | sound | banner + colormap tint |
| Barrel blast | `EXPLOSION1` | fx + smoke + `S_FLASH` (gold standard) |

The barrel blast is the one event with full multi-channel feedback;
everything in the "none" rows above is invisible or inaudible to the
player. All options below reuse existing machinery: `playSound()`,
`spawnFx()` / `scheduleFx()` (red-tile telegraph already exists for boss
skills), `message_t` banners, colormap tints, `flashScreen()`,
`visualCues_t` shimmer, `drawKeys()`.

## Options

### A. Doors, keys, levers

| # | Event | Cue | Reuse | Effort |
|---|-------|-----|-------|--------|
| A1 | Key unlocks door | Key jingle on the *door tile* + one-shot `FX_SFX_SPARKLE` at door; door swap animates | `SOUND_KEY`, existing fx (or new `SFX_IMPACT_RING`, `SND_door_unlock`) | S |
| A2 | Locked-door bump | Door tile flashes red 2–3 ticks (existing `ColorMask` red tint, no new sprite) + dull knock + `FX_KEY_GLOW` mote over the door (**shipped 2026-12-06/07**); `drawKeys()` HUD-slot pulse deferred | existing tint, `FX_KEY_GLOW` | M |
| A3 | Lever/switch pull | Flip `TILES_LEVER_SW0/1` state visual + `SOUND_POW` + puff fx at lever | existing (or new `SND_lever_pull`, `SFX_DUST_PUFF`) | S |

### B. Passages & secrets

| # | Event | Cue | Reuse | Effort |
|---|-------|-----|-------|--------|
| B1 | Passage/secret opens | Staggered one-shot fx (smoke/sparkle) on each vanishing tile — ripple via `scheduleFx(ticks)` replacing single global `SOUND_0009` | `scheduleFx`, `FX_SMOKE_BOMB` (or new `SND_passage_rumble`) | M |
| B2 | Secret proximity | Faint shimmer on walls adjacent to `40-4F` secrets | `visualCues_t` pattern (or new `SFX_KEY_GLOW`) | M; needs proximity scan, toggleable |

### C. Hazards

| # | Event | Cue | Reuse | Effort |
|---|-------|-----|-------|--------|
| C1 | Crusher stroke-end | Red target-tile telegraph on the reciprocation lane (boss `scheduleFx` pattern); screen shake (G1) on reversal. **Corrected 2026-12-07:** crushers are 16×16 stone blocks repeating a vertical/lateral cycle — never fall, so no pre-drop dust and no heavy slam | boss telegraph pattern (or new `SND_crusher_warn`) | M |
| C2 | Trap (EB) / freeze trap (EA) | Per-type fx at trigger tile: `FX_ICE_SPIKES` for freeze, `FX_SMOKE_BOMB` + `POUF` for plain trap | existing fx (or new `SND_trap_snap`, `SND_freeze_shatter`) | S |
| C3 | Swamp entry / water tick | `SPLASH01` on entry, lighter splash per damage tick, bubble fx on tile | `SPLASH01` (or new `SND_water_tick`, `SFX_WATER_SPLASH`, `SFX_WATER_BUBBLES`) | S |
| C4 | Vine lash | `SOUND_VINE_HISS` + `FX_VINE_LASH` (green ring) when vine damages player | shipped 2026-12-06 (hiss = in-house synth placeholder) | S |
| C5 | Fire tile tick | Small `FX_SFX_FLAME` pop + OUCH per damage tick | existing | S |

### D. Pushables

| # | Event | Cue | Reuse | Effort |
|---|-------|-----|-------|--------|
| D1 | Boulder / ice cube pushed | Grind sound per push + dust puff at destination tile | `SOUND_POW` vol-down (or new `SND_push_grind`, `SFX_DUST_PUFF`) | S |
| D2 | Ice cube crushes monster | `POW` + `POUF` at squash point | existing (or new `SFX_IMPACT_RING`) | S |

### E. Chute

| # | Event | Cue | Reuse | Effort |
|---|-------|-----|-------|--------|
| E1 | Chute drop | `SOUND_SPRING05` + whirl fx at chute tile, brief `fazeScreen()` on arrival | existing (or new `SFX_WHIRLPOOL`) | S |

### F. Time & monsters

| # | Event | Cue | Reuse | Effort |
|---|-------|-----|-------|--------|
| F1 | Idle monster wakes (E0–E9) | One-shot fx + growl (`SOUND_DINOSAUR3`, currently unused) | unused sound (or new `SFX_WAKE_PUFF`) | S |
| F2 | Respawn spawn (C0–CF) | Dim sparkle at spawn point so respawn sources are discoverable | `FX_SFX_SPARKLE` | S |
| F3 | Bell stops time | Screen tint while frozen (reuse freeze colormap infra) + one-shot radial wave fx + `SOUND_BELLS1`; tint cleared on end | colormap system (or new `SND_time_stop`, `SFX_TIME_STOP`) | M |
| F4 | Timeout pressure | Beep cadence accelerates ≤5 s + red pulse on `drawTimeout()` | existing BEEP | S |

### G. Engine-level enablers

| # | Item | Status / note | Effort |
|---|------|---------------|--------|
| G1 | **Screen shake (HW) — APPROVED 2026-12-08** | Implement the `SCREEN_SHAKES` sketch commented out in `engine_hw.cpp` (~:347). Design: `Engine::shake(int amplitudePx, int ticks)` applies a decaying random/alternating viewport translate in `EngineHW::drawScreen()` before world draw; UI/HUD drawn unshaken. Presets: barrel blast 4px/6 ticks, crusher impact 3px/5 ticks, boulder slam 2px/3 ticks. Do not persist in save state (transient render state). EngineSW parity: open (see Q2). | M |
| G2 | Wire unused sounds | `SOUND_POW`, `SOUND_SHOOT3`, `SOUND_BONUS`, `SOUND_DINOSAUR3` declared in `data/game.cfg` but never played | S |
| G3 | Sound registration mechanics | `enum SoundFx` (`src/sounds.h`) + `[sounds]` in `data/game.cfg`; `initSounds()` maps uid = index+1, so **append new ids at the end** — never renumber (save/recorder compat). Volume via existing `ISound::setVolume`. | S |

## Proposed new sounds (royalty-free or synthesized placeholders)

Approved: pull from royalty-free sources (Kenney.nl audio packs CC0,
OpenGameArt CC0, freesound.org CC0-only) — record each in
`docs/ASSET_LICENSES.md` with source URL and license. Until then, a
placeholder can be synthesized (sox/ffmpeg: noise bursts, filtered
sine/square sweeps, pitch-shifted existing assets). All one-shots unless
noted, mono, ~44 kHz, normalized to existing `data/sounds` loudness.

| Proposed id | Used by | Len | Description | Search keywords / synth recipe |
|-------------|---------|-----|-------------|-------------------------------|
| `SND_door_unlock` | A1 | 0.4 s | Bright metallic latch click into a short wooden creak-open; higher pitch than `pow.ogg`, no reverb tail | "unlock click wooden door creak"; synth: bandpassed click + upward-filtered noise chirp |
| `SND_door_bump` | A2 | 0.2 s | Dull muffled wood knock, low-passed, no rattle; reads as "blocked", not "damage" | "wood knock muted"; synth: 120 Hz sine thump, 50 ms decay |
| `SND_lever_pull` | A3 | 0.5 s | Stone-on-stone scrape ending in a heavy clunk + single ratchet click | "stone scrape clunk mechanism lever"; synth: descending noise sweep + click transient |
| `SND_passage_rumble` | B1 | 1.0 s | Low grinding rumble, slight rise then fade, like a wall sliding on grit; mix under `FX_SMOKE_BOMB` stagger | "stone wall sliding rumble"; synth: brown noise, lowpass sweep 150→400 Hz, fade |
| `SND_crusher_warn` | C1 | 0.4 s loop | Mechanical wind-up ticking, 3 accelerating ticks; telegraph only, quiet | "clockwork tick wind-up trap"; synth: 3 square blips, rising rate |
| `SND_crusher_impact` | C1 | 0.6 s | Heavy stone slab slam with grit/debris rattle tail; punchier and lower than `explosion1.ogg` | **superseded 2026-12-07:** spec assumed a falling slab; falling-rock/metal-clank/stone-knock candidates all read wrong against the endless cycle — reversal ships shake-only, §4 ruling open |
| `SND_trap_snap` | C2 | 0.25 s | Iron jaw snap with spring twang; dry, sharp | "bear trap snap spring metal"; synth: pitch-swept click + short ring 800→200 Hz |
| `SND_freeze_shatter` | C2 | 0.4 s | Ice crackle-shatter: bright glassy shards, quick decay, tinselly | "ice shatter crystals"; synth: highpassed impulse train 2–6 kHz, fast decay |
| `SND_water_tick` | C3 | 0.2 s | Small bubbly drip/plip for per-tick damage; much lighter than `splash01.ogg` | "bubble drip plip water"; synth: sine 900→300 Hz glide, 60 ms |
| `SND_vine_hiss` | C4 | 0.2 s | Short plant-whip lash: dry airy swish with a light slap transient | "whip swish lash vegetation"; synth: bandpassed noise doppler sweep + transient |
| `SND_push_grind` | D1 | 0.4 s | Continuous stone grinding scrape, quiet, gritty mid-band; loops acceptably if reused | "rock grind drag scrape"; synth: filtered noise with slow AM, -12 dB vs `pow.ogg` |
| `SND_chute_whoosh` | E1 | 0.5 s | Descending air whoosh (doppler down) ending in a soft spring boing | "whoosh down fall spring boing"; synth: noise lowpass 3→0.5 kHz sweep + `spring05` tail |
| `SND_time_stop` | F3 | 1.0 s | Reverse-cymbal swell resolving into one deep muted bell toll with long tail | "reverse cymbal swell deep bell toll"; placeholder: reverse of `bells1.ogg` head |
| `SND_spawn_ting` | F2 | 0.3 s | Soft single high chime, quiet (-10 dB vs `gold3.ogg`), so spawn points murmur, not shout | "soft high chime sparkle quiet"; synth: 1.8 kHz sine + 2.7 kHz partial, 200 ms decay |

Reused-instead-of-new: `SOUND_KEY` (A1 fallback), `SOUND_POUF` (C2
fallback), `SPLASH01` (C3 entry), `SOUND_DINOSAUR3` (F1), `SOUND_POW`
(D2), `SOUND_SPRING05` (E1 fallback), `SOUND_BELLS1` (F3).

## Proposed new fx frames for `sfx.png`

**DELIVERED 2026-12-06 (sheet pass).** Seven of eight proposals plus the
green C4 variant (all eight now sheeted); the id mechanism differed from
the note at the end of this section: new sheet ids land in the generated
`Fx` enum ahead of the hand-written `FxSfx` block, so the `FX_SFX_*` ids
shift and `ENGINE_VERSION` bumped to `0x02010003`, then again to
`0x02010004` for the green-ring follow-up (old saves are
version-gated anyway; L12 trace golden regenerated). Actuals:
`FX_WATER_SPLASH` 32×32×6 (Pixel-Spell-VFX water splash, 6 of 8),
`FX_WATER_BUBBLES` 64×64×8 (gigapack bubble burst, not downscaled),
`FX_DUST_PUFF` 32×32×6 (brown smoke burst), `FX_IMPACT_RING` 48×48×7
(white `symmetrical_impact_001` small), `FX_VINE_LASH` 48×48×7
(`symmetrical_impact_001` small_green — the plan's green C4 tint,
shipped as its own entry instead of a `ColorMask`), `FX_TIME_STOP`
64×64×6 (gigapack
`spell_haste_001` clock face — literal rotating hands beat the
hex-ripple sketch), `FX_WAKE_PUFF` 48×48×4 (looping grey smoke),
`FX_WHIRLPOOL` 32×32×8 (Pixel-Spell-VFX wind tornado — side-on vortex,
not top-down spiral, but seam-free loop). `FX_KEY_GLOW` sheeted
2026-12-07 (48×48×6, gigapack `status_sparkling_001` small_yellow,
even-spaced 6 of 24) and wired to the A2 locked-door bump as a "needs a
key" mote; the `drawKeys()` HUD-slot pulse remains a deferred §4 call.
Config lines and
frame-subset selections: `private_tools/sheet/config/sfx.txt`; ledgers:
[feedback-cues-skip-notes.md](feedback-cues-skip-notes.md) §2.

Sheet is 400×400 px, currently 77 packed frames (32×32, 32×48, 48×48;
metadata `sfx.png` obLT chunk → generated `src/sfx_private.h` by the
cs3-data-private sheet tool). Existing art dialect: "Side Scroller TD"
vfx pack + `dungeon_gathering`. New entries should match that palette
and be sourced/discovered from the same families. Frame counts follow
existing conventions (`speed = 6` tick sequences).

| Proposed fx id | Size × frames | Description | Serves |
|----------------|---------------|-------------|--------|
| `FX_WATER_SPLASH` | 32×32 × 6 | White-cyan droplet crown bursting up from tile baseline, collapsing into one expanding ripple ring that fades | C3 entry |
| `FX_WATER_BUBBLES` | 32×32 × 4 (repeatable) | Three translucent bubbles (small→medium→large) rising ~half a tile, white top highlight caps, popping on last frame | C3 damage ticks |
| `FX_DUST_PUFF` | 32×32 × 5 | Grey-tan grit puff expanding outward from the tile's bottom edge, thinning to wisps; gravity-drifting down at the end | A3, C1 pre/post-drop, D1, boulder slam |
| `FX_IMPACT_RING` | 32×32 × 4 | Single thin white shockwave ring expanding from center to beyond the tile, 4 short radial streaks on frame 1, alpha fade | A1, C4 (green tint), D2 |
| `FX_KEY_GLOW` | 32×32 × 4 (repeatable, dim) | Slow pulsing warm-yellow glow mote with a tiny 4-point star blink; alpha-capped ~40 % so it hints, never advertises | A2 keyhole pulse, B2 secret proximity |
| `FX_WHIRLPOOL` | 32×32 × 8 (repeatable) | Top-down spiral vortex: two rotating arms curling into a dark center, slight vertical bob of the rim | E1 chute idle/drop |
| `FX_TIME_STOP` | 48×48 × 6 | One-shot radial wavefront: blue-white expanding hexagonal ripple with two faint clock-hand strokes crossing at center | F3 bell |
| `FX_WAKE_PUFF` | 32×32 × 4 | Small grey breath puff rising off the tile top, plus a single "z"-shaped flick in the last frame | F1 idle wake |

No new sprite needed: A2 red deny-flash reuses the `ColorMask` tint
pass; C2 keeps `FX_ICE_SPIKES` / `FX_SMOKE_BOMB`; F2 keeps
`FX_SFX_SPARKLE`.

Note: new fx ids enter serialized `fx_t.effectID` — ids only *appended*
after `MAX_FX_ALL`, no renumbering, per serialized-state rules
(AGENTS.md). Sheet rebuild regenerates `sfx_private.h` from
`sfx.idx`; runtime `loadFx` tolerates missing images per existing
loader behavior — verify one map with the new fx before wiring gameplay.

Per-asset supply notes (spec, sourcing, synth recipes, license handling)
for everything not yet in the repo:
[feedback-cues-asset-notes.md](feedback-cues-asset-notes.md).

## Recommended starter set

**A1, A3, C1, C2, C3, G1, G2** (+ `SND_crusher_warn`,
`SND_crusher_impact`, `SFX_DUST_PUFF`, `SFX_WATER_SPLASH` as the only
new assets) — covers the fully-silent events (doors, levers, crushers,
traps, water) and lands the approved screen shake.

## Risks / constraints

- New fx ids serialize inside `fx_t` (save-state/recorder surface):
  append-only, never renumber.
- Cues fire on a 24 Hz tick; keep flashes 2–4 ticks so they read without
  input lag.
- `SOUND_0009` on automators (`ATTR_AUTO`) is shared with passages — any
  B1 change must keep automator behavior testable.
- New sound uids in `data/game.cfg` `[sounds]`: append-only (uid =
  index+1 in `initSounds()`).
- Dual renderer: tint/shimmer options land in shared code where cheap;
  G1 shake is HW-first per approval, EngineSW parity tracked as Q2.

## Open questions for maintainer

None outstanding; see decision log.

## Decision log

| Option | Verdict | Notes |
|--------|---------|-------|
| New sounds | **approved 2026-12-08** | royalty-free sources or described placeholders |
| G1 screen shake | **approved 2026-12-08; implemented 2026-12-06** | HW-only; SW is map-editor-only; S_TIME_TAKEN-parity offset (no RNG); see `docs/plans/archive/feedback-cues-phase1-plan.md` |
| New `sfx.png` frames | **approved in principle 2026-12-08** | room remains on sheet; detail provided above |
| A2 locked-door bump | **approved 2026-12-08; implemented 2026-12-06** | red-cell blink + `door_bump.wav`; see `docs/plans/archive/feedback-cues-phase1-plan.md` |
| B2 secret proximity shimmer | **dropped 2026-12-08; REOPENED and SHIPPED 2026-12-07** | dropped over distinct secret-wall tiles; maintainer re-ruled — the in-phase group pulse is the trigger↔passage relation cue. Ships as `CGame::manageSecretShimmer()`: dim `FX_KEY_GLOW` breathes in-phase on every unopened cell sharing the secret attr value within 4 tiles; playtest-confirmed 2026-12-07 |
| Low-health screen breath (post-proposal) | **requested and implemented 2026-12-07** | `EngineHW::drawScreen()` dim red pulse (~1 Hz, alpha 25↔55) at ≤ ¼ `maxHealth()`, god-mode/death opt-out; draw-time wall-clock phase, zero serialized state, no version bump; SW skipped by editor-only ruling; playtest-confirmed 2026-12-07 |
| A1, A3, B1, C1–C5, D1–D2, E1, F1–F4, G2 | **implemented 2026-12-06/07** | **A1, A3, C1 (shake only — impact sound muted pending §4 ruling), C2, C3, D1, F1 (growl-only), G2 implemented 2026-12-06; B1, C4 (`TYPE_VAMPLANT` lash: green ring + swosh-09 swish on hit and capture), C5, D2 (arrest-edge), E1, F2 (pre-existing), F3 (grey-out + toll), F4 (beep cadence + red flash) implemented 2026-12-06/07** — see `docs/plans/archive/feedback-cues-phase2-plan.md` and `docs/plans/feedback-cues-skip-notes.md`; survivors: C1 pre-drop telegraph + crusher stroke-end sound ruling, A2 `drawKeys()` HUD-slot pulse (bullet fire audio closed: B0's `SOUND_SHOOT3` wired via bosses.ini, bbdragon stays silent by ruling; `SOUND_BONUS` owns treasure pickups; B2 secret shimmer closed by the new §1 cue row) |
