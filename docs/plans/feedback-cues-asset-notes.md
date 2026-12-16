# Feedback Cues — Asset Notes (not yet supplied)

Status: **ASSET BACKLOG — see `feedback-cues-skip-notes.md` for what the
phases shipped as stand-ins.** `door_unlock.wav` and `crusher_impact.wav`
were in-house synths on 2026-12-06; `door_unlock` was superseded the same
day by maintainer-supplied `UnlockDoor.ogg` (CC0 cleared per maintainer) and
`SND_lever_pull` by `slam_01.ogg` (hash-matched CC0 — cleared);
`door_bump` and `crusher_impact` superseded by the CC0 rubberduck packs
(also supplied: `SND_water_tick`→`plop_01`, `SND_spawn_ting`→`bell_02`,
`SND_passage_rumble`→`bfh1_rock_falling_01`, `SND_trap_snap`,
`SND_freeze_shatter`, `SND_time_stop`→`gong_01`,
`SND_push_grind`→`impact`; `UnlockDoor.ogg` CC0 per maintainer).
`SND_vine_hiss` supplied 2026-12-07 as `swosh-09.ogg` (qubodup
"swoshes", public domain); synth `vine_hiss.wav` kept as fallback.
Still outstanding below: `SND_crusher_warn` (candidate ruled wrong;
the crusher telegraph stays a deferred design call).
**Crusher impact SUPPLIED + WIRED 2026-12-16:** the fresh search ran
the same day the item was deferred; the maintainer's audition picked
SFXMint `rock-break-07` **from their own CC0 collection** (the gated
site download never came into play); the selection-day ritual ran
(trim → mono → peak-normalize → cfg swap → call uncommented →
`docs/ASSET_LICENSES.md`), build + ctest 144/144. The sourced lists
below are history; the shortlist record lives under
`SND_crusher_impact`.
**The fx side is DONE** — eight frames sheeted (see
environmental-feedback-cues-plan.md §"Proposed new fx frames" DELIVERED
block and skip-notes §2 for sources/actuals); `FX_KEY_GLOW` followed
2026-12-07 on the A2 locked-door deny.
Nothing else here exists in the repo yet.
Companion to [environmental-feedback-cues-plan.md](environmental-feedback-cues-plan.md)
(§"Proposed new sounds", §"Proposed new fx frames") and
[archive/feedback-cues-phase1-plan.md](archive/feedback-cues-phase1-plan.md).
Updated 2026-12-08 with sourced candidates (sources license-checked on
their pages as of this date; **re-verify the license badge on the entry
page before pulling** — only CC0 files may enter the repo; CC-BY/OGA-BY
allowed only with an attribution line in `docs/ASSET_LICENSES.md`).
`door_bump.wav` is excluded — it is synthesized in-house per the phase-1
plan.

Legend:
- **SYNTH** — we can generate an acceptable placeholder ourselves (recipe given).
- **PULL** — specific royalty-free source identified below.
- **ART** — needs pixel-art frames; primary source is the local
  unTied gigapack, added via `private_tools/sheet` (`config/sfx.txt` +
  `bin/copy-sfx.sh`); raw sheets stay private-tool-side, only generated
  `sfx.png`/`.idx`/`sfx_private.h` ship. 400×400 sheet has room.

Common wiring (identical for every sound): append `SOUND_*` to
`enum SoundFx` in `src/sounds.h` (before `SOUND_COUNT`), append the file
line to `[sounds]` in `data/game.cfg` (uid = index+1, append-only), drop
the file in `data/sounds/`, log source URL + license + original filename
in `docs/ASSET_LICENSES.md`. Common wiring for every fx: source sheet →
`private_tools/sheet/data/` + `config/sfx.txt` line + `bin/copy-sfx.sh`
(publishes `sfx.png`/`.idx` to cs3-data-private and `sfx_private.h` to
`src/`), then append the id after `MAX_FX_ALL` in `src/gamesfx.h` and
the `fxData_t` row in `src/gamesfx.cpp`; no renumbering,
save-compatible by construction. Processing for pulled audio (project
standard): mono, 44.1 kHz, trim silence, peak-normalize to existing
`data/sounds` loudness, `.ogg` (`.wav` acceptable like `ouchfast.wav`).

---

## Sounds

### SND_door_unlock — PULL
- File: `door_unlock.ogg` (~0.4 s) · Used by: A1 (door tile unlock)
- Spec: bright metallic latch click → short wooden creak-open; pitch
  above `pow.ogg`; dry; loudness ≈ `key.ogg`.
- Sources (in priority order):
  1. OpenGameArt **Door Lock Sounds** — CC0, purpose-built locked-door
     kit: <https://opengameart.org/content/door-lock-sounds>
  2. OpenGameArt **100 CC0 metal and wood SFX** (rubberduck) — has
     "lock open and close", "keys", "wooden door open":
     <https://opengameart.org/content/100-cc0-metal-and-wood-sfx>
  3. OpenGameArt **Opening lock and door** (RPG) — CC0 single:
     <https://opengameart.org/content/opening-lock-and-door>
- Fallback until pulled: reuse `SOUND_KEY` at door position.

### SND_door_bump — supplied in phase 1 (synth; not an outstanding asset).

### SND_lever_pull — PULL
- File: `lever_pull.ogg` (~0.5 s) · Used by: A3 (lever/switch)
- Spec: stone-on-stone scrape → heavy clunk + one ratchet click; must
  not read as damage.
- Sources:
  1. OpenGameArt **100 CC0 SFX** (rubberduck) — "2x switch", "5x tools",
     "3x machine loop" (harvest clunk):
     <https://opengameart.org/content/100-cc0-sfx>
  2. OpenGameArt **87 Clickety Clips** — CC0 clicks/snaps/switches:
     <https://opengameart.org/content/87-clickety-clips>
  3. Kenney **UI Audio** (50 button/switch sounds, CC0):
     <https://kenney.nl/assets/ui-audio>
  - Layer a scrape from Kenney **Impact Sounds** (below) under the
    clunk for the stone character.
- Fallback: `SOUND_POW`.

### SND_passage_rumble — PULL
- File: `passage_rumble.ogg` (~1.0 s) · Used by: B1 (tiles vanish)
- Spec: low grinding wall-slide, slight rise then fade; ≈ -8 dB vs
  `explosion1`; must not mask timeout `beep`.
- Sources:
  1. OpenGameArt **75 CC0 breaking / falling / hit sfx** (rubberduck):
     <https://opengameart.org/content/75-cc0-breaking-falling-hit-sfx>
  2. OpenGameArt **100 CC0 SFX** — "3x machine loop" slowed -30 % in
     ffmpeg (`asetrate=44100*0.7`).
  3. Freesound CC0-filtered search "stone wall slide rumble":
     <https://freesound.org/search/?q=stone+wall+slide+rumble&f=license:%22Creative+Commons+0%22>
- Fallback: keep `SOUND_0009`.

### SND_crusher_warn — PULL
- File: `crusher_warn.ogg` (~0.4 s, loop-clean) · Used by: C1 telegraph
- Spec: mechanical wind-up, 3 accelerating clockwork ticks; quiet;
  instantly means "leave the tile".
- Sources:
  1. OpenGameArt **Ticking Clock** (bart) — CC0, ogg+wav:
     <https://opengameart.org/content/ticking-clock-0>
  2. OpenGameArt **Clock Tick** (IgnasD) — CC0 single tick, assemble the
     accelerating triple ourselves in ffmpeg.
  3. Kenney **Interface Sounds** — `tick_000..009` (CC0, commonly used
     as warning ticks): <https://kenney.nl/assets/interface-sounds>
- Fallback: visual-only telegraph (do NOT reuse `SOUND_BEEP` — clashes
  with timeout).

### SND_crusher_impact — SUPPLIED + WIRED 2026-12-16
- File: `sfxmint-rock-break-07.ogg` (0.14 s) in cfg · Used by: C1
  stroke-end reversal (pairs with phase-1 shake). The 2026-12-07
  candidates (falling-rock, metal clank, `bfh1_rock_hit_01` knock)
  read wrong against the block's endless cycle; hunt deferred
  2026-12-16, fresh search ran the same day, and the maintainer's
  audition picked SFXMint **`rock-break-07` from their own CC0
  collection**. Ritual same day: trailing silence trimmed (0.64 s →
  0.142 s), downmixed mono, peak normalized to −0.5 dB (existing cue
  cluster 0.0…−5.8, median ≈ −0.4), cfg line swapped (id/line kept —
  append-only), `playSound` call uncommented in `handleCrusher()`,
  `docs/ASSET_LICENSES.md` entry added, build + ctest 144/144.
  Provenance flag (undisclosed stock-library generation method) is
  recorded in the license entry — the maintainer accepted the pick
  with that flag on record.
- **Spec correction:** the proposal below assumed a falling slab. Crushers
  are 16×16 stone blocks repeating a vertical or lateral cycle; they never
  fall. So: no pre-drop dust, no heavy slam — a single dry stone knock at
  each stroke-end reversal, short enough to sit inside the cycle rhythm.
  No fx at the reversal (`FX_DUST_PUFF` there read as smoke).
- Original spec (kept for the record): heavy stone slab slam, grit rattle
  tail; ~octave below `explosion1.ogg`. Candidates if the knock ever reads
  wrong:
  1. Kenney **Impact Sounds** (130 CC0 material hits — `impactHeavy_*`,
     stone/wood variants): <https://kenney.nl/assets/impact-sounds>
  2. OpenGameArt **75 CC0 breaking / falling / hit sfx** — `bfh1_hit_05`
     (0.28 s) / `bfh1_hit_09` (0.26 s), longer thuds.
  3. Freesound CC0 search "stone knock".
- Fallback: `SOUND_EXPLOSION1` (too bright; shake-only until pulled).

#### Crusher impact — fresh search 2026-12-16 (shortlist, auditioned)
- **PICKED 2026-12-16 (maintainer ear): SFXMint `rock-break-07`** —
  sourced from the maintainer's own CC0 collection, not the gated
  site download; processed + wired the same day (entry above).
  Provenance flag (undisclosed generation method) accepted with the
  record. The other shortlist rows stay on file as history.
- Spec (unchanged): one quiet dry stone knock per stroke-end reversal,
  ~0.1–0.5 s, loop-safe inside the endless reciprocating cycle of a
  16×16 stone block that never falls. Rejection bar from 2026-12-07:
  too heavy / wrong material / too event-y.
- Local inventory checked first: exhausted — every rock/hit file in
  `data/sounds/` is rejected, already in use (`bfh1_hit_07` = mob death
  thud), or too long (`bfh1_rock_falling_01`, 0.92 s). The §4 ruling
  (no in-repo re-round) holds.
- Audition staging: downloads + slices in `/tmp/opencode/crusher-audition/`
  (scratch); on selection the pick moves into `data/sounds/`.

| # | Candidate | Stats (ffprobe/volumedetect) | License (badge re-verified 2026-12-16) | Notes |
|---|---|---|---|---|
| 1 | OGA **100 CC0 SFX #2** (looneybits) `sfx100v2_stones_01.ogg` | 0.49 s · mean −31.1 dB · max −1.2 | CC0 (pack page License(s) → publicdomain/zero/1.0) | quietest of the three `stones_` files |
| 2 | same pack `sfx100v2_stones_03.ogg` | 0.53 s · mean −30.6 · max −0.6 | same | just past the 0.5 s window |
| 3 | same pack `sfx100v2_hit_03.ogg` | 0.22 s · mean −27.2 · max −0.9 | same | shortest; material unknown (generic "hit") |
| 4 | Freesound **179365** "Small Rock and Stone Hits" (lolamadeus) — 4 isolated slices from the 15 s multi-hit | hit_a 0.25 s · −22.2 · hit_c 0.23 s · −24.2 · hit_d 0.26 s · −32.2 · hit_b 0.53 s · −40.3 (dark horse) | CC0 1.0 (sound page) | slices from the lq preview (source ≈ 0.36/7.40/8.27/6.52 s); repo-bound original needs a free Freesound login |
| 5 | Kenney **Impact Sounds** `impactGeneric_light_000..004` | 0.12–0.14 s · mean −20…−21 | CC0 (pack page, 130 assets) | very short ticks; timbre unknown from metadata — the ear decides |
| 6 | Kenney **Impact Sounds** `impactPlate_light_000..004` | 0.49–0.66 s · mean −24.5…−27.4 | same | "plate" likely metallic — if it reads metal it repeats the 2026-12-07 clank rejection |
| 7 | SFXMint `stone-block-07` · `rock-break-07` · `rock-crumbling-03` | stone-block-07 0.15 s · RMS −24.1 (best paper match: "stone block knocked once"); rock-break-07 0.15 s in 0.65 s file · RMS −30.1 ("hammer chips rock"); rock-crumbling-03 0.45 s · RMS −29.1 ("falling debris" vs never-falls spec) | CC0 1.0 (each sound page) | **gated:** web+API downloads need a free account key (3/day, no card); stock-library generation method undisclosed (site runs AI-generated "AI Studio") — provenance is the maintainer's call |

- Cut: Kenney `impactMining_000..004` — 0.80–0.99 s, ~2× the window (the
  pre-search lead's "~0.34 s" was wrong); OGA `stones_02` (0.56 s) and
  `hit_01`/`hit_02` (louder) stay on deck in the same folder.
- Sources (links verified 2026-12-16; license badges re-checked on each
  page that day):
  1. OGA **100 CC0 SFX #2** (looneybits):
     <https://opengameart.org/content/100-cc0-sfx-2> · zip
     <https://opengameart.org/sites/default/files/sfx_100_v2.zip> ·
     files `sfx100v2_stones_01.ogg`, `sfx100v2_stones_03.ogg`,
     `sfx100v2_hit_03.ogg` (on-deck: `stones_02`, `hit_01`, `hit_02`).
  2. Freesound **179365** "Small Rock and Stone Hits" (lolamadeus,
     CC0 1.0): <https://freesound.org/people/lolamadeus/sounds/179365/>
     · original wav behind a free login; lq preview the slices came
     from: <https://cdn.freesound.org/previews/179/179365_544580-lq.mp3>
     (slice source times ≈ 0.36 / 6.52 / 7.40 / 8.27 s).
  3. Kenney **Impact Sounds** (CC0, 130 assets):
     <https://kenney.nl/assets/impact-sounds> · Download button on the
     page, no account (the signed-link endpoint behind it is
     session-gated; plain curl gets `forbidden`) · zip files under
     `Audio/`: `impactGeneric_light_000..004.ogg`,
     `impactPlate_light_000..004.ogg` (cut: `impactMining_*`).
  4. SFXMint (CC0 1.0 per sound page):
     <https://sfxmint.com/sounds/stone-block-07> ·
     <https://sfxmint.com/sounds/rock-break-07> ·
     <https://sfxmint.com/sounds/rock-crumbling-03> · direct files
     `https://sfxmint.com/dl/<name>.mp3` / `.wav` — needs a free
     account key (3 downloads/day, web+API shared, no card).
- Selection-day ritual: pick → trim silence, mono 44.1 kHz,
  peak-normalize to `data/sounds` loudness, `.ogg` into `data/sounds/`,
  swap the filename on the cfg line (id/line stays — append-only),
  uncomment `playSound(SOUND_CRUSHER_IMPACT)` in `handleCrusher()`,
  source line in `docs/ASSET_LICENSES.md` (CC0 needs no attribution;
  repo convention records it anyway), build + ctest. No serialized-state
  change — no `ENGINE_VERSION` bump, trace golden unaffected.

### SND_trap_snap — PULL
- File: `trap_snap.ogg` (~0.25 s) · Used by: C2 (attr EB trap)
- Spec: iron jaw snap + short spring twang; dry sharp transient;
  metallic vs `pouf`.
- Sources:
  1. OpenGameArt **100 CC0 SFX** — "9x spring" (shorten tail) +
     metal hits.
  2. OpenGameArt **100 CC0 metal and wood SFX** — "spring", "slam".
  3. OpenGameArt **87 Clickety Clips** — snap subset.
- Fallback: `SOUND_POUF`.

### SND_freeze_shatter — PULL
- File: `freeze_shatter.ogg` (~0.4 s) · Used by: C2 (attr EA, with
  `FX_ICE_SPIKES`)
- Spec: bright glassy crackle-shatter, 2–6 kHz, fast decay, no low end.
- Sources:
  1. OpenGameArt **Glass Break** — CC0 game-ready wav:
     <https://opengameart.org/content/glass-break>
  2. OpenGameArt **100 CC0 SFX** — "5x glass" (pick brightest, EQ-cut
     lows).
  3. Kenney **Impact Sounds** — `impactGlass_*_light` pitched +3 semis.
- Fallback: visual-only (`FX_ICE_SPIKES` sells it).

### SND_water_tick — PULL or SYNTH
- File: `water_tick.wav` (~0.2 s, -8 dB vs `splash01`) · Used by: C3
  swamp damage tick
- Spec: bubbly plip, pitch glide ~900→300 Hz; non-fatiguing (fires per
  tick), must never mask timeout beep.
- Sources:
  1. Kenney **Foley Sounds** — `Water/drip1..4.ogg` (CC0; pick smallest
     drip): <https://kenney.nl/assets/foley-sounds>
  2. OpenGameArt **100 CC0 SFX** — "2x plop" (exact match).
  3. OpenGameArt "40 CC0 water / splash / slime SFX" (search OGA for
     title; verify CC0 badge on entry page).
- Synth fallback recipe:
  `ffmpeg -f lavfi -i "aevalsrc=sin(2*PI*(900-3000*t)*t)*exp(-20*t):d=0.12:s=44100" -ac 1 -c:a pcm_s16le water_tick.wav`

### SND_vine_hiss — SUPPLIED 2026-12-07 (real asset)
- File: `swosh-09.ogg` (0.19 s, converted FLAC→ogg for the mixer — the
  build disables `SDLMIXER_FLAC`) · Used by: C4 lash on player hits +
  vamplant capture of a monster (swish + green ring at both sites)
- Source: qubodup (Iwan Gabovitch) "swoshes" pack, public
  domain/CC0/WTFPL — attribution optional, recorded in
  `docs/ASSET_LICENSES.md`. The in-house synth `vine_hiss.wav` is kept
  in `data/sounds/` as unreferenced fallback.

### SND_push_grind — PULL or SYNTH
- File: `push_grind.wav` (~0.4 s, -12 dB vs `pow.ogg`) · Used by: D1
  boulder/ice push
- Spec: short stone-drag scrape, 200–1500 Hz gritty, slight AM wobble;
  very quiet (fires per push).
- Sources:
  1. OpenGameArt **31 pings and metal filing sounds** — CC0; the filing
     clips ARE the grind (EQ-cut highs):
     <https://opengameart.org/content/31-pings-and-metal-filing-sounds>
  2. Kenney **Interface Sounds** — `scratch_00x` (established
     scrape-for-grind substitution; community precedent of lowpassing
     it).
- Synth fallback recipe:
  `ffmpeg -f lavfi -i "anoisesrc=color=brown:amplitude=0.3:d=0.4,volume=0.25,bandpass=f=600:width_percent=120,tremolo=f=18:d=0.6,afade=t=out:st=0.1:d=0.3" -ac 1 -c:a pcm_s16le push_grind.wav`

### SND_chute_whoosh — PULL or SYNTH
- File: `chute_whoosh.ogg` (~0.5 s) · Used by: E1 chute drop
- Spec: descending doppler whoosh (noise band 3 kHz→500 Hz) ending in
  soft spring boing.
- Sources:
  1. OpenGameArt **wind whoosh loop** — CC0 (crop + pitch-bend down).
  2. OpenGameArt **100 CC0 SFX** — "9x spring" for the boing tail
     (same zip as trap_snap — one pull, two assets).
  3. Freesound CC0 search "whoosh down fall".
- Synth fallback: `anoisesrc` pink + descending `lowpass` sweep, tail =
  last 0.15 s of `spring05.ogg` at -6 dB.
- Fallback in-game: `SOUND_SPRING05` alone.

### SND_time_stop — PULL
- File: `time_stop.ogg` (~1.0 s) · Used by: F3 bell cast
- Spec: reverse-cymbal swell (~0.6 s) → one deep muted bell toll, long
  decay; related to but distinct from `bells1.ogg` (exit fanfare) so it
  never reads as "exit opened".
- Sources:
  1. OpenGameArt **100 CC0 SFX** — "2x gong" + "3x bell" (the muted
     gong is the toll; distinct enough from bells1).
  2. Freesound CC0 search "reverse cymbal" (for the swell; or reverse
     the gong head ourselves: `ffmpeg -af areverse`).
- Placeholder: reverse-play first 0.6 s of `bells1.ogg` + gong pull.

### SND_spawn_ting — PULL or SYNTH
- File: `spawn_ting.wav` (~0.3 s, -10 dB vs `gold3`) · Used by: F2
  respawn spawn
- Spec: soft two-partial chime (~1.8 + 2.7 kHz), 200 ms decay; murmur,
  never a startle (respawns fire often).
- Sources:
  1. Kenney **Impact Sounds** — `impactGlass_light_00x` at -10 dB
     (community-proven "clink" recipe).
  2. Kenney **Digital Audio** (60 CC0 synthy blips — pick a quiet sine
     ping): <https://kenney.nl/assets/digital-audio>
- Synth fallback recipe:
  `ffmpeg -f lavfi -i "sine=frequency=1800:d=0.3,volume=0.3" -f lavfi -i "sine=frequency=2700:d=0.3,volume=0.1" -filter_complex "amix=inputs=2,afade=t=out:st=0.05:d=0.25" -ac 1 -c:a pcm_s16le spawn_ting.wav`

---

## sfx.png fx frames — SUPPLIED 2026-12-06 (specs kept for the record)

Shipped actuals (sources in `config/sfx.txt`; licenses in
`docs/ASSET_LICENSES.md`): splash = Pixel-Spell-VFX `11_water_splash`
(6/8), bubbles = gigapack `directional_bubble_burst_001` small_blue
(8/40, 64 px kept), dust = `symmetrical_smoke_burst_001` small_brown
(6/10), ring = `symmetrical_impact_001` small_white (7, D2), lash ring =
`symmetrical_impact_001` small_green as `FX_VINE_LASH` (7, C4), time-stop = `spell_haste_001` small_blue clock face
(6/29 — better than the hex-ripple spec below), wake = 
`looping_smoke_burst_001` small_gray (4/15, no "z" glyph), whirlpool =
Pixel-Spell-VFX `09_wind_tornado` (side-on vortex, seam-free).
`FX_KEY_GLOW` = `status_sparkling_001` small_yellow, 6 even-spaced of 24
(48 px kept, repeatable loop) — wired to the A2 locked-door bump. The
gigapack mapping table below misjudged two slots
(whirlpool "weak", time-stop "hand-redraw") — Pixel-Spell-VFX covered
both without retouch.

### Pipeline (authoritative)

The sheet is defined by `private_tools/sheet/config/sfx.txt`, one line
per layer: `"<source-sheet>:<cell-width>"` (optionally `@N` or
`@[i,j,..]` to subset frames) ` NAME [FRONT|BACK]` (frame
count commented above each line). `private_tools/sheet/bin/copy-sfx.sh`
runs `build/sheet config/sfx.txt --idx --obl --json`, copies
`sfx.png`/`sfx.idx` → `cs3-data-private/pixels/`, and `sfx_private.h`
(etc.) → `cs3-runtime-sdl/src/`. **That invocation lacks `--hdr`, so the
`_public.h`/`_private.h` headers are NOT regenerated by the script** —
run `build/sheet config/sfx.txt --hdr` once before it (learned the hard
way in the 2026-12-06 pass). Adding an fx = drop the source sheet
under `private_tools/sheet/data/`, append the `sfx.txt` line, run the
script, then insert the `fxData_t` row in `src/gamesfx.cpp` at the
entry's id index, referencing `FX_<NAME>_BASEID/_FRAMES` (the `Fx` enum
is generated into `sfx_public.h`; inserting inside the sheet block
shifts the `FX_SFX_*` ids that `fx_t.effectID` serializes, so bump
`ENGINE_VERSION` + mirrored test constant and regen trace goldens).
**Import rule: always feed the sheet tool a
complete horizontal sprite-sheet image (gigapack `spritesheet/` files),
never the per-frame images from the gigapack `PNG/` folders** — the
manifest format `"<sheet>:<cell-width>"` exists for exactly this. Where
an effect only exists as a frame tree, first assemble the subset into a
single-row strip (`ffmpeg … hstack`, results under
`private_tools/sheet/data/feedback_gathering/`); the rule is about what
the tool reads, not about hand-drawing. Raw
sheets never enter the public runtime
repo — same as existing paid "Side Scroller TD"/`dungeon_gathering`
sources.

### Primary source: Super Pixel Effects Gigapack (Will Tice / unTied Games)

Already on disk at `private_tools/sheet/data/Super Pixel Effects Gigapack/`
(free tier = 107 animation types; `asset_list.txt` marks [Free]/[Paid],
`PNG/` frames + `spritesheet/` sheets, nominal 15 fps).
**License is NOT CC0**: commercial use OK **with attribution**
("Super Pixel Effects Gigapack — Will Tice / unTied Games" in
`docs/ASSET_LICENSES.md` + game credits); no public redistribution of
raw files — satisfied by keeping them private-tool-side only; no AI
training use.

Free-tier mapping to our backlog:

| Needed | Gigapack [Free] candidate | Fit |
|--------|---------------------------|-----|
| FX_IMPACT_RING | `Impacts/symmetrical_impact_001..004` S 48; `Explosions/symmetrical_explosion_001/002` S 32 — recolor to neutral white for ColorMask reuse | excellent |
| FX_DUST_PUFF | `Smoke Bursts/symmetrical_smoke_burst_001` S 32; `looping_smoke_burst_002` S 32 for crusher idle churn — desaturate/tint tan, `FX_ALIGN_BOTTOM` | very good |
| FX_WATER_SPLASH | `Splatters/burst_splatter_001` S 32; `directional_splatter_001/006` S 32 — tint white-cyan | good |
| FX_WATER_BUBBLES | `Magic Bursts/directional_bubble_burst_001` S 64 — downscale, keep rising bubbles, drop the pop | workable |
| FX_KEY_GLOW | `Magic Bursts/round_sparkle_burst_001..003` S 32; `status_sparkling_001` S 48 loops — reuse for diamond shimmer | excellent |
| FX_WHIRLPOOL | none swirl; `Sci-fi/scifi_warp_001..003` S 48/64 as chute drop-vortex (retint teal) or hand-redraw | weak |
| FX_TIME_STOP | none clock-themed; `round_light_burst_001` S 128×72 = radial pulse only | hand-redraw stands |
| FX_WAKE_PUFF | sleep/confused are [Paid]; `status_confused_001` S 48 as alt | smoke burst + hand "z" |

Bonus [Free] finds worth a slot: `Symbols/symbol_alert_001/002`,
`symbol_warning_001` S 40 — classic "!" pop, candidate to replace the
red-tile crusher telegraph (C1) and mark idle-monster wake (F1);
`Magic Bursts/round_firework_burst_001/002` S 48 — exit-reveal
celebration; `Fantasy Spells/spell_haste_001`,
`spell_defense_up_001`, `spell_attack_up_001`, `spell_poison_001` —
powerup cast fx (sugar rush / shield / rage / poison).

Retouch rules for every pull: resize to target cell, quantize to the
existing `sfx.png` palette, re-key alpha, hand-clean worst frames;
gigapack timing is 15 fps vs our `speed = 6` ticks/frame — pick short
variants or set `speed = 3..4` per row (the `g_fxData` speed/ttl are
already flagged design placeholders).

Fallback sources (only if a gigapack slot is missing/paid-only):
Kenney **Particle Pack** (80× 512×512 CC0 sprites,
<https://kenney.nl/assets/particle-pack>) and **Smoke Particles**
(70× CC0 sheets, <https://kenney.nl/assets/smoke-particles>) downsampled
+ quantized; itch.io CC0 pixel-effect packs (CC0 badge on entry page
mandatory).

### FX_WATER_SPLASH — ART (32×32 × 6)
- Used by: C3 entry. One-shot.
- Frames: droplet crown bursts from tile baseline (f1 small, f2–3 full
  3–5 white-cyan drops), collapse to one expanding ripple ring (f4–6,
  alpha fade).
- Source: gigapack splatter (mapping table above).

### FX_WATER_BUBBLES — ART (32×32 × 4, repeatable)
- Used by: C3 damage ticks.
- Frames: three translucent bubbles rising ~half tile, white highlight
  caps, f4 = pop flecks.
- Source: gigapack `directional_bubble_burst_001` (mapping table).

### FX_DUST_PUFF — ART (32×32 × 5)
- Used by: A3 lever, C1 pre/post-drop, D1 destination, future boulder
  slam. One-shot, `FX_ALIGN_BOTTOM`.
- Frames: grey-tan grit puff from bottom edge; f1 tight, f2–3 broad low
  cloud, f4–5 wisps drifting down. Must read on dark AND light floors
  (test against layer0/1).
- Source: gigapack `symmetrical_smoke_burst_001`, tinted tan.

### FX_IMPACT_RING — ART (32×32 × 4)
- Used by: A1 unlock, D2 ice crush. (C4 vine got its own green
  `FX_VINE_LASH` entry instead of a runtime tint.)
  One-shot, center.
- Frames: thin white shockwave ring center→beyond tile; 4 radial
  streaks on f1; alpha fade f2–4. Keep neutral white for ColorMask
  recolor.
- Source: gigapack `symmetrical_impact_001..004`, recolored white.

### FX_KEY_GLOW — ART — SHIPPED 2026-12-07 (48×48 × 6, repeatable)
- Used by: A2 locked-door deny mote (graduates the phase-1 red rect).
- Shipped: gigapack `status_sparkling_001` small_yellow, frames
  0/4/8/12/16/20 of 24 — warm-yellow sparkle loop, art already dim so
  no alpha cap was applied. The 32 px / alpha-40 % spec below is the
  original proposal, kept for the record.
- Original spec: warm-yellow glow mote + tiny 4-point star blink; alpha
  cap ~40 %; source `round_sparkle_burst_001..003`, yellow tint, dimmed.

### FX_WHIRLPOOL — ART (32×32 × 8, repeatable)
- Used by: E1 chute idle/drop.
- Frames: top-down spiral, two arms into dark center, rim bob ±2 px;
  seam-free loop (45°/frame rotation).
- Source: no pack coverage — `scifi_warp` retint experiment or
  hand-draw 2 key frames + rotate (ffmpeg `rotate` filter draft).

### FX_TIME_STOP — ART (48×48 × 6)
- Used by: F3 bell cast. One-shot, center.
- Frames: blue-white expanding hexagonal wavefront; two faint clock-
  hand strokes crossing center, rotating across sequence; alpha fade by
  f6. Largest new entry — confirm 400×400 pack room with sheet tool.
- Source: gigapack `round_light_burst_001` base + hand-drawn clock
  hands.

### FX_WAKE_PUFF — ART (32×32 × 4)
- Used by: F1 idle-monster wake. One-shot, top-of-tile anchor.
- Frames: small grey breath puff off tile top; single "z"-shaped white
  flick on f4 only (≤10 px glyph).
- Source: gigapack smoke puff scaled small; "z" hand-drawn.

---

## Supply order (proposed)

1. **Two zip pulls cover most sounds** (both CC0, both one download):
   OGA **100 CC0 SFX** (→ `trap_snap` spring, `time_stop` gong/bell,
   `lever_pull` switch, `water_tick` plop, `chute_whoosh` tail,
   `freeze_shatter` glass) and Kenney **Impact Sounds** (→
   `crusher_impact`, `spawn_ting` glass-light, grind base). Then
   OGA **Door Lock Sounds** single for `door_unlock`, OGA **Ticking
   Clock** for `crusher_warn`.
2. **SYNTH for anything the pulls miss**: `water_tick`, `push_grind`,
   `spawn_ting`, `vine_hiss`, `chute_whoosh` (recipes above).
3. **ART batch via the sfx.txt → copy-sfx.sh pipeline — DONE 2026-12-06**
   (sources deviated from the plan: Pixel-Spell-VFX supplied splash +
   whirlpool, gigapack `spell_haste_001` supplied the clock for
   `FX_TIME_STOP`; no retouch/downscale was needed — see SUPPLIED banner
   above). `FX_KEY_GLOW` sheeted 2026-12-07 on the A2 deny mote; the
   `drawKeys()` HUD-slot pulse idea stays open. Trial the
   gigapack "!" alert symbol as C1/F1 telegraph — still open (§4 of the
   skip-notes ledger).

Every supplied asset: flip its status line here, record
author/source-URL/original-filename/license/edits in
`docs/ASSET_LICENSES.md`, note the wiring commit.
