# Audit: src/game_ai.cpp
Date: 2026-11-17

## Summary
The file is structurally sound — the deferred-delete (`deletedMonsters` as `std::set<int, std::greater<int>>` + descending erase) and deferred-spawn (`newMonsters`) patterns in `manageMonsters` are correctly designed, and `queueRespawn(int)` bounds-checks properly. However, several kill paths (bullet splash vs. icecube/vamplant, `handleVamPlant`, `pushChain`) fail to consult `deletedMonsters`, which allows double-kills → duplicate respawn entries and map tiles overwritten (PU restored by blast then clobbered to `TILES_BLANK`). `speeds[def.speed]` is an unchecked data-driven stack index. Counts: 0 Critical, 3 High, 7 Medium, 12 Low.

Status (closed 2026-12-23): zero open findings — every High/Medium/Low above
is FIXED, CLOSED by ruling, VERIFIED-not-a-bug, ACCEPTED, or TRIAGED-latent by
ruling (the `spawnBullet` dangle keeps its call-site warning comment; reserve
headroom or return an index if that API ever spreads). The deferred monster/V3
dup extraction was resolved 2026-11-26 (`977e2a1`: single `handleMonsterV3`,
dedup by deletion). Notes verification items, settled 2026-12-23 against
current code: (1) re-death — moot per the 2026-11-18 blast ruling; icecube
overlap — `testHitbox1` (boss.cpp:89) reports per hitbox × per tile with no
cross-box dedup, but the icecube action is self-deduplicating (it deletes the
monster and blanks the tile before the next overlapping box's predicate
re-runs), so one `sustainDamage` + one melt per icecube per tick; (2) same
answer — player damage is `std::max`-idempotent (game_ai.cpp:400), barrel
`fuseBarrel` arms only from `NoTTL` (game.cpp:162); (3) settled by the
2026-11-18 VERIFIED stamp (`addHealth` gates god mode internally); (4) the
hatched actor keeps `frame == ANIMZ_EGG_HATCH_LEN`, but frame is consumed only
in the `TILES_EGG_WHOLE` egg branch (engine_hw.cpp:785, gamemixin.cpp:1307) —
the re-typed dragon never enters it, the non-egg branch ignores frame, and the
egg phase itself is bounded by the `frame < ANIMZ_EGG_HATCH_LEN` guard
(`m_frame` default-inits to 0, actor.h:284), so the stale value is inert.
Moved to `finalized/` per triage §7 step 7.

## Findings

### High
**FIXED 2026-11-17 (BUG-H11):** deleted-count guard added to both branches. **L890-L897, L912-L919: [bug] `handleBullet` icecube/vamplant splash branches call `findMonsterAt` + `queueRespawn(i)` + `deletedMonsters.insert(i)` without the `!deletedMonsters.count(id)` guard that `blastRadius` correctly applies at L754. If the target was already killed earlier this tick (e.g. barrel blast), `queueRespawn` runs a second time (duplicate spawn entries → double respawns) and `m_map.set(pos, TILES_BLANK)` clobbers the PU tile that the blast already restored, permanently deleting the underlying tile. Fix: skip when `deletedMonsters.count(id)`, matching L754.
**TRIAGED 2026-11-17:** latent only; call-site warning comment added. **L387 + L540 (via `handleMonsterV3`): [ub] `spawnBullet` does `m_monsters.emplace_back` (src/game.cpp:1836-1846 confirms vector storage), which can reallocate and dangle the `CActor &actor` reference bound at L387 and passed into `handleMonsterV3`. Today nothing touches `actor` after the `spawnBullet` call (function returns immediately), so it is latent — one added statement after L540 turns this into use-after-free. Note the irony: L453 comments "moved here to avoid reallocation while using a reference", yet this call path still reallocates mid-reference. Fix: reserve headroom for `m_monsters`, or re-fetch by index after spawning.
**FIXED 2026-11-17 (BUG-H11):** deleted set passed in and consulted. **L630-L635: [bug] `handleVamPlant` converts a monster found via `findMonsterAt` with no `deletedMonsters` guard: a monster already marked for deletion this tick is converted to `TYPE_VAMPLANT` and `m_map.set(p, TILES_VAMPLANT)` runs, but the actor is erased at end of `manageMonsters` → orphaned VAMPLANT tile with no actor (and the blast-restored PU tile is overwritten). Fix: same deleted-check; pass the set (or an `isDeleted` predicate) into `handleVamPlant`.

### Medium
**FIXED 2026-11-18: capture is now `&boss`.**
- L214: [bug/perf] Lambda captures `boss` **by value** — `CBoss &boss` is a reference parameter, so `[boss, this, &playerDamage]` deep-copies the entire `CBoss` object (`m_bosses` is `std::vector<CBoss>`, game.h:225) per hitbox callback creation. Only `boss.damage()` (const) is used, so behavior is accidentally correct. Fix: `[&boss, this, &playerDamage]`.
**FIXED 2026-11-18: `boss` capture dropped.**
- L795: [dead] `[boss, &bp, &bossDamage]` — `boss` is never used in the lambda body (only `bp` and `bossDamage`), yet a full `CBoss` copy is made per (boss × blast position). Drop the capture.
**CLOSED 2026-11-18 — DESIGN RULING (maintainer): blast damage applies to
bosses regardless of state, Hidden included; the loop's lack of a state
guard is intentional and now commented in `game_ai.cpp`. Corpse
double-counting was verified impossible (`sustainDamage` fires `justDied`
only on the death transition; repeat Death-state hits are no-ops). Pinned
by `t_game_ai` scenario "hidden boss blast".**
- L786-L803: [bug] (needs verification) `blastRadius` boss damage loop has no `boss.state()` check (unlike `manageBosses` L282/L292, which skip Hidden/Death). A dead boss can absorb splash and re-enter `sustainDamage`; if `sustainDamage` re-triggers death effects (score/state), killing near a corpse double-counts. Verify `CBoss::sustainDamage` and add a state guard.
**VERIFIED 2026-11-18 — NOT A BUG: `CGame::addHealth` gates god mode
internally (`!S_GOD_MODE_TIMER && hurtStage == HurtNone`, game.cpp:934-943),
which is exactly what `isGodMode()` tests. Splash via `addHealth` respects
god mode and also inherits invincibility frames; the explicit `!isGodMode()`
call-site checks guard their extra side effects, not the health math.**
- L743-L747: [bug] (needs verification) Blast splash damages the player via `addHealth(radiusDamage)` with no `isGodMode()` check, while `handleCrusher` (L650), `handleIceCube` (L682) and `handleBullet` (L899) all gate damage on god mode. If `addHealth` does not gate god mode internally, god mode wrongly dies to barrels. Make consistent.
- L400: [ub] **FIXED 2026-11-18** (verified in code: `def.speed < speedCount` short-circuit guard at game_ai.cpp:406; out-of-range defs now treated as always-tick). Original finding: `speeds[def.speed]` — `TileDef::speed` is `uint16_t` from autogenerated data (tilesdefs.h:31) indexing a 9-element stack array with no clamp. Current `src/tilesdata.cpp` values are 0-6, but any tile def with speed ≥ 9 is an out-of-bounds read. Fix: `def.speed < speedCount ? speeds[def.speed] : true` with a `LOGW` (or validate at data load).
- L212: [bug] **FIXED 2026-11-18** (now `getTileDef(m_map.at(...)).type == TYPE_PLAYER`, matching the two sibling hitbox lambdas and all other player-detection sites; stock data unchanged since only tile 02 carries `TYPE_PLAYER`). Original finding: Player contact test hardcodes `m_map.at(...) == TILES_ANNIE2` while every other player-detection site uses `def.type == TYPE_PLAYER` (L615). Any other player tile id (boat/variant frames) is invisible to boss hitbox contact damage. Use the tile type.
- L144-L160: [bug] **FIXED 2026-11-17 (commit `e2ba2c0`; maintainer ruling: fallback runs only when the path AI did not move the boss — one move per tick).** `handleBossPath` gates the fallback on `followPath`'s result (`pathMoved` → early return, game_ai.cpp:147); `t_game_ai` "boss path" asserts exactly 1 half-tile advance per gated tick. Original finding: `handleBossPath` ran the fallback chase movement unconditionally after `boss.followPath()` may already have moved the boss this tick — potential double-move per tick when a path algo is active.

### Low
- L44: [dead] **FIXED 2026-11-18** (entry deleted from the anonymous enum; zero references confirmed). Original: `RESPAWN_FACTOR = 10` is declared and never referenced anywhere in `src/`.
- L523: [dead] **RESOLVED 2026-11-26 (commit `977e2a1`)** — no longer dead: `manageMonsters` now dispatches `TYPE_MONSTER` through `handleMonsterV3` too, so the `TYPE_MONSTERV3 || TYPE_GHOST` guard is load-bearing (it makes legacy monsters skip pathfinding/bullet spawning and fall through to the wander tail). DO-NOT-REMOVE comment added in source. Original: `if (actor.type() == TYPE_MONSTERV3)` inside `handleMonsterV3` is always true — the only caller dispatched on exactly that type (L407).
- L533-L534: [dead] **FIXED 2026-11-18** (folded into `const JoyAim aim = actor.getAim();`; the `setAim(getAim())` round-trip was a pure self-assign). Original: `JoyAim aim = actor.getAim(); actor.setAim(aim);` is a no-op get/set round-trip.
- L859-L860: [dead] **FIXED 2026-11-18** (commented-out `canMove` block deleted from `handleBullet`). Original: Commented-out code block. Delete (git remembers).
- L890, L912: [bug-fragility] **FIXED 2026-11-18** (both inner lookups renamed to `victim` — icecube and vamplant branches). Original: Inner `int i = findMonsterAt(...)` shadows the parameter `i` (the killer's index). Currently correct only because the outer `i` was already inserted at L874.
- L771, L917: [bug] **FIXED 2026-11-18** (`SFX_EXPLOSION0`→`SFX_EXPLOSION0_TIMEOUT`, `SFX_EXPLOSION1`→`SFX_EXPLOSION1_TIMEOUT`; all `_TIMEOUT`s equal 10 so zero behavior change). Original finding: Copy-paste timeout constants: `SFX_EXPLOSION0` paired with `SFX_EXPLOSION6_TIMEOUT` (L771) and `SFX_EXPLOSION1` with `SFX_EXPLOSION6_TIMEOUT` (L917). Harmless today only because all explosion timeouts equal 10 (gamesfx.h:53-57); pair each sfx with its own `_TIMEOUT`.
- L713-L717: [ub] **FIXED 2026-11-18** (both loops use `int i` against `const int r = static_cast<int>(radius)`; no `size_t` negation remains). Original: `index.emplace_back(-radius + i)` negates a `size_t` (unsigned wraparound, then narrowing to int). Works on two's complement but should just take `int radius`.
- L738-L739: [bug] **RULLED 2026-11-18: falloff curve ACCEPTED as-is** (full damage Manhattan <= 3, then `damage/(manhattan/2)`); code comment added. Only the redundant `abs()` on `distance` was dropped — the `abs()` on `radiusDamage` is load-bearing (caller passes negative `def.health` deltas; positive stored splash is required by `sustainDamage`'s negative-heal guard; caught by `testHiddenBossBlast` when briefly removed). Original finding: Distance falloff `(abs(tx)+abs(ty))/2` integer-divides, so all offsets with Manhattan distance ≤ 3 deal full damage (adjacent tiles compute distance 0 → full `damage`), and `std::abs(distance)` is redundant on a non-negative value. Likely not the intended ramp.
- L195: [error-handling] **FIXED 2026-11-18** (`LOGI("bullet path algo")` removed; `startPath` call untouched). Original: fires once per boss shot — log spam on the hot path.
- L95, L130-L133: [error-handling] **ACCEPTED AS-IS 2026-11-18** — these conditions indicate broken level data or a permanently cornered boss; the log flood *is* the diagnostic, and throttling is machinery a runtime-log reader can grep instead. Original: `LOGW`/`LOGE` inside per-tick paths (blocked spawn attempt, out-of-bounds player) will flood logs when the condition persists.
- L494, L563, L610: [shrink] **FIXED 2026-11-18** (all three loops now `i < std::size(g_dirs)`; `<iterator>` included). Original: `i < sizeof(g_dirs)` only works because `JoyAim : uint8_t` (joyaim.h:23) makes sizeof == count; it silently reads OOB if the underlying type widens.
- L881-L883: [shrink] **FIXED 2026-11-18** (comment corrected to "aim blocked (wall/edge): the bullet did not advance onto a tile"). Original: Comment "coordonate outside map bounds" (typo, and wrong): the condition `translate(...) == actor.pos()` means movement blocked at a wall/edge, not out-of-bounds.
- L120-L121, L165-L166, L295-L296: [shrink] **FIXED 2026-11-18** (all three sites now derive `bx`/`by` from `boss.worldPos()`). Original: `boss.x()/2, boss.y()/2` is re-derived in three functions; `CBoss::worldPos()` (boss.h:81) already provides it.
- L472-L508 vs L553-L576: [shrink] **RESOLVED 2026-11-26 (commit `977e2a1`)** — deduplicated by deletion instead of extraction: `handleMonster` removed; `manageMonsters` dispatches `TYPE_MONSTER`/`TYPE_MONSTERV3`/`TYPE_GHOST` to the single `handleMonsterV3`, whose type guard routes legacy monsters past the pathfinding block to the shared wander tail. Original: `handleMonster` and `handleMonsterV3` duplicated the identical sticky/damage + patrol + AI_FOCUS block (~35 lines). Extract one shared tail helper.
- L978-L984: [error-handling] **FIXED 2026-11-18** (`LOGW("queueRespawn: monster index %d out of range")` added before `return false`). Original: `queueRespawn(const int)` returns false silently on out-of-range index.

## Notes
- Runtime verification needed for: (1) `CBoss::sustainDamage` re-death behavior against dead bosses (Medium L786 finding) and per-hitbox-tile repeat damage when two hitboxes overlap one icecube tile (L237-L242 applies `ICE_CUBE_DAMAGE` per `HitResult` even when the monster lookup already returned INVALID); (2) whether `testHitbox1` reports the same map position once per overlapping hitbox (drives both the double-damage question above and the L214 repeat player damage — player damage is protected by `std::max` so it is fine); (3) whether `addHealth` internally honors god mode; (4) whether `handleEgg` leaving `frame >= ANIMZ_EGG_HATCH_LEN` on the newly typed actor (L817-L823) causes out-of-range sprite frames downstream.
- `spawnBullet` (L91-L116) hands out a raw `CActor*` into the `m_monsters` vector; `handleBossBullet` uses it safely today (L188-L197, no intervening push). Any future code between spawn and use that touches `m_monsters` invalidates it — consider returning an index instead if this API spreads.
- `m_spawns` entries with `active == 0` are never pruned (L54-L89); bounded by level lifetime, acceptable, but a `std::erase_if` at level load would keep the vector tidy.
- Interplay: `shadowActorMove` (game.cpp:1868) requires the actor to have a live grid entry to move at all; the deferred-delete design leaves dead entries in `m_monsterGrid` until end-of-tick rebuild, which is precisely why the missing `deletedMonsters` guards (High findings) reach "live" indices of already-dead actors.
