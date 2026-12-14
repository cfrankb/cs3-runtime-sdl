# Brief: Boss-phase landscape (codebase map for boss phases + new boss skills)

Audience: AI agents. Recall map for implementing `docs/plans/archive/boss_phase.md`
(phases gated by hp %, `phase=` skill gating, teleport / meteor shower /
ice storm / firewall). Line numbers are as of 2026-12-14; trust the
identifiers, not the lines. Related recipe: `boss-skill-recipe.md`.
Authoritative spec: `docs/spec/gamespec/boss-skills.md`.

## Skill pipeline (name → code)

- Registry: `g_skillDefs` (`std::vector<bossSkillDef_t>`), `src/bossdata.cpp`
  (~:1229), declared `extern` in `src/bossdata.h`. Existing tokens:
  `BULLET`, `SPECIAL1`, `LIGHTNING_STRIKE`, `METEOR`, `ICE_SPIKE`.
- Row struct `bossSkillDef_t` (`src/bossdata.h`): `name, kind
  (SKILL_BULLET|SKILL_SPECIAL1|SKILL_FX), effectId, telegraphFx,
  telegraphTtl, damage, freeze_on_hit, telegraphColor, baseFrame,
  hitboxFile, frames, firstHitFrame, lastHitFrame`. Hitbox frames are
  filled from `data/fx/<hitboxFile>.json` by `loadFxSkills()`
  (called from `src/engine_hw.cpp`).
- Ini parsing (`data/bosses/bosses.ini`): repeated `skill` lines joined
  with `;` in `Loader::load`; per-slot keys parsed in `BossAccum::build`
  (`src/bossdata.cpp` ~:796–876): `resolveSkill()` token, `rate=` via
  `rfind`, `tile=/algo=/sound=/ttl=` BULLET-only; **unknown key → LOGW and
  is ignored** — that is exactly where `phase=` slots in. Top-level scalar
  key dispatch lives ~:995–1105 (`speed/damage/flags/hitbox/...`);
  `phase switch at` would be a new top-level key there.
- Slot struct `bossSkill_t {uint8_t skill; uint8_t rate; bulletSpec_t
  bullet;}` (`src/bossdata.h`), stored in `bossData_t::skills[4]` +
  `skillCount` (cap 4). Ini data is **static loaded, never serialized** —
  adding `phaseMask`/thresholds there needs no `ENGINE_VERSION` bump.

## Boss representation

- `CBoss : public ISprite` (`src/boss.h`). `m_hp` saved in savegames;
  **no initial/max member** — `maxHp()` is computed:
  `m_bossData->hp * (2 + skill) / 2` (`src/boss.cpp` ~:464; ctor sets
  `m_hp = maxHp()`). `maxHp()` is reconstructible (game skill is
  saved), but the phases plan stores `m_initialHp` explicitly on the
  wire anyway (see Versioning below).
- Damage choke point: `CBoss::sustainDamage(int)` (`src/boss.cpp` ~:470)
  — the one place hp drops; hook for phase-transition side effects
  (sound/flash). Death: `m_hp==0 → setState(Death)`; `animate()`
  completes Death→Hidden. Goal-boss completion in `manageBosses` tail +
  `CGame::isLevelCompleted()`.
- Boss flags precedent: `bossData_t::flags` bits `FLAG_FIREBALL`,
  `BOSS_FLAG_PROXIMITY_ATTACK`, `BOSS_FLAG_ICE_DAMAGE`,
  `BOSS_FLAG_POISON_SPIT` (`src/bossdata.h`), consumed in
  `handleBossHitboxContact`. A `BOSS_FLAG_FIRE_IMMUNE` follows this
  pattern. **Immunities do not exist today** (only god-mode checks).

## Cast loop (where the phase filter goes)

- `CGame::manageBosses(uint32_t ticks)` (`src/game_ai.cpp` ~:345–504),
  pumped per tick from `CGameMixin`. Skill cast loop ~:404–433:
  `if (slot.rate == 0 || rng.range(0, slot.rate) != 0) continue;` then
  `switch (g_skillDefs[slot.skill].kind)`:
  - `SKILL_BULLET` → `handleBossBullet`
  - `SKILL_SPECIAL1` → rate gates contact/lunge (`special1Slot()`,
    `lungeDue(bi)` table)
  - `SKILL_FX` → `scheduleFx(effectId, player.x(), player.y(),
    telegraphTtl, color)` (or immediate `spawnFx`).
- A phase gate is one extra `continue` in that loop
  (`slot.phaseMask & (1u << boss.phase())`).

## Fx / telegraph machinery to reuse

- `CGame::spawnFx(effectID, tileX, tileY)` / `spawnFxPx`; table
  `g_fxData` (`src/gamesfx.cpp`), ids `enum Fx` (`src/sfx_public.h`)
  incl. `FX_FIRE_COLUMN`, `FX_ICE_SPIKES`, `FX_BLUE_LIGHTNING`,
  `FX_TARGET_MARK`, `FX_KEY_GLOW`. ⚠ Adding a new `Fx` enum id shifts
  serialized `effectID`s in live fx (`m_fx` **is** saved) → historical
  ENGINE_VERSION bumps. **Reuse existing ids to dodge the bump.**
- `CGame::scheduleFx(...)` / `scheduleTell(tileX, tileY, ticks, color,
  glowCaster)` (`src/game.cpp`); pending table `m_pendingFx` (transient,
  not saved), countdown + spawn in `tickFx()`. "Longer tell" = bigger
  `telegraphTtl` (rows use 18) or valstore `ID_MONSTER_TELL_LEAD`.
- Tells render via `FX_TARGET_MARK` red/yellow tile marker +
  `tintTelegraphTile` fallback (`src/engine_sw.cpp`), caster charge-glow
  `drawGlowBlit`/`addGlowBlit`, hints in `CGame::getFxToDraw`.
  `docs/plans/telegraph-art-task.md`: ground-marker art still missing,
  red-tint placeholder is interim.
- Multi-target skills (meteor shower, ice storm, firewall) = call the
  existing `scheduleFx` per-tile entry N times at different tiles;
  today SKILL_FX only ever targets the player tile. `CGame::translate
  (Pos, aim)` for stepping a firewall line.

## Area damage

- To player: everything funnels through `CGame::addHealth(hp, silent,
  hitRing, ignoreShield)`; fx-vs-player damage in `tickFx` AABB check
  (~`src/game.cpp:2219–2256`).
- Anything-in-an-area primitive: `CGame::blastRadius(pos, radius,
  damage, deletedMonsters)` (`src/game_ai.cpp` ~:936–1045) — hits player
  (`addHealth`), kills monsters instantly, and calls
  `boss.sustainDamage()` on boss hitboxes. Firewall per-tile tick can
  reuse/mirror this. Fire tile precedent: `TYPE_FIRE` (`src/sprtypes.h`).
- To boss only: `CBoss::sustainDamage`.

## Versioning rules (AGENTS.md)

- `ENGINE_VERSION` (`src/game.cpp` ~:73, currently `0x02010008`)
  mirrored by `EXPECTED_VERSION` (`tests/unit/t_game.cpp`) — bump
  together.
- Adding a member to `CBoss` = serialized-state change → bump. The
  boss-phases plan (`docs/plans/boss-phases-implementation-plan.md`)
  adds `m_initialHp` + serializes `m_pendingFx`/`m_bossLungeDue` in one
  bump to `0x02010009`.
- `CBoss::read/write` wire record (`src/boss.cpp` ~:591–675): 13 fixed
  bytes — `type u8, framePtr u16, x i16, y i16, hp u16, state u8,
  speed u16, aim u8` — then variable-length `m_path`; `MIN_BOSS_RECORD
  = 13` (`src/game.cpp` ~:79) guards count-vs-bytes on read. New fixed
  fields go **before** the path block.
- Save-side transiency today: `m_fx` **is** serialized (raw `fx_t`, so
  `enum Fx` id insertions shift saved `effectID`s — historical bumps
  0x02010003..6); `m_pendingFx` and `m_bossLungeDue` are explicitly
  "Transient: NOT serialized" (`src/game.h` comments).

## Tests

- Suites: `tests/unit/t_*.cpp` registered via `add_test_suite` +
  per-test `add_test` in `tests/CMakeLists.txt` (autogenerated — use
  `python bin/refresh.py`).
- Models to copy: `test_bossdata_skill_ini` (`t_bossdata.cpp`) for ini
  parsing; `testBossSkillCast` (`t_game_ai.cpp` ~:1430) — copy a
  `bossData_t`, `g_game->getBosses().emplace_back(x, y, &data)`, drive
  `manageBosses(1)` / `tickFx()`, assert `pendingFx()` / `getFx()`;
  `test_boss` (`t_boss.cpp`) save round-trip via `CFileMem`.
- Verify with `ctest -R "bossdata|fx|game_ai|boss"`.

## Post-ship update (2026-12-14, plan M1–M6 shipped)

The map above is the pre-ship survey; these lines are now superseded —
`docs/spec/gamespec/boss-skills.md` (§1–§4, §2a) is authoritative.

- Registry tokens: 9 (added `METEOR_SHOWER`, `ICE_STORM`, `TELEPORT`,
  `FIREWALL`); kinds: `SKILL_FX_MULTI`, `SKILL_TELEPORT`, `SKILL_FIREWALL`.
- `bossSkill_t` carries `phaseMask`; `bossData_t` carries
  `phasePct[3]/phaseCount` (ini `phase=` / `phase switch at`).
- The phase gate is live at three sites (cast loop, lunge arming,
  SPECIAL1 contact), keyed `1u << (boss.phase() - 1)`.
- `m_pendingFx` and `m_bossLungeDue` are **no longer transient** — both
  are save sections since M2; wire record gained `initialHp u16` before
  the path block, `MIN_BOSS_RECORD` 13 → 15, `ENGINE_VERSION`
  0x02010009.
- `BOSS_FLAG_FIRE_IMMUNE` (0x00000002) exists, consumed only by
  `CGame::burnTile` (fires from `tickFx` on every `FX_FIRE_COLUMN`
  landing — not firewall-cast-specific).
- Teleport tells ride `pendingFx` as `TELEPORT_TELL` (-2) sentinels that
  `tickFx` never consumes; the `manageBosses` boss-loop-head sweep fires
  them. `resetWorld()`-style test drains spin on leaked sentinels.
