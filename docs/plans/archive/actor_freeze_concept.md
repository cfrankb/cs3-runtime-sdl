# actor freeze concept

give CActor actors their own freeze timers.

this would allow random mobs like TILES_INSECT1 to be frozen.

## harmonize freezing mechanic

migrating the freezing mechanism to the CActor/ISprite object, allows to reconcile the player's freezing logic and generalize it for broader use.

player is a CActor already. migration of this mechanic for generalisation is the next step

### current state (survey 2026-12-14)

The freeze mechanic today lives entirely in CGame/CGameStats (player-only):

- `CGame::freezePlayer()` (`src/game.cpp:423`): sets `S_FREEZE_TIMER` to
  `getValStore(ID_FREEZE_TIMER)` (80) + `SOUND_FREEZE_SHATTER`.
- Consumers: `CGame::isFrozen()` (`game.cpp:2597`), input/phase gate in
  `CGameMixin::stepGamePlay` (`gamemixin.cpp:394-408`), grey-out tint in
  `EngineHW::player2Frame` (`engine_hw.cpp:671`) and `EngineSW`
  (`engine_sw.cpp:904`), timer decay in `CGame::decTimers`
  (`game.cpp:690`).
- Triggers: `ATTR_FREEZE_TRAP` 0xea step-on (`game.cpp:432`, adds the
  `EVENT_FREEZE` banner — "the trap's own dialect"), boss skill
  `freeze_on_hit` on a landing fx hitbox (`game.cpp:2342`).
- Separate mechanic, untouched here: `S_TIME_FREEZE_TIMER` (bell time-stop,
  gates the whole `manage*` block in `stepGamePlay`).
- Note: ISprite is a pure interface with no data — the timer must live in
  CActor, not ISprite.

## list of CActor, TYPES and TILES

candidate to be frozen can identified by TYPE or TILES IDS.

**Recommendation: gate by `TileDef::type`** — the same dispatch
`manageMonsters` already uses — so no per-tile table is needed. Every mob
of a freeze-capable type is automatically freezeable.

### freeze-capable TYPES (recommended)

| type | id | tiles covered |
|------|----|---------------|
| `TYPE_MONSTER` | 0x08 | 60 SKELETON, 62 DEICO, 66 INSECT1, 67 LUTIN, 68 MANKA, 69 MUSH_IDLE, 6a OCTOPUS, 6b OOO, 6c TEDDY93, 6e YAHOO, 6f YIGA |
| `TYPE_MONSTERV3` | 0x14 | 61 BABYDRAGON (shooter), 73 ZOMBIE (patrol) |
| `TYPE_GHOST` | 0x18 | 70 GHOST |
| `TYPE_VAMPLANT` | 0x0a | 6d VAMPLANT (maintainer ruling 2026-12-14: freezing halts its lash/spread) |
| `TYPE_DRONE` | 0x09 | 71 WHTEWORM, 72 ETURTLE (maintainer ruling 2026-12-14: added; hidden `FLAG_HIDDEN` wanderers) |

### optional TYPES (maintainer call)

None outstanding — the mob family (MONSTER, MONSTERV3, GHOST, VAMPLANT,
DRONE) is the approved freeze set.

### excluded (physics/hazard/mechanic actors)

Bullets (`TYPE_FIREBALL`, `TYPE_LIGHTNING_BOLT` — a frozen mid-air bullet
detonating on unfreeze is a second feature), `TYPE_BOULDER`, `TYPE_ICECUBE`
and crushers (ice/push physics keeps winning: `pushChain` may shove a
frozen mob, that is fine), `TYPE_BARREL`, `TYPE_EGG`.

If a specific tile must later be exempted, add a per-tile opt-out table
following the `g_monsterVoices` precedent (`game_ai.cpp:75`) — YAGNI now.

## implementation plan

### Phase 1 — per-actor freeze timer (the mechanic)

1. **CActor** (`src/actor.h`): add `uint16_t m_freezeTimer = 0` with
   `freeze(int ticks)`, `isFrozen()`, `freezeTimer()`, decremented once per
   game tick; plus `uint16_t m_heldAnim = CAnimator::NO_ANIMZ` — the
   absolute animz frame index captured at the freeze edge (`NO_ANIMZ` =
   0xffff doubles as the not-frozen flag for the draw passes). Both
   serialized at the END of the
   wire record (after the `m_transit*` fields) in `readCommon`/`writeCommon`
   — CActor data-structure change per AGENTS.md: bump `ENGINE_VERSION`
   (`src/game.cpp:76`, 0x02010009 → 0x0201000a) and the mirrored
   `EXPECTED_VERSION` (`tests/unit/t_game.cpp:52`) together.
2. **Gate** (`CGame::manageMonsters`, `game_ai.cpp:717`): once per actor,
   before the idle-attr branch, decrement the timer; if it was frozen,
   `continue` — skips AI dispatch, movement and contact damage for the
   freeze-capable types (`TYPE_MONSTER`/`TYPE_MONSTERV3`/`TYPE_GHOST`/
   `TYPE_VAMPLANT`/`TYPE_DRONE`; a frozen VAMPLANT stops lashing and
   spreading, a frozen DRONE stops its fixed-line wander). Frozen
   mob is inert and safe to touch; a frozen sleeper stays asleep until it
   thaws. Non-capped types are never frozen so the check is unconditional
   and cheap.
3. **Freeze hub** (`CGame::freezeActor(CActor &, int ticks)`): the single
   entry that all freeze triggers call (maintainer ruling 2026-12-14:
   frozen CActors are greyed out AND stop animating — mandatory). Repeat
   throttle mirrors the ICE_SPIKE player path (`isFrozen()` guard: a
   re-hit while frozen never re-slaves the held frame). On the freeze edge
   it snapshots the actor's CURRENT animation frame into `m_heldAnim` —
   CGame reaches the animator via `getAnimator()` (`gamemixin.cpp:70`):
   plain mobs `animator.at(tileID)` (`m_tileMainLayer`, the shared per-
   species frame, `animator.cpp:111`); special-case mobs the
   `calcSpecialFrame` index `aim * info.frames + info.base + info.offset`
   (`animator.cpp:197`, frozen aim included). On thaw `m_heldAnim` resets
   to `NO_ANIMZ`. Absolute ANIMZ_* ids are `animzdata.h` constants so the
   held value is save/load stable.
4. **Render — halt + grey-out**: carry `uint16_t heldAnim = NO_ANIMZ` in
   `sprite_t` (`engine.h:305`), set from the actor in `Engine::gatherActors`.
   Both backends' plain pass (`engine_hw.cpp:1028-1047`,
   `engine_sw.cpp:1069-1090`) and special pass (`calcSpecialFrame`,
   `engine_hw.cpp:706`, `engine_sw.h:217`): when `heldAnim != NO_ANIMZ`
   draw `m_tileset_animz.getTile(heldAnim, COLOR_GRAYSCALE)` instead of
   the animated lookup (`TileSet::getTile` already takes the mask,
   `tileset_tex.h:62`; the BUG-C8 nullptr guards cover a stale index).
   Same grey the player wears (`player2Frame`, `engine_hw.cpp:671`) — the
   player needs no held frame, its phase clock is already gated.
5. **Trigger** (recommended, makes the mechanic testable in-game): a
   `freezeTile()` mirroring `burnTile` (`game_ai.cpp:1134`), called when a
   `FX_ICE_SPIKES` pendingFx lands (`game.cpp:2293` — the `FX_FIRE_COLUMN`
   precedent; the skill's `freeze_on_hit` still only freezes the player).
   `freezeTile()` routes every struck mob through `freezeActor(...)` for
   `getValStore(ID_FREEZE_TIMER)` ticks; no `EVENT_FREEZE` banner (trap
   dialect), shatter sound stays the trigger's call. If declined: ship
   mechanic + tests only, `freezeActor()` driven from tests.
6. **Determinism**: decrement is tick-driven, triggers and the held-frame
   snapshot ride the deterministic fx/animator clocks — recorder/trace
   safe. Regenerate golden traces if the recorder actor snapshots shift.
7. **Tests**: `t_actor` (wire round-trip + timer + held-frame helpers),
   `t_game_ai` (frozen mob never moves/deals contact damage; ICE_SPIKE
   landing freezes a mob on the tile), `t_animator` (a frozen mob's
   `m_heldAnim` is unchanged across `animate()` cycles while a live
   neighbour's frame advances), `t_game` version check.
   `ctest --test-dir build`.

### Phase 2 — player migration (the harmonisation) — IMPLEMENTED 2026-12-14

1. `CGame::freezePlayer()` → `m_player.freeze(getValStore(ID_FREEZE_TIMER))`
   + shatter sound; `CGame::isFrozen()` → `m_player.isFrozen()`; decay lives
   in `decTimers()` for EVERY CActor — `m_player.decFreeze()` plus a loop
   over `m_monsters` (maintainer ruling: one decay site, the AI gate only
   gates) — at the old stat-dec tick site (bell time-stop overlap
   identical, open item (d) moot). Side effect of the move, in line with
   the harmonisation: a mob now acts on the same tick it thaws, exactly
   like the player, and mob freeze decays during bell time-stop like the
   player's; `resetStats()` thaws via `m_player.freeze(0)` (which now also
   clears the held-frame on 0).
2. `S_FREEZE_TIMER` was NOT deleted from the `GameStat` enum: CGameStats is
   a keyed map, so deleting the entry would silently shift every stat key
   after it on the wire for zero benefit. The slot stays reserved
   (`gamestats.h`); the stat simply never appears in saves anymore. That
   made Phase 2 wire-neutral — `t_trace` passed against the unchanged
   golden and no second `ENGINE_VERSION` bump was needed, realising the
   one-bump recommendation below.
3. Migrated stat seeds: `tests/unit/t_fx.cpp` (long-freeze throttle seed →
   `player().freeze(1000)` + `freezeTimer()` check) and
   `tests/unit/t_gamemixin.cpp` (freeze mask seed → `player().freeze(1)`).

### deferred (add when needed)

- **Separate mob duration knob** in valstore: reuses `ID_FREEZE_TIMER` (80)
  until tuning diverges.

## explore boss freezing options

**Conclusion: bosses stay out of this feature — keep them immune.**

- `CBoss` is not a CActor: separate `ISprite` class with its own wire
  record and `m_bossData`. Freezing it means duplicating the timer, wire
  bump, and gates in `manageBosses` (path, skill firing,
  `handleBossHitboxContact`) plus a greyed boss draw pass — a second
  feature with its own serialized-state surface, no code reuse from Phase 1.
- Balance: bosses are phase/hp-driven pressure engines; a full 80-tick
  lockup hands the player a free damage window per ICE_SPIKE hit and
  interacts badly with the phase-switch thresholds (plan M2).
- The boss freeze *fantasy* is already served: `freeze_on_hit` (ICE_SPIKE)
  freezes the **player** — the boss is the one dealing freeze, not wearing it.
- If the maintainer later wants it: mirror the Phase 1 pattern into CBoss,
  gate per boss with a new `BOSS_FLAG_FREEZE_IMMUNE`-style knob (precedent:
  `BOSS_FLAG_FIRE_IMMUNE`, `bossdata.h:62` used by `burnTile`) and a
  shortened "stagger" timer (~half of `ID_FREEZE_TIMER`).


## final review
submit your conclusion to the maintainer for review and discussion. don't start coding without approval.

### review state (2026-12-14)

- Coding: Phase 1 (M1) APPROVED and IMPLEMENTED — maintainer
  "implement first milestone" (2026-12-14). `ctest --test-dir build`
  138/138; `ENGINE_VERSION` bumped 0x0201000a with `EXPECTED_VERSION`
  and the L12 tickhash golden regenerated (tile trace byte-identical;
  the flip is the 4 extra wire bytes per actor, not behavior).
  `freezeActor`/`freezeTile` landed public on CGame (tests drive the
  hub directly, no friend plumbing). HW grayscale variants are now
  cached for the tiles + animz atlases, not just the users sheet.
- Phase 2 (player harmonisation): APPROVED and IMPLEMENTED 2026-12-14
  (maintainer "implement next phase") — see the Phase 2 section for the
  stat-slot deviation and why it is wire-neutral. Frozen-contact and
  freeze-vs-idle dialects ride unchanged: the player gate was and stays
  input/phase-only; sleepers are mob-AI-only.
- Approved: freeze-capable TYPES = MONSTER, MONSTERV3, GHOST, VAMPLANT,
  DRONE (maintainer rulings 2026-12-14 added TYPE_VAMPLANT and TYPE_DRONE).
- Mandatory (maintainer 2026-12-14): frozen CActors are greyed out AND stop
  animating — implemented via the held-frame snapshot (Phase 1 steps 3-4);
  a frozen mob holds its own frame while same-species mobs keep animating.
- Provisional: FX_ICE_SPIKES `freezeTile()` trigger = in (shipped with M1).
