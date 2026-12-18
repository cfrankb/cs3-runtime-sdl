# Feedback Cues — Skip / Deferral Ledger (Phases 1–3 + sheet passes)

Status: **IMPLEMENTATION COMPLETE 2026-12-07 — §6 playtest lap in
progress (nine cues confirmed 2026-12-07); remaining are the §4 design
calls, the open §6 rows and the valgrind pass (blocked on glibc-debug);
crusher impact sound SUPPLIED + WIRED 2026-12-16 (§4/§5) — deferred
that morning, fresh search ran, maintainer audition picked SFXMint
`rock-break-07` (§4).** Post-ledger additions
2026-12-07:
B2 secret shimmer (reopened + shipped) and the low-health red screen
breath, both in §1. Playtest lap: 15 cues confirmed 2026-12-07/08.
Companions: [environmental-feedback-cues-plan.md](environmental-feedback-cues-plan.md)
(decisions), [feedback-cues-asset-notes.md](feedback-cues-asset-notes.md)
(asset supply recipes/sources), archived
[phase 1](archive/feedback-cues-phase1-plan.md) /
[phase 2](archive/feedback-cues-phase2-plan.md) plans.
Date: 2026-12-07

Every deliberate stand-in in code carries a `TODO (ponytail: feedback`
marker and every in-house placeholder wav a `TODO` at its registration and
call site — `grep -rn "TODO" src/ data/game.cfg` lands on each swap site
(`grep -rln "ponytail: feedback" src/` for the stand-ins only).

## 1. Code stand-ins — swap when the real asset is supplied

| Event (call site) | Ships today | Real asset when supplied | Prerequisite |
|---|---|---|---|
| A3 lever pull — `CGame::move()` `TYPE_SWITCH` branch | `SOUND_LEVER_PULL` (`slam_01.ogg`, CC0) + `FX_DUST_PUFF` | — | confirmed 2026-12-07 |
| C1 crusher stroke-end — `CGame::handleCrusher()` reversal block | phase-1 shake + `SOUND_CRUSHER_IMPACT` (`sfxmint-rock-break-07.ogg`, CC0 sfxmint) wired 2026-12-16, **muted again 2026-12-18** (playtest: reversal knock reads distracting; shake-only ships) — earlier candidates (rock-fall, metal clank, `bfh1_rock_hit_01` knock) ruled wrong; fresh search + maintainer audition settled it (§4) | — | supplied + wired 2026-12-16; muted 2026-12-18 |
| C2 plain trap — `CGame::manageTrigger()` `ATTR_TRAP` | `SOUND_TRAP_SNAP` (`bfh1_wood_breaking_02.ogg`, CC0, supplied 2026-12-06) + smoke (per-design) | — | confirmed 2026-12-07 |
| C2 freeze trap — `manageTrigger()` `ATTR_FREEZE_TRAP` | `SOUND_FREEZE_SHATTER` (`bfh1_glass_breaking_01.ogg`, CC0) + `FX_ICE_SPIKES` (per-design) | — | confirmed 2026-12-07 |
| C3 water entry — `CGame::move()` success path | wade steps alternate `SOUND_WEIRD_04`/`SOUND_WEIRD_05` (`weird_04/05.ogg`, CC0 rubberduck) on destination-cell parity (pseudo-random per tile, deterministic); `FX_WATER_SPLASH` (entry) / `FX_WATER_BUBBLES` (wading) unchanged; `SOUND_WATER_TICK` (`plop_01.ogg`) retired from the call to §5 | — | trial 2026-12-09 (replaces the confirmed 2026-12-07 plop — replay the §6 water row after audition) |
| D1 boulder/ice push — `CGame::move()` `pushChain` branch | `SOUND_PUSH_GRIND` (`impact.ogg` sustained grind, CC0, supplied 2026-12-06 — POW ruled wrong by maintainer) | — | done |
| F1 idle wake — `CGame::manageMonsters()` idle branch | tileID split (maintainer 2026-12-07): `TILES_EGG_WHOLE` → `SOUND_MONSTER_WAKE` (`monster_11.ogg`), else `SOUND_MONSTER_WAKE2` (`monster.6.ogg`) — Starninjas CC0, replaced `SOUND_DINOSAUR3` see §4 + `FX_WAKE_PUFF` | — | confirmed 2026-12-07 |
| A1 door unlock — `CGame::move()` success path | `SOUND_DOOR_UNLOCK` (`UnlockDoor.ogg`, CC0 per maintainer attestation) + `FX_SFX_SPARKLE` (per-design) | — | confirmed 2026-12-08 |
| A2 locked-door deny — `CGame::move()` blocked path | red-cell blink + `SOUND_DOOR_BUMP` (`bfh1_wood_hit_02.ogg`, CC0) + `FX_KEY_GLOW` mote over the door (sheeted 2026-12-07) | — | confirmed 2026-12-07 (`drawKeys()` HUD-slot pulse open, §4) |
| Treasure pickups (scrolls/potions/stars/heart) — `consume()`/`playTileSound()` | `SOUND_BONUS` (`bonus.ogg`) default for `FLAG_TREASURE`; chest/amulet/diamond/fruit keep their mappings; no fx (sparkle reserved for passages/secrets) | — | confirmed 2026-12-07 |
| Player hit (monster contact/trap/crusher/fire) — `addHealth()` hurt branch | `SOUND_OUCHFAST` + `FX_IMPACT_RING` at player tile, i-frame-gated; water/swamp wading passes `hitRing=false` | — | confirmed 2026-12-07 (incl. `tickFx` index-iteration hardening) |
| B2 secret hint cadence — `CGameMixin::stepGamePlay()` → `CGame::manageSecretShimmer()` | retuned per maintainer ruling 2026-12-09 (secret-hint-cadence-plan.md): dim `FX_KEY_GLOW` motes pulse once in-phase on every unopened cell sharing a secret attr value (0x40-4f) when a group cell scrolls into the view tile rect; cue ≤ 1 s (mote ttl), random 5–25 s silence before the next pulse, hint dies with `clearAttr()` | — | automated `test_fx_secret_hint`; playtest open |
| Low health — `EngineHW::drawScreen()` red-breath block | dim red screen pulse (~1 Hz, alpha 25↔55) at ≤ ¼ `maxHealth()`, god-mode/death opt-out; draw-time wall-clock phase, zero serialized state; SW backend skipped by map-editor-only ruling | — | confirmed 2026-12-07 |

## 2. `sfx.png` sheet pass — DONE 2026-12-06

Seven new fx sheeted via `private_tools/sheet` (`config/sfx.txt` +
`bin/copy-sfx.sh`, headers need the extra `--hdr` flag): `FX_WATER_SPLASH`
(Pixel-Spell-VFX water splash, 6/8 fr), `FX_WATER_BUBBLES` (Gigapack
bubble burst, 8/40 fr), `FX_DUST_PUFF` (Gigapack smoke burst brown,
6/10 fr), `FX_IMPACT_RING` (Gigapack symmetrical impact white, 7 fr —
D2 ice arrest; C4's green-tint variant shipped as its own entry
`FX_VINE_LASH` (gigapack `symmetrical_impact_001` small_green, 48×48×7 —
`ENGINE_VERSION` 0x02010004),
`FX_TIME_STOP` (Gigapack spell_haste clock face — better than the
proposal's hex-ripple sketch), `FX_WAKE_PUFF` (Gigapack looping smoke,
4/15 fr), `FX_WHIRLPOOL` (Pixel-Spell-VFX wind tornado, 8 fr loop).
`FX_KEY_GLOW` sheeted 2026-12-07 (`ENGINE_VERSION` 0x02010005) —
gigapack `status_sparkling_001` small_yellow, 6 even-spaced of 24 fr,
48×48; wired to the A2 locked-door deny (glow mote over the door).
Note: the new sheet ids land ahead of the `FX_SFX_*` dialect block, so
every saved `fx_t.effectID` shifts — `ENGINE_VERSION` bumped to
`0x02010003` (gate rejects old saves anyway) and the L12 trace golden
was regenerated with `TRACE_REGEN=1`. Licenses: `docs/ASSET_LICENSES.md`.
Descriptions/counts: parent proposal §"Proposed new fx frames".

## 3. In-house synth placeholders to replace (royalty-free hunt)

**CLOSED 2026-12-06.** All three in-house wavs superseded: `door_bump` →
`bfh1_wood_hit_02.ogg`, `crusher_impact` → `bfh1_rock_hit_01.ogg`
(CC0 rubberduck pack, `docs/ASSET_LICENSES.md`), `door_unlock` →
`UnlockDoor.ogg`. Original wavs kept in `data/sounds/` as fallbacks
(unreferenced). `slam_01.ogg` (`SOUND_LEVER_PULL`) **hash-matched to
rubberduck's CC0 “100 CC0 SFX” pack 2026-12-06 → CC0 cleared**.
`UnlockDoor.ogg` cleared the same day: CC0 per maintainer attestation
(source page still welcome in `docs/ASSET_LICENSES.md`). **All feedback
cues audio is now royalty-free — no license flags remain.**
Also wired from the two CC0 packs the same day: `SOUND_WATER_TICK`
(`plop_01`), `SOUND_PASSAGE_RUMBLE` (`bfh1_rock_falling_01`, replaces
`SOUND_0009` in the passage/secret branch — menu use of 0009 untouched),
`SOUND_SPAWN_TING` (`bell_02`, F2), `SOUND_TIME_STOP` (`gong_01`, F3 —
reverb re-rings every 40 freeze ticks in `decTimers`, deterministic),
`SOUND_PUSH_GRIND` (`impact`, D1 — maintainer ruled POW wrong),
`SOUND_VINE_HISS` (`vine_hiss.wav` synth 2026-12-06, replaced
2026-12-07 by `swosh-09.ogg` from qubodup's "swoshes" pack — C4 lash on
the player **and** on vamplant capture of a monster, both with the
`FX_VINE_LASH` ring; see asset notes).

## 4. Features deferred — design/scope calls

- **C1 crusher stroke-end sound** — **SUPPLIED + WIRED 2026-12-16.**
  Arc: 2026-12-07 candidates (rock-fall, metal clank, dry stone knock
  `bfh1_rock_hit_01` — all ruled wrong against the 16×16 stone
  block's repetitive vertical/lateral cycle) → deferred 2026-12-16
  (maintainer ruling: fresh search required, no in-repo re-round) →
  fresh search + shortlist same day → maintainer's audition picked
  **SFXMint `rock-break-07`** (from their own CC0 collection; the
  gated site download never came into play). Ritual executed:
  trim/mono/peak-normalize into `data/sounds/`, cfg line swapped
  (id/line kept — append-only), `playSound` call uncommented,
  `docs/ASSET_LICENSES.md` entry added (provenance flag recorded,
  accepted by the maintainer), build + ctest 144/144. Details in
  asset-notes under `SND_crusher_impact`.
- **C1 pre-drop lane telegraph** — crusher oscillates visibly and the
  slam already shakes + thumps; a strike-lane red telegraph needs path
  lookahead. Marker-art pattern to follow:
  [telegraph-art-task.md](telegraph-art-task.md). Decide: build or close.
- **A2 `drawKeys()` matching-slot pulse** — the glow fx shipped
  (2026-12-07, `FX_KEY_GLOW` on the locked-door deny); the HUD-slot
  pulse idea stays deferred — add if playtesting shows players miss the
  key↔door link despite the door-top mote.
- **Boulder slam shake** — phase 1 deferred it to phase 2; phase 2 shipped
  the push grind (D1) but a boulder *stop* event (aim-clear paths in
  `handleIceCube`-style moves) still has no shake/puff. Decide: hook the
  aim-clear edge or close.
- **`SOUND_SHOOT3`** — **CLOSED 2026-12-07 (maintainer ruling): no
  action.** Already wired via data for B0 (earlier literal-grep audit
  mis-reported it as unwired). The bbdragon (`TYPE_MONSTERV3`,
  `game_ai.cpp:~604`) fires the same `TYPE_FIREBALL` silently — stays
  silent by ruling: only two TYPE_FIREBALL users exist, adding a third
  is redundant, and a distinct monster report would need a new sfx for
  no real gain. Revisit only if a third TYPE_FIREBALL species ships.
- **`SOUND_DINOSAUR3` double-identity** — **RESOLVED 2026-12-07.**
  Phase 3's F1 wake cue adopted the then-unwired `SOUND_DINOSAUR3`,
  but `bosses.ini` assigns it as B0's `attack_sound` — sleepers waking
  during the boss fight tooted the boss alarm. Fix: new append-only id
  `SOUND_MONSTER_WAKE` (cfg line 35, `monster_11.ogg`, Starninjas "16
  Monster Growls", CC0 — quietest of pack: mean −25.1 dB vs dinosaur3's
  −15.8); `SOUND_DINOSAUR3` returns to being B0-exclusive. Same day the
  maintainer split the cue by identity: `TILES_EGG_WHOLE` keeps
  `SOUND_MONSTER_WAKE` (`monster_11.ogg`), other idle monsters get
  `SOUND_MONSTER_WAKE2` (`monster.6.ogg`, same pack). No
  serialized-state change (sounds are not in the save stream).
- **`SOUND_BONUS`** — **RESOLVED 2026-12-07.** It owns the
  `FLAG_TREASURE` pickup family: `playTileSound()` now defaults treasure
  pickups (scrolls, potions, stars, heart) to `SOUND_BONUS` with the
  chest/amulet/fruit/diamond mappings overriding. No pickup fx:
  `FX_SFX_SPARKLE` is reserved for passages/secrets (maintainer
  ruling 2026-12-07).
- **Player-hit cue (new 2026-12-07)** — every landed hit through
  `addHealth()` (monster contact, trap, crusher, fire; i-frame-gated
  like the ouch) now draws `FX_IMPACT_RING` at the player tile beside
  `SOUND_OUCHFAST`; no new ids. Water/swamp wading hits opt out via the
  `hitRing` parameter (they own the splash/bubble cues). Side fix
  shipped with it: `tickFx()`
  switched from iterator to index iteration — the skill-hitbox
  `addHealth` (and any `onEnd` spawner) could `emplace_back` into
  `m_fx` mid-loop and invalidate the iterators (latent UB; exposed by
  the new spawn, caught by `test_fx_skill_hit` hanging).
- **Phase 3 — IMPLEMENTED 2026-12-06** (B1 ripple, C4 vine lash =
  `TYPE_VAMPLANT`, C5 fire pop, D2 ice-cube arrest slam, E1 chute whoosh,
  F2 was already shipped in `manageSpawns`, F3 bell toll + grey-out,
  F4 urgent beep cadence + red timeout flash; all with existing assets,
  no new ids, no serialized-state change — the F4 half-beat slot is a
  runtime-only mixin bool). Caveats: the engine stops an ice cube on a
  monster instead of crush-killing, so the D2 cue marks the impact-stop
  edge; F3's grey-out tints only the player sprite (the freeze colormap
  infra is per-sprite); F3's wave fx shipped with the §2 sheet pass.

## 5. Asset ids registered but unwired (kept for §1/§4 swaps)

- `SOUND_CRUSHER_IMPACT` — **MUTED AGAIN 2026-12-18**: wired
  2026-12-16 (id/cfg line append-only; the earlier `bfh1_rock_hit_01.ogg`
  value was superseded on the same line by `sfxmint-rock-break-07.ogg`
  after the 2026-12-07 candidates were ruled wrong and the fresh-search
  audition picked the replacement), then commented out in
  `handleCrusher()` on playtest feedback — the knock fires on every
  reversal of every crusher and reads distracting. Shake stays; restore
  is one uncomment. §4 carries the full arc.
- `SOUND_WATER_TICK` (cfg: `plop_01.ogg`) — superseded in the wade call
  by the `SOUND_WEIRD_04/05` parity trial (2026-12-09, §1 C3 row); id
  and cfg line kept (append-only), confirmed plop restorable in one
  line if the trial fails the ear test.

Otherwise none: no other `SoundFx` ids or `[sounds]` lines were added
ahead of their code; the sheet pass (§2) appended the `Fx` ids with their
wiring in the same commit (including `FX_KEY_GLOW`, 2026-12-07).

## 6. Verification still pending (not automatable in this environment)

- [x] Manual playtest (new 2026-12-07, confirmed 2026-12-07): take any hit
      (monster, trap, crusher, fire) — expect ouch + one impact ring on
      Annie's tile per i-frame window, and no
      ring for poison drains (silent path) or water/swamp wading damage
      (splash/bubbles are their cue).
- [x] Manual playtest (new 2026-12-07, confirmed 2026-12-07): pick up a
      scroll/potion/stars/
      heart — expect bonus.ogg, no sparkle (sparkle = passages/secrets
      only); chest/amulet/diamond/fruit unchanged.
- [x] Manual playtest (new 2026-12-07, confirmed 2026-12-07): bump a
      locked door without the
      key — expect red-cell blink + knock + one yellow sparkle-loop mote
      over the door (~1 s, loops out its 24-tick ttl); with the key,
      expect unlock chime + existing sparkle and NO glow.

- [x] Manual playtest (new 2026-12-07, confirmed 2026-12-07): a vamplant
      lashes the player — one green `FX_VINE_LASH` ring + swish per hit,
      not per tick (i-frame gating).
- [x] Manual playtest (new 2026-12-07, confirmed 2026-12-08): a vamplant
      captures a wandering monster (`else` conversion branch in
      `handleVamPlant()`) — one swish + one green `FX_VINE_LASH` ring at
      the victim's tile; no double-cue when a plant touches the player and
      a monster on the same tick.

- [x] Manual playtest (phase 1/2, confirmed 2026-12-07): lever grit puff,
      plain/freeze trap fx, swamp splash on entry / bubbles while wading
      (silent and splashless with boat), idle-wake growl+wake-puff.
- [x] Manual playtest (phase 1/2, confirmed 2026-12-08): door unlock
      chime+sparkle (on top of the earlier bump+thump, lever puff and
      trap confirmations).
- [ ] Manual playtest: crusher stroke-end
      (shake only — see §4), boulder grind,
      barrel/crusher HUD stable; editor (SW) pixel-identical.
- [x] Manual playtest (phase 3, confirmed 2026-12-07): passage/secret
      sparkle ripples outward from the player; ice cube into monster
      thud+shockwave ring (cube survives); timeout under 5 s double-beeps
      and flashes red, timeout still decrements exactly one per second.
- [ ] Manual playtest (phase 3 + sheet pass): fire-step
      flame pop, chute whoosh+whirlpool vortex, bell toll plays the
      clock-face time-stop fx and player greys out while time is frozen
      and returns on resume.
- [x] Manual playtest (new 2026-12-07, confirmed 2026-12-07): B2 secret
      shimmer — the whole attr group (trigger cell and passage walls
      together) breathes in-phase dim `FX_KEY_GLOW` from ~4 tiles out;
      opening silences the group; motes read as hints not a beacon.
      (RETIRED 2026-12-09 by the cadence ruling below.)
- [ ] Manual playtest (cadence retune 2026-12-09): the B2 shimmer breathes
      once when the wall scrolls into view, goes dark within 1 s, stays
      silent 5-25 s before any repeat; opening the secret stops everything
      immediately.
- [x] Manual playtest (new 2026-12-07, confirmed 2026-12-07): take damage
      down to ≤ ¼ health —
      dim red breath over the screen (~1 Hz), subtle enough to read the
      level through; heart row and event text stay crisp over the tint.
- [ ] Valgrind pass — tool installed 2026-12-07 (3.25.1) but cannot run
      any binary on this box: Manjaro's `ld.so` is stripped and glibc
      2.44 debuginfo is absent, so memcheck dies at startup ("mandatory
      redirection of memcmp in ld-linux-x86-64.so.2 not found"). Fix is
      maintainer-side: enable the debug repos in `/etc/pacman.conf` and
      `sudo pacman -S glibc-debug`, then re-run
      `valgrind --leak-check=full --show-leak-kinds=definite
      --error-exitcode=97 ./build/tests/t_<suite> <test_name>` per suite
      (suite binaries take a test-name argument; run from the repo root).
- [ ] Scripted replay diff as the determinism spot-check (shake is
      `S_TIME_TAKEN`-parity, cues are event-driven — ctest green, but the
      one-diff check was never actually run).
- [ ] Manual dual-backend playtest (HW/SW cue parity 2026-12-10, from
      [archive/hw-sw-cue-parity-plan.md](archive/hw-sw-cue-parity-plan.md)
      §5): walk the same segment in both builds — fire-step screen breath,
      locked-door deny red blink, boss-cam shake with stable HP bars and
      captions, F4 urgent-red final seconds, F3 bell grey-out. ctest pins
      the math (shake, blendTint, glow); the eye test is maintainer-side.

## Closed by ruling — no action

- `hasKeyDoorAt()` wrapper — YAGNI; `CGame::doorKeyTile()` is the single
  shared door↔key expression (phase-1 plan §3 note).
- SW/EngineSW cue parity — maintainer ruling 2026-12-08: SW renderer is
  map-editor-only. **Superseded 2026-12-08**: mirroring plan at
  [archive/hw-sw-cue-parity-plan.md](archive/hw-sw-cue-parity-plan.md).
  **CLOSED SHIPPED 2026-12-10**: gaps 1–5 implemented in `EngineSW`
  (shake via shared `Engine::calcShake`, urgent timeout red, F3
  freeze-clock grey, low-health breath via `blendTint`, door-deny red
  blink; gap 3's flame pop was already game-side). Manual dual-backend
  playtest remains with the maintainer.
