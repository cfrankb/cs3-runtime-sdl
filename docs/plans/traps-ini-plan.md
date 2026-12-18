# Plan — hostiles.ini: irregular hostiles on the half-tile grid (CHostile, minimal)

Status: **PROPOSED** (v11, 2026-12-16 — reopened; scope enlarged
traps → hostiles, type space split by residency, savegame
serialization + monster vitals confirmed, per maintainer
rulings). The filename keeps its traps-ini heritage. Maintainer
rulings this plan encodes:

1. **Do not modify `CBoss`** — no member extraction, no delegates, no
   shared-view refactor. Hostiles are standalone.
2. Hierarchy stays flat: `ISprite → CActor | CBoss | CHostile`
   (`CActor` is the sibling class, not a base — hostiles do not reuse
   `CActor`'s tile-based movement).
3. **No details** in the initial cut (no hp bars, no name
   overlay) — family-wide. v10's "no score / no hp / no
   destructibility" is **amended by v11**: monster-kind has
   health + points (ruling 15); trap/bullet kinds stay
   scoreless and indestructible.
4. **Hostiles initially share ONE sprite sheet** — no
   sheet-generalization work; one new sheet asset.
5. Trap-kind moves parametrically (lateral saws) and **never
   pathfinds** (v4 ruling, unchanged). v8's "no projectile, mechanics
   deferred" is **superseded by v9**: bullet-kind is in scope; the
   *firing* mechanism stays open (§7 Q2).
6. Hostiles do not require `CActor`-style AI — confirmed: `CHostile`
   has no pathfinder, no target, no aggro; `update()` is timer +
   rectangle math (plus greedy chase for monster-kind, §7 Q1).
7. Attr band `0xd8-0xdf` is a good start; more bands get pegged later
   if needed — not this plan's problem.
8. **Ini grammar identical to `bosses.ini`: `[name_of_hostile]`
   sections with a `type 0xd8` key line**, plus a `kind` key (v9).
   v7's `[0xNN]`-as-type fork was rejected; no per-file syntax
   divergence.
9. **Scope (v9, 2026-12-16): a hostile is a bullet, a trap or a
   monster** (`kind` key: `trap` (default) | `bullet` | `monster`).
   One family, one ini, one sheet, one class — the kind selects
   behavior, not machinery.
10. **Sizes (v9, 2026-12-16): all multiples of 8 px.** `TILE_SIZE =
    16` (`src/engine.h:66`), so a half-tile is 8 px and every
    dimension — hitbox, sprite cell, motion step — is an integer
    number of half-tiles. The 8-px grid is native, not a render
    overlay: `m_x/m_y` are half-tile units (`GRANULAR_FACTOR = 2`,
    the convention bosses proved — `BOSS_GRANULAR_FACTOR`,
    `src/boss.h:141`).
11. **Movement (v9, 2026-12-16): half-tile increments.** Every step
    is ±1 on `m_x/m_y` (`CBoss::move`, `src/boss.cpp:314-335`). No
    sub-grid interpolation in logic; `CActor`'s P3 pixel transit
    (`src/actor.h:76-106`) is presentation-only and stays in
    `CActor`'s domain.
12. **Existing machinery untouched (compat).** `CActor` monsters and
    bullets (`m_monsters`, `spawnBullet` `src/game_ai.cpp:142-169`,
    `bulletSpec_t` `src/bossdata.h:233`) and `CBoss` stay as they
    are; hostiles are a parallel family, not a replacement
    (AGENTS.md: never remove compatibility layers).
13. **Type space (v10, 2026-12-16): `type` is `uint16_t`, split by
    residency.** Map-resident hostiles — placed on map cells — take
    typeIDs in the lower `0x80-0xff` range: the map attr byte is
    `uint8_t` (`CMap::getAttr` `src/map.h:88`), so residents must
    fit it, and below `0x80` is passage-attr territory
    (`PASSAGE_ATTR_MIN/MAX` `src/attr.h:20-21`), not hostile space.
    Non-resident hostiles — runtime-only (fired/emitted, §7 Q2) —
    take typeIDs `>= 0x100`: unrepresentable in an attr byte,
    therefore collision-free with every attr consumer by
    construction, and never spawned from the map. The initial
    pinned resident band stays `0xd8-0xdf` (ruling 7); pinning
    further bands within `0x80-0xff` extends resident capacity.
14. **Serialization (v10, 2026-12-16): every hostile on the current
    map is serialized and deserialized with the savegame** — all
    kinds, both residency tiers, in the version-gated record block
    (§3.5); the wire `type` field is `u16` so non-resident types
    round-trip untruncated.
15. **Monster vitals (v11, 2026-12-16): monster-kind hostiles have
    health and points.** `hp` + `score` ini keys (monster-kind
    only; trap/bullet sections still reject both — the per-kind
    table), current hp tracked on the sprite, payout via
    `CGame::addPoints` on death (`src/game.cpp:1521-1530`, auto
    bonus lives; boss-death pattern `src/game_ai.cpp:406-408`).
    Damage surface = the world's two existing damage pathways —
    `burnTile` fire-column (`src/game_ai.cpp:1166`) and
    `blastRadius` blast (`:1270`) — which today reach bosses only;
    monster-kind hostiles join both through their flat hitbox
    rect. Q4 is answered by this ruling.

History: v1 tile premise wrong (tile hazards = `CActor` territory);
v2 rode traps inside `CBoss`; v3/v5 sharing bases — rejected
(maintainer: don't modify CBoss, flat hierarchy); v6 drew on `CActor`
movement conventions — corrected (sibling class, wrong model); v7's
`[0xNN]` section syntax and trap `bullet` line — both rejected; v8
kept the flat minimal trap plan and deferred projectiles.
**v9 (2026-12-16): reopened — scope enlarged traps → hostiles.**
Hostiles are bullets, traps or monsters; varying sizes, all
multiples of 8 px; motion in half-tile increments (rulings 9–11).
The v8 projectile deferral is superseded; the firing mechanism stays
open (Q2). Out of scope, unchanged: attr-step stat traps
`ATTR_TRAP`/`ATTR_FREEZE_TRAP`/`ATTR_POISON_TRAP`
(`src/attr.h:41-43`, `CGame::manageTrigger`).
**v10 (2026-12-16): `type` widened to `uint16_t`; ID space split by
residency — map residents `0x80-0xff` (attr-byte width),
non-residents `>= 0x100` (runtime-only)** (ruling 13); wire record
type field u8 → u16, record 16 → 17 bytes; savegame serialization
of every live hostile confirmed as a hard requirement (ruling 14).
**v11 (2026-12-16): monster-kind vitals ruled — health + points
(ruling 15, Q4 answered):** `hp`/`score` keys (monster-kind only),
`sustainDamage` mirroring `CBoss`, damage through the existing
`burnTile`/`blastRadius` pathways, `addPoints` payout on death;
wire record 17 → 19 bytes (hp u16). Ruling 3 amended: "no
details" (hp bars/names) stays family-wide; trap/bullet stay
scoreless and indestructible.

## 0. Ground (verified 2026-12-16 @ `b6ee0e9`)

- Half-tile conventions to copy (not share) — all from **`CBoss`**,
  nothing from `CActor` (whose movement is full-tile and
  pathfinding-driven, `ACTOR_GRANULAR_FACTOR = 1` `src/actor.h:319`):
  footprint probe `CBoss::canMove` (`src/boss.cpp:183-312`,
  newly-covered-tile scan :285-310), ±1 half-tile step
  `CBoss::move` (`src/boss.cpp:314-335`), map solidity check
  `CBoss::isSolid` is a 3-line `TileDef` lookup
  (`src/boss.cpp:60-73`), 8-px render grid (`GRID_SIZE = 8`,
  "bosses are drawn on a 8x8 grid overlayed on top of the regular
  16x16 grid" — `src/engine_hw.cpp:1322-1324`; twin
  `EngineSW::drawBossses` `src/engine_sw.cpp:1151`; shared
  `Engine::planBossDraw` `src/engine.h:514` is `CBoss`-typed —
  hostiles copy the anchor math, they never touch it, ruling 1).
- `TILE_SIZE = 16` (`src/engine.h:66`) ⇒ half-tile = 8 px: rulings
  10–11 are the boss grid read as a family-wide contract.
- Repeat-hit throttling is free: `addHealth`'s `S_PLAYER_HURT`
  invincibility window (`src/game.cpp:1290-1322`) — the same
  reliance boss contact damage has.
- Pump call site `game.manageBosses(m_ticks)`
  (`src/gamemixin.cpp:424`); `manageBosses` body
  (`src/game_ai.cpp:437`); expired-actor sweep pattern + iterator
  hazard (`src/game.cpp:2314,2337`).
- Spawn attr scan (`CGame::spawnMonsters` `src/game.cpp:836`;
  container clears :838-841; boss branch :876-893), free codes
  `0xd8-0xdf` (`src/attr.h:38`). The map attr byte is `uint8_t`
  (`CMap::getAttr` `src/map.h:88`) — the structural reason the
  resident tier caps at `0xff`; its upper half is shared with other
  consumers (IDLE `0xe0-0xe9`, legacy traps `0xea-0xec`, MSG
  `0xf0-0xff` — `src/attr.h:39-46`), so the spawn gate stays
  band-pinned, never a `0x80-0xff` catch-all.
- `ISprite::type()` is a legacy `uint8_t` surface
  (`src/isprite.h:33`) with zero polymorphic call sites (every
  `.type()` consumer in `src/` is `CActor`- or `CMenuItem`-typed;
  `CBoss::type()` is only called on the concrete `CBoss`) —
  hostiles live in their own vector, so `CHostile` satisfies the
  override nominally; the authoritative type is `m_data->type` (§2).
- Greedy chase precedent (monster-kind, no `CPath`): the boss
  fallback movement in `handleBossPath` (`src/game_ai.cpp:199-228`).
- Damage + payout precedents (ruling 15): the world's damage
  pathways are `burnTile` (`src/game_ai.cpp:1166-1214`; fire
  damage from `skillForFx(FX_FIRE_COLUMN)`; boss loop :1200-1213)
  and `blastRadius` (`:1270-1379`; per-boss max damage across
  `blastPositions` :1362-1378) — CActor mobs die one-shot from
  both (:1191-1197, :1330-1352). Boss hp surface:
  `CBoss::sustainDamage` (`src/boss.cpp:626-643` — death gate,
  clamp, justDied), wire hp u16 + `checkBound`
  (`src/boss.cpp:774-777`), ini `hp`/`score` keys
  (`src/bossdata.h:261,263`); boss `maxHp()` skill-scales the ini
  hp (`src/boss.cpp:605`) — boss-only, hostile hp stays the ini
  value verbatim. Payout: `justDied → addPoints(data()->score)`
  (`src/game_ai.cpp:406-408`); `addPoints` auto bonus lives
  (`src/game.cpp:1521-1530`).
- Save: `CGame::read/write` version-gated per-class records (boss
  record read `src/game.cpp:1731-1745` with `countWithinBudget` +
  `MIN_BOSS_RECORD` :88, write :1923+; wire fields + bound checks
  `CBoss::read` `src/boss.cpp:704-812`); `ENGINE_VERSION =
  0x0201000b` (`src/game.cpp:82`) + mirrored `EXPECTED_VERSION`
  (`tests/t_game.cpp:52`) — new container ⇒ both bump together
  (AGENTS.md).
- Ini loader precedent: `src/bossdata.cpp` INI helpers (`:407+`,
  "mirror parse.py tokeniser"); its duplicate *section-name* warning
  (`:1044`) is exactly the check `hostiledata.cpp` gets right the
  first time.
- Boot precedent: `loadBossData` (`src/engine_hw.cpp:240`).
- Tests register explicitly (`add_test_suite`,
  `tests/CMakeLists.txt`); CI runs plain `ctest`
  (`.github/workflows/linux-tests.yml:47`) ⇒ a registered suite is
  wired automatically. `src/` CMake is autogenerated — run
  `python bin/refresh.py` after adding sources (AGENTS.md).

## 1. hostiles.ini

**Grammar identical to `bosses.ini` (decision 8):** `[name_of_hostile]`
sections, `type 0xd8` key line (1–4 hex digits — residents
`0x80-0xff`, non-residents `>= 0x100`, ruling 13), `name value
key=value` tokens, `#` comments. Labels are comments-only
(hostiles have no runtime name — decision 3); they exist for
authors and for LOGE messages. Type
uniqueness is enforced on the **`type` key**, not the section name
(the boss loader's duplicate-*section-name* warning at
`src/bossdata.cpp:1044` is the gap this loader closes). Cross-file
type collisions with bosses are structurally impossible (disjoint
bands, separate tables).

**ID space (ruling 13):** `type < 0x80` is not hostile space
(passage-attr territory). `0x80-0xff` = **map-resident**: the ID
must fall in a pinned hostile attr band (initially `0xd8-0xdf`,
ruling 7) so the spawn scan can claim it from the `uint8_t` map
attr. `>= 0x100` = **non-resident**: runtime-only (fired/emitted
bullets, §7 Q2) — unrepresentable in an attr byte, hence
collision-free with every attr consumer by construction, and never
spawned from the map.

Live file: `<prefix>/hostiles/hostiles.ini`. Doc sample
`docs/spec/hostiles/hostiles.ini`. No `sheet` key (single shared
hostile sheet, §4). No `show_details`, `is_goal`, `distance`,
`path`, `skill`, `bullet`; `hp`/`score` exist but monster-kind
only (ruling 15) — trap/bullet sections still reject them.

**Kinds (ruling 9):** `kind trap` (default when absent) | `kind
bullet` | `kind monster`. Per-kind key table; a key foreign to the
section's kind is rejected like a boss-only key (LOGE + row
dropped):

| key | trap | bullet | monster |
|---|---|---|---|
| `type` | required u16 — resident: pinned band `0xd8-0xdf`; non-resident: `>= 0x100` | same | same |
| `kind` | optional, default `trap` | optional | optional |
| `speed_anime` | ✓ | ✓ | ✓ |
| `damage` / `damage attack=N` | ✓ (attack = Strike) | ✓ | ✓ |
| `hitbox x, y, w, h` | ✓ half-tile units | ✓ | ✓ |
| `aims` | ✓ | ✓ | ✓ |
| `idle N` | ✓ | ✓ | ✓ |
| `attack N` | ✓ (Strike seq) | — | — |
| `trigger` | ✓ (`proximity=` / `cycle=`) | — | — |
| `motion` | ✓ (`axis=h/v range= speed=`) | — | — |
| `speed N` | — (saw speed lives in `motion`) | ✓ ticks per half-tile step | ✓ same |
| `ttl N` | — | ✓ ticks before despawn (default 64) | — |
| `aim` | — | ✓ departure dir (default `up`) | — |
| `hp N` | — | — | ✓ max hp, default 1 (ini value verbatim — no skill scaling) |
| `score N` | — | — | ✓ points awarded on death, default 0 |

All geometry is integer half-tiles ⇒ multiples of 8 px (ruling 10);
sprite cells follow the same authoring rule (§4).

```ini
# hostiles.ini — boss-grammar ini; types in the hostile band 0xd8-0xdf

[spike_pit]
type            0xd8
kind            trap
speed_anime     2
damage          8 attack=24          # contact damage on Idle / Strike
hitbox          0, 4, 4, 4           # half-tile units (boss convention)
trigger         proximity=5
aims            1
idle            6                    # frame count; sheet base derived at load
attack          10

[buzz_saw]
type            0xd9
kind            trap
speed_anime     1
damage          24 attack=24
hitbox          1, 2, 2, 2
motion          axis=h range=8 speed=2
aims            1
idle            8                    # the spin IS the idle seq

[pop_up_spikes]
type            0xda
kind            trap
speed_anime     2
damage          0 attack=28          # harmless while retracted
hitbox          0, 2, 4, 2
trigger         cycle=30             # periodic lunge: Strike = spikes out
aims            1
idle            2
attack          4

[dart]
type            0xdb
kind            bullet
speed           1                    # ticks per half-tile step
ttl             48                   # despawns mid-flight
damage          16
hitbox          0, 0, 1, 1           # 8x8 px
aim             right                # map-authored departure dir
aims            4                    # one idle frame set per direction
idle            1

[spark]
type            0x100                # non-resident: runtime-only, can
                                     # never be map-placed (ruling 13);
                                     # no firing source yet — Q2
kind            bullet
speed           2
ttl             24
damage          8
hitbox          0, 0, 1, 1
aims            4
idle            1

[grunt]
type            0xdc
kind            monster
speed           4                    # ticks per greedy chase step
damage          16
hp              24                   # ruling 15: hp pool (fire/blast)
score           50                   # addPoints payout on death
hitbox          0, 0, 2, 2           # 16x16 px footprint
aims            2
idle            4
```

Loader (`src/hostiledata.{h,cpp}`, ~220 lines; forked tokeniser, not
the boss `Loader`):

```cpp
struct hostileData_t
{
    const char *name;               // section label, LOGE messages only
    uint16_t type;                  // ruling 13: resident 0x80-0xff / non-resident >= 0x100
    uint8_t kind;                   // KIND_TRAP | KIND_BULLET | KIND_MONSTER
    int speed_anime;
    int damage, damage_attack;
    int hp, score;                  // monster-only (ruling 15); defaults 1 / 0
    hitbox_t hitbox;                // reuse existing struct; half-tile units
    int speed;                      // bullet/monster: ticks per half-tile step
    int16_t ttl;                    // bullet: despawn ticks
    JoyAim aim;                     // bullet: map-authored departure dir
    uint8_t trigger;                // trap: NONE | PROXIMITY | CYCLE | STEP
    uint8_t trigger_param;          // radius / period ticks
    uint8_t motion_axis;            // trap: NONE | H | V
    int16_t motion_range; uint8_t motion_speed;
    int aims;
    boss_seq_t idle, attack;      // reuse existing struct; base = cumulative frame offset
};
extern std::vector<hostileData_t> g_hostileData;
const hostileData_t *getHostileData(uint16_t type);
int loadHostileData(const std::string &iniPath);   // missing file: LOGW, 0
void freeHostileData();
```

Validation: `type` required, parsed as `uint16_t` (1–4 hex digits),
tier-checked (ruling 13): `< 0x80` → LOGE + dropped (passage-attr
territory); `0x80-0xff` → resident, must fall in a pinned hostile
band (`ATTR_HOSTILE_MIN..MAX`, new `#define`s `0xd8`/`0xdf`,
avoiding legacy `ATTR_TRAP 0xeb`) else LOGE + dropped (those codes
belong to other consumers); `>= 0x100` → non-resident, accepted
as-is. **duplicate `type` across sections →
LOGE naming both sections + lines, later row dropped**
(maintainer-requested detection; a first-match lookup must never
silently shadow a second declaration); `kind` ∈ {trap, bullet,
monster} (unknown → LOGE + drop); the per-kind key table above
enforced (foreign keys — `hp`/`score` on a trap/bullet section,
`bullet` anywhere, ... → LOGE + row dropped); `motion` + `trigger`
mutex (trap); `hitbox` w/h ≥ 1 half-tile, positions/dimensions
bounds-checked like the boss loader's sanity caps, `hp` ≥ 1,
`score` ≥ 0; missing file = LOGW + empty table, success.

## 2. `CHostile : public ISprite` (`src/hostile.{h,cpp}`, ~180 lines)

`ISprite` is the abstract interface (`src/isprite.h:27`); `CActor`
and `CBoss` are its existing concrete implementors; `CHostile` is a
third peer implementing the same pure-virtual surface with its own
half-tile members. One class, three kinds — the kind lives in
`m_data->kind`, is never serialized, and is re-derived on load.

```cpp
class CHostile : public ISprite
{
public:
    enum HostileState : uint8_t { Idle, Strike, Done, MAX_STATES = Done };
    CHostile() = default;
    CHostile(int16_t x, int16_t y, const hostileData_t *data);
    // ISprite: full override set. x/y/pos/setAim/getAim from own
    // members; type() returns static_cast<uint8_t>(m_data->type) —
    // the legacy u8 surface (src/isprite.h:33) satisfied nominally:
    // zero polymorphic callers reach hostiles (§0) and the
    // authoritative type is m_data->type (u16); widening ISprite
    // would touch the CActor/CBoss overrides (rulings 1, 12).
    // getGranularFactor() = 2; isBoss() -> false;
    // getTTL(): bullet -> m_ttl, else NoTTL; distance() = CBoss
    // formula (4 lines). canMove/move: own half-tile step + map-solid
    // check copied from the CBoss::isSolid pattern (ground TileDef
    // lookup only — no actor occupancy, §7 Q3); the canMove probe is
    // the CBoss newly-covered-tile pattern (src/boss.cpp:285-310)
    // with footprint = hitbox.
    void update(const uint32_t ticks, const CActor &player);
    bool isDone() const { return m_state == Done; }
    bool sustainDamage(int lostHP);  // monster-only (ruling 15): mirrors
    // CBoss::sustainDamage (src/boss.cpp:626-643) — Done gate (a dead
    // hostile is immune, no second payout), clamp at 0, true on death;
    // trap/bullet: always false. The caller pays addPoints on true.
    bool read(IFile &); bool write(IFile &);
    const hostileData_t *data() const { return m_data; }
    int currentFrame() const;   // idle/attack seq base + aim*len + ptr
private:
    const hostileData_t *m_data = nullptr;
    int16_t m_x = 0, m_y = 0;   // half-tile units (ruling 10)
    uint8_t m_aim = 0;
    int m_framePtr = 0;
    HostileState m_state = Idle;
    int8_t m_dir = 1;           // sweep direction (trap motion)
    int16_t m_steps = 0;        // half-tiles traveled this sweep (trap)
    uint16_t m_cool = 0;        // cycle countdown (trap)
    int16_t m_ttl = 0;          // bullet remaining ticks (NoTTL = -1)
    int16_t m_hp = 0;           // monster current hp (ruling 15; wire u16)
};
```

The ctor seeds `m_hp = m_data->hp` for monster-kind — the ini
value verbatim (the boss's skill-scaled `maxHp()`,
`src/boss.cpp:605`, is boss-only); trap/bullet keep 0.

`update()` per tick (~60 lines total, no AI member, no pathfinder,
no CPath):

- **all kinds — animate** on `speed_anime` divisor; `Strike` seq
  wraps → `Idle` and reload `m_cool`; `Idle` seq loops.
- **all kinds — contact**: rect-overlap of `m_data->hitbox` (at
  `m_x/m_y`, half-tile units, same anchor convention) against the
  player's tile → `addHealth(-(Strike ? damage_attack : damage))`;
  repeat hits throttled by `S_PLAYER_HURT`. 0-damage hostiles
  inert. Damage fires from the rect only — no per-frame JSON boxes
  yet (§7).
- **trap**: as v8 — motion sweep (every `motion_speed` ticks, aim =
  `m_dir` along axis, `canMove`/`move` or flip, flip at
  `motion_range`); `PROXIMITY`: `distance(player) <= trigger_param`
  → `Strike` (lunge-style quadrant math); `CYCLE`: `m_cool` expiry
  → `Strike` (periodic lunge, e.g. pop-up spikes); `STEP` deferred.
- **bullet**: every `speed` ticks, step 1 half-tile along `m_aim`
  (`canMove`/`move`); wall block or `m_ttl` expiry → `Done`
  (despawn; `manageHostiles` swap-erases `Done` rows each pump —
  expired-sentinel pattern, iterator hazard `src/game.cpp:2337`).
  No trigger, no motion keys.
- **monster**: every `speed` ticks, greedy axis-chase — dominant
  tile-space axis first (`m_x/2` vs `player.x()`), other axis on
  block, stay when both blocked (`handleBossPath` fallback pattern,
  `src/game_ai.cpp:199-228`, minus the lunge guard: a hostile
  parked on the player is dealing contact damage, which is the
  point). `Done` fires only on death — hp exhaustion via
  `sustainDamage` (ruling 15, §3 item 6) — never from the chase.
  The brain is open question Q1.

## 3. CGame integration (the only edits to existing files)

1. **Boot** (`src/engine_hw.cpp:240` area): `loadHostileData(prefix
   + "hostiles/hostiles.ini")` after `loadBossData`.
2. **Spawn** `CGame::spawnMonsters` (`src/game.cpp:862+` attr
   scan): new `RANGE(attr, ATTR_HOSTILE_MIN, ATTR_HOSTILE_MAX)`
   branch → `getHostileData(attr)` (the `uint8_t` attr widens into
   the u16 type space as-is — residents only; non-resident types
   `>= 0x100` never appear in an attr, ruling 13) →
   `m_hostiles.emplace_back(pos.x * 2, pos.y * 2, data)` (map cell
   → half-tile origin, boss-branch pattern `src/game.cpp:881-884`);
   the gate stays band-pinned — never a `0x80-0xff` catch-all:
   IDLE/legacy-trap/MSG attrs share the upper half (§0).
   unknown type → LOGW + ignored; attr consumed (cell stripped to
   ground, boss-branch pattern); `m_hostiles.clear()` beside the
   others (`src/game.cpp:838-841`). Member
   `std::vector<CHostile> m_hostiles` + `hostiles()` accessor per
   repo test convention.
3. **Pump**: `manageHostiles(ticks)` (`src/game_ai.cpp`, next to
   `manageBosses` :437) → per hostile `update()`, `Done` rows
   swap-erased; called at the pump beside `manageBosses`
   (`src/gamemixin.cpp:424`).
4. **Render**: new `drawHostiles()` per renderer (`engine_hw.cpp`
   + `engine_sw.cpp`, beside each `drawBossses` :1313 / :1151),
   modeled on each body minus hp-bar/mirroring/walkbox/telegraph
   branches: one tile from `m_hostileSheet`, 8-px anchor rect
   (hitbox-derived; `planBossDraw` math copied, not shared — ruling
   1), skip `isDone()`. Two small copies — existing double-render
   convention.
5. **Save/load** `CGame::read/write` — **ruling 14: every hostile
   on the current map is serialized and deserialized with the
   savegame**, all kinds, both residency tiers. New hostile block
   after bosses. Uniform record across kinds: `type u16 | framePtr
   u16 | x i16 | y i16 | state u8 | aim u8 | dir i8 | steps i16 |
   cool u16 | hp u16 | ttl i16` = **19 bytes** (type widened u8 →
   u16 so non-resident types `>= 0x100` round-trip untruncated,
   ruling 13; hp u16 added v11, ruling 15); `kind` is re-derived via
   `getHostileData(type)` (never serialized — the join fails → LOGE
   + reject, same as `CBoss::read` `src/boss.cpp:750-756`); `ttl`
   is bullet-only and `hp` monster-only live state (each other
   kind stores 0). Bound checks per the `CBoss::read` pattern
   (`src/boss.cpp:704-812`):
   `framePtr` within seq length, `x/y` ≤ map·2, `state <
   MAX_STATES`, `aim < TOTAL_AIMS` (`AIM_NONE` legal, boss
   precedent), `dir ∈ {±1}`, `|steps| ≤ range`, `ttl ≥ 0`,
   `type` joins `getHostileData`, `hp`: monster-kind ≤ `m_data->hp`
   after the join (u16 `checkBound` pattern `src/boss.cpp:774-777`),
   trap/bullet always written 0 / ignored on read.
   `MIN_HOSTILE_RECORD = 19` beside `MIN_BOSS_RECORD`
   (`src/game.cpp:88`) + `countWithinBudget` gate (boss pattern
   `src/game.cpp:1731-1736`). **Same commit: `ENGINE_VERSION` bump
   (`src/game.cpp:82`, `0x0201000b` → next free) + `EXPECTED_VERSION`
   mirror (`tests/t_game.cpp:52`)**; previous version still loads
   (no hostile block), version-gated per existing pattern; no
   back-compat removal (AGENTS.md). Hostiles not yet spawned are
   map attr data — the map's own serialization carries them; the
   record block covers live `m_hostiles` only (boss/monster
   pattern).
6. **Monster-vitals pathways (ruling 15)** — `burnTile`
   (`src/game_ai.cpp:1166`; boss loop :1200-1213) and
   `blastRadius` (`:1270`; boss loop :1362-1378) each gain a
   monster-kind hostile loop beside their boss loop: hitbox rect
   (half-tile conversion — the §2 contact-damage math) vs the
   fire tile / each `blastPos_t` position, per-hostile max
   damage across positions (boss pattern `:1373`) →
   `sustainDamage`; `justDied` → `addPoints(data()->score)` +
   `spawnFx(FX_SFX_EXPLOSION0)` (mob-death cue `:1193-1195`
   minus the voice — hostiles have no tileID to key
   `monsterVoiceFor` on). Dead rows ride the `manageHostiles`
   sweep (§3 item 3) — no `deletedMonsters`-style immediate
   erase (hostiles are not CActors). Boss-only flags
   (`BOSS_FLAG_FIRE_IMMUNE`) do not apply: every monster-kind
   hostile burns.

## 4. Assets

**One** new hostile sheet: manifest entry + `m_hostileSheet` in both
renderers, loaded like sheets 0-2 (`engine_hw.cpp` boot,
`ASSET_SHEET*` pattern). `hostileData_t` frame bases are assigned at
load per section (cumulative frame counts within the sheet) — the
ini lists only frame counts, so hostile art order on the sheet is a
loader detail, not an authoring burden. **Authoring rule (ruling
10): sheet cells are multiples of 8 px** (8/16/24/32 — the varying
sizes of ruling 9 live here and in `hitbox`). Sheet membership is
then implicit in the frame-id range — same trick bosses use to share
one physical strip across sheets 0-2 (`docs/spec/bosses/bosses.ini`).
Deferred alternative: reuse an existing sheet index if the artist
packs hostiles onto sheets 0-2.

## 5. Rollout

1. `hostiledata` + band `#define`s + tests. Nothing queries it — no
   behavior change. (Phases 1–2 are trap-only: unblocked regardless
   of the §7 rulings.)
2. `CHostile` + spawn + `manageHostiles` + **trap kind** + contact
   damage + `drawHostiles` + save/load + version bump. First
   playable spike pit.
3. **bullet kind**: flight + `ttl` + wall despawn + `Done` sweep
   (the map-authored `aim` key makes it testable without a firing
   source; Q2 owns the firing mechanism).
4. **monster kind**: vitals (hp/score + `burnTile`/`blastRadius`
   pathways — ruled, ruling 15; ships independently of Q1) + greedy
   chase brain — lands when Q1 is ruled (the machinery is the boss
   fallback pattern; a parametric-only ruling shrinks the chase to
   `motion`-key reuse).

## 6. Tests & docs

- `tests/unit/t_hostiledata.cpp`: fixture ini — values, ID-space
  validation (ruling 13: `0x50` dropped as passage territory,
  `0xb2` dropped as out-of-band resident, `0xd8` resident
  accepted, `0x100` + `0x1234` non-resident accepted, `0xd8` +
  `0x1d8` distinct despite the shared low byte), duplicate-`type`-
  key drop (two sections, same u16 type), `kind` parse + default
  (`trap`), per-kind key rejection (foreign keys — `hp`/`score` on
  a trap/bullet section, `bullet` anywhere, ...), monster `hp`/
  `score` parse + defaults (1 / 0) + bounds (`hp` ≥ 1, `score` ≥ 0
  — ruling 15), `motion`+`trigger` mutex, missing file
  = empty + success.
- `tests/unit/t_hostile.cpp`: trap — proximity → `Strike` → wrap →
  `Idle`; saw trace (flip at range, flip at wall); `CYCLE` period →
  `Strike`; contact damage only when rects overlap, 0-damage inert.
  bullet — half-tile straight steps at `speed` cadence; wall →
  `Done`; `ttl` expiry → `Done`; contact. monster — greedy step
  toward player (dominant axis, blocked fallback), stay at wall;
  contact; vitals (ruling 15) — `sustainDamage` clamp + death gate
  (no second payout after hp 0), `justDied` exactly once,
  trap/bullet no-op false. Record round-trip mid-sweep / mid-flight,
  including a non-resident type (`>= 0x100`) exercising the u16
  wire field and a damaged monster (hp < initial) exercising the
  hp u16 field.
- Pathway coverage (`burnTile`/`blastRadius` → `sustainDamage` →
  `addPoints` payout, ruling 15) in `tests/unit/t_game_ai.cpp` —
  the existing game fixture already covers boss blasts there
  (`src/game_ai.cpp:1361` comment).
- Suite registration: `add_test_suite(t_hostiledata ...)` /
  `add_test_suite(t_hostile ...)` in `tests/CMakeLists.txt`; CI
  needs no edit (plain `ctest`, `.github/workflows/linux-tests.yml`).
  `python bin/refresh.py` after adding `src/` files.
- `tests/t_game.cpp`: save+load with live hostiles (one per kind,
  plus one non-resident type — ruling 14 round-trip);
  `EXPECTED_VERSION` mirror; old-version save loads.
- Trace goldens do not move until authored content uses the band
  (nothing does yet — determinism_harness H1 goldens stay valid).
- Spec `docs/spec/hostiles/` (ini sample + README) indexed from
  `docs/spec/README.md` + compliance mirror (SHA256 checkpoint per
  docs rules — flip only after build + ctest, never before).

## 7. Deferred & open questions (rulings needed; phases 1–2 do not wait)

- **Q1 — monster-kind brain.** Proposed: greedy axis-chase (§2, no
  `CPath`). v4's "never pathfind" was a *trap* ruling; whether it
  extends to monsters is unruled. Alternatives: parametric-only
  (reuse `motion` keys), or boss-style path algos (`CPath` member —
  heaviest, contradicts ruling 6 as written). CPath caveat: the
  algos are granularity-agnostic (`findPath` scales map bounds by
  `getGranularFactor()`, `src/ai_path.cpp:460-463` — factor 2 =
  half-tile grid), but `followPath` dispatches on `isBoss()`/
  `CActor` cast (`:1704-1742`); a `CHostile` answering
  `isBoss()=false` fails safe (LOGE + Blocked), so CPath use is an
  explicit followPath decision, not free.
- **Q2 — bullet source.** Proposed initial: map-authored only (the
  `aim` key), which keeps phase 3 standalone. The dart-hole case (v8
  §7): a `fire`-style key on trap kinds emitting bullet-kind
  hostiles toward the player — decide the mechanism when an author
  needs it. Existing boss/tile bullet machinery (`spawnBullet` /
  `bulletSpec_t`) is untouched either way (ruling 12); convergence
  is a later, separate decision. Fired/emitted hostiles are the
  canonical non-resident consumers: typeIDs `>= 0x100` (ruling
  13), no attr band needed — the resident dart (`0xdb`) stays the
  map-authored variant.
- **Q3 — occupancy.** Proposed: hostiles block nothing and appear in
  no occupancy query (contact-damage model, like bosses today;
  `canMove` checks ground solidity only). Monster-kind walking
  through monsters/player may want `findMonsterAt` in the solid
  check later; v8 already deferred trap blocking.
- ~~**Q4 — monster hp/score.**~~ **Ruled (v11, ruling 15):**
  monster-kind has hp + score (§1 keys, §2 `sustainDamage`, §3
  item 6 pathways). Trap/bullet stay scoreless and indestructible.
  v8's "destructible hostiles need hp + blast interaction" is
  absorbed: blast = `blastRadius` pathway, fire = `burnTile`
  pathway.
- Per-frame JSON hitboxes for strike reach (contact stays main-rect
  until an authored hostile needs more — then reuse `getHitboxes`
  keying with a hostile sheet offset).
- `STEP` trigger (player inside MAIN rect — 3 lines from contact
  check; ship when needed).
- Second hostile sheet → sheet index in ini + renderer branch.
- More hostile types than 8 → peg another attr band within
  `0x80-0xff` (maintainer-approved path; the loader band-checks
  against the widened range, and any pegged band must stay
  disjoint from every other attr consumer — ruling 13); beyond
  that, non-resident types (`>= 0x100`) cost no attr codes at all.
- Other damage surfaces for monster-kind (ice-cube splash
  `src/game_ai.cpp:396-408`, player contact…) — ruling 15 covers
  `burnTile`/`blastRadius` only; extend when an author needs more.
- Death voice cue — hostiles carry no tileID, so `monsterVoiceFor`
  has no species key; FX-only for now.
- Aims-3 mirroring.

## 8. Skipped on purpose

- Any `CBoss` change (maintainer ruling); shared helpers/views/
  extraction — `Engine::planBossDraw` stays `CBoss`-typed; the
  copied patterns are a handful of lines each.
- `CActor`-derived movement/AI reuse — `CActor` is a sibling class
  of `CBoss`, not a base; its full-tile pathfinding movement and
  16-px-quantized px anchor (`m_px = m_x << 4`, `src/actor.h:268`)
  are the wrong model for 8-px-grid hostiles (v6 wording error,
  corrected).
- `CEntity` mid-layer {CBoss, CHostile, player} under `ISprite` —
  rejected (2026-12-18 audit): the player is a `CActor`
  (`src/game.h:337`, granularity 1, identity-stamped), so the group
  spans branches and crosses its own tile/half-tile axis (1 vs 2
  vs 2); the traits that could justify it (hp, sub-tile motion) cut
  across class boundaries. If a polymorphic "damageable" need ever
  arises: a small interface, not a tree layer — today's pathways
  are per-kind loops over typed vectors (ruling 15).
- Replacing existing `CActor` monsters/bullets — compat (ruling 12,
  AGENTS.md).
- Tile-sized hazards — `CActor` territory.
- Pathfinding — ruling (trap kind); monster-kind brain per Q1.
- hp bars / name details — ruled out family-wide (ruling 3, as
  amended). Monster hp/score ruled **in** (ruling 15, v11);
  trap/bullet kinds stay scoreless and indestructible — no hp
  pool for them (YAGNI until an author needs one).
- Sub-half-tile motion interpolation — ruling 11; presentation-only
  transit stays in `CActor`'s P3 domain.
