# Asset Licensing

## bitfont.bin by 
- License: Public Domain
- Source: []()
- Attribution: “bitfont.bin” by , licensed under Public Domain

## door_bump.wav — SUPERSEDED 2026-12-06
- License: GPL (project-original work)
- Source: synthesized in-house (ffmpeg `aevalsrc` sweep 110→70 Hz, 0.18 s,
  exponential decay) — no third-party source
- Attribution: “door_bump.wav”, locked-door bump placeholder
  (docs/plans/feedback-cues-phase1-plan.md); replace with a royalty-free
  wood-knock if desired
- ~~TODO: placeholder — replace with royalty-free CC0 wood-knock~~ done
  below
- Done 2026-12-06: replaced in cfg by `bfh1_wood_hit_02.ogg` (CC0 pack
  below); wav kept in `data/sounds/` as in-house fallback

## door_unlock.wav — SUPERSEDED 2026-12-06
- License: GPL (project-original work)
- Source: synthesized in-house (ffmpeg `aevalsrc`: click transient +
  700→2800 Hz rising chirp, 0.35 s) — no third-party source
- Attribution: “door_unlock.wav”, key-unlocks-door cue
  (docs/plans/archive/feedback-cues-phase2-plan.md)
- Replaced by UnlockDoor.ogg in `game.cfg`; file kept in `data/sounds/`
  as in-house fallback
- ~~TODO: placeholder~~ resolved by UnlockDoor.ogg entry below

## UnlockDoor.ogg — CLEARED 2026-12-06
- License: **CC0** — maintainer attests CC0 provenance (2026-12-06);
  exact source page not recorded (file dated 2017-05-17; hash does not
  match either rubberduck pack). If the OGA page is ever identified, add
  the URL here for the audit trail.
- Source: maintainer-provided 2026-12-06, CC0 per maintainer
- Attribution: none required (CC0)
- Used by: `SOUND_DOOR_UNLOCK` (A1 door unlock chime)

## slam_01.ogg — RESOLVED 2026-12-06
- License: **CC0 1.0** — md5 `23b5b2f8…c8c66` is byte-identical to
  `slam_01.ogg` in rubberduck's “100 CC0 SFX” pack (see pack entry
  below); the maintainer's copy traces to that pack (file date 2018-06-26
  predates the 2018-06-29 page by the zip build time)
- Attribution: see “100 CC0 SFX” entry
- Used by: `SOUND_LEVER_PULL` (A3 lever pull)

## crusher_impact.wav — SUPERSEDED 2026-12-06
- License: GPL (project-original work)
- Source: synthesized in-house (ffmpeg `aevalsrc`: 60 Hz thump + decaying
  grit tail, 0.5 s) — no third-party source
- Attribution: “crusher_impact.wav”, crusher slam-end cue
  (docs/plans/archive/feedback-cues-phase2-plan.md)
- ~~TODO: placeholder — replace with royalty-free CC0 debris thump~~ done
  below
- Done 2026-12-06: replaced in cfg by `bfh1_rock_falling_02.ogg` (CC0 pack
  below); re-picks: crusher cue is now `bfh1_rock_hit_01.ogg`
  (2026-12-07 — crushers are 16×16 stone blocks on a repeat cycle;
  falling-rock and metal reads both wrong) — neither earlier pick remains
  in cfg, wav kept in `data/sounds/` as in-house fallback

## 75 CC0 breaking / falling / hit sfx pack (rubberduck)
- License: CC0 1.0 Universal (license field on the source page, checked
  2026-12-06; page title itself declares CC0)
- Source: https://opengameart.org/content/75-cc0-breaking-falling-hit-sfx
  (author rubberduck, 2019-10-08), obtained via maintainer at
  `/home/cfrankb/medias/cc0_sounds/sfx_breaking_and_falling/`
- Attribution (CC0; credit anyway per attribution line):
  “75 CC0 breaking / falling / hit sfx” by rubberduck, OpenGameArt.org
- Files used (copied unchanged into `data/sounds/`):
  - `bfh1_wood_hit_02.ogg` — `SOUND_DOOR_BUMP` (A2 locked-door bump)
  - `bfh1_rock_hit_01.ogg` — `SOUND_CRUSHER_IMPACT` (C1 crusher
    stroke-end knock; re-picked 2026-12-07 over `rock_falling_02`).
    Registered in cfg but the `playSound` call is commented out — the
    reversal ships shake-only (skip-notes §4/§5)
  - `bfh1_wood_breaking_02.ogg` — `SOUND_TRAP_SNAP` (C2 plain trap)
  - `bfh1_glass_breaking_01.ogg` — `SOUND_FREEZE_SHATTER` (C2 freeze trap)
  - `bfh1_rock_falling_01.ogg` — `SOUND_PASSAGE_RUMBLE` (B1 passage/secret)

## 100 CC0 SFX pack (rubberduck)
- License: CC0 1.0 Universal (license field on the source page, checked
  2026-12-06)
- Source: https://opengameart.org/content/100-cc0-sfx
  (author rubberduck, 2018-06-29), obtained via maintainer at
  `/home/cfrankb/medias/cc0_sounds/100-CC0-SFX/`
- Attribution: “100 CC0 SFX” by rubberduck, OpenGameArt.org
- Files used (copied unchanged into `data/sounds/`):
  - `slam_01.ogg` — `SOUND_LEVER_PULL` (A3; same file the maintainer
    supplied — hash-matched)
  - `plop_01.ogg` — `SOUND_WATER_TICK` (C3 swamp step)
  - `bell_02.ogg` — `SOUND_SPAWN_TING` (F2 respawn)
  - `gong_01.ogg` — `SOUND_TIME_STOP` (F3 freeze-duration bell reverb)
  - `impact.ogg` — `SOUND_PUSH_GRIND` (D1 boulder/ice push)
  - `weird_04.ogg` — `SOUND_WEIRD_04` (C3 water/swamp wade step A,
    parity-alternating with `weird_05.ogg`; maintainer-supplied trial
    2026-12-09; runtime copy is a re-encode of the pack master,
    decoded-audio identical, corr 0.999 — distinct sounds from the
    identically-named files in “80 CC0 creature SFX”)
  - `weird_05.ogg` — `SOUND_WEIRD_05` (C3 water/swamp wade step B;
    same re-encode note; wired 2026-12-10 as Beholder `death_sound`,
    plan approval ledger)


## swoshes pack (qubodup) — supplied 2026-12-07
- License: public domain / CC0 / WTFPL per the pack's own `swoosh.txt`
  ("Free for *any* use"); author Iwan Gabovitch (qubodup.net), submitted
  to opengameart.org
- Source: `/home/cfrankb/medias/cc0_sounds/swoshes/` (43 FLAC swoshes)
- Attribution: optional per author; credit anyway —
  “swoshes by qubodup (Iwan Gabovitch), opengameart.org”
- Files used: `swosh-09.ogg` — `SOUND_VINE_HISS` (C4 vamplant lash +
  vamplant capture). Converted FLAC→ogg at supply time because the
  runtime build forces `SDLMIXER_FLAC=OFF`; no gain/trim applied.

## 16 Monster Growls pack (Starninjas) — supplied 2026-12-07
- License: CC0 — opengameart.org "16 Monster Growls"
  (https://opengameart.org/content/16-monster-growls), author Starninjas
- Source: `/home/cfrankb/medias/cc0_sounds/monster_-_starninjas/`
  (16 ogg growls, stereo)
- Files used:
  - `monster_11.ogg` — `SOUND_MONSTER_WAKE` (F1 wake growl,
    `TILES_EGG_WHOLE`). Renamed from `monster.11.ogg` (dot convention),
    flattened stereo→mono 44.1 kHz; no gain change (mean −25.1 / peak
    −5.6 dB, quietest of the pack — chosen to stay distinct from B0's
    `dinosaur3.ogg` attack roar at mean −15.8 dB).
  - `monster.6.ogg` — `SOUND_MONSTER_WAKE2` (F1 wake growl, non-egg
    idle monsters; maintainer tileID split 2026-12-07). Original pack
    name kept; flattened stereo→mono 44.1 kHz, no gain change
    (mean −21.5 / peak −2.4 dB).
  - `monster.13.ogg` → `mon_die_md.ogg` — `SOUND_MON_DIE_MD` (combat-cues
    Track A; flattened stereo→mono 44.1 kHz, no gain change).
  - `monster.15.ogg` → `boss_hurt.ogg` — `SOUND_BOSS_HURT` (combat-cues
    Track A; flattened stereo→mono 44.1 kHz, no gain change; b1 Ghost
    boss exempted by ruling).

## 80 CC0 creature SFX packs (rubberduck) — supplied 2026-12-09
- License: CC0 1.0 Universal (license field on the source pages)
- Source: https://opengameart.org/content/80-cc0-creature-sfx and
  https://opengameart.org/content/80-cc0-creture-sfx-2
  (author rubberduck), obtained via maintainer at
  `/home/cfrankb/medias/cc0_sounds/80-CC0-creature-SFX/`
- Attribution: “80 CC0 creature SFX” by rubberduck, OpenGameArt.org
- Files used (copied unchanged into `data/sounds/`):
  - `bug_02.ogg` — `SOUND_INSECT_ATTACK` (maintainer pick)
  - `eat_04.ogg` — `SOUND_TEDDY_ATTACK` (maintainer pick)
  - `alien_02.ogg` — `SOUND_OCTOPUS_ATTACK` (maintainer pick)
  - `bug_04.ogg` — `SOUND_MUSH_ATTACK` (maintainer pick)
  - `burble_02.ogg` — `SOUND_EGG_HATCH`
  - `cute_03.ogg` — `SOUND_MON_DIE_SM`
  - `scream_01.ogg` / `scream_02.ogg` / `weird_01_cr.ogg` /
    `weird_03_cr.ogg` / `alien_03.ogg` / `alien_04.ogg` /
    `monster_01.ogg` / `monster_07.ogg` — registered 2026-12-10,
    copied byte-identical from upstream zip
    `80-CC0-creature-SFX_0.zip` (sha256 verified 2026-12-10);
    `_cr` suffix on the two `weird_*` files resolves the name clash
    with the 100-CC0-SFX pack files of the same name (ids
    `SOUND_WEIRD_01_CR/_03_CR`); wired 2026-12-10 in `bosses.ini`:
    `scream_02` + `scream_01` + `monster_07` = Harpy
    attack/hurt/death, `alien_03` = Beholder hurt;
    `weird_01_cr`/`weird_03_cr`/`alien_04`/`monster_01` remain
    registered unwired alternates
  - `bug_12.ogg` / `bug_13.ogg` — registered 2026-12-10 from the
    sequel pack (“80 CC0 creature sfx 2”, source page above, staged at
    `/home/cfrankb/medias/cc0_sounds/80-CC0-creature-sfx-2/`), copied
    byte-identical; `bug_13` = `SOUND_BOSS_ARACHINE_HISS` (Arachine
    lunge attack, spectral pick — shortest most noise-like insect
    hiss of the pack; provisional, ear-test swap is append-only),
    `bug_12` = `SOUND_BOSS_ARACHINE_HISS_ALT` unwired alternate

## 75 CC0 breaking / falling / hit sfx pack — additional file
- `bfh1_hit_07.ogg` — `SOUND_MON_DIE_HV` (heavy mob blast death; pack
  entry above)

## 100 CC0 SFX pack — additional file
- `slam_03.ogg` — layered into `boss_die.ogg` mix (pack entry above)

## kenney Digital Audio pack — supplied 2026-12-09
- License: CC0 1.0 Universal (kenney.nl asset license)
- Source: `/home/cfrankb/medias/cc0_sounds/kenney_digital-audio/`
- Attribution: “Digital Audio” by Kenney (kenney.nl)
- Files used: `laser9.ogg` — `SOUND_BOSS_BEHOLDER_RAY` (Beholder
  attack_sound, bosses.ini data)

## Breviceps dragon snarl (Freesound 466830) — supplied 2026-12-09
- License: CC0 1.0 (freesound.org/people/Breviceps/sounds/466830/)
- Source: `/home/cfrankb/medias/cc0_sounds/466830__breviceps__dragon-snarl-roar-attack.wav`
- Attribution: Breviceps, freesound.org
- Files used: first 1.6 s mixed mono with rubberduck `slam_03.ogg`
  (afade tail) into `boss_die.ogg` — `SOUND_BOSS_DIE`

## SFXMint rock-break-07 — sound, supplied 2026-12-16
- License: CC0 1.0 (sound-page badge re-verified 2026-12-16)
- Source: <https://sfxmint.com/sounds/rock-break-07> ("Hammer Chip Rock
  Smash 07"); `/home/cfrankb/medias/cc0_sounds/sfxmint/sfxmint-rock-break-07.ogg`
  (maintainer's CC0 collection)
- Attribution: none required (CC0)
- Files used: `sfxmint-rock-break-07.ogg` — trailing silence trimmed
  (0.64 s → 0.14 s), downmixed mono, peak normalized to −0.5 dB
  (existing cue cluster 0.0…−5.8 dB, median ≈ −0.4);
  `SOUND_CRUSHER_IMPACT` crusher end-of-stroke knock
  (`handleCrusher()` reversal, wired 2026-12-16)
- Provenance note: SFXMint does not disclose how its stock-library
  sounds are generated (the site also runs AI-generated "AI Studio");
  the maintainer accepted this pick 2026-12-16 with that flag on record

## Super Pixel Effects Gigapack — art, sheet pass 2026-12-06
- License: unTied Games proprietary license
  (http://untiedgames.com/files/license.txt): bundling inside a game OK,
  attribution REQUIRED, no standalone redistribution, no engine/tool
  bundling, no AI training
- Source: purchased pack in `private_tools/sheet/data/` (maintainer-owned)
- Attribution: "Super Pixel Effects Gigapack - Will Tice / unTied Games"
  — include in game credits if a credits screen is ever added
- Used by: `sfx.png` frames via strips under
  `private_tools/sheet/data/feedback_gathering/` (frame subsets of the
  pack's pre-sliced PNG trees): `FX_WATER_BUBBLES`, `FX_DUST_PUFF`,
  `FX_IMPACT_RING`, `FX_VINE_LASH`, `FX_TIME_STOP`, `FX_WAKE_PUFF`,
  `FX_KEY_GLOW` (status_sparkling_001 small_yellow, 2026-12-07)
- NOTE: the packed `sfx.png`/`.idx` in `cs3-data-private/pixels/` must
  not be redistributed outside this project (no-redistribution clause)

## Pixel-Spell-VFX — art, sheet pass 2026-12-06
- License: GameDev Market Pro Licence (per pack README) — bundle in
  products OK; attribution not required; no standalone redistribution
- Source: purchased pack in `private_tools/sheet/data/` (maintainer-owned)
  — Digital Googes, "Pixel Spell VFX"
- Attribution: none required
- Used by: `sfx.png` frames from `spritesheets/32x32/` strips:
  `FX_WATER_SPLASH` (11 water splash), `FX_WHIRLPOOL` (09 wind tornado)

## PVFX Foundry 1.2 (thirteen spritesheets) — art, sheet pass 2026-12-10
- License: CC0 1.0 (pack LICENSE.txt; repo arcanite24/pixel-vfx-studio,
  MIT-credited pixelfx toolkit — the exported pixels are CC0)
- Source: pvfx.foundry pack 1.2.0, commit `11f9960`, staged under
  `private_tools/sheet/data/pvfx-foundry-thirteen-spritesheets/`
- Attribution: none required (CC0)
- Used by: `sfx.png` telegraph target marker loop, `status/target-mark`
  (lit tier, grid layout, 16x68px frames): `FX_TARGET_MARK` RED row
  straight from `effects/status/target-mark/lit/grid/sprite-sheet.png`;
  YELLOW row from `pvfx_gathering/target_mark_yellow.png`, our
  hue-rotate derivative of the same CC0 clip (derivative also CC0)

## Glitchedtones "teleportation-02" (Freesound 375972) — sound, ledger backfill 2026-12-29
- License: CC0 1.0 ("Creative Commons 0" badge on the sound page,
  re-verified on-page 2026-12-29)
- Source: https://freesound.org/people/Glitchedtones/sounds/375972/
- Attribution: none required (CC0)
- Files used: `boss_teleport.ogg` — `SOUND_BOSS_TELEPORT` (boss teleport
  cast cue, `src/game_ai.cpp`; cfg line `data/game.cfg` uid 60). Ledger
  backfill: the file predates this ledger; the gap was flagged during the
  teleport-tile asset hunt (docs/plans/teleport _tile.md) 2026-12-29.
- Ruled 2026-12-29 (maintainer): this cue doubles as the **player
  teleport-tile placeholder** (no new sound pulled; a real teleport cue
  can be swapped in later, append-only).
- Housekeeping note: a byte-identical unreferenced duplicate
  `375972__glitchedtones__teleportation-02.ogg` sits beside it in
  `data/sounds/` (same md5 `93881215eabd68496e66d1d6d57b5d93`); kept
  pending maintainer word on deletion.
