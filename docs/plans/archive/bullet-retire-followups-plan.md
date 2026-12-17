# Plan: follow-ups to the `bullet` keyword retirement

Date: 2026-11-25
Status: resolved 2026-12-16 — all four items closed (F1 parked, F2
ignored, F3 ruled + landed, F4 row landed); archived per the file's own
rule. Original scope: deferred work from
`docs/plans/archive/skill-bullet-payload-plan.md` (§6 out-of-scope + the
retirement §8).

## F1 — `damage=` per skill slot

**PARK 2026-12-16 (maintainer ruling) — and the premise below is
wrong.** Per-bullet damage is already built in: each `SKILL_BULLET`
slot names its own fired `tile` (`bulletSpec_t::tile`), `spawnBullet`
makes the actor carry that tile identity, and the contact handler
applies `addHealth(def.health)` from the actor's own tile def
(`TileDef::health` = damage-to-player, the established
monster/bullet semantic — see `handleBullet`). Two BULLET slots
naming different tiles already deal different damage; there is no
missing per-actor damage channel, and a `damage=` key would have
nothing to override. Revive only on a driver the tile dialect cannot
express (e.g. two slots sharing one tile visual but wanting different
damage — and `tileDefs` is maintainer-external, so that conversation
lives outside this repo). The sketch below is kept as the historical
record of the wrong premise.

The retirement gave each `SKILL_BULLET` slot its own payload
(`bulletSpec_t { tile, algo, sound, ttl }`) but not its own damage: bullet
damage still resolves from `bossData_t::damage` / `damage_special1`
scalars, so a boss with two BULLET slots cannot deal different damage per
projectile. Same argument applies to two `SKILL_SPECIAL1` slots sharing
`damage_special1`.

Sketch (smaller than it looks — the payload plumbing from the retirement
already exists):

- `bulletSpec_t` gains `uint8_t damage;` — but the bullet actor is spawned
  by `spawnBullet` and damages the player through the actor's tile damage
  (`TileDef::damage`), not through a per-actor field. Blocking question:
  bullets carry no per-actor damage channel, so this item needs either a
  damage override on the bullet actor or a decision to keep tile-damage
  semantics and drop F1. Investigate `spawnBullet` → actor → hit path
  before writing any code.
- Parser: `damage=` key in the skill loop, BULLET-only (reuse the
  non-BULLET-key `LOGW` branch), default 0 = "use boss scalar damage" so
  existing ini data is untouched.
- SPECIAL1 side: `handleBossHitboxContact` already takes the slot; swap
  `damage_special1` read for `slot.damage > 0 ? slot.damage :
  bd->damage_special1`.
- `bossSkill_t` is ini-loaded data, never serialized: no
  `ENGINE_VERSION` bump (same ruling as the retirement).

Test pins: `[Multi]` fixture slot gains `damage=`; pin the dealt-delta
value in a `testBossSkillCast`-style scenario, plus a slot-less-defaults
pin. Docs: `docs/spec/gamespec/boss-skills.md` §1/§4 + recipe §1 table.

Drive this when a boss actually needs two different bullet damages.

## F2 — asset-tree ini sweep for the retired keyword

`data/bosses/bosses.ini` (untracked dev tree) is migrated. Any other
ini copies still carrying `bullet ...` lines silently lose that boss's
fire (the keyword now warns as unknown). Known copies:

- `docs/spec/bosses/bosses.ini` — intentionally NOT migrated: it is the
  spec-mirror harness's fixture (`parse.py` / `bossdata_runtime.cpp` are
  independent implementations that still implement the keyword) and its
  tests (`docs/spec/bosses/tests/main.cpp` checks `demon.bullet ==
  TILES_FIREBALL`) assert legacy semantics. Migrating it means porting
  the mirror harness to the slot dialect first. Decide: does the spec
  mirror follow the runtime dialect (port parser + fixture + its tests
  together) or is it frozen as a legacy-format oracle?
- `private/` trees outside this repo (maintainer-owned): the migration
  table in the archived plan §8 is the recipe.

No runtime-code change; only touch this when the mirror harness is
scheduled for an update anyway.

**Disposition 2026-12-16 (maintainer ruling — resolved, ignored):**
`docs/spec/bosses/*` is out of scope — ignore it. No port to the slot
dialect, no maintenance, runtime divergence is not a concern (the
mirror's C++ parser has zero `skill`/slot support). The `private/` trees
stay maintainer-owned; the archived §8 migration table is the recipe if
ever wanted. No repo-side action remains for F2.

## F3 — loader-side flag mirror for SPECIAL1 proximity

The retirement gated `BOSS_FLAG_PROXIMITY_ATTACK` lunges on the
`SKILL_SPECIAL1` slot's rate at runtime; declaring the slot effectively
implies the flag's behavior. The flag bit itself is NOT set at load, so
`getBossData` consumers (tools, the spec mirror, any future animation or
UI code reading `flags`) do not see the implication.

Only build this when a second consumer of the flag appears: in
`BossAccum::build()`, after the skill loop, `if (special1Slot)
d.flags |= BOSS_FLAG_PROXIMITY_ATTACK;` — and note it would then be
indistinguishable from an authored flag when dumped. Deferred per
ponytail: one consumer, gate where the data is.

**Disposition 2026-12-16 (maintainer ruling — resolved, mirror unbuilt):**
`PROXIMITY_ATTACK ≡ SPECIAL1` — the presence of **either** activates the
attack animation. The equivalence lives in the lunge gate itself, not in a
load-time bit mirror: a declared slot governs (rate cadence + phase mask;
`rate=0` still disables, flag or not), a flag-only boss arms
unconditionally — no rate source survives the retirement, so tell-first
and the tell lead + Attack-state length self-throttle the cadence. Landed:
`src/game_ai.cpp` (gate) + `tests/unit/t_game_ai.cpp` (flag-only pin +
rate=0 tie-break pin) + spec `gamespec/boss-skills.md` §3 + recipe brief.
Zero wire change (no `ENGINE_VERSION` bump); trace goldens unmoved
(slot-boss rng stream byte-identical). The mirror stays unbuilt — the
gate-level equivalence is what consumers actually needed.

## F4 — `bossSkill_t::bullet` surface guard

`bulletSpec_t` lives inside `bossSkill_t` (not a protected struct, so the
AGENTS serialized-state rule does not catch it), but the retired keyword
means it is now the *only* bullet payload surface. If `CFrame`-style
"keep compliance documentation current" tracking is ever extended to
bossdata, record the field list (tile/algo/sound/ttl) and the parser's
key set there so accidental surface changes get caught like the frame
contract. Cheap version: a `docs/shared-surface.md` row for
`bulletSpec_t` / skill ini keys. Do alongside the next bossdata change,
not as its own commit.

**Disposition 2026-12-16 (maintainer ruling — landed):** the row was
added to `docs/shared-surface.md` on ruling day (overriding the "fold
into the next bossdata change" timing): field set + parser key set
recorded as an authored-content contract the ENGINE_VERSION rule does
not cover.

## Verification (when any item lands)

```sh
python bin/refresh.py   # only if new test files were added
cmake -B build && cmake --build build
ctest --test-dir build -R "bossdata|game_ai|fx"
```

Spec/compliance hash updates per AGENTS.md after tests pass. Completed
items get struck here with a link to their plan/archive entry; move this
file to `docs/plans/archive/` when all are resolved or rejected.
