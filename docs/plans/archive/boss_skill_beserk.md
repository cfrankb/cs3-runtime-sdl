# boss skill beserk

Status: **PLAN — no code yet** (2026-12-26). Ground truth verified against
`src/` at this date; the engine design below is ready to execute as written.
Open maintainer calls are flagged **Q1–Q3** (§9) and queued in
`docs/plans/README.md` (#34).

## premise

- add new skill `beserk` for bosses to use
- create new boss animation `run`

## animation: run

animation `run` is used to show the boss accelerating and moving faster.

Engine-side this is a new optional boss seq (`run`) beside `moving`/`attack`/
`hurt`/`death`/`idle` (§2). The **art** (frames in the boss sheet + the ini
`run N` line) is a content task — the shipped `data/bosses/bosses.ini`
(private asset repo) has no `run` line today (checked 2026-12-26). Until art
exists the charge falls back to `moving` at the accelerated cadence, which
already reads as "running" (same frames, faster) — the premise's "if
available (default to `moving`)" made this the designed path, not a gap.

## skill definition

example declaration
```
skill beserk rate=99 speed=1 damage=10 phase=2,3 cooldown=333
```

Key mapping against today's parser (verified `src/bossdata.cpp:847-955`):

| example key | status today | plan |
|---|---|---|
| `rate=99` | exists (rng gate, per eligible action tick) | unchanged |
| `speed=1` | **does not exist** | new skill-line key: charge cadence in ticks per half-tile step (1 = every tick); absent → 1 |
| `damage=10` | **does not exist on skill lines** (damage lives on the registry row, `bossSkillDef_t::damage`) | new skill-line key overriding the row value; absent → row (10) |
| `phase=2,3` | exists (cast mask) | unchanged |
| `cooldown=333` | **no cooldown concept exists** (cadence is only `rate` + `phase`) | new skill-line key: ticks between charge activations (333 ≈ 13.9 s at 24 Hz); absent → 0 (rate gate only) |

Token spelling: registry lookup is a **case-sensitive exact match**
(`resolveSkill`, `src/bossdata.cpp:611-619`) and every existing token is
ALL-CAPS (`BULLET`, `ICE_SPIKE`, `TELEPORT`, …). The example's lowercase
`beserk` works only if the registry row is named `beserk` too. **Q1**: keep
the plan's literal `beserk`, or rename to `BERSERK` for convention? Default
until ruled: `beserk` everywhere (row name = ini token, exact).

Three new scalar keys means the `docs/briefs/bosses-ini-key.md` ritual per
key (field → parse → consumer → tests → docs). Skill-line keys parse in the
`kv` if-chain at `bossdata.cpp:884-935` (not the boss-level tokenizer
whitelist at :1196 — that one only gains `run`, §2). Keys on a non-CHARGE
skill line follow the existing bullet-key pattern: `LOGW` + ignored.

## boss control flow

activate only when player is a direct line of attack.
move boss toward player

steps in the esclation

- first give out a cue/vfx/sound 
- give player some time to respond
- switch to `run` animation if available (default to `moving`)
- move boss at new accelerate speed
    - stop when encountering an obstable
    - impact on player causes damage
    - respect IFrames
- cooldown enforced

Mapping onto the engine (§5): "direct line of attack" = player cardinally
aligned (same tile row or column) with the boss, inside the existing chase
leash. "cue/vfx/sound" + "time to respond" = the tell phase (YELLOW boss
flash via `scheduleTell` + the boss's `attack_sound`, lead =
`ID_MONSTER_TELL_LEAD`, the same shared knob the SPECIAL1 lunge uses).
"move toward player" = a **locked** cardinal direction chosen at the fire
edge (`facingTo`) — the line is dodgeable by stepping off it; no homing
(re-homing would make the charge an un-dodgeable grinder and contradict
"give player some time to respond"). Obstacle stop, i-frames and cooldown
are §5.4–§5.6.

## vfx, sound and cues

harmoize with existing hints

- go over existing sfx
- search firsr: `docs/briefs/vfx_sources.md`
- investigate CC0 or paid options
- report on possible choices. build a table

### v1 — ship with zero new assets (recommendation)

Every cue point reuses shipped vocabulary; no sheet pulls, no enum growth.

| cue point | what fires | existing source |
|---|---|---|
| tell (arm edge) | YELLOW tile tint + caster charge-glow | `scheduleTell(x, y, lead, TELEGRAPH_YELLOW, bi)` — the lunge's shipped tell (`src/game_ai.cpp:696-708`, addendum 2026-12-13: boss flash, not a red tile marker) |
| tell (arm edge) | the boss's attack voice (the "roar" cue) | `playSound(bd->attack_sound)` — per-boss ini field, same sound the lunge fires |
| fire edge | ground dust puff at the boss's tile ("push-off") | `FX_DUST_PUFF` (`src/sfx_public.h:19`, frames 91..96, already sheeted from the gigapack) |
| player impact | hp loss + ouch + impact ring | `addHealth(-dmg)` built-ins: `SOUND_OUCHFAST` + `FX_IMPACT_RING` (`src/game.cpp:1475-1484`) |
| obstacle stop / fire whoosh | *(silent in v1)* | add only if playtest says the cue reads weak |

Reaction window = tell lead (`ID_MONSTER_TELL_LEAD`, default 8 ticks ≈ 1/3 s
at 24 Hz, `src/valstore.cpp:58`) — same beat as the lunge tell; the valstore
knob is shared ("one shared constant; split it then" — lunge plan §S2).

### v2 candidates — local first (all zero-download, license-checked on disk)

`docs/briefs/vfx_sources.md` lists the local packs; the two CC0 packs below
already contain purpose-built charge/dash art:

| need | candidate | location | license | notes |
|---|---|---|---|---|
| dash dust trail (per step while running) | pvfx-foundry `smoke/dash-dust` | `private_tools/sheet/data/pvfx-foundry-thirteen-spritesheets/effects/smoke/dash-dust/lit/grid/` | **CC0 1.0** (pack LICENSE) | 13 frames, 68×32 canvas, per-frame manifest |
| dash dust trail (alt) | tiny-pixel-fx-vol1 `dash_dust_mono` (+ ember/frost/venom/arcane variants) | `.../tiny-pixel-fx-vol1/sheets_32px/` | **CC0 1.0** (pack LICENSE) | 8 frames × 32 px, 256×32 strip — feed-hstack ready |
| launch gust | pvfx-foundry `wind/wind-gust` | `.../effects/wind/wind-gust/` | **CC0 1.0** | 13 frames |
| launch boom (alt) | pvfx-foundry `wind/sonic-boom` | `.../effects/wind/sonic-boom/` | **CC0 1.0** | 16 frames |
| impact on stop | existing `FX_IMPACT_RING` | in-engine (`sfx_public.h:20`) | — | free via `addHealth`; no pull |

### v2 candidates — SFX pulls (only if the existing voices fail audition)

| need | candidate | source | license | notes |
|---|---|---|---|---|
| roar / wind-up | Monster Sound Pack Vol 1 (Ogrebane) | <https://opengameart.org/content/monster-sound-pack-volume-1> | **CC0** | growls/grunts/death, made for Summoning Wars; `.wav` (convert) |
| roar / wind-up | 80 CC0 creature SFX | <https://opengameart.org/content/80-cc0-creature-sfx> | **CC0** | 3× roar, 1× howl, 13× monster, 2× scream |
| roar (local, no pull) | `gruup.wav` (`SOUND_GRUUP`), `scream_01/02`, `monster_01/06/07/11` | `data/sounds/` — ids already wired | existing | semantic reuse of mob/harpy voices; audition before wiring |
| dash whoosh (fire edge) | `swosh-09.ogg` (`SOUND_VINE_HISS`) | `data/sounds/` | qubodup, public domain | generic swosh; id semantics are vine-specific — reuse is a naming smell, note in `docs/ASSET_LICENSES.md` if wired |
| dash whoosh (fire edge) | OGA wind whoosh loop | OGA (the `chute_whoosh` source #1 in `docs/plans/feedback-cues-asset-notes.md`) | **CC0** | crop + pitch-bend down |
| obstacle-stop thud | Kenney Impact Sounds | <https://kenney.nl/assets/impact-sounds> | **CC0** | 130 material hits; in-engine alternative: `SOUND_CRUSHER_IMPACT` (sfxmint `rock-break-07`, CC0) — crusher-specific id |
| (gated) anything | SFXMint roars/impacts | <https://sfxmint.com> | CC0 per sound page | free account key (3 dl/day); **provenance flag** (undisclosed stock-library generation) — maintainer call, precedent 2026-12-16 (`rock-break-07`) |

### paid options (only if CC0 is exhausted)

Repo rule (`docs/plans/feedback-cues-asset-notes.md` header): **only CC0
files may enter the repo; CC-BY/OGA-BY allowed only with an attribution line
in `docs/ASSET_LICENSES.md`**; re-verify the license badge on the entry page
before pulling. Paid/raw sheets never enter the public repo — they stay
private-tool-side and only the generated `sfx.png`/`.idx` ship (precedents:
"Side Scroller TD", `dungeon_gathering`, the gigapack — attribution-required,
commercial OK).

| pack | price | license | notes |
|---|---|---|---|
| itch.io "Combat Effects 13 – Hits & Impacts" | $1.99 | royalty-free (pack terms; re-verify) | pixel hits/impacts sheets |
| PixelDuck / Craftpix freebies | free–$$ | varies, often attribution | account required |
| Pixabay "boss roar" | free | Pixabay license (**not CC0**) | per-file verification required |

### fx pipeline note (if v2 pulls art)

Per `feedback-cues-asset-notes.md` §Pipeline: drop the source sheet under
`private_tools/sheet/data/`, append the `sfx.txt` line, run
`build/sheet config/sfx.txt --hdr` **once** (copy-sfx.sh lacks `--hdr`), then
`bin/copy-sfx.sh`; append the new `Fx` id **after** `MAX_FX_ALL` in
`src/gamesfx.h` and the `fxData_t` row in `src/gamesfx.cpp` — never insert
inside the sheet block (id shifts desync serialized `fx_t.effectID` →
`ENGINE_VERSION` bump + trace-golden regen). Feed the tool complete
horizontal sheets, never per-frame `PNG/` trees. Audio processing standard:
mono, 44.1 kHz, trim silence, peak-normalize to `data/sounds` loudness,
`.ogg`.

## implementation plan

### 0. Ground truth (verified 2026-12-26)

- Kinds: `SkillKind` enum `src/bossdata.h:175-190` (BULLET, SPECIAL1, FX,
  FX_MULTI, TELEPORT, FIREWALL); registry `g_skillDefs`
  `src/bossdata.cpp:1328-1428`; slot `bossSkill_t` `src/bossdata.h:245-254`
  (`skill`, `rate`, `bullet`, `phaseMask`). Registry + slots are **static ini
  data, never serialized** (recipe header) → no wire impact.
- Cast loop: `CGame::manageBosses` `src/game_ai.cpp:455-738`; per-slot rng
  gate + phase mask at :554-562, `switch (sk.kind)` at :564 is the only
  per-kind code. Movement gate `ticks % boss.speed()` at :529-530; bosses
  move in half-tile space (`BOSS_GRANULAR_FACTOR = 2`), `CBoss::move`
  `src/boss.cpp:314-335`, `CBoss::canMove` `src/boss.cpp:183-312`.
- Animation: state→seq map `CBoss::getCurrentSeq` `src/boss.cpp:378-403`
  (Chase→`moving`, Attack→`attack`, …); seqs `boss_seq_t {base, lenght}` on
  `bossData_t` (`moving/attack/hurt/death/idle`, `src/bossdata.h:290-294`);
  ini seq lines tokenize at `src/bossdata.cpp:1196-1200` (whitelist) →
  `handleSeq` :1211-1269; `seqFrom` :733-747. **Trap**: `setState`
  `src/boss.cpp:593-600` forces `Hidden` on a zero-length seq.
- Lunge precedent (the tell→due→fire template): `src/game_ai.cpp:663-720`,
  runtime due table `lungeDueFor` `src/game.h:340-346` (serialized since
  boss-phases M2), tell lead knob `ID_MONSTER_TELL_LEAD` (`src/valstore.cpp:58`).
- i-frames: every damage channel funnels through `CGame::addHealth`
  `src/game.cpp:1442-1490` — lands only when `S_PLAYER_HURT == HurtNone`;
  the window counts down every 3 ticks (~9 ticks ≈ 0.375 s,
  `CGameMixin::advancePlayerPhase` `src/gamemixin.cpp:292-322`). Overlap for
  N ticks = at most one landed hit per window, for free.
- `BossState` is serialized as uint8 with `checkBound` against
  `MAX_STATES = Corpse` (`src/boss.cpp:781`, `src/boss.h:48-62`); appending
  an enum value needs **no** `ENGINE_VERSION` bump
  (`docs/briefs/bosses-ini-key.md` step 5, Corpse precedent).
- Shipped ini (`data/bosses/bosses.ini`, private repo symlink) has no
  `run` line and no `beserk` skill (checked 2026-12-26).

### 1. Skill kind — `SKILL_CHARGE`

- Append `SKILL_CHARGE` to `SkillKind` (`src/bossdata.h:175-190`) — static
  table, no wire impact. Naming: the kind describes the mechanic (charge);
  the ini token stays the plan's `beserk` (Q1).
- Registry row in `g_skillDefs` (`src/bossdata.cpp:1328+`), designated-
  initializer style with trailing members spelled out:
  `{.name = "beserk", .kind = SKILL_CHARGE, .damage = 10, ...}` — no
  `effectId`, no `hitboxFile`, no `baseFrame`: charge damage is a direct
  `addHealth` channel (§5.5), not an fx-hitbox one. `telegraphColor` stays
  unused (the cast case hardcodes YELLOW like the lunge does).
- `case SKILL_CHARGE` in the cast-loop switch (`src/game_ai.cpp:564`).

### 2. `run` animation support

Per `docs/briefs/bosses-ini-key.md` steps 1–3:

1. `boss_seq_t run;` member on `bossData_t` (`src/bossdata.h:290-294`),
   commented "static ini data, never serialized" (load-only → no wire
   impact).
2. `run` added to the seq-line tokenizer whitelist
   (`src/bossdata.cpp:1196-1200`) so `run 4` / `run @moving` parse through
   `handleSeq` instead of drawing `Warning: unknown field`.
3. `d.run = seqFrom("run");` beside the siblings (`src/bossdata.cpp:743-747`).
4. `getCurrentSeq()` (`src/boss.cpp:378-403`): new
   `case CBoss::BossState::Charge:` returning the `run` seq **when its
   `lenght > 0`, else `&d->moving`** — the premise's "default to `moving`",
   and it defuses the `setState` zero-length→`Hidden` trap
   (`src/boss.cpp:598-599`) for any boss without `run` art.
5. `animate()` (`src/boss.cpp:405-448`): `Charge` is deliberately **not** in
   the end-of-seq transition list (only Hurt/Attack/Death are) — the run seq
   loops; the charge ends by game logic (§5.4), never by seq end. Verify the
   frame pointer wraps on looped seqs.
6. Art + ini `run N` line: content task (Q2). Absent art is the designed
   fallback, not a blocker.

### 3. New `BossState::Charge`

Append `Charge` **after `Corpse`** in `src/boss.h:48-62` (append-only keeps
old saves loadable; `MAX_STATES` follows the enumerator, `checkBound`
`src/boss.cpp:781` admits it; old binaries reject a Charge-bearing save
gracefully — Corpse precedent). No `ENGINE_VERSION` bump (enum append, not a
member change — `bosses-ini-key.md` step 5). Step 4 of the ritual: grep
every `switch`/predicate consumer of `BossState` and handle `Charge`
(renderers draw via `getCurrentSeq`/`currentFrame`, so they follow
automatically; the state-machine sites are `animate`, `manageBosses`
skips, the lunge block, `handleBossHitboxContact`).

### 4. ini surface — three new skill-line keys

`speed=`, `damage=`, `cooldown=` parsed in the skill-line `kv` if-chain
(`src/bossdata.cpp:884-935`), stored on `bossSkill_t`
(`src/bossdata.h:245-254`) as charge payload (ini-static, never serialized):

```cpp
uint8_t chargeSpeed = 1;  // speed= : ticks per half-tile step; absent/0 → 1
int16_t damageOvr = -1;   // damage= : overrides the registry row; absent → row
uint16_t cooldown = 0;    // cooldown= : ticks between activations; absent → 0
```

- Values through the existing `toU8`/`toInt` helpers (LOGW + default on
  garbage); `chargeSpeed == 0` clamps to 1.
- On a non-CHARGE skill line: `LOGW` + ignored — symmetric with the existing
  bullet-key warning (`bossdata.cpp:911-913`).
- These are per-slot fields on ini-loaded data: no `CActor`/`CMap`/`CLayer`/
  `CBoss` member change → no version bump.

### 5. Runtime — the charge lifecycle

One runtime record per boss, keyed by boss-list index (the `lungeDueFor`
pattern, `src/game.h:340-346`), in `CGame`:

```cpp
struct BossChargeRec {
    uint32_t due = 0;      // tell expiry tick (0 = none pending)
    uint32_t cdUntil = 0;  // cooldown floor tick
    uint8_t phase = 0;     // 0 = idle, 1 = running
    uint8_t dir = 0;       // locked JoyAim cardinal
    uint8_t speed = 1;     // ticks per step (from slot chargeSpeed)
    uint16_t steps = 0;    // steps taken this charge
    int16_t dmg = 0;       // resolved damage (slot override or row)
};
std::vector<BossChargeRec> m_bossCharge; // runtime-only, NOT serialized
```

**Runtime-only, not serialized → no `ENGINE_VERSION` bump, no
`tests/t_game.cpp` mirror.** (`m_bossLungeDue` got serialized with the
boss-phases M2 save section; this deliberately does not follow — a cooldown
that resets on load is acceptable, and the mid-charge-save edge is handled
by the self-heal below.) Test hook accessor next to `bossLungeDue()`
(`src/game.h:241`).

`GamePrivate` constant (`src/game_ai.cpp:43-61`): `CHARGE_MAX_STEPS = 24`
(≈12 tiles ≈ 1 s at speed 1; playtest tuning knob).

#### 5.1 Arm (tell) — cast loop, action ticks, Chase state

In the cast loop (`src/game_ai.cpp:554-562`), for `SKILL_CHARGE` slots,
check eligibility **before** the `rng.range` roll (skip the roll while
ineligible — no rng consumption, mirroring the lunge's `slotArmed`
invariant): rate > 0, phase mask (existing check), `rec.due == 0`,
`rec.phase == 0`, `ticks >= rec.cdUntil`, and **alignment**: player shares
the boss's tile row or column (cardinal "direct line of attack"; compare
tile coordinates via the existing tile/anchor helpers — `tileAlignedPos()`
`src/boss.h:162-165` vs player pos; implementer confirms the accessor).
Range is implicitly bounded by the chase leash (`distance_pursuit` drops the
boss to Patrol) and by `CHARGE_MAX_STEPS` — no new range knob (YAGNI).

On roll pass (arm edge):

```cpp
scheduleTell(bw.x, bw.y, tellLead, TELEGRAPH_YELLOW, static_cast<int>(bi));
rec.due = ticks + tellLead;              // tellLead = getValStore(ID_MONSTER_TELL_LEAD)
playSound(bd->attack_sound);             // the roar IS the cue (escalation step 1)
```

The tell is a snapshot at the boss's arm tile (the lunge behaves the same);
the boss keeps chasing during the lead — that lead **is** the player's
reaction window (escalation step 2).

#### 5.2 Fire (committed) — stepper, every tick

Stepper block placed after the stale lunge-tell drop
(`src/game_ai.cpp:518-524`), **before** `handleBossHitboxContact` (:527) and
before the `ticks % boss.speed()` movement gate (:529-530) — so the charge
runs every tick and is never gated by the boss's walk cadence:

```cpp
BossChargeRec &rec = chargeRecFor(bi);
if (boss.state() == CBoss::BossState::Charge && rec.phase != 1)
    boss.setState(CBoss::BossState::Chase);   // self-heal: loaded mid-charge save
                                              // (m_state is serialized, rec is not)
if (rec.due != 0)
{
    if (boss.state() != CBoss::BossState::Chase)
        rec.due = 0;                          // stale drop (lunge invariant)
    else if (ticks >= rec.due)
    {
        rec.due = 0;
        rec.dir = static_cast<uint8_t>(boss.facingTo(player.pos())); // locked line
        rec.speed = slot.chargeSpeed == 0 ? 1 : slot.chargeSpeed;
        rec.steps = 0;
        rec.dmg = slot.damageOvr >= 0 ? slot.damageOvr
                                      : g_skillDefs[slot.skill].damage;
        rec.cdUntil = ticks + slot.cooldown;  // cooldown starts at fire
        rec.phase = 1;
        boss.setState(CBoss::BossState::Charge); // → run seq, else moving (§2.4)
        spawnFx(FX_DUST_PUFF, bw.x, bw.y);      // launch puff (existing fx)
        continue;
    }
}
if (rec.phase == 1)
{
    if (boss.state() != CBoss::BossState::Charge)
        rec.phase = 0;                        // interrupted (Hurt/Death/Patrol)
    else
    {
        // 5.3 step logic …
        continue;                             // committed: skip chase/cast/lunge
    }
}
```

While `phase == 1` the `continue` also keeps the lunge block and the cast
loop from acting on a committed boss (no cross-skill state fights). Edge:
the Death/Corpse skip (:513-516) runs **before** the stepper — clear the
record there too (one line), or a boss dying mid-charge leaves a stale
`phase == 1`.

#### 5.3 Run step — per tick, own cadence

```cpp
// contact: existing per-boss contact radius knob, same shape as the lunge fire test
if (boss.distance(player) <= bd->distance_attack)
{
    addHealth(-rec.dmg);          // i-frames + ouch + ring for free (§5.5)
    endCharge();                  // ends on overlap whether or not damage landed
    continue;
}
if (ticks % rec.speed != 0)
    continue;                     // not a step tick
if (!boss.canMove(rec.dir))
{ endCharge(); continue; }        // obstacle stop (escalation: "stop when encountering an obstable")
boss.move(rec.dir);               // half-tile step, sets m_aim
if (++rec.steps >= CHARGE_MAX_STEPS)
    endCharge();
```

`endCharge()` = `boss.setState(CBoss::BossState::Chase)` + `rec.phase = 0`
(`dir`/`speed`/`steps` are re-initialized at the next fire; `cdUntil` keeps
running). The charge **ends on overlap even while the player is invulnerable**
— ending only on a landed hit would let the boss pin an i-framed player and
cash in the moment the window expires; overlap-spent is the fair read of
"respect IFrames".

Interrupt rule: any exit from `Charge` state (Hurt, Death, Patrol via the
chase-leash) ends the charge without touching the cooldown (it started at
fire).

#### 5.4 Cooldown

`rec.cdUntil = ticks + slot.cooldown` at fire; the arm gate (§5.1) refuses
while `ticks < rec.cdUntil`. `cooldown = 0` (absent key) = rate gate only.
Per-boss single timer (a second `beserk` slot on the same boss would share
it — acceptable; one beserk slot per boss in practice). Runtime-only: a
save/load resets it (documented trade-off, §5).

#### 5.5 Damage channel

`addHealth(-rec.dmg)` — the single shared gate (`src/game.cpp:1442-1490`):
god-mode and the `S_PLAYER_HURT` i-frame window throttle for free; landed
hits carry `SOUND_OUCHFAST` + `FX_IMPACT_RING`. Call shape matches the
SPECIAL1 contact (`src/game_ai.cpp:409`). No hitbox JSON, no fx collision
registration — the charge is its own damage channel, so
`handleBossHitboxContact`'s SPECIAL1-Attack-state guard (S3) is untouched
and SPECIAL1 boxes cannot fire mid-charge (Charge ≠ Attack).

#### 5.6 Determinism

- rng: the charge arm rolls exactly where an FX-kind roll would; eligibility
  skips happen **before** the roll (no consumption while ineligible), the
  established lunge invariant. No rng calls are added inside the run.
- Trace goldens: engine-only merge changes no rng consumption (no shipped
  boss declares `beserk` yet). When Q2 content lands, goldens regenerate
  (cadence shift), same as any skill-line change.

### 6. Cues (v1)

Exactly the v1 table above: YELLOW tell + `attack_sound` at arm, `FX_DUST_PUFF`
at fire, `addHealth` built-ins at impact. No new `SoundFx` ids, no new `Fx`
ids, no renderer changes — "harmoize with existing hints" literally. v2
pulls only on a playtest verdict (Q3).

### 7. Tests

Per `bosses-ini-key.md` step 6 and the existing harness patterns:

- **`tests/unit/t_bossdata.cpp`** (ini fixture: `tests/out/<dir>` +
  `loadBossData(dir, dir)` + `freeBossData()`, pattern at :561+):
  - `run 4` / `run @moving` lines land `d.run.base/lenght`; absent → zero
    length; unknown-field warning gone for `run`.
  - `skill beserk rate=99 speed=2 damage=7 cooldown=333 phase=2,3` →
    slot fields + phaseMask; `speed=`/`damage=`/`cooldown=` absent →
    defaults (1 / -1 / 0).
  - the three keys on a non-CHARGE skill line → ignored (slot shape
    unchanged); unknown token still `LOGE` + skipped; 4-slot cap intact.
  - token case-sensitivity pin: `BESERK` vs `beserk` resolves per Q1 ruling.
- **`tests/unit/t_boss.cpp`** (manual `bossData_t`, no asset repo):
  - `setState(Charge)` + `run` present → frames come from the run seq;
    `run` zero-length → falls back to `moving` (never `Hidden` while
    `moving` lives); both zero-length → `Hidden` (existing trap, documented).
  - `animate()` loops the Charge seq (no auto-transition); `checkBound`
    admits Charge (`MAX_STATES`).
- **`tests/unit/t_game_ai.cpp`** (copy-`bossData_t` + `setSpeed(1)` cast
  pattern, `testBossSkillCast` :2238-2360; real-data `bossFixture()` :1721):
  1. aligned boss arms (pending tell at the boss tile, `glowColor ==
     TELEGRAPH_YELLOW`, `glowCaster == bi`); non-aligned (off-row/column)
     never arms across N ticks.
  2. tell precedes fire: `Charge` state only at `due`; direction locked to
     `facingTo` at the fire tick.
  3. run steps toward the player at `chargeSpeed`; wall in the path →
     obstacle stop back to `Chase`.
  4. player in the path → exactly one landed hit inside the i-frame window
     (second overlap tick does no damage), charge ends on overlap.
  5. cooldown: re-arm blocked until `cdUntil`; `rate = 0` never arms.
  6. phase gating (`setHP(initialHp()/2)` → phase 2) per the example line.
  7. stale drop: Hurt during the tell clears `due`.
  8. self-heal: `state == Charge` with an empty record demotes to `Chase`.
- Commands: `cmake -B build && cmake --build build`,
  `ctest --test-dir build -R "bossdata|t_boss|fx|game_ai"`, then full
  `ctest --test-dir build`; valgrind pass (AGENTS.md); zero pedantic
  warnings on g++ (plain vector/struct/enumerators — MSVC/mingw/zig/clang
  clean by construction); `python3 itools/gen_compliance.py` **after**
  tests are green (never bump a hash before testing).

### 8. Content, docs, verify

- **Content (Q2)**: which boss declares `skill beserk …` and in which
  phases; whether its sheet carries `run` frames (art task) or ships
  fallback-only. Shipped-ini edits go in **both** trees
  (`setup/data/bosses/bosses.ini` + the `data/` symlink tree, recipe §2/§4);
  `bosses-ini-key.md` step 7: leave the shipped ini untouched unless a boss
  is named.
- **Docs after implementation**: `docs/briefs/boss-skill-recipe.md` §6 gains
  the charge kind (7th pattern) + checklist row;
  `docs/spec/gamespec/boss-skills.md` gains the kind row, cast trigger and
  damage-channel section; compliance module hashes/checkpoints refreshed via
  `gen_compliance.py`; `docs/plans/README.md` #34 status flipped; this file
  moves to `docs/plans/archive/` when fully implemented (AGENTS.md).
- **Playtest verify**: tell flash + roar visible/audible ~8 ticks before the
  charge; dust at launch; `run` (or accelerated `moving`) during; obstacle
  stop; one hit per i-frame window; cooldown gap observable.

### 9. Explicitly skipped (YAGNI) + open questions

Skipped: homing/re-acquire (locked line only); serialized cooldown
(runtime-only + self-heal); new fx art or `SoundFx` ids in v1 (reuse
`FX_DUST_PUFF` + existing voices); per-boss tell-lead knob (shared
`ID_MONSTER_TELL_LEAD`); per-state animation cadence (`speed_anime` stays
boss-level); multi-hit-per-pass charges (one overlap spends the charge);
a dedicated charge-range ini knob (chase leash + `CHARGE_MAX_STEPS` cap);
`run` art pipeline (content task, fallback designed).

**Q1** — token spelling/case: `beserk` (plan literal, default) vs `BERSERK`
(all-caps convention). Case-sensitive exact match either way.
**Q2** — content: which boss, which phases, `run` art yes/no.
**Q3** — v2 asset pull go/no-go: first choice is the **local CC0** pvfx
`dash-dust` (zero download, zero license risk); OGA monster-pack roar only
if the existing voices fail audition.
