# Boss Skills (`bossSkillDef_t` registry) Specification

Status: **Implemented** (2026-11-21, plan
`docs/plans/archive/fx-boss-skills-plan.md`,
steps 1-6; telegraph art deferred to
[`docs/plans/telegraph-art-task.md`](../plans/telegraph-art-task.md)).
Phases and the four pattern skills shipped 2026-12-14
(`docs/plans/archive/boss-phases-implementation-plan.md`).
`LIGHTNING_STORM` shipped 2026-12-28
(`docs/plans/archive/skill_lightning_storm.md`).

Extract: a named skill is a registry row; a boss declares up to four
`skill NAME rate=N [phase=…]` slots; the Chase-branch cast trigger rolls
each slot against its rate inside the boss's hp-derived phase gate;
`SKILL_FX` strikes damage via authored hitboxes.

## 1. Registry — `g_skillDefs` (`src/bossdata.h`)

Hand-authored `std::vector<bossSkillDef_t>`; rows are looked up by ini token
(`resolveSkill` scan by `name`) and by damaging effect (`skillForFx`, an
fx->skill scan by `effectId`, `nullptr` when no skill owns the fx; **the
first matching row wins** — pattern clones that share a base row's
`effectId` carry no hitboxes, so every landing resolves to the base row's
damage/boxes/freeze: a clone is volume, not weight).

| field | meaning |
|-------|---------|
| `name` | ini token: `BULLET`, `SPECIAL1`, `LIGHTNING_STRIKE`, `METEOR`, `ICE_SPIKE`, `METEOR_SHOWER`, `ICE_STORM`, `LIGHTNING_STORM`, `TELEPORT`, `FIREWALL`, `BERSERK` (uppercase only — the registry match is case-sensitive; maintainer ruling 2026-12-28 renamed the plan's Q1 lowercase `beserk` token) |
| `kind` | `SKILL_BULLET` / `SKILL_SPECIAL1` / `SKILL_FX` / `SKILL_FX_MULTI` / `SKILL_TELEPORT` / `SKILL_FIREWALL` / `SKILL_CHARGE` |
| `effectId` | damaging Fx id (index into `g_fxData`) for the `SKILL_FX`-family kinds; may be shared by several rows (§1 first-match rule) |
| `telegraphFx` / `telegraphTtl` | warning Fx id, `-1` = none; warning lead (ticks) before the strike spawns, `0` = cast is instant |
| `stagger` | extra lead ticks per extra scatter target (`SKILL_FX_MULTI` cast); `0` = all strikes land on the same tick (simultaneous burst — `LIGHTNING_STORM`); default 3 mirrors `MULTI_STAGGER` (plan skill_lightning_storm) |
| `damage` | hp dealt to player per collision registration; `0` = status-only strike (never hurts) |
| `freeze_on_hit` | `true`: a landing hit also runs the freeze mechanic (`CGame::freezePlayer`: `S_FREEZE_TIMER` + `SOUND_FREEZE_SHATTER`), silently — no `EVENT_FREEZE` banner, that is the `ATTR_FREEZE_TRAP` trigger's own dialect (`docs/bugs/resolved/bug_ice_spike.md`); a dodged strike never freezes. `isFrozen()` throttles the repeat while the boxes keep overlapping |
| `telegraphColor` | declared tell severity (`TelegraphColor`); `TELEGRAPH_NONE` = derive from `damage` via `telegraphColorFor()` — a damage-free strike must declare `TELEGRAPH_RED` to keep the tile marker |
| `baseFrame` | fx-sheet frameID of the hitbox run's first frame |
| `hitboxFile` | hitbox JSON filename under `<fxDir>/`; `nullptr` = no file-authored boxes |
| `default_box` | `true`: synthesize one box at load on the fx's **last** frame (`fxDataAt(effectId)` layer `base + count - 1`): bottom rect of the table extents (`w x 8` px, frame-bottom flush, center-anchor-relative), appended to any file boxes |
| `frames` | sparse per-frame boxes (`sprite_hitbox_t`, keys `baseFrame + rawId`, box `x/y` px offsets from the fx center anchor); absent frames never damage |
| `firstHitFrame` / `lastHitFrame` | min/max keys, derived at load |

`BULLET` slots carry their full attack payload per slot (`bulletSpec_t
{ tile, algo, sound, ttl }` inside `bossSkill_t`, plan
skill-bullet-payload); `SPECIAL1` rows stay kind markers whose damage lives
in `bossData_t::damage_special1`. The registry is a static ini/JSON-loaded
table, **not** serialized state: no `ENGINE_VERSION` coupling.

## 2. Boss slots — `bossData_t::skills` (`src/bossdata.h`)

`bossSkill_t { uint8_t skill /* g_skillDefs index */; uint8_t rate;
bulletSpec_t bullet; uint32_t phaseMask; uint8_t chargeSpeed; int16_t
damageOvr; uint16_t cooldown; uint8_t count; }`, filled from repeated ini lines
`skill NAME rate=N [phase=P[,P…]]`
(BULLET additionally `skill BULLET rate=N tile=T [algo=A] [sound=S]
[ttl=T]`; CHARGE additionally `skill BERSERK rate=N [speed=S] [damage=D]
[cooldown=C]` — plan boss_skill_beserk §4: the three charge keys land on
CHARGE slots only, on other kinds they `LOGW` + are ignored; `speed=` 0
clamps to 1, `damage=` clamps to 0..32767 (`-1` sentinel = fall back to
the registry row), `cooldown=` clamps to 0..65535; FX_MULTI additionally
`skill NAME rate=N [count=C]` — plan skill_lightning_storm: `count=`
scales the scatter, lands on FX_MULTI slots only (on other kinds `LOGW` +
ignored), absent/0 = the `MULTI_TARGETS` default) into `skills[0..skillCount)` in file order. Cap 4: a 5th line
`LOGW` + ignored. Unknown token: `LOGE` + entry skipped, counter not
advanced. BULLET validity (maintainer ruling 2026-11-25): `tile=` is
mandatory and non-blank and `rate > 0`, else `LOGE` + entry skipped.
`rate` is the rng gate bound (`rng.range(0, rate) == 0` casts; `rate = 0` =
declared, never fires — `rng.range` degenerates at 0; for BULLET, rate 0 is
rejected at load instead). Bosses without `skill` lines keep
`skillCount = 0` and cast nothing. A boss declaring `BERSERK` may also carry
the optional `run N` / `run @moving` sequence line (`bossData_t::run`):
the Charge state animates it, falling back to `moving` when absent or
zero-length (never the `Hidden` trap while `moving` lives).

### 2a. Phases (boss-phases plan M1/M2)

`phase=N[,N…]` on a skill line sets `phaseMask` bit `N-1` (phases are
1-based); the key is absent = castable in every phase (all bits). Boss-level
thresholds come from one `phase switch at 75%, 50%, 25%` line: percentages
>100 are dropped, at most 3 switches are kept, and the list is **sorted
descending at load** into `bossData_t::phasePct/phaseCount`.

The phase is *derived*, never latched: `CBoss::phase()` counts how many
thresholds the current hp % (`m_hp * 100 / m_initialHp`, integer floor) has
fallen to/below, +1. `m_initialHp` (hp at spawn/save-load, serialized before
the path block) makes the percentage survive heals-of-the-soul and save
round-trips; it was added with `ENGINE_VERSION` 0x02010009 together with the
`pendingFx` and lunge-due save sections. A boss with no thresholds is always
phase 1.

The gate `phaseMask & (1 << (phase()-1))` is applied at exactly three
places: the Chase-branch cast loop (§3), the `BOSS_FLAG_PROXIMITY_ATTACK`
lunge arming (§3 SPECIAL1), and the SPECIAL1 contact-hit rate gate (§4).
Bosses never heal, so a phase never regresses; no state machine, no extra
serialized member beyond `m_initialHp`. `bossSkill_t`/`bossData_t` phase
fields are static ini data — **not** serialized.

## 3. Cast trigger (`CGame::manageBosses`, Chase branch)

Per slot: slots failing the phase gate (§2a) are skipped, then
`rng.range(0, rate) != 0` skips (rng seeded `setTick(ticks)` per
tick; `distance_pursuit` already holds in Chase).

- `SKILL_BULLET` -> `handleBossBullet(boss, slot.bullet)`: the slot's
  `tile/algo/sound/ttl` payload spawns edge-aimed from the boss hitbox.
- `SKILL_SPECIAL1` -> no cast spawn; the slot instead rate-gates the
  contact hit-test (§4) and the lunge. Maintainer ruling 2026-12-16:
  `BOSS_FLAG_PROXIMITY_ATTACK` ≡ `SKILL_SPECIAL1` — the presence of
  **either** activates the attack animation. A declared slot governs: the
  lunge fires on the phase-gated slot's cadence (`rate > 0`; `rate = 0`
  still disables it, flag or not). A flag-only boss has no rate source
  left — the retired `bullet` line's rate died with the payload retire —
  so it arms unconditionally: tell-first, and the tell lead plus the
  Attack-state length self-throttle the cadence. (Supersedes the
  2026-11-25 wording "slot-less flagged bosses never lunge".)
- `SKILL_FX` -> warn-first cast: with `telegraphTtl > 0`,
  `scheduleFx(effectId, player.x(), player.y(), telegraphTtl)` schedules the
  strike against the tile the player stands on; it spawns there
  `telegraphTtl` ticks later in `tickFx` (authored rows: 18 ticks = 3/4 s at
  the 24 Hz clock). Until then both renderers tint the target tile 25% red —
  a placeholder for the missing marker art. `telegraphTtl == 0` = no
  warning, immediate `spawnFx` (legacy behavior). `telegraphFx >= 0`
  additionally spawns the marker fx immediately (same tile, same tick);
  `playSound(attack_sound)` fires with the hint.
- `SKILL_FX_MULTI` -> same warn-first cast, scattered: N tiles at rng
  offsets within +-3 tiles of the player (`MULTI_SPREAD`, `GamePrivate`),
  each lead staggered +`stagger` ticks per target (row knob, default 3 =
  `MULTI_STAGGER`). N = the slot's `count=` override, else `MULTI_TARGETS`
  (5); `LIGHTNING_STORM` declares `stagger` 0 — a simultaneous burst of
  `count` lightning bolts landing on one tick (plan skill_lightning_storm).
  A pattern the player walks out of, not one tile to flee.
- `SKILL_FIREWALL` -> a line of `FIREWALL_TILES` (7) tiles stepping from
  the boss toward the player along the dominant **cardinal** axis
  (`CGame::translate`), one red tell + strike per tile, leads staggered
  +3 ticks; the line stops at the map edge and does not stop at solids.
- `SKILL_TELEPORT` -> no tile strike: the cast pushes a `TELEPORT_TELL`
  (-2) sentinel entry into `pendingFx` (YELLOW caster glow, `tileX = -1`,
  30-tick lead). `tickFx` counts sentinels down but never consumes them;
  the `manageBosses` boss-loop-head sweep fires them (tick-seeded rng) in
  two phases: at tell expiry the destination is rng-picked and locked
  into the entry's `tileX`/`tileY` (`>= 0` from then on) and re-armed for
  a 6-tick (1/4 s) silhouette window, during which both renderers preview
  the boss at the landing tile — its own frame as a glow blit flashing
  red/yellow on a 2-tick beat; at window expiry the boss jumps to the
  locked tile (legal = in-map, `!boss.isSolid` footprint; the player tile
  is excluded only at pick time, so walking into a locked silhouette gets
  you jumped on), with `FX_SMOKE_BOMB` at both ends; no candidate = the
  tell fizzles, a spot gone solid = a silent fizzle. One tell in flight
  per boss; the locked destination rides the saved `pendingFx` entry (a
  locked tile off the restored map rewinds to the tell phase).
- `SKILL_CHARGE` -> two-phase charge (plan boss_skill_beserk §5): the cast
  tick only **arms** — a YELLOW boss tell (`scheduleTell`, lead = the shared
  `ID_MONSTER_TELL_LEAD` knob) + the `attack_sound` roar, record
  `due = tick + lead`. Eligibility (record free, cooldown elapsed, player
  on the boss's tile row or column) gates the rng roll **itself**, so an
  ineligible slot consumes no rng and never shifts the other slots' rolls.
  At `due` (boss still in Chase) the run fires: direction locks to
  `facingTo(player)` at the fire tick (no homing — stepping off the line
  dodges), `speed=`/`damage=`/`cooldown=` resolve from the slot payload,
  `FX_DUST_PUFF` spawns at launch, state -> `Charge`. A per-tick stepper
  (ahead of the walk-cadence gate in `manageBosses`) then strides the boss
  along the locked line at `speed=` ticks per step: contact within
  `distance_attack` deals one `addHealth(-damage)` through the shared
  i-frame gate and ends the run **even against an invulnerable player**
  (never pin an i-framed player to cash in when the window expires);
  an obstacle or the `CHARGE_MAX_STEPS` (24) cap ends it back to Chase.
  A pending tell drops on any state away from Chase (lunge invariant S2);
  leaving Charge mid-run clears only the run record (the cooldown keeps
  running). The record is **runtime-only** — not a save section: a
  mid-charge load restores Charge with an empty record and the next tick
  demotes to Chase (self-heal).
- Pending strikes (`m_pendingFx`) and armed lunges (`m_bossLungeDue`) are
  serialized save sections (ENGINE_VERSION 0x02010009): a strike or lunge
  in flight survives save/load. Load-time sanitize drops entries with
  `ticks <= 0`, clamps `glowCaster` to a live boss, and drops teleport
  sentinels whose caster died or hid.

## 4. Damage

- **Fx collision** (`CGame::tickFx`, extended-fx 1.4 consumer): for each live
  fx with `skillForFx(effectID)`, the current frame (`fxFrameIndex`, front
  layer preferred) is looked up in `frames` (a miss — sparse authoring — is
  the common case); each box at `fx.x + box.x, fx.y + box.y` AABB-tests the
  player's 16px tile rect; overlap deals `addHealth(-damage)`. Repeat
  registrations throttle on the `addHealth` invincibility window (like boss
  contact); no per-instance hit bookkeeping, no `fx_t` growth, no wire change.
  A landed hit on a **frozen** player latches `S_PLAYER_HURT = HurtStart`
  inside `addHealth` itself (the mixin's stage machine is parked while
  `isFrozen()`, so the freeze would otherwise leave the gate open and every
  overlapping hit would land); one freeze instance costs exactly one hit
  **Box authoring is the damage window** (absent lead-in frames = telegraph
  time). Rows with `freeze_on_hit` additionally call `CGame::freezePlayer()`
  on the registering collision — the `ATTR_FREEZE_TRAP` mechanic (`game.cpp`,
  `ICE_SPIKE` row of plan `docs/plans/archive/new_boss_skill_ice_spike.md`),
  shared with the trigger so the trap and the skill cannot drift apart. `ICE_SPIKE`
  declares `damage = 0`: the strike only immobilises, it never hurts. The
  `effectId` link is fx-blind with first-match resolution (§1), so the
  trap's own `FX_ICE_SPIKES` cue
  inherits the row's hitboxes — harmless here (`damage 0`, and the trap has
  already set `S_FREEZE_TIMER`, which the `isFrozen()` gate then respects).
- **SPECIAL1 contact** (`CGame::handleBossHitboxContact(boss, ticks)`): while
  the boss declares a phase-gated (§2a) `SKILL_SPECIAL1` slot, `SPECIAL1`-type
  contact hits land
  only on ticks passing `rng.range(0, rate)` (rng re-seeded `setTick(ticks)`);
  `MAIN`/`ATTACK`/`SPECIAL2` hits and slot-less bosses are untouched.
- **Charge contact** (plan boss_skill_beserk §5.5): a running `SKILL_CHARGE`
  boss within `distance_attack` of the player deals `addHealth(-damage)`
  exactly once per run — `damage` = the slot's `damage=` override, else the
  registry row — through the shared `addHealth` gate (i-frames, shields,
  god mode all apply). The run ends on overlap whether or not the hit
  landed; no fx hitboxes and no per-instance hit bookkeeping.
- **Fire-column burn** (`CGame::burnTile(pos)`, plan M5): fires from `tickFx`
  at the landing tick of **every** `FX_FIRE_COLUMN` strike, keyed on the
  landing fx id, not the caster — METEOR / METEOR_SHOWER / FIREWALL columns
  all burn. It mirrors the `blastRadius` per-actor branches for the single
  tile: barrels are lit (`fuseBarrel`), mob monsters/drones/vamplants/
  monsterv3/ghosts/eggs die (voice + `FX_SFX_EXPLOSION0`, direct erase +
  grid rebuild), icecubes melt, and any boss whose hitbox covers the tile
  takes the base row's `sustainDamage` — unless it declares
  `BOSS_FLAG_FIRE_IMMUNE` (0x00000002, ini `flags`; spares only this burn,
  not `blastRadius`). The player is deliberately excluded: that damage
  rides the fx hitbox pass above (`addHealth` invincibility throttles
  repeats). The scan is one-shot at landing; standing in a live column
  afterwards does nothing (deferred simplification).

## 5. Hitbox data — `data/fx/<NAME>.json`

Same §0b grid schema as boss per-aim JSONs (`readHitboxJson` shared core;
`{ "frame": { cols, width, height }, "hitboxes": [ { x, y, w, h, type } ] }`,
frame derived by `col = x / width`, `rawId = row * cols + col`, `type: 0`
dropped). Fx differences: keyed by plain fx-sheet frameID `baseFrame + rawId`
(single fx sheet, no `SHEET_SPACER`), box coords converted to px relative to
the frame center anchor (`off - frameW/2`), no half-tile quantization.
Damaging boxes are authored `type: 2` (SPECIAL1) — shared vocabulary, not a
shared consumer. The JSON filename is declared per row via
`bossSkillDef_t::hitboxFile` (under `<fxDir>/`); a skill with no hitboxes
declares `nullptr` **and** `default_box = false` — `loadFxSkills` skips it
silently. A declared file that fails to read is a `LOGW` + its boxes are
skipped. Rows declaring neither source keep no boxes and never damage.
`loadFxSkills(fxDir)` runs at startup beside `loadBossData`.

## 6. Compatibility

- The reserved `fxData_t::damage/splashRadius/hitboxes/hitboxCount` fields
  (extended-fx 1.4) stay declared/unused; the consumer above binds the
  registry's `frames`, not the table's.
- Retired 2026-11-25 (maintainer ruling): the `bullet` ini keyword, the
  `bossData_t::bullet*` fields and the legacy fire gate are gone — bullet
  attacks exist only as `skill BULLET` slots. Data trees migrate as
  `bullet T rate=N algo=A sound=S ttl=T` ->
  `skill BULLET rate=N tile=T algo=A sound=S ttl=T`; blank-tile rate lines
  are dropped entirely (proximity cadence comes from the SPECIAL1 slot).

## 7. Tests

`t_bossdata` (`test_bossdata_skill_ini`, `test_bossdata_fxskills`,
`test_bossdata_fx_data`), `t_fx` (`test_fx_align`, `test_fx_skill_hit`),
`t_game_ai` (`testBossSkillCast`).
