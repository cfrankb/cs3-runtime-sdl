# Additional Feedback Cues — Exploration Plan

Status: **EXPLORATION ROUND COMPLETE + SPUN OFF 2026-12-09 — still no
code here; rulings on record (see Decision Log).** Findings:
monster/boss sound matrices (§2b/§2c/§2f), telegraph & glow tell design
(§2d/§2e). **Spin-off exists:
[combat-cues-implementation-plan.md](combat-cues-implementation-plan.md)
(Track A sounds, Track B telegraph/glow) — implementation facts and
open questions now live there, including the finding that mobs take no
incremental damage (pain column deferred).** The §1 Step-0 full matrix
refresh remains open for the non-combat axis (pickups/HUD/level flow).
Date: 2026-12-09. Scope: find the *next* round of feedback cues beyond
the shipped environmental family. This plan only explores and triages;
each approved cluster spins off its own phase plan.

Companions (do not re-litigate what they closed):
[environmental-feedback-cues-plan.md](environmental-feedback-cues-plan.md)
(decisions log), [feedback-cues-skip-notes.md](feedback-cues-skip-notes.md)
(§4 deferrals, §5 unwired ids, §6 playtest lap),
[feedback-cues-asset-notes.md](feedback-cues-asset-notes.md),
[hw-sw-cue-parity-plan.md](hw-sw-cue-parity-plan.md) (open — five SW
gaps, consumes no new assets).

## 1. Step 0 — refresh the silent-events matrix

The parent proposal's matrix is stale (its "none" rows are mostly
shipped). Rebuild it the same way, audited against current code, and
extend it to the monster/combat/pickup/HUD axis the family never
covered:

- `CGame::consume()`, `playTileSound()`, `addHealth()` hurt branch
- `CGame::manageTrigger()`, automators, `handleCrusher()`,
  `handleVamPlant()`, `manageMonsters()`, `manageSpawns()`
- boss attack / hit / death paths in `game_ai.cpp`
- level-end and player-death sequences (`SOUND_EXIT`, `SOUND_DEATH`
  are wired — verify what the player actually sees, not just hears)
- weapon/melee firing paths (barrel blast is the known gold standard)

Deliverable: combat axis DONE same day — species inventory §2c, sound
matrices §2f. Remaining: level-end/player-death/pickup axis of the
parent-proposal-format matrix, same audit method as §N2's corrected
grep rule.

## 2. Known suspected gaps (from preliminary greps, to confirm in Step 0)

| # | Candidate | Evidence today | Notes |
|---|-----------|----------------|-------|
| N1 | Poison drain is fully silent | `addHealth(silent=…)` "poison drains, see `decTimers`"; §6 explicitly expects "no ring for poison drains" | Silent-by-design or oversight? Needs a maintainer ruling before any cue; if cued: faint drip per tick + existing `FX_POISON_AURA` already covers visuals |
| ~~N2~~ | ~~Declared-but-unplayed sound ids~~ | **CLOSED 2026-12-09: all four wired, no gap.** `SOUND_GRUUP` → fruit eat (`isFruit()` branch, `playTileSound()` game.cpp:1796, e.g. `TILES_APPLE`); `SOUND_COIN1` → chest/amulet; `SOUND_GOLD3` → diamond; `SOUND_HIT2` → bullet-hits-monster (`game_ai.cpp:517/525`) | Lesson (third time: `SOUND_SHOOT3`, §4 ledger): a literal `playSound(SOUND_x` grep misses `snd = SOUND_x` assignments and `.sound =` designators. Step 0 must grep bare `SOUND_[A-Z0-9_]+` across `src/*.cpp`, excluding `sounds.h`/`names.cpp`, before calling any id orphaned |
| N3 | Monster attack tells | **CLOSED 2026-12-09 — designed in §2d/§2e:** yellow glow on shooter through windup (rate-lead scheduled), severity red for damage ≥ 12 | implementation rides the phase plan |
| N4 | Boss spawn / boss hit / boss death fanfare | **CLOSED 2026-12-09 — §2b/§2f:** hurt/death hooks verified absent (`sustainDamage`, boss.cpp:388-402); 5-boss matrix with attack-slot data fixes (`attack_sound` ini needs no code) + shared `SOUND_BOSS_HURT/DIE` | rides the phase plan |
| N5 | Pickup → HUD slot confirmation flash | **COMPLICATED (maintainer 2026-12-09): keys have no fixed HUD slots.** `drawKeys()` packs held keys right→left in array order (`engine_hw.cpp:876-915`), so a key's screen cell shifts every time a key is gained or spent — "flash the slot for key X" needs slot addressing (fixed-slot HUD relayout, or keying the flash to the array index during the packed draw loop). Partial coverage already ships: the `indicators[]` `MAX_KEY_STATE` white-flash→fade-in pulses a newly-picked-up key in place | Deferred pending a stable-slot HUD; the generalized "one mechanism, several slots" idea dies with the fixed-slot assumption (weapons/amulets have no slots at all). A2's `drawKeys()` pulse (§4 ledger) inherits this ruling |
| N6 | Milestone cues (last diamond, all secrets) | unexplored | `gamestats` knows totals; a one-shot sting + banner when the *last* diamond of a level is taken is cheap pressure-release |
| N7 | Hazard idle ambiences | chute `FX_WHIRLPOOL`, swamp shimmer, conveyor: event cues exist, idle "this is alive" cue mostly absent | Low priority — idle cues risk noise; explore whether one dim looping motes pass over hazard tiles reads |
| N8 | Player weapon fire audio | melee/unarmed and any non-barrel damage source | Map against `SOUND_SHOOT3` data wiring before touching |

## 2b. Boss & monster hit/death sound candidates (2026-12-09)

Code anchors (verified): boss hurt/death transitions in
`CBoss::sustainDamage` (`boss.cpp:388-402`, `justDied` flag already
returned; callers `game_ai.cpp:277` ice, `:962` barrel splash) — silent
today; monster corpse removal loop (`game_ai.cpp:550`) — silent today;
monster bullet-hit already plays `SOUND_HIT2` (`:517/:525`), so monster
need is a **death** cue plus optional per-species pain growl. Wiring
shape to explore: per-boss `hurt_sound`/`death_sound` ini keys beside
`attack_sound` (`bossdata.cpp:654` `resolveSound` pattern).

Local library `/home/cfrankb/medias/cc0_sounds/` (measured
dur/mean-vol 2026-12-09; starninjas pack already licensed, 11/6 used
for wakes):

| Event | Candidate | dur / mean | Note |
|-------|-----------|-----------|------|
| Monster death (small) | `monster_-_starninjas/monster.12.ogg` | 0.82 s / −22.9 dB | shortest unused growl |
| Monster death (alt) | `monster.13 / monster.14 / monster.16` | ~1 s / −20…−21 dB | variety for species split |
| Boss hurt (pain) | `monster.9.ogg` | 1.24 s / −18.5 dB | loudest+wiliest unused; i-frame-gate like player ring |
| Boss hurt (alt) | `monster.15.ogg` | 0.99 s / −18.0 dB | deepest |
| Boss death (body) | `sfx_breaking_and_falling/bfh1_hit_07.ogg` | 0.46 s / −19.8 dB | already-licensed pack's punchiest hit |
| Boss death (layer 2) | `100-CC0-SFX/slam_03.ogg` | 0.56 s / −17.8 dB | heavy slab tail; `slam_01` owns the lever |
| Generic flesh thud (monster corpse) | `100-CC0-SFX/hit_03 / hit_04` | 0.43–0.45 s / −21.5/−23.8 dB | understated alternative to growls |

Online CC0 finds (register in `docs/ASSET_LICENSES.md` on adoption):

| Source | What | License | Fit |
|--------|------|---------|-----|
| OpenGameArt [“80 CC0 creature SFX”](https://opengameart.org/content/80-cc0-creature-sfx) + [“#2”](https://opengameart.org/content/80-cc0-creture-sfx-2) (rubberduck — same author as our `bfh1`/plop/bell packs) | named `grunt_0x`, `hurt_0x`, `die_0x`, `attack_0x`, `monster_0x` files, 160 total | CC0 | primary hunt: per-species monster death + boss pain, consistent dialect |
| Freesound [Breviceps “Dragon: Several roars, growls and snarls” 479380](https://freesound.org/people/Breviceps/sounds/479380/) and [“Snarl, Roar + Attack” 466830](https://freesound.org/people/Breviceps/sounds/466830) | big-creature roars/growls | CC0 | boss hurt/death vocal layer (split clips; stereo→mono) |
| OpenGameArt [“5 Hit Sounds + Dying”](https://opengameart.org/content/5-hit-sounds-dying) (TinyWorlds) | 5 hits + 1 dying | CC0 | flesh-thud alternates if `hit_0x` reads too weak |
| Freesound [qubodup “Goblin Growl” 442817](https://freesound.org/people/qubodup/sounds/442817/) | single short growl | CC0 | small-monster pain (author already in ledger via swosh-09) |

Rejected on license (CC-BY/NC despite "free" wording — CC0-only rule):
Michael Klier “Large Monster Grunt Hit” (CC-BY 3.0), Robinhood76
monster pack (attribution/NC terms), michelbaradari monster 7z.

## 2c. Monster species inventory — full sound gamut (2026-12-09)

All `TYPE_MONSTER` / `TYPE_MONSTERV3` tiles (`tilesdata.cpp`, hp =
`-health`), audited against `manageMonsters`/`handleEgg`/`handleBarrel`/
`handleIceCube`/`handleBullet` (`game_ai.cpp`):

| Tile | Species | hp | ai / notes | today's sounds |
|------|---------|----|------------|----------------|
| 60 | `TILES_SKELETON` | 20 | ai3 — toughest | wake only |
| 61 | `TILES_BABYDRAGON` | 9 | V3, astar; **fires** `TILES_FIREBALL_SM` rate 16 | wake only; fire launch silent by §4 ruling |
| 62 | `TILES_DEICO` | 4 | ai7 | wake only |
| 66 | `TILES_INSECT1` | 6 | ai1 | wake only |
| 67 | `TILES_LUTIN` | 7 | ai2 | wake only |
| 68 | `TILES_MANKA` | 8 | ai1 | wake only |
| 69 | `TILES_MUSH_IDLE` | 6 | ai11 | wake only |
| 6a | `TILES_OCTOPUS` (cyclops.zip) | 10 | ai2 | wake only |
| 6b | `TILES_OOO` | 9 | ai3 | wake only |
| 6c | `TILES_TEDDY93` | 10 | ai2 | wake only |
| 6e | `TILES_YAHOO` | 6 | ai7 | wake only |
| 6f | `TILES_YIGA` | 6 | ai3 | wake only |
| 73 | `TILES_ZOMBIE` | 9 | V3, AI_PATROL, astar | wake only |

Scope extension 2026-12-09 (maintainer catch): `TILES_GHOST` (70, hp 9)
and the `TYPE_DRONE` pair `TILES_WHTEWORM` (71, hp 5) / `TILES_ETURTLE`
(72, hp 8) are not `TYPE_MONSTER`/`_V3` but ride the same
`isMonsterType()` mob loop (`game.cpp:795-814`) with the same silent
pain/death paths — they join the §2f matrix. `TYPE_VAMPLANT` (6d) is the
third mob family member; already cue-closed (capture hiss+ring).

Gamut coverage per species (identical for all — everything shared is
one-size-fits-all):

| Gamut slot | Today | Where |
|------------|-------|-------|
| idle→wake growl | ✅ `SOUND_MONSTER_WAKE` (egg) / `_WAKE2` (other), F1 | `manageMonsters` idle branch |
| egg hatch (cracked → actor reborn, `handleEgg`) | ❌ silent | `game_ai.cpp:966-989` |
| aggro / first-spotted | ❌ none exists | — |
| melee contact hit on player | ❌ (player's own ouch+ring is the only cue) | `addHealth` |
| ranged launch (baby dragon only) | ❌ silent **by §4 ruling** — closed | `game_ai.cpp:616-624` |
| bullet/projectile impact | ✅ shared `SOUND_HIT2` + explosion fx (fireball, lightning) | `:517/:525` |
| pain growl when hurt (barrel splash / ice / vine lash) | ❌ no per-species pain; only the killer's own sound | `handleBarrel`/`handleIceCube` |
| death (corpse removal) | ❌ silent | `:550` loop |
| special: vamplant capture | ✅ hiss + `FX_VINE_LASH` — closed | `handleVamPlant` |

Lazy proposal (not 13×2 ids): **three size tiers × {pain, death} = 6
append-only ids**, mapped by a static `tileID → (hurt,death)` table in
`game_ai.cpp` (no `TileDef` member change):

- Small (hp ≤ 8: deico, insect1, lutin, manka, mush, yahoo, yiga):
  squeaky — candidates `monster.1/.12`, rubberduck `grunt_0x`/`die_0x`
  (light), TinyWorlds hits.
- Medium (hp 9–10: ooo, zombie, octopus, teddy93): mid growls —
  `monster.13/.14/.16`, rubberduck `hurt_0x`.
- Heavy (hp 20+: skeleton; babydragon shares small/medium pain + big
  death): `monster.9/.15`, Breviceps clips.
- Hatch cue (optional 7th): wet shell crack at the `handleEgg` type-swap
  edge — rubberduck `attack_0x`/egg-crack hunt; the F1 wake growl fires
  on the same event for sleepers, so gate the two.

Pain must be i-frame/rate-gated per monster like the player ring (§1
player-hit row) — barrels splash multiple monsters one tick; cap at one
pain voice per tick globally if voices overlap (listener-ear rule, not
engine rule).

## 2d. Bullet-attack tells — monster & boss (2026-12-09)

**Answer to "flashing colors?": not on the sprite.** A flashing monster
would need a new per-actor colour-mod channel in both renderers (HW has
`ColorMask`/`SDL_SetTextureColorMod` only for the player chain and HUD
keys; SW would need a per-frame blend loop) — worst cost/parity buy in
the whole cue family, and it fights the hw-sw parity plan. Flashing
**colors already exist** where they belong: the telegraph tile pass
(`fxDraw_t.telegraph` → `tintTelegraphTile`, implemented in *both*
`engine_hw.cpp:1189` and `engine_sw.cpp:686-688`).

Existing machinery per shooter:

| Shooter | Today | Tell path |
|---------|-------|-----------|
| Boss skills | data-driven pre-fire tell **already ships**: `sk.telegraphTtl` (18 ticks) → `scheduleFx(effectId, player tile, ttl)` or `sk.telegraphFx` → cast-time `spawnFx` (`game_ai.cpp:373-378`, `bossdata.cpp:1175/1186`) | free — tune effect ids / ttl per skill in `bosses.ini`; only verify bullet-skills actually carry a tell |
| Babydragon (`TILES_BABYDRAGON`), V3 shooters | fully silent; launch is deterministic: `ticks % def.rate == 0` within `def.range` (`game_ai.cpp:616-624`) | rate is *periodic* → pre-tell: when `ticks % def.rate == def.rate - LEAD` call existing `scheduleFx(tellFx, tileInFront, LEAD)` so it expires exactly at the launch tick; LEAD as tiledef data knob (default 0 = off), same shape as boss `telegraphTtl` |

Tiers of tell (pick per maintainer taste, cheapest first):

1. **Launch cue** (not a pre-tell): `spawnFx(FX_SFX_FLAME, muzzle)` at
   the `spawnBullet` site — one line each for babydragon +
   `handleBossBullet`; the bullet sprite itself is already visible, so
   this is garnish, not awareness.
2. **Pre-fire telegraph tile**: existing red-tint telegraph pass pulses
   the muzzle/aim cell for LEAD ticks before launch — flashing color
   achieved with zero new renderer code, both backends for free.
3. **Tell sound**: §2b growl/launch candidates, rate-lead-gated (same
   `ticks % rate` phase); pairs with (2) for off-screen warning.

Boss bullet attacks need **nothing new** unless Step 0 finds a skill
with `telegraphFx=-1 && telegraphTtl==0` while carrying a bullet payload
— that's a `bosses.ini` data fix, not code.

**MAINTAINER RULING 2026-12-09 (supersedes the same-day yellow-for-
monsters note): severity-coded telegraph colors — bullet attack tells
are YELLOW; high-damage attacks like LIGHTNING_STRIKE and METEOR are
RED.** The skill rows already carry the severity number: `bossSkillDef_t
.damage` = 16 (LIGHTNING_STRIKE) / 24 (METEOR), both already pre-scheduled
with `telegraphTtl=18` (`bossdata.cpp:1172-1191`) — the color derives
from damage, nothing new to configure per boss.

Minimal shape (verified against the red-hardcoded sites):

- Color pick at the `scheduleFx` telegraph site: `damage >=
  TELEGRAPH_RED_DAMAGE` → RED else YELLOW; constant starts at 12
  (lightning 16 + meteor 24 land red, babydragon fireball / generic
  bullets land yellow — retune with the §"ponytail damage placeholders"
  pass in `bossdata.cpp:1171`).
- `pendingFx_t` + `fxDraw_t`: `bool telegraph` → `uint8_t
  telegraphColor` (`TELEGRAPH_NONE/RED/YELLOW`). `m_pendingFx` is
  runtime-only, "not saved" (`game.h:281`) and `fxDraw_t` is a
  per-frame view struct — **no serialized-state change, no
  `ENGINE_VERSION` bump**.
- HW `drawFx` (`engine_hw.cpp:1189-1200`): pick
  `SDL_Color{255,255,0,64}` vs the current red from the enum.
- SW `tintTelegraphTile` (`engine_sw.cpp:643`): take the color as a
  param; yellow blend keeps R,G, drops B (mirror the ×3/4 form).
  Parity-plan §3.3 already plans a shared `blendRed` helper — the
  helper gains a color arg at the same time, one implementation.
- Game side: monster pre-tell (§2d tier 2) schedules YELLOW (bullet
  severity by definition); boss SKILL_FX rows color from their
  `.damage`.

Yellow sheet-art alternative (`FX_KEY_GLOW` motes) rejected: that id
already means "key/secret hint" (A2 deny, B2 shimmer) — overloading it
would muddy three cues to save one tint constant.

## 2e. Glow telegraphs — action-game charge glow (ruling 2026-12-09)

Final ruling shape (two channels, one color rule):

| Attack | Target-location tile | Actor glow |
|--------|---------------------|------------|
| Boss heavy (LIGHTNING_STRIKE 16, METEOR 24) | RED pulse on target tile — **ships today** (`scheduleFx` ttl 18 + telegraph pass) | boss glows **red** through the windup |
| Monster/boss projectile launch | (none needed — the bullet is the threat path) | shooter glows **yellow** through the windup |

The actor glow was the thing §2d refused ("flashing colors on sprites")
— now explicitly requested, so it gets the cheapest honest channel
instead of a refusal:

**Plumbing (no serialized state):** the windup already exists as
`pendingFx_t` (runtime-only, `game.h:281`). Add to it: `glowColor` +
caster ref. Give `scheduleFx` a caster parameter; bosses are stable
objects for the level (index into the boss list — never erased
mid-level), monster V3 shooters snapshot `pos` (8-tick windups, wander
within a tile reads fine; stale refs die with the pendingFx entry).
`CActor`/`CBoss` gain **no members** → no `ENGINE_VERSION` bump. Game
exposes `glowFor(index/pos) -> color` alongside `getFxToDraw`.

**HW render (the cheap glow):** second draw pass of the actor's own
texture with `SDL_BLENDMODE_ADD` + `SDL_SetTextureColorMod(color)` and
alpha oscillating on `m_ticks` — classic charge-glow halo, ~6 lines in
the actor draw loop; HUD and non-glowing actors untouched. Pulse
accelerates as the pendingFx ttl approaches 0 (action-game urgency
ramp; heavy skills get the ramp, yellow launches stay flat).

**SW render:** additive/blend loop over the actor frame rect — this is
the same shared helper the hw-sw parity plan §3.3 wants (`blendRed` →
`blendColor(CFrame&, ..., SDL/RGB color, alpha)`); glow is that helper
in ADD direction. Lands together with the parity work, one maths
implementation, and the parity plan §2 gains a glow-parity row.

**Cadence:** glow starts when the tell is scheduled (boss:
`telegraphTtl` head; monster: `rate - LEAD`), ends at cast/launch tick;
never loops across casts (no permanent glowing monsters).

## 2f. Sound matrices — monsters & bosses (2026-12-09)

New ids are the §2c tier set, append-only (G3 rules):
`SOUND_MON_HURT_SM/MD/HV`, `SOUND_MON_DIE_SM/MD/HV`, `SOUND_EGG_HATCH`,
plus boss-shared `SOUND_BOSS_HURT`, `SOUND_BOSS_DIE` and (only where no
existing id fits) per-boss attack ids. ✅ = ships today; ⚖ = closed by
ruling; files = §2b candidates.

### Monster matrix (gamut slots × species; hit-impact shared)

> **2026-12-09 implementation-plan finding:** the pain (hurt) column has
> no hook to attach to — mobs take no incremental damage in today's
> runtime (blast kills are instant), so hurt ids are deferred to a
> future combat phase. The pain cells below list the *intended* tier ids
> for that phase; only death/attack/hatch ship now.

| Species | attack | wake ✅ | pain (hurt) | death | launch | notes |
|---------|--------|---------|-------------|-------|--------|-------|
| SKELETON (20) | prop `monster_06.ogg` (0.83 s / −15.4 dB; alt `troll_02`) | `MONSTER_WAKE2` | `SOUND_MON_HURT_HV` ← `monster.15` | `SOUND_MON_DIE_HV` ← `bfh1_hit_07` + growl layer | — | toughest, gets the heavy slot |
| BABYDRAGON (9, V3) | prop `roar_03.ogg` (0.46 s / −17.5 dB) bite (launch ⚖ silent §4) | `MONSTER_WAKE` (egg) | `SOUND_MON_HURT_MD` ← `monster.13` | `SOUND_MON_DIE_HV` | ⚖ | hatches from egg — `SOUND_EGG_HATCH` at the `handleEgg` swap |
| DEICO (4) | prop `grunt_02.ogg` (0.53 s / −16.6 dB) | `MONSTER_WAKE2` | `SOUND_MON_HURT_SM` ← `monster.1` | `SOUND_MON_DIE_SM` ← rubberduck `die_0x` light / `hit_03` | — | |
| INSECT1 (6) | **`bug_02.ogg`** (rubberduck 80-CC0-creature pack, 0.57 s / −26.5 dB — maintainer pick 2026-12-09) as new `SOUND_INSECT_ATTACK` | `MONSTER_WAKE2` | `SOUND_MON_HURT_SM` | `SOUND_MON_DIE_SM` | — | |
| LUTIN (7) | prop `cute_01.ogg` (0.39 s / −22.4 dB; alt `alien_06`) | `MONSTER_WAKE2` | `SOUND_MON_HURT_SM` | `SOUND_MON_DIE_SM` | — | |
| MANKA (8) | `barking_01.ogg` **rejected 2026-12-09** — re-prop `ooh.ogg` (0.74 s / −19.9 dB) chatter call; alts `monster_04` (1.28 s / −16.2) loud whoop, `weird_05` (0.67 s / −13.2) | `MONSTER_WAKE2` | `SOUND_MON_HURT_SM` | `SOUND_MON_DIE_SM` | — | online fallback: ZapSplat "Monkey loud calling noise in forest 1" (CC0 page, account download) |
| MUSH_IDLE (6) | **`bug_04.ogg`** (0.44 s / −17.9 dB — maintainer pick) as `SOUND_MUSH_ATTACK` | `MONSTER_WAKE2` | `SOUND_MON_HURT_SM` | `SOUND_MON_DIE_SM` | — | |
| OCTOPUS (10) | **`alien_02.ogg`** (rubberduck 80-CC0 pack, 0.78 s / −21.7 dB — maintainer pick) as `SOUND_OCTOPUS_ATTACK` | `MONSTER_WAKE2` | `SOUND_MON_HURT_MD` ← `monster.14` | `SOUND_MON_DIE_MD` ← rubberduck `die_0x` mid | — | |
| OOO (9) | TBD | `MONSTER_WAKE2` | `SOUND_MON_HURT_MD` | `SOUND_MON_DIE_MD` | — | |
| TEDDY93 (10) | **`eat_04.ogg`** (rubberduck 80-CC0 pack, 0.45 s / −24.0 dB — maintainer pick) as `SOUND_TEDDY_ATTACK` | `MONSTER_WAKE2` | `SOUND_MON_HURT_MD` | `SOUND_MON_DIE_MD` | — | |
| YAHOO (6) | prop `troll_03.ogg` (0.42 s / −13.9 dB) the loud little guy | `MONSTER_WAKE2` | `SOUND_MON_HURT_SM` | `SOUND_MON_DIE_SM` | — | |
| YIGA (6) | prop `scream_02.ogg` (0.96 s / −15.8 dB) witch shriek | `MONSTER_WAKE2` | `SOUND_MON_HURT_SM` | `SOUND_MON_DIE_SM` | — | |
| ZOMBIE (9, V3) | prop `burble_01.ogg` (0.99 s / −25.0 dB) wet groan | `MONSTER_WAKE2` | `SOUND_MON_HURT_MD` | `SOUND_MON_DIE_MD` | — | patrol AI, no bullet |
| GHOST (9, `TYPE_GHOST`) | ⚖ | ⚖ | ⚖ **no sound — ruled 2026-12-09** (silence is the scare factor) | ⚖ | ⚖ | fully cue-less by design; moan-pair idea withdrawn |
| WHTEWORM (5, `TYPE_DRONE`) | prop `burble_02.ogg` (0.93 s / −24.5 dB; alt `alien_05` for a smaller squish) | — drones never idle | `SOUND_MON_HURT_SM` | `SOUND_MON_DIE_SM` | — | |
| ETURTLE (8, `TYPE_DRONE`) | prop `grunt_04.ogg` (0.61 s / −18.5 dB) low grunt | — | `SOUND_MON_HURT_MD` | `SOUND_MON_DIE_MD` | — | |

Attack column = lunge/connect on player (today: only the player's own
ouch fires). Laziest fill while TBD: re-gate the species' tier growl
(attack = landing on player, pain = taking damage); distinct per-species
files only where the ear test wants identity — maintainer picks so far:
`bug_02` (INSECT1), `eat_04` (TEDDY93), `alien_02` (OCTOPUS), `bug_04`
(MUSH_IDLE); every remaining row proposes from the same licensed
80-CC0-creature pack, each registered append-only as
`SOUND_<SPECIES>_ATTACK`. Boss b1 (Ghost) ruled **silent until further
notice 2026-12-09** — attack, hurt and death all exempted.

Shared slots (all species, already ship): bullet/projectile impact
`SOUND_HIT2`; barrel death = the blast itself; pain gate §2c (one voice
/tick cap).

### Boss matrix (`setup/data/bosses/bosses.ini`, 5 entries)

| Boss (type) | attack sound | cast tell (§2e) | pain | death |
|-------------|--------------|-----------------|------|-------|
| Mr. Demon (b0, dmg 16) | ✅ `SOUND_DINOSAUR3` (ini) | red glow + tile (heavy, dmg ≥ 12) | `SOUND_BOSS_HURT` ← `monster.9` | `SOUND_BOSS_DIE` ← Breviceps 466830 clip + `slam_03` |
| Ghost (b1, dmg 5) | ⚖ **silent until further notice (ruled 2026-12-09)** — moan suggestion withdrawn | yellow (bullet-severity; visual cues unaffected) | ⚖ exempt | ⚖ exempt |
| Harpy (b2, dmg 5) | ini → new `SOUND_BOSS_HARPY_SCREECH` ← freesound CC0 bird-screech hunt (none local fits) | yellow | shared | shared |
| Beholder (b3, dmg 9/special 20) | ini → new `SOUND_BOSS_BEHOLDER_RAY` ← kenney `laser1-9` (CC0, already in the local library) | **red** specials (dmg 20 ≥ 12) | shared | shared |
| Arachine (b4, dmg 6/special 10) | ini → new `SOUND_BOSS_ARACHINE_HISS` ← insect-scuttle CC0 hunt (freesound tarantula/leggy Foley) | yellow specials (10 < 12) | shared | shared |

Notes:
- Boss **attack audio needs no new code** — `attack_sound` is already an
  ini key resolved by `resolveSound` (`bossdata.cpp:654`); three rows
  (Harpy/Beholder/Arachine) are pure data + asset supply, b1 exempt by
  the silent ruling (ini stays `SOUND_NONE`, a `playSound` no-op).
  Pain/death are the only new code hooks (boss `sustainDamage`,
  `boss.cpp:388-402`), shared 2 ids with a b1 skip-guard.
- Red/yellow split follows the §2d `TELEGRAPH_RED_DAMAGE = 12` line:
  Mr. Demon 16 and Beholder specials 20 glow red; Ghost/Harpy/Arachine
  yellow.
- Shared `SOUND_BOSS_HURT/DIE` per boss is acceptable at 5 bosses;
  split per-boss death ids only if the shared die sounds muddy in
  playtest (§2c tier logic's precedent).

## 3. Engine capabilities to probe (enablers, like G1 was)

- `ISound::setVolume` exists; **no pan/positionality** — off-screen
  event awareness (e.g. a passage opened out of view) has no native
  channel. Probe whether the audio backend can do cheap stereo pan
  before inventing visual substitutes.
- HUD slot animation surface in `drawKeys()` / heart row — **answered
  2026-12-09**: a per-key tick hook exists (the `indicators[]` countdown
  driven by `decKeyIndicators()` from the draw loop), so per-key anim is
  cheap; the blocker is slot identity (§2 N5), not animation.
- `gamestats` access from the render layer for milestone checks (N6) —
  must stay draw-time/read-only, zero serialized state (low-health
  breath is the precedent).
- `sfx.png` remaining room (last census: 77 frames packed at 400×400)
  and whether any N-cluster candidate can reuse an existing sheet entry
  before a new sheet pass is proposed.

Deliverable: one paragraph of findings per probe, in this file.

## 4. Explicitly out of scope (owned elsewhere)

- SW render parity gaps 1–5 — [hw-sw-cue-parity-plan.md](hw-sw-cue-parity-plan.md).
- C1 crusher stroke-end sound + pre-drop lane telegraph — §4/§5 ledger
  (slot registered, candidates ruled wrong; new candidates go there,
  not here).
- Boulder *stop* slam, `drawKeys()` A2-slot pulse alone — §4 ledger
  (N5 subsumes the pulse only if the generalized mechanism ships).
- `SOUND_SHOOT3`/bbdragon silence, `SOUND_BONUS` treasure family —
  closed by ruling.
- Valgrind pass + scripted replay diff + open §6 playtest rows —
  maintenance, not exploration.

## 5. Constraints (carry-over, non-negotiable)

- `SoundFx` ids and `[sounds]` cfg lines: **append-only**, uid =
  index+1. Fx ids append after `MAX_FX_ALL`; any sheet pass bumps
  `ENGINE_VERSION` and regenerates trace goldens.
- No `CActor`/`CMap`/`CLayer` data-structure changes without the
  mirrored version bump (AGENTS.md).
- Cues fire on the 24 Hz tick; keep flashes 2–4 ticks.
- Cues stay out of the save stream and trace goldens.
- New assets: royalty-free only, logged in `docs/ASSET_LICENSES.md`;
  placeholders synth'd per the asset-notes recipes.
- Existing rulings bind new proposals: `FX_SFX_SPARKLE` is reserved
  for passages/secrets; no cue without a maintainer verdict.

## 6. Method and deliverables

1. Step 0 matrix refresh (grep + read pass, this plan's §1 lists).
2. Triage: per candidate a row — trigger site (function), audio today,
   visual today, proposed cue, reuse/new asset, effort S/M, risk.
3. Present the triage table to the maintainer for verdicts (same
   decision-log format as the parent proposal).
4. Approved clusters → spin-off phase plan(s); this file becomes the
   umbrella decision log.

Stop conditions: if Step 0 finds no fully-silent events worth cueing,
close this plan with the refreshed matrix as its artifact — the parity
plan and §4 ledger already hold the real backlog.

## Decision log (2026-12-09)

Spin-off: Track A (sounds) + Track B (telegraph/glow) are now specified
in [combat-cues-implementation-plan.md](combat-cues-implementation-plan.md)
— including the same-plan finding that mobs take no incremental damage
(pain column deferred to a future combat phase).

| Item | Verdict | Notes |
|------|---------|-------|
| N2 sound-id "orphans" | **closed — false alarm** | all four wired via `snd =`/`.sound =`; corrected grep rule recorded in §2 |
| N5 HUD-slot flash | **complicated / parked** | keys have no fixed slots (`drawKeys()` packed layout); pickup fade-in already pulses new keys; A2 §4 pulse inherits |
| Telegraph colors | **ruled** | bullet tells YELLOW; high-damage (LIGHTNING_STRIKE 16, METEOR 24) RED; threshold const 12 (§2d) |
| Telegraph target | **ruled** | heavy skills: red pulse on target tile (ships today) + boss red glow |
| Attack tells | **ruled** | monster/boss projectile launch: yellow glow on shooter through windup; action-game charge-glow style (§2e, runtime-only plumbing, no version bump) |
| Monster sound gamut | **matrix adopted, assets filling in** | §2f; maintainer attack picks: `bug_02` INSECT1, `eat_04` TEDDY93, `alien_02` OCTOPUS, `bug_04` MUSH_IDLE; MANKA `barking_01` rejected (re-prop `ooh`); 10 rows proposed from the same pack; 70+ files measured from `/home/cfrankb/medias/cc0_sounds/`. Implementation-plan finding: **hurt ids deferred** — mobs have no incremental damage, only 3 `SOUND_MON_DIE_*` + `SOUND_EGG_HATCH` ship now |
| Ghost mob | **ruled silent** | fully cue-less by design; moan-pair idea withdrawn |
| Ghost boss b1 | **ruled silent until further notice** | attack/hurt/death all exempted (2026-12-09); visual tells unaffected |
| Secret/passage hint cadence | **ruled** | cues ≤ 1 s from entering view, then random 5–25 s silence, die with the attr — planned in [secret-hint-cadence-plan.md](secret-hint-cadence-plan.md) |
| VFX supply | **pointer recorded** | PVFX Foundry 1.2 (CC0, 253 fx) at `private_tools/sheet/data/pvfx-foundry-thirteen-spritesheets/` → Track V of the combat-cues plan (target-mark, meteor/lightning strikes, death poofs, poison aura art) |
| Monster/boss launch sounds | **unchanged rulings** | babydragon fire launch stays silent (§4 ledger) |
| Open for next round | N1 poison silence, N6 milestones, N7 idle ambiences, N8 weapon fire, Step-0 non-combat matrix | |
