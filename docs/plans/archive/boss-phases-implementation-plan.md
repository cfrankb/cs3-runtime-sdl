# Boss phases — implementation plan

Requirements: `docs/plans/archive/boss_phase.md`.
Codebase map: `docs/briefs/boss-phase-landscape.md`.
Spec to update at the end: `docs/spec/gamespec/boss-skills.md`
(+ compliance hashes per AGENTS.md, only after green tests).

## Design decisions (locked up front)

1. **Phase is derived; initial hp is stored.** `phase = 1 + (number of
   thresholds the hp ratio has dropped below)`, computed in a new
   `CBoss::phase()` accessor — no latched phase member (bosses cannot
   heal). But the serializer **is** upgraded: `CBoss` gains `m_initialHp`
   (u16, set in ctor, written/read in `CBoss::write`/`read` before the
   variable-length path block) to satisfy "save initial/max boss health"
   exactly, instead of reconstructing `maxHp()` from saved game skill.
   That is a serialized-state change → **one `ENGINE_VERSION` bump for
   the whole plan** (Milestone 2), mirrored in `EXPECTED_VERSION`
   (`tests/unit/t_game.cpp`) per AGENTS.md BUG-H12.
2. **Phase gating is a bitmask on the (static, unsaved) skill slot.**
   `phase=2,3` → `phaseMask = 0b1100`; absent → mask of all phases
   (default = all phases, per spec). Gate = one `continue` in the
   `manageBosses` cast loop.
3. **No new `Fx` enum ids.** All four new skills reuse existing fx
   (`FX_FIRE_COLUMN`, `FX_ICE_SPIKES`, charge-glow/`FX_KEY_GLOW`), so
   serialized live-fx `effectID`s never shift.
4. Cap of 4 skill slots stays; phase thresholds are a small fixed array
   in `bossData_t` (max 3 switches → 4 phases, matching 25/50/75%).

## Milestone 1 — Ini grammar: `phase=` and `phase switch at`

Static data only; nothing serialized.

- `bossSkill_t` (`src/bossdata.h`): add `uint32_t phaseMask` (default
  all-ones).
- `BossAccum::build` (`src/bossdata.cpp`): parse `phase=` list before the
  unknown-key `LOGW`; comma-separated phase numbers, 1-based, out-of-range
  → `LOGW` and clamp.
- `bossData_t`: add thresholds (e.g. `uint8_t phasePct[3]`, count),
  default empty = 1 phase. New top-level key `phase switch at 75%, 50%,
  25%` in the scalar-key dispatch; tolerant of `phase swith at` typo?
  **No** — parse the spec spelling `phase switch at`, keep the doc's
  `swith` as a documented alias only if the data file needs it.
- Tests: extend `test_bossdata_skill_ini` (`tests/unit/t_bossdata.cpp`):
  mask values, default-all case, thresholds parse, unknown phase value.

Exit: `ctest -R bossdata` green. Ships a parse-only feature (no behavior
change yet), safe to land alone.

**STATUS: SHIPPED 2026-12-14** — `phaseMask`/`phasePct` in `bossdata.h`,
parsing in `BossAccum::build` + `Loader::load`, assertions extended in
`test_bossdata_skill_ini`. Full suite 138/138 green.

## Milestone 2 — Phase state, cast gating, savegame upgrade

One milestone owns **all** serialized-state changes so `ENGINE_VERSION`
bumps exactly once: `0x02010008 → 0x02010009` in `src/game.cpp` with the
mirrored `EXPECTED_VERSION` in `tests/unit/t_game.cpp`.

- `CBoss` gains `m_initialHp` (u16): set to `maxHp()` in the ctor,
  appended to the fixed wire block **before** the variable-length path
  in `CBoss::write`/`read` (`src/boss.cpp` ~:591–675). `phase()` and any
  hp-% math use `m_initialHp` on restore (fall back to computed `maxHp()`
  only for in-level freshness). `MIN_BOSS_RECORD` 13 → 15
  (`src/game.cpp` ~:79) and its comment updated.
- `CBoss::phase()` (`src/boss.h/.cpp`): pure function of
  `m_hp * 100 / initialHp` vs `m_bossData` thresholds.
- Cast loop (`CGame::manageBosses`, `src/game_ai.cpp`): skip slot when
  `!(slot.phaseMask & (1u << (boss.phase() - 1)))`. Check the
  SPECIAL1/lunge path too — apply the same gate there.
- Optional transition cue inside `CBoss::sustainDamage`: when
  `phase()` changes across the call, play hurt_sound/flash (no extra
  state stored; recomputed).
- **VFX state becomes saveable.** `m_fx` already round-trips; upgrade
  the rest so mid-cast tells survive save/load (required by M3–M5,
  whose firewall/meteor casts keep multi-tile pending strikes alive for
  seconds):
  - New `pendingFx` save section in `CGame::write`/`read` after the fx
    block: count + fixed record of all six fields (`effectId, tileX,
    tileY, ticks, glowColor, glowCaster`). `glowCaster` is a boss-list
    index — bosses restore in the same order, so the index stays valid;
    sanity-bound it on read like the other counts
    (`countWithinBudget`). Tell-only (`effectId = -1`) and no-tile
    (`tileX = -1`) sentinels ride along untouched.
  - `m_bossLungeDue` (the SPECIAL1 lunge due-tick table, `src/game.h`)
    gets the same treatment (count + {boss index, due tick} pairs) so a
    telegraphed lunge is not lost or double-fired across a save.
  - Update the "Transient: NOT serialized" comments in `src/game.h`
    accordingly; renderer hints (`getFxToDraw`) already read from
    `pendingFx()` so restore needs no render-side change.
- Tests: extend `testBossSkillCast` (`tests/unit/t_game_ai.cpp`) — same
  boss, hp dropped below 50%, phase-2-only skill now casts and
  phase-1-only skill stops; extend `test_boss`
  (`tests/unit/t_boss.cpp`) CFileMem round-trip with `m_initialHp`; a
  `t_game` case saving mid-cast (two pending fx + one tell + one
  lunge-due) and asserting full restore; version-gate test still
  rejects the old constant.

Exit: `ctest -R "boss|game|game_ai"` green.

**STATUS: SHIPPED 2026-12-14** — `m_initialHp` rides the boss wire before
the path block (`MIN_BOSS_RECORD` 15), `CBoss::phase()`, phase-mask gates
in the `manageBosses` cast loop, the SPECIAL1 lunge `slotArmed` check and
`handleBossHitboxContact`. `pendingFx` (six fields, field-by-field) and
`m_bossLungeDue` (full table, index implicit by position) save after the
fx block; read validates via `countWithinBudget`, drops dead countdowns
and out-of-range `glowCaster`. Transition cue skipped (optional).
Mid-cast round-trip test lives in `test_gamemixin_savegame` (the only
full savegame round-trip harness), covering both pending entries +
lunge ticks. The tick-hash golden `tests/in/refs/
trace_levels1_L12_tickhash.txt` was regenerated with `TRACE_REGEN=1` for
the new save bytes; the human-readable tile/actor trace is byte-identical
(zero behavior drift). Full `ctest` 138/138 green.

## Milestone 3 — Multi-cast skills: METEOR_SHOWER, ICE_STORM

Cheapest skills: no new fx, no new code path beyond multi-tile targeting.

- Two `g_skillDefs` rows cloned from `METEOR` / `ICE_SPIKE` with longer
  `telegraphTtl` and higher name tokens `METEOR_SHOWER`, `ICE_STORM`.
- Cast side: scatter N tile targets around the player (rng offsets, e.g.
  ±3 tiles) and call `scheduleFx` once per tile with staggered ttl. Keep
  N as a row field or literal constant — start with a literal (`ponytail:
  tune to a row knob if bosses want variety`).
- Tests: one `testBossSkillCast`-style case each: cast yields N pending
  fx at distinct tiles.

Exit: `ctest -R "bossdata|fx|game_ai"` green.

**STATUS: SHIPPED 2026-12-14** — `SKILL_FX_MULTI` kind + `METEOR_SHOWER` /
`ICE_STORM` registry rows (longer ttl 24, no own hitboxFile: landings
resolve through `skillForFx(effectId)` to the base rows). Cast loop casts
5 scatter targets (+-3 tiles, clamped to map, staggered +3 ticks;
literals in `GamePrivate`, `ponytail:` knob-promotion comment). Test:
`testBossSkillCast` multi case asserts 5 pending in the scatter patch and
5 fx instances after draining. ini tokens resolve by name — no parser
change. No serialized-state change: no version bump. Full ctest green.

## Milestone 4 — TELEPORT

New skill kind (`SKILL_TELEPORT`) — it moves the boss, not a tile fx.

- Registry row + resolve token.
- Cast: `scheduleTell`-style longer lead with blue charge-glow on the
  boss (existing `glowForBoss`/`drawGlowBlit` path); on fire edge,
  pick a free tile adjacent to the player (`canMove`/`isSolid` checks,
  fall back to "no move" if none), `CBoss::move` there, blue flash
  (reuse a glow/blue cue fx at both old and new tile).
- During the tell: boss keeps current state; the move is instantaneous
  at fire time (no Hidden-state disappearance needed for v1 — flash,
  move, flash reads fine and avoids state-machine surgery).
- Tests: seeded rng, boss teleports to a tile adjacent to the player;
  no solid/water destination chosen.

Exit: `ctest -R game_ai` green.

**STATUS: SHIPPED 2026-12-14** — `SKILL_TELEPORT` kind + `TELEPORT` row
(ini token resolves by name). The tell is a `TELEPORT_TELL` (-2) sentinel
in `pendingFx` (`tileX = -1`, `TELEGRAPH_YELLOW` caster glow per deferred
note 4 — no blue pipeline), one in flight per boss, `TELEPORT_LEAD = 30`
ticks. `tickFx` counts sentinels down but never consumes them; the fire
lives in the `manageBosses` loop head (the destination pick needs the
tick-seeded rng) and drops the tell for Hidden/Death bosses. Because it
rides `pendingFx`, the M2 save section serializes it for free — no
version bump; `read()` drops a sentinel whose caster index died with the
boss list. `CGame::teleportBoss` picks rng among the 8 tiles adjacent to
the player whose NORMAL-mode hitbox footprint is in-map, not solid and
not the player's tile; no candidate = the tell fizzles. `FX_SMOKE_BOMB`
marks both jump ends. Test: `testBossSkillCast` M4 case (wall-row fixture
so walk-chase can't reach the player; asserts sentinel consumption,
adjacency, footprint legality, arrival smoke).

## Milestone 5 — FIREWALL

- Registry row `FIREWALL`, kind `SKILL_FX`-family but with a line target:
  compute tile line from boss toward player along `aim`
  (`CGame::translate(Pos, aim)`), length ~6–8 tiles.
- Telegraph: one `scheduleTell` per line tile, red, longer ttl (spec:
  "longer tell"). Fire spawns **one tile at a time**: stagger each
  tile's `scheduleFx(FX_FIRE_COLUMN, ...)` ttl by +2–3 ticks.
- Damage: per-tile tick reusing the `tickFx` fx-hitbox AABB check
  already damages the player. Monster + boss damage: mirror the
  `blastRadius` per-tile scan (radius 0/1) — kills monsters, calls
  `sustainDamage` on bosses.
- Immunity: new `BOSS_FLAG_FIRE_IMMUNE` bit (`src/bossdata.h`, consumed
  in the firewall scan); monsters are instant-kill anyway.
- Tests: line tiles all pending with staggered ttls; firewall tick
  damages a placed monster/boss; fire-immune boss takes none.

Exit: `ctest -R "fx|game_ai"` green.

**STATUS: SHIPPED 2026-12-14** — `SKILL_FIREWALL` kind + `FIREWALL` row
(`FX_FIRE_COLUMN`, row `telegraphTtl = 30`, line literal
`FIREWALL_TILES = 7`, stagger reuses `MULTI_STAGGER = 3`). The cast runs
the line along the dominant cardinal axis from the boss toward the
player, one red `scheduleFx` per tile, each lead +3 ticks; the line
breaks at the map edge. Burn ruling: the tile scan keys on the LANDING
FX id, not the caster — `CGame::burnTile` fires from `tickFx` on every
`FX_FIRE_COLUMN` strike (a fire column burns what stands on it, whoever
called it; METEOR/METEOR_SHOWER landings gain the scan too, and no
shipped content emitted fire columns before this, so no golden drift).
`burnTile` mirrors the blastRadius per-actor branches for the single
tile (barrels lit, mob monsters killed, icecubes melted, bosses
`sustainDamage` unless `BOSS_FLAG_FIRE_IMMUNE` 0x00000002 — a
`bossData_t` ini flag, no serialized member, NO version bump). Player
damage rides the base METEOR row's fx hitbox pass unchanged. Tests: line
geometry (7 pendings, exact tiles, staggered leads), mob kill on a line
tile, boss burn vs. fire-immune twin trials.

## Milestone 6 — Content + docs closeout

- `data/bosses/bosses.ini`: give Mr.Demon / Beholder / Arachine phase
  lines + new skills (e.g. Beholder: `phase switch at 50%, 25%`,
  `ICE_SPIKE rate=6 phase=1`, `ICE_STORM rate=5 phase=2,3`).
- Spec: new "Phases" section in `docs/spec/gamespec/boss-skills.md`
  (grammar, defaults, derivation rule) + rows for the 4 skills; note in
  `docs/spec/gamespec/extended-fx.md` if firewall touches fx contracts.
- Compliance: flip open items, recompute module SHA256s **after** green
  `ctest --test-dir build`.
- Briefs: mark `docs/briefs/boss-phase-landscape.md` lines stale-check;
  extend `docs/briefs/boss-skill-recipe.md` with a "line/multi-tile
  target" note if Milestone 5 invented one.
- Move this plan to `docs/plans/archive` when done (AGENTS.md rule).

**STATUS: SHIPPED 2026-12-14** — Mr.Demon (phase switch at 50%: METEOR
gated to phase 1, FIREWALL + TELEPORT phase 2, `BOSS_FLAG_FIRE_IMMUNE`),
Beholder (50%/25%: ICE_SPIKE phase 1, ICE_STORM phase 2,3, TELEPORT
phase 3), Arachine (50%: FIREWALL phase 2); `define
BOSS_FLAG_FIRE_IMMUNE` mirror line added (doc-only). Spec:
`docs/spec/gamespec/boss-skills.md` gained §2a Phases, the pattern-kind
cast bullets, the fire-column burn rule, and corrections to the two
stale claims ("pending strikes not serialized", "1:1 fx<->skill").
`extended-fx.md` untouched: the firewall added a consumer, not an fx
contract change. Compliance hashes regenerated via
`itools/gen_compliance.py` after 138/138 green; briefs updated
(landscape post-ship section, recipe §6 + phase grammar). No trace
golden drift from the content (no traced level crosses a threshold or
casts a new skill).

## Sequencing / risk notes

- M1→M2 are the only touching-points in shared code (parser + cast
  loop + savegame); M3–M5 are independent of each other and can land in
  any order.
- Biggest risk: firewall area damage stepping on `blastRadius`
  semantics (player i-frames via `addHealth`, score credit). Reuse,
  don't fork, the damage entry points.
- `ENGINE_VERSION` churn is confined to M2 (single bump
  0x02010008 → 0x02010009 covering `m_initialHp` + pendingFx +
  lunge-due sections); M3–M5 must not add `Fx` ids or serialized
  members, keeping it a one-bump plan.
- Build/test per AGENTS.md: `cmake -B build && cmake --build build &&
  ctest --test-dir build`; `python bin/refresh.py` after adding tests.

## Skipped / deferred features (with re-entry criteria)

Deliberate cuts taken while shipping M1–M5 (ponytail). Each lists what
was NOT built and the trigger that makes it worth building.

1. **Phase-transition cue** (`CBoss::sustainDamage`, planned optional
   in M2): no hurt_sound/flash/fire-and-forget fx fires when `phase()`
   changes mid-fight. Phase flips are currently signalled only by the
   newly-armed skills appearing. Add when: playtesting shows players
   don't notice phase changes (e.g. emit `playSound(bd->hurt_sound)` +
   a tell when the derived phase increments — no stored state needed,
   compare `phase()` before/after the hp change).

2. **Scatter knobs as registry row fields** (M3): `MULTI_TARGETS` (5),
   `MULTI_SPREAD` (+-3 tiles), `MULTI_STAGGER` (+3 ticks) are literals
   in `GamePrivate` (`src/game_ai.cpp`), shared by every
   `SKILL_FX_MULTI` row. Add `scatterTargets/scatterSpread/scatterStagger`
   to `bossSkillDef_t` when: two shipped bosses demonstrably want
   different scatter shapes (e.g. Beholder wants a wide lazy storm,
   Arachine a tight fast one).

3. **Scatter target de-duplication** (M3): two rng rolls may land on
   the same tile, stacking two strikes on one square (double damage
   through `tickFx`, no pending-entry dedup in `scheduleFx`). Accepted:
   the rng space (49 cells, 5 draws) makes full collisions rare and
   "sometimes the shower doubles up" is tolerable design. Add a used-
   tile set when: a tuning pass shows unlucky double-taps feel unfair.

4. **TELEGRAPH_BLUE renderer color** (M4 ruling, 2026-12-14): the
   charge-glow pipeline is red/yellow binary end to end
   (`EngineSW::addGlowBlit`/`tintTelegraphTile`,
   `EngineHW::drawGlowBlit` + the fallback `SDL_Color` rect; the
   `FX_TARGET_MARK_*` sheet rows exist only in RED and YELLOW). The
   original requirement sketches a *blue* charge glow for TELEPORT;
   shipping it needs: a `TELEGRAPH_BLUE` enum append in `gamesfx.h`
   (safe: append-only, glowColor values ride the pendingFx wire but
   existing values do not shift), a color-mod branch in both engines'
   glow blits, a tint/fallback branch, and either blue target-mark
   sheet art or a documented tint-only fallback. M4 therefore tells
   the teleport with the existing YELLOW caster flash (tell has no
   tile marker, `tileX = -1`, so it still reads apart from RED tile
   strikes) plus smoke fx at both ends of the jump. Add blue when:
   a renderer milestone touches the glow pipeline anyway, or
   yellow-caster-glow overloads the SPECIAL1 lunge tell in play.

5. **Lunge-due table as sparse pairs** (M2): the save writes the whole
   `m_bossLungeDue` u32 vector instead of the planned {boss index, due
   tick} pairs. Costs 4 bytes per boss-list slot (most zero) instead of
   6 per *pending* lunge. Change to pairs when: per-level boss counts
   grow enough for the zeros to matter (they won't below ~dozens).

6. **Teleport mid-tell state machine** (M4): during the teleport tell
   the boss keeps fighting normally and the jump is instantaneous at
   fire time; no Hidden fade-out, and a boss that dies or hides before
   the tell expires simply loses the jump. Add a real state when:
   designers want the boss to visibly vanish/re-materialize.

7. **Firewall line and burn simplifications** (M5): the line follows
   only the dominant CARDINAL axis (a boss northeast of the player
   still fires a straight wall), does not stop at solid tiles, and the
   burn scan fires ONCE at each column's landing tick — an actor that
   walks into a live flame column afterwards is unhurt, and repeated
   hits on a standing boss need the per-fx throttle pattern. Also note
   `BOSS_FLAG_FIRE_IMMUNE` spares only the fire-column burn
   (`burnTile`); barrel `blastRadius` hits still land. Add per-tick
   burning / true 8-direction lines / solid-blocking when: firewall
   damage-per-stand-time is tuned, or walls must split a line.
