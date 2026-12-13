# Combat Cues — Implementation Plan (monsters & bosses)

Status: **TRACK A SHIPPED 2026-12-09** (sounds: ids 1–10 + Beholder ray,
voice table, death/hatch/contact hooks, boss pain/death with b1 skip,
Beholder ini row, `t_combatcues` suite; pain ids still deferred per §0).
**TRACK B SHIPPED 2026-12-09** (`TelegraphColor` enum + `telegraphColorFor`
picker in `gamesfx.h`; `fxDraw_t.telegraphColor`; `pendingFx_t` glow fields
+ `scheduleTell`; RED/YELLOW tile hints both renderers; V3/ghost pre-fire
YELLOW tells (`MONSTER_TELL_LEAD = 8`); HW additive charge-glow re-blits
for shooters and bosses with ttl-accelerating blink; SW glow shipped
2026-12-10 via the parity plan §3.3 (`EngineSW::addGlowBlit`); `t_combatcues` severity/pipeline tests).
**TRACK V FIRST SLICE SHIPPED 2026-12-10** (pvfx `status/target-mark`
baked into `sfx.png` RED + our hue-rotate YELLOW derivative via
`private_tools/sheet` config pass; telegraph marker loop replaces the
rect placeholder in both renderers, rect kept as pre-bake-sheet fallback;
`FX_TARGET_MARK` id insert shifts the `FX_SFX_*` block →
`ENGINE_VERSION` 0x02010006 + trace golden regen; strikes and the rest
of the slot table remain PLAN backlog).
**Track A boss voices COMPLETE** (checked 2026-12-11: per-boss
`hurt_sound`/`death_sound` ini keys; harpy + beholder picks wired in
`bosses.ini`; creature-pack `weird_*` files renamed `_cr` to resolve the
100-CC0-SFX name clash). What is left is tracked in *Remaining work*
below. Date: 2026-12-09. Spun off
from [additional-feedback-cues-exploration-plan.md](additional-feedback-cues-exploration-plan.md)
(§2d/§2e tell design, §2f sound matrices, Decision Log rulings).
Ledgers that bind this plan: [feedback-cues-skip-notes.md](feedback-cues-skip-notes.md),
[hw-sw-cue-parity-plan.md](hw-sw-cue-parity-plan.md) (§3.3 blend helper).

Three tracks; A and B are independent (either can ship alone), V
supplies art for B:

- **Track A — sounds** (monster deaths, egg hatch, species attacks,
  boss attack/pain/death). No renderer changes.
- **Track B — telegraph colors + glow** (yellow/red severity rule,
  charge-glow on casters). No new sound ids.
- **Track V — vfx supply** (PVFX Foundry CC0 pack → marker art, skill
  strike fx, death poofs). Rides Track B; art/bake phase.

No `ENGINE_VERSION` bump anywhere: nothing here adds, removes, or
retypes a `CActor`/`CMap`/`CLayer` member; `m_pendingFx` is runtime-only
"not saved" (`game.h:281`), `fxDraw_t` is a per-frame view struct
(`gamesfx.h:167`), and all asset/ini/cfg growth is append-only.

---

## 0. Ground truth (verified 2026-12-09)

| Fact | Site |
|------|------|
| Sound uid = `[sounds]` line index + 1 (`m_sound->add(name, i + 1)`) | `runtime.cpp:1555-1563` |
| Enum `SoundFx` starts `SOUND_NONE=0`; last id `SOUND_WEIRD_05`; `SOUND_COUNT` sentinel | `sounds.h:21-62` |
| Parallel name table `_N(SOUND_*)` (used by boss ini `resolveSound`, `bossdata.cpp:654`) | `names.cpp:60-102` |
| Sound files live in `setup/data/sounds/`, path built as `sounds/<file>` | `runtime.cpp:1559` |
| Monster contact hit on player = `addHealth(def.health)` | `game_ai.cpp` handleMonsterV3 (2 sites), handleDrone (1 site) |
| `addHealth` damage lands only when `hp<0 && !S_GOD_MODE_TIMER && S_PLAYER_HURT==HurtNone` | `game.cpp:1152-1171` |
| **Mobs have no HP**: the only mob damage edge is `blastRadius` instant-kill (`deletedMonsters.emplace(id); spawnFx(FX_SFX_EXPLOSION0…)` — silent today) | `game_ai.cpp:920-932` |
| Egg → babydragon swap | `handleEgg`, `game_ai.cpp:966-990` |
| V3/ghost shooter gate (deterministic): `def.bullet && def.rate && ticks % def.rate == 0` → `spawnBullet` | `game_ai.cpp:616-625` |
| Boss bullet cast (`playSound(bd->attack_sound)` already wired) | `handleBossBullet`, `game_ai.cpp:180-218` |
| Boss SKILL_FX cast: `scheduleFx(effectId, player tile, telegraphTtl)` + `playSound(attack_sound)` | `game_ai.cpp:369-380` |
| Boss damage funnel (pain/death hook point): `CBoss::sustainDamage` → `justDied`; callers `game_ai.cpp:277,962` | `boss.cpp:388-403` |
| Telegraph hint render: HW red `SDL_Color{255,0,0,64}` / SW `tintTelegraphTile` ×3/4 blend | `engine_hw.cpp:1189-1201`, `engine_sw.cpp:641-676` |
| `pendingFx_t {effectId,tileX,tileY,ticks}`; expiry always `spawnFx` | `game.h:186-192`, `game.cpp:2060-2072` |
| Telegraph entries emitted for **every** pendingFx in the front pass | `game.cpp:2222-2238` |
| `m_bosses` never erased mid-level (only `clear()` in spawn/reset) → boss-list index is a stable handle | `game.cpp:827,1585` |
| HW boss draw loop (glow host): `EngineHW::drawBossses` iterating `m_game->bosses()` | `engine_hw.cpp:1217-1229` |
| HW actor draw: `gatherActors(...)` sprite loop in `drawViewPortDynamic` | `engine_hw.cpp:921-981` |

**Finding that refines the §2f matrix:** mobs take no incremental
damage — there is no player weapon in the runtime yet, and blast kills
are instant. The **pain (hurt) column has no hook to attach to** and is
deferred to a future combat phase; the hurt ids are *not* registered
now (append-only lets them join later without breakage). Death sounds
fire at the blast kill branch instead.

---

## Track A — sounds

### A1. New ids (append-only; three parallel lists stay aligned)

Append to `SoundFx` (before `SOUND_COUNT`), `kSounds[]` in
`names.cpp`, and the `[sounds]` section of `setup/data/game.cfg` **in
the same order**; copy the ogg into `setup/data/sounds/`.

| # | id | file | source | status |
|---|----|------|--------|--------|
| 1 | `SOUND_INSECT_ATTACK` | `bug_02.ogg` | rubberduck 80-CC0-creature-SFX | maintainer pick |
| 2 | `SOUND_TEDDY_ATTACK` | `eat_04.ogg` | same pack | maintainer pick |
| 3 | `SOUND_OCTOPUS_ATTACK` | `alien_02.ogg` | same pack | maintainer pick |
| 4 | `SOUND_MUSH_ATTACK` | `bug_04.ogg` | same pack | maintainer pick |
| 5 | `SOUND_EGG_HATCH` | `burble_02.ogg` | same pack | **SHIPPED** (ledger: no direct approval) |
| 6 | `SOUND_MON_DIE_SM` | `cute_03.ogg` | same pack | **SHIPPED** (ledger: no direct approval) |
| 7 | `SOUND_MON_DIE_MD` | `mon_die_md.ogg` (← Starninjas `monster.13`, mono) | starninjas | **SHIPPED** (ledger: no direct approval) |
| 8 | `SOUND_MON_DIE_HV` | `bfh1_hit_07.ogg` | bfh1 pack | **SHIPPED** (ledger: no direct approval) |
| 9 | `SOUND_BOSS_HURT` | `boss_hurt.ogg` (← Starninjas `monster.15`; plan had proposed `monster.9`) | local | **SHIPPED**, playtest-approved for Mr. Demon; per-boss `hurt_sound` overrides live |
| 10 | `SOUND_BOSS_DIE` | Breviceps 466830 + `slam_03.ogg` layer | hunt + local | **SHIPPED**, playtest-approved; per-boss `death_sound` overrides live |
| 11 | ~~`SOUND_BOSS_GHOST_MOAN`~~ | — | — | **⚖ withdrawn 2026-12-09: boss b1 stays silent until further notice (maintainer ruling)** |
| 12 | `SOUND_BOSS_HARPY_SCREECH` | local creature pack | local | **SHIPPED 2026-12-10** as `SOUND_SCREAM_02` (approval ledger; online hunt not needed) |
| 13 | `SOUND_BOSS_BEHOLDER_RAY` | kenney `laser1-9` (Digital Audio, CC0) | local | **SHIPPED** as `laser9.ogg`, live in `bosses.ini` |
| 14 | `SOUND_BOSS_ARACHINE_HISS` | local sequel pack `bug_13.ogg` | local | **SHIPPED 2026-12-10** — spectral pick (shortest most noise-like insect hiss: 0.28 s, −21.5 dB, flatness 0.32 @ centroid 6.5 kHz); provisional, ear-test swap append-only; alt `bug_12` (`SOUND_BOSS_ARACHINE_HISS_ALT`) registered unwired |

Proposed-species attack rows (`SOUND_SKELETON_ATTACK` ← `monster_06`,
BABYDRAGON ← `roar_03`, DEICO ← `grunt_02`, LUTIN ← `cute_01`, MANKA ←
`ooh` (barking_01 rejected), YAHOO ← `troll_03`, YIGA ← `scream_02`,
ZOMBIE ← `burble_01`, WHTEWORM ← `burble_02`, ETURTLE ← `grunt_04`)
join this table only after the maintainer confirms each pick. Ghost mob
and boss b1: no ids (ruled silent until further notice 2026-12-09).

### A2. Static tile→sound table (game_ai.cpp)

```cpp
// species voice table (docs/plans/combat-cues-implementation-plan.md A2)
struct monsterVoice_t { uint16_t tileID; int attack; int die; };
static constexpr monsterVoice_t g_monsterVoices[] = {
    {TILES_INSECT1,  SOUND_INSECT_ATTACK,  SOUND_MON_DIE_SM},
    {TILES_TEDDY93,  SOUND_TEDDY_ATTACK,   SOUND_MON_DIE_MD},
    /* …confirmed rows only; missing entry = SOUND_NONE */
};
```

Linear scan (≤16 entries) via `monsterVoiceFor(tileID)`; species with no
entry stay silent, so rows confirm independently. No TileDef change.

### A3. Hooks (4 edits, all in game_ai.cpp / boss.cpp)

1. **Death**: in `blastRadius` mob kill branch (`game_ai.cpp:920-932`),
   before the `spawnFx`, `playSound(voice.die)` (skip when NONE; skip
   `TILES_GHOST`). Barrel/icecube keep their existing sounds. When
   Track V's death-poof bake lands, the voice table grows an `fxID`
   column and the hardcoded `FX_SFX_EXPLOSION0` picks per tier.
2. **Egg hatch**: at the `handleEgg` swap (`game_ai.cpp:976+`),
   `playSound(SOUND_EGG_HATCH)`.
3. **Species attack**: make `addHealth` return `bool` ("damage landed",
   the HurtNone/god-mode/closure gate at `game.cpp:1152-1165` is already
   the single choke point); at the 3 contact sites call
   `if (addHealth(def.health)) playSound(voice.attack);`. Void-callers
   unaffected (bool return is source-compatible everywhere).
4. **Boss pain/death**: inside `CBoss::sustainDamage` (`boss.cpp:388`):
   death → `CGame::getGame()->playSound(SOUND_BOSS_DIE)`; hurt →
   `SOUND_BOSS_HURT` **only on state transition into Hurt** (test
   `m_state != Hurt` before `setState(Hurt)`), so the state machine
   (`boss.cpp:284/317` recovery) rate-limits the ouch — no new fields.
   **b1 (Ghost) exception**: "silent until further notice" covers
   hurt/death too — one guard in the hooks: skip both sounds when the
   boss's identity is b1 (`m_bossData` id/name check, no new member).

### A4. Boss attack audio = pure ini data

`attack_sound` is already resolved (`bossdata.cpp:654`) and played by
both cast paths (`game_ai.cpp:379` SKILL_FX, `game_ai.cpp:210`
bullets). Add `attack_sound SOUND_BOSS_BEHOLDER_RAY` etc. rows to
`setup/data/bosses/bosses.ini` for the confirmed bosses. No code.

---

## Track B — telegraph colors + charge glow

### B1. Severity-colored telegraphs (both renderers)

- New shared enum in `gamesfx.h`:
  `TELEGRAPH_NONE/RED/YELLOW` (uint8_t).
- `fxDraw_t.telegraph: bool` → `telegraphColor: uint8_t`
  (`gamesfx.h:174`); `pendingFx_t` gains `uint8_t glowColor` +
  `int16_t glowCaster = -1` (runtime-only struct, `game.h:186`).
- `scheduleFx` gains defaulted params
  `(effectID, x, y, ticks, color = TELEGRAPH_RED, caster = -1)` —
  existing boss callsites unchanged except the color pick.
- Color pick at the SKILL_FX schedule site (`game_ai.cpp:373`):
  `static constexpr int TELEGRAPH_RED_DAMAGE = 12;`
  `sk.damage >= TELEGRAPH_RED_DAMAGE ? RED : YELLOW` — lightning (16)
  and meteor (24) land red, others yellow (ruling 2026-12-09).
- `getFxToDraw` telegraph emit (`game.cpp:2222-2238`): copy
  `p.glowColor` (default RED when unset).
- The colored **rect placeholder ships first**; Track V's
  `status/target-mark` bake replaces it with marker art behind the same
  enum (renderer keeps the rect path until the fx id exists).
- HW (`engine_hw.cpp:1199`): `SDL_Color{255,255,0,64}` vs
  `{255,0,0,64}` from the enum. SW (`engine_sw.cpp:643`):
  `tintTelegraphTile` gains a color param; yellow keeps R,G and drops B
  by ¼ (mirror the ×3/4 form). `grep bool telegraph` for the two
  aggregate-init sites (`game.cpp:2219`, `:2236`) — positional init
  breaks loudly at compile.

### B2. Tell-only pendingFx (monster pre-fire, YELLOW)

- `scheduleTell(tileX, tileY, ticks, color, caster)` pushes
  `effectId = -1`; `tickFx` spawn becomes
  `if (m_pendingFx[i].effectId >= 0) spawnFx(…)` (erase already runs).
  The existing telegraph emit then pulses the shooter tile for free —
  accepted side effect (yellow sheet under the windup monster).
- V3/ghost windup (`game_ai.cpp:616-625`): before the fire gate, when
  `def.bullet && def.rate > MONSTER_TELL_LEAD &&
  ticks % def.rate == def.rate - MONSTER_TELL_LEAD` →
  `scheduleTell(actor.x(), actor.y(), MONSTER_TELL_LEAD, YELLOW, -1)`.
  `static constexpr int MONSTER_TELL_LEAD = 8;` (24 Hz ticks ≈ ⅓ s).
  Deterministic — recorder-safe. Babydragon launch *sound* stays silent
  (§4 ruling); the visual tell is new scope and ships.

### B3. Caster glow

- Query API on `CGame`:
  `uint8_t glowForPos(int16_t x, int16_t y) const` (monster entries,
  `glowCaster == -1`) and `uint8_t glowForBoss(size_t i) const`
  (entries whose `glowCaster == i`); both scan `m_pendingFx` (≤ a
  handful of entries).
- **HW monsters** (`drawViewPortDynamic` sprite loop, host
  `engine_hw.cpp:978`): after the normal blit, if `glowForPos`, second
  blit of the same texture with `SDL_BLENDMODE_ADD`,
  `SDL_SetTextureColorMod(yellow)`, alpha = `0x40 + 0x40 *
  (((m_ticks / std::max(pendingTtl, 1)) & 1))` — blink; restore blend
  mode after (~8 lines, mirrors the HUD key pattern at
  `engine_hw.cpp:893-906`).
- **HW bosses** (`drawBossses`, `engine_hw.cpp:1217+`): same pass keyed
  by `glowForBoss(i)`; red entries get the accelerating ramp
  (blink period shrinks as ttl→0), yellow flat.
- **Boss bullet casts**: RNG-gated (`game_ai.cpp:356`), so no pre-glow
  is possible — glow starts at cast: `scheduleTell(-1 tile…, 6 ticks,
  YELLOW, bossIdx)` with `effectId = -1` (guard the tile emit when
  `tileX < 0` in `getFxToDraw`). Reads as a muzzle flash.
- **SW**: glow needs the shared per-pixel `blendColor` helper the
  parity plan §3.3 already schedules. Land SW glow with that work;
  until then SW shows the tile telegraph only (it already does — B1/B2
  make it colored). Add a glow-parity row to the parity plan §2.

---

## Assets & licenses

- Copy chosen files from `/home/cfrankb/medias/cc0_sounds/` (80-CC0-
  creature-SFX, bfh1, starninjas, kenney_digital-audio packs) into
  `setup/data/sounds/`.
- Add a pack entry for **80-CC0-creature-SFX** (rubberduck,
  opengameart.org/content/80-cc0-creature-sfx + …-2) to
  `docs/ASSET_LICENSES.md` and `setup/legal/ASSET_LICENSES.md` — one
  line per pack, then per-file rows like the existing `slam_01` entry.
- Harpy screech / Arachine hiss: resolved locally 2026-12-10 (asset
  table rows 12/14) — no online hunt needed. Future hunts: CC0-only
  candidates, log URL + license at pickup (reject CC-BY/NC regardless
  of "free").

## Track V — VFX supply: PVFX Foundry 1.2 (added 2026-12-09, maintainer pointer)

Source: `/home/cfrankb/toolkit/gcc/private_tools/sheet/data/
pvfx-foundry-thirteen-spritesheets/` — 253 effects, 17 families, per
effect `lit|strict × grid|packed` sheets + exact-frame `manifest.json`,
**CC0 asset scope** (LICENSE.txt; repo `arcanite24/pixel-vfx-studio`,
MIT-credited pixelfx toolkit — pixels are CC0), palette `variants`
carry same-frame alternate colors.

Slots in this plan (and one shipped suppression) that map 1:1:

| Cue slot | Today | pvfx effect (`family/effect`) |
|----------|-------|-------------------------------|
| Telegraph target-tile marker (`"no marker art yet"` red rect, `engine_hw.cpp:1191`, `engine_sw.cpp:641`) | placeholder rect | `status/target-mark` (68 px loop, centered pivot); **yellow/red telegraph colors ride the palette-variant mechanism** — the Track B enum picks which tint variant to bake |
| METEOR / LIGHTNING_STRIKE cast fx (the two RED skills) | generic SKILL_FX rows | `fire/meteor-strike`, `lightning/lightning-strike` (also `fire-cast`/`lightning-cast` for the windup overlay on the caster) |
| Caster charge-glow backdrop (Track B3 additive re-blit stays the floor) | re-blit only | optional upgrade: `arcane/arcane-cast` or `arcane/magic-circle` at the caster tile |
| Mob blast-death fx (`FX_SFX_EXPLOSION0` for every species) | one generic | tier map: SM/MD `impacts/death-poof`, HV `impacts/ground-slam` or `crater-impact` |
| `FX_POISON_AURA` (suppressed: "suppress until g_fxSheet_data covers them", `game.cpp` getFxToDraw) | no art | `status/poisoned` (CC0 — the "private assets land separately" note can retire) |
| Egg hatch pop (Track A #5) | silent | `nature/sprout-burst` at the swap |

Integration cost (the one non-free part): the engine's fx tables load
frames from the `sfx.png` obLT metadata chunk / animz tileset
(`gamesfx.h:180-182`), not from pvfx manifests. Ship a bake step (the
maintainer's `private_tools/sheet` tooling is the natural host): select
the handful of effects, flatten `grid` sheets into the runtime fx sheet
tail, emit matching `g_fxData` rows (frame base/count, speed from
manifest `duration_ms`, loop mode → `FX_REPEATABLE`, `impact_ms` → the
skill `telegraphTtl` alignment knob). Per-effect framesets stay
out-of-source until a sheet budget is agreed — start with
`target-mark` + the two skill strikes (Track B's own art need), the
rest is a ranked backlog.

License bookkeeping: one pack entry in `docs/ASSET_LICENSES.md` +
`setup/legal/ASSET_LICENSES.md` (CC0, pvfx.foundry 1.2.0, commit
`11f9960`), then per-used-effect rows.

### Track V first slice — SHIPPED 2026-12-10 (target-mark)

- The pack has **no palette `variants` on `status/target-mark`** (the
  table's "ride the variant mechanism" premise was wrong for this
  effect): the YELLOW row is our hue-rotate derivative,
  `pvfx_gathering/target_mark_yellow.png`, baked alongside the CC0 base
  RED row. Both rows are one ident with layers, so `sfx_private.h`
  carries `FX_TARGET_MARK_{RED,YELLOW}_BASEID/_FRAMES` (16 frames,
  68 px, renderer animates at `m_ticks >> 2` ≈ 60 ms/frame).
- `sheet` slices pvfx grid sheets natively with `:68,68@16` (row-major,
  matches the manifest frame order) — no pre-flatten step needed.
- The marker is renderer-only sprite data (drawn from the Track B
  telegraph draw entries); the inserted `g_fxData` row exists solely to
  keep the table parallel with the generated `Fx` ids and is never
  spawned. Like 0x02010003/4/5, the id shift bumped `ENGINE_VERSION`
  and required `TRACE_REGEN=1` golden rewrites (tile trace verified
  byte-identical across the regen).
- **Strikes deferred**: swapping METEOR/LIGHTNING_STRIKE to pvfx art
  changes frame counts (8→26, 6→18) and canvas scale, so the authored
  `data/fx/METEOR.json` / `LIGHTNING_STRIKE.json` hitbox frame windows
  must be re-authored and the sheet-budget agreed — maintainer eye-test
  gate before that bake.

## Verification (required before "verified")

1. `cmake -B build && cmake --build build` then `ctest --test-dir build`
   (all suites, tracks B and V change shared headers — build everything).
2. New suite `tests/unit/t_combatcues.cpp` (add via `bin/refresh.py` +
   `cmake --build build`), smallest checks that fail if wiring breaks:
   - `[sounds]` cfg line count == `SOUND_COUNT - 1` and `kSounds[]`
     length == `SOUND_COUNT` — the three-list alignment is the only
     thing that can silently shift a uid.
   - `TELEGRAPH_RED_DAMAGE` picker: 24/16 → RED, 10/9/5 → YELLOW.
3. Playtest lap: skeleton blast death = HV thud; egg hatch pop; insect
   chirp on touch (once per i-frame window); meteor lands on a RED tile
   with the boss red-blinking; V3 shooter tile blinks yellow ~⅓ s
   before every shot; ghost stays fully silent.
4. Compliance docs: flip the relevant `docs/compliance/` open items and
   refresh module SHA256 rows **after** tests pass, never before.

## Explicitly out of scope

- Monster pain/hurt ids (no damage source exists yet — see §0 finding).
- Ghost mob and ghost **boss b1** (ruled fully silent until further
  notice 2026-12-09 — attack, hurt and death all exempted).
- babydragon fireball launch sound (skip-notes §4 ruling stands).
- Per-actor sprite color-mod channel (glow uses the additive re-blit,
  not a new renderer surface).
- HUD slot pulse (N5, parked).
- Secret/passage hint cadence (ruling 2026-12-09) — own plan:
  [secret-hint-cadence-plan.md](secret-hint-cadence-plan.md).

## Approval ledger — proposed picks without direct maintainer approval

Maintainer-approved picks are only the four attack sounds (`bug_02`,
`eat_04`, `alien_02`, `bug_04`). Everything else below was
proposed/hunted by us. Reviewed 2026-12-10.

**Update 2026-12-10:** `SOUND_BOSS_HURT`/`SOUND_BOSS_DIE` approved by
playtest for Mr. Demon ("work perfectly"). The per-boss override
mechanism shipped the same day: `hurt_sound`/`death_sound` keys in
`bosses.ini` (parsed like `attack_sound`, `bossdata.cpp`), fields
`bossData_t::hurt_sound/death_sound`; `CBoss::sustainDamage` plays the
per-boss ids, absent key = generic voice, `SOUND_NONE` = mute. Ghost
row now states the silent ruling in data (hard b1 guard kept as
safety net). Mr. Demon row carries the generic ids explicitly as the
baseline + whitelist exercise. Verified by
`t_combatcues::test_boss_sound_defaults`. (`bossData_t` is ini-loaded
data, not serialized state — no `ENGINE_VERSION` touch.)

Proposed picks that shipped anyway (no recorded direct approval —
review candidates; swapping one is ogg + `kSounds[]` line, uid order
untouched):

| id | shipped file | plan status then |
|----|--------------|------------------|
| `SOUND_EGG_HATCH` | `burble_02.ogg` (rubberduck) | "needs pick" (TBD) |
| `SOUND_MON_DIE_SM` | `cute_03.ogg` (rubberduck) | "needs pick" (TBD) |
| `SOUND_MON_DIE_MD` | `mon_die_md.ogg` ← Starninjas `monster.13` | "needs pick" (TBD) |
| `SOUND_MON_DIE_HV` | `bfh1_hit_07.ogg` | "needs pick" (TBD) |
| `SOUND_BOSS_HURT` | `boss_hurt.ogg` ← Starninjas `monster.15` | "proposed" — **file changed in flight**: plan proposed `monster.9`, shipped `monster.15` |
| `SOUND_BOSS_DIE` | Breviceps 466830 + `slam_03` layer | "needs pick" (hunt + local) |
| `SOUND_BOSS_BEHOLDER_RAY` | `laser9.ogg` (kenney) | "proposed"; live in `bosses.ini:111` |

### Harpy (b2) + Beholder (b3) sound picks (2026-12-10 measured; SHIPPED on maintainer go "add missing sounds")

All candidates from **“80 CC0 creature SFX” by rubberduck**,
CC0 1.0, https://opengameart.org/content/80-cc0-creature-sfx (zip
`80-CC0-creature-SFX_0.zip`, staged at
`/home/cfrankb/medias/cc0_sounds/80-CC0-creature-SFX/`). The eight
registered oggs were verified **byte-identical to that upstream zip**
(sha256, 2026-12-10). ⚠ Name-collision trap: the pack also holds its
own `weird_01-05`, but the shipped `SOUND_WEIRD_04/05` (water wade)
are from the *different* **“100 CC0 SFX” by rubberduck**,
https://opengameart.org/content/100-cc0-sfx — so the Beholder-death
primary `SOUND_WEIRD_05` (shipped file, re-encode of the 100-pack
master, decoded-identical) is a 100-pack sound, not a creature-pack
one. Every row is now a pure `bosses.ini` data change
(attack_sound / hurt_sound / death_sound keys).

| slot | primary pick | dur / mean dB | notes |
|------|--------------|---------------|-------|
| Harpy `attack_sound` (today NONE) | `scream_02.ogg` | 0.96 s / −15.8 dB | “80 CC0 creature SFX” rubberduck, OGA `80-cc0-creature-sfx`; iconic screech, **but** drives both the `rate=3` BULLET volley and the LIGHTNING_STRIKE cast — loud+long may fatigue |
| Harpy `attack_sound` alt | `weird_01_cr.ogg` / `weird_03_cr.ogg` | 0.60 s / −23.0 dB · 0.39 s / −24.3 dB | short eerie shrieks, volley-safe |
| Harpy `hurt_sound` (optional flavor) | `monster_07.ogg` | 1.13 s / −15.8 dB | else keep generic `monster.15` |
| Harpy `death_sound` (optional flavor) | `scream_01.ogg` | 0.96 s / −16.0 dB | same scream family as the attack shriek |
| Beholder `hurt_sound` | `alien_03.ogg` | 0.83 s / −20.5 dB | wet alien shriek vs Demon's ouch; alt `monster_01.ogg` (1.00 s / −21.0 dB) |
| Beholder `death_sound` | `weird_05.ogg` (`SOUND_WEIRD_05`, 100-pack) | 0.67 s / −13.2 dB | loud weird death; subtle alt `alien_04.ogg` (0.72 s / −26.0 dB) |

Wired 2026-12-10 (maintainer go "add missing sounds"): `bosses.ini`
Harpy `attack_sound SOUND_SCREAM_02` / `hurt_sound SOUND_MONSTER_07` /
`death_sound SOUND_SCREAM_01`; Beholder `hurt_sound SOUND_ALIEN_03` /
`death_sound SOUND_WEIRD_05`; pinned by
`t_combatcues::test_boss_sound_defaults`. The creature-pack `weird_*`
files ship as `weird_01_cr.ogg` / `weird_03_cr.ogg` (`_cr` suffix
resolves the 100-pack filename clash); `weird_01_cr` / `weird_03_cr` /
`alien_04` / `monster_01` stay registered as unwired alternates.

Beholder `attack_sound` (`laser9.ogg` ray, `rate=10`) stays as shipped.
The online harpy-screech hunt is **superseded** by the wired `scream_02`
pick; note ZapSplat "bird screech" pages are royalty-free **not CC0** —
license recheck required before any future use (per the CC-BY/NC
rejection ruling).

Names registered 2026-12-10 (append-only triplet + oggs in both sound
trees + license rows): `SOUND_SCREAM_01/02`, `SOUND_WEIRD_01_CR/03_CR`
(files suffixed `_cr`, see the Wired note above), `SOUND_ALIEN_03/04`,
`SOUND_MONSTER_01/07`; Beholder death primary reuses existing
`SOUND_WEIRD_05`.

Proposed, not shipped — gated on maintainer confirmation
(`g_monsterVoices` is confirmed-picks-only):

- 10 species attacks (all rubberduck 80-CC0 pack): SKELETON ←
  `monster_06`, BABYDRAGON ← `roar_03`, DEICO ← `grunt_02`, LUTIN ←
  `cute_01`, MANKA ← `ooh` (barking_01 rejected; alts `monster_04` /
  `weird_05`), YAHOO ← `troll_03`, YIGA ← `scream_02`, ZOMBIE ←
  `burble_01`, WHTEWORM ← `burble_02` (same file as shipped
  egg-hatch), ETURTLE ← `grunt_04`
- Arachine (b4) hurt/death: provisionally wired with the harpy files
  2026-12-12 — insect-scuttle-specific alternatives still welcome
- Online CC0 hunt, never found: Arachine scuttle (the harpy screech
  hunt was superseded by `scream_02`)

Not up for approval: ghost mob + boss b1 (ruled silent), mob hurt
column (deferred — no incremental damage), babydragon launch (§4
ledger).

## Remaining work (checked 2026-12-11)

Data-only, gated on maintainer ear — each item is one ini/table row:

1. **10 proposed species attack rows** (Approval Ledger above) —
   `g_monsterVoices` grows one row per confirmed pick.
2. **Arachine (b4) hurt/death voices** — wired provisionally with the
   harpy files `SOUND_MONSTER_07`/`SOUND_SCREAM_01` (maintainer,
   `bosses.ini` 2026-12-12; pinned in `test_boss_sound_defaults`); an
   insect-scuttle-specific swap stays append-only.

Track V bakes — the real remaining work (sheet tooling + frame-window
re-author + eye-test gate each):

3. `fire/meteor-strike` + `lightning/lightning-strike` as the RED
   skills' cast fx (hitbox windows 8→26 / 6→18 frames).
4. Death-poof tier variety (`impacts/death-poof` vs `ground-slam` /
   `crater-impact`); voice table grows an `fxID` column replacing the
   hardcoded `FX_SFX_EXPLOSION0` per tier.
5. `status/poisoned` → unblocks the suppressed `FX_POISON_AURA`.
6. `nature/sprout-burst` egg-hatch pop; optional `arcane/arcane-cast`
   caster backdrop.
7. Adjacent: [telegraph-art-task.md](telegraph-art-task.md) — the two
   `telegraphFx = -1` rows in `bossdata.cpp` (re-evaluate
   `FX_TARGET_MARK` before authoring new art).

Process:

8. Compliance open-item flips + SHA256 checkpoint for the 2026-12-10/11
   work (per-boss `hurt_sound`/`death_sound` keys, harpy/beholder
   wiring, `_cr` rename, candidate id registration) — maintainer
   `gen_compliance` pass; the `2aa4948` checkpoint only covers through
   the Track V target-mark commit.

Once 3–7 ship or are explicitly parked this plan is archive-eligible;
1–2 can live on as a small data-pick checklist. Dead/withdrawn (no
action): beholder ray shipped, harpy hunt superseded, ghost mob + b1
silent, HUD-slot pulse parked, babydragon launch silent, mob hurt
column deferred.

## Requirement addendum — cue split (2026-12-13, maintainer)

Skill hints/cues split by channel, replacing "every pendingFx tints its
tile":

- **Meteor / lightning (RED skills)** keep the red vfx target-tile marker
  (current operation, `FX_TARGET_MARK` red rows).
- **Bullet casts and SPECIAL1 lunges** read as the **boss/monster yellow
  flash, not a yellow tile marker**: `getFxToDraw` now emits tile hints
  for `TELEGRAPH_RED` only (`game.cpp`); the bullet site and the
  SPECIAL1 tell schedule `TELEGRAPH_YELLOW` unconditionally
  (`game_ai.cpp`). Monster V3 pre-fire was already YELLOW → the shooter
  now flashes instead of a yellow sheet under it.
- **Extra yellow emphasis (Stellar-Blade-style hard pulse)**, both
  renderers: gold-white tint (255,236,150), fixed fast 2-tick beat,
  on-phase alpha 0xF0 (vs red 0x80) with the HW on-phase blit doubled;
  SW mirror rides the same envelope (`addGlowBlit`).

Pinned by `t_combatcues::test_tell_pipeline` (yellow emits no marker,
keeps its glow), `t_game_ai` lunge-tell check and
`t_gamemixin_glow_blit` pixel expectations. No serialized-state change;
no `ENGINE_VERSION` touch.

## Open questions — status after ship (checked 2026-12-10)

1. **Still open:** the 10 proposed attack files + Arachine hurt/death
   pick — see *Remaining work* and the Approval Ledger above;
   `g_monsterVoices` (`game_ai.cpp:67-72`) is
   deliberately "confirmed picks only", rows join as picks are confirmed.
2. **Resolved by ship:** hatch `burble_02`, dies `cute_03` /
   `monster.13` / `bfh1_hit_07`, boss die Breviceps 466830 + `slam_03`
   (`sounds.h:65-70`); boss hurt `monster.15` (b1 skip-guarded).
3. **Resolved by ship:** `MONSTER_TELL_LEAD = 8` lives in
   `game_ai.cpp:48` — retune there if taste shifts.
4. **Partially resolved:** `status/target-mark` baked with the sheet pass
   (`FX_TARGET_MARK`, `ENGINE_VERSION` 0x02010006); the
   `fire/meteor-strike` + `lightning/lightning-strike` bake, death-poof
   tier fx, `status/poisoned` aura art and `nature/sprout-burst` remain
   Track V backlog.
