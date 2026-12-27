# Hunter traits — per-character implementation plan

Status: **IMPLEMENTED 2026-12-27 — all decisions closed (D1, D3 ruled;
D4, D5 adopted unopposed); §3 code + §6 tests landed (`t_game.cpp:
testHunterTraits`), full ctest 159/159 green, commit pending. Open:
manual in-game eyeball.** Supersedes the §5 wiring sketch of
`professional-ui-ux-plan.md` (whose P2 landing shipped the trait line as
display only).

## 1. Spec (maintainer, 2026-12-26/27)

| Hunter (userID = `data/game.cfg [users]` index) | Trait | Mechan |
|---|---|---|
| Annie (0) | extra life (6 lives) | run-start lives = `ID_DEFAULT_LIVES` + 1 → 6 at the shipped default 5 (`valstore.cpp:71`); composes with hardcore (`setDefaultLives(1)` → 2), see D4 |
| Lisa (1) | sugar rush meter starts at lv3 | seed `S_SUGAR_LEVEL = 2` at revive — HUD "Lvl" prints `S_SUGAR_LEVEL + 1` → displays "Lvl 3" (D1 ruled 2026-12-27) |
| Alana (2) | +1 shield when she revives | seed `S_SHIELD = 1` in `resetStatsUponDeath()` — maintainer clarification 2026-12-27: "always +1 shield when she revives"; **not** a cap change (D2 closed) |
| Paul (3) | starts each level with 3 bombs | `S_BOMB` top-up `max(S_BOMB, 3)` at every level start (D3 ruled 2026-12-27) |

## 2. Current state (verified against `src/` @ HEAD `8711cf3`, 2026-12-27)

- **Traits are display only.** `engine.cpp:562-590` (`drawUserMenu`) draws
  a static index-keyed string table (`engine.cpp:573-578`); its own comment
  says "trait consumption is not wired yet". Lisa's row is already stale
  ("SUGAR RUSH +50%" vs the new lv3 spec) — the divergence class this plan
  removes by making one table feed both display and seeds.
- **userID identity.** `[users]` order in `data/game.cfg:92-96` is Annie,
  Lisa, Alana, Paul; `initUserMenu()` stamps menu userData = index
  (`runtime.cpp:2600-2612`); the only `setUserID()` call site is the
  `MENU_ITEM_SELECT_USER` handler (`runtime.cpp:2341-2349`). `S_USER` is
  persisted through `CGameStats` serialization.
- **Lives** are a `CGame` member, not a stat: seeded in the ctor
  (`game.cpp:119`) and `restartGame()` (`game.cpp:812`) from
  `m_defaultLives` (valstore `ID_DEFAULT_LIVES` = 5; hardcore override
  `setDefaultLives(1)` at `runtime.cpp:1968`); spent in `killPlayer()`
  (`game.cpp:1638`); game over at 0 (`game.cpp:1647`); serialized
  (`game.cpp:1839`/`2050`). `setLives()`/`defaultLives()` are public
  (`game.h:190`/`291`).
- **Per-life reset point:** `resetStatsUponDeath()` (`game.cpp:820-827`)
  zeroes `S_SUGAR`, `S_SUGAR_LEVEL`, `S_SHIELD`, `S_BOAT`, `S_BOMB`.
  Called from `restartLevel()` (death, `game.cpp:794-799`),
  `restartGame()` (`game.cpp:805-814`) and `setupTitleScreen()`
  (`runtime.cpp:1751`).
- **Level-load reset** `resetStats()` (`game.cpp:890-919`) does **not**
  touch sugar/shields/bombs: those carry across level progression by
  design (R12: carried bombs die on death only, `game.cpp:826`).
- **`loadLevel()` (`game.cpp:642-727`) is the universal level-start
  chokepoint** — menu new game (after selection), death restart
  (`CGameMixin::restartLevel` → `beginLevelIntro(MODE_RESTART)` →
  `gamemixin.cpp:1400`), level progression, timeout, headless `init()`.
- **Sugar mechanics:** `S_SUGAR` counts fruit cubes toward
  `MAX_SUGAR_RUSH_LEVEL` (5, `game.h:95`); the rush fires at max cubes
  (`game.cpp:478-487`): `S_SUGAR_LEVEL = min(inc, 5)` and rush duration
  = `ID_SUGAR_RUSH_BASE_DELAY` (200) `* 1.5 * sugarLevel`. HUD "Lvl %d"
  prints `S_SUGAR_LEVEL + 1` (`engine_hw.cpp:703`, `engine_sw.cpp:1700`).
- **Shield mechanics:** pickup capped at `ID_MAX_SHIELDS` = 2
  (`game.cpp:448-453`); mitigation `hp * (maxFactor - shields) *
  (1 + skill) / maxFactor` with `maxFactor = max(ID_MAX_FACTOR=4,
  ID_MAX_SHIELDS+1)` and shields clamped to `ID_MAX_SHIELDS`
  (`game.cpp:1477-1485`); HUD "SHIELD %d%%" = 25 × `S_SHIELD`
  (`engine.cpp:1013`). A seeded 1 shield needs **no formula change**.
- **Bombs:** `S_BOMB`, cap `ID_BOMB_CAP` = 9 (`game.cpp:199`), carried
  across levels, zeroed on death.
- **Ordering trap (the crux):** the menu NEW GAME flow runs
  `game.restartGame()` + `resetStatsUponDeath()` **before** `setUserID()`
  (`runtime.cpp:2290-2294` → selection at `:2344`). Trait seeding keyed
  on `S_USER` at those points would see the *previous* run's hunter (or
  0 = Annie on first launch). The game-over auto-replay path
  (`gamemixin.cpp:148-177` → `CGameMixin::restartGame`) keeps `S_USER`
  (stats are not cleared for it), so it is consistent there.
- **valstore has no setter** (`valstore.h:83-89`) and is a global JSON
  ledger — traits must not mutate it (leaks across runs/hunters, the
  §5 sketch's own warning). No new valstore constants are needed: the
  trait values live in the table below.

## 3. Design

### 3.1 One trait table (`src/game.h` + `src/game.cpp`)

```cpp
struct HunterTrait
{
    const char *label; // select-screen trait line
    int livesDelta;    // added to defaultLives() at run start
    int sugarLevel;    // S_SUGAR_LEVEL seed at revive (0 = none)
    int bombs;         // S_BOMB seed at revive + level-start floor
    int shields;       // S_SHIELD seed at revive
};
const HunterTrait &hunterTrait(int userID); // zeroed row for unknown ids
```

Rows in `[users]` order:

| idx | label | lives | sugar | bombs | shields |
|----|-------|-------|-------|-------|---------|
| 0 Annie | `TRAIT: +1 LIFE` | 1 | 0 | 0 | 0 |
| 1 Lisa | `TRAIT: STARTS AT SUGAR LVL 3` | 0 | 2 | 0 | 0 |
| 2 Alana | `TRAIT: +1 SHIELD` | 0 | 0 | 0 | 1 |
| 3 Paul | `TRAIT: STARTS WITH 3 BOMBS` | 0 | 0 | 3 | 0 |

`drawUserMenu()` (`engine.cpp:573-584`) replaces its static string table
with `hunterTrait(menu.index()).label` — display and seeds can never
drift apart again. Unknown/added hunters (cfg grows past 4) get the
zeroed row: no trait, empty-safe label.

### 3.2 Seed points

1. **Lives (Annie).** `restartGame()`: `m_lives = defaultLives() +
   hunterTrait(getUserID()).livesDelta` — correct for the game-over
   replay path (`S_USER` persists). The ctor seed stays plain
   (pre-selection placeholder). **PLUS** the SELECT_USER handler
   re-seeds after `setUserID()` (`runtime.cpp:2344`):
   `setLives(defaultLives() + hunterTrait(userID).livesDelta)` — this is
   the ordering-trap fix for menu new game. (DRY option: a tiny private
   `seedLivesForHunter()` called from both sites; the formula is one
   line either way.)
2. **`CGame::seedHunterLoadout()`** (new, public — runtime calls it):
   overwrites `S_SUGAR_LEVEL`, `S_BOMB`, `S_SHIELD` to the confirmed
   hunter's table values. Called from:
   - the **tail of `resetStatsUponDeath()`** (after the zeroes) —
     covers death revive, game restart, title reset;
   - the **SELECT_USER handler** right after `setUserID()` — overwrites
     whatever the stale-user seed left (e.g. previous run was Lisa →
     `S_SUGAR_LEVEL` 2 must not ride into a Paul run).
   It must **not** touch `m_lives`: a revive must not refund lives
   (`killPlayer()` decrements before `restartLevel()` runs).
   Bombs stay in the loadout even though `loadLevel()` floors them (§3.2
   item 3): `CGameMixin::restartGame()` orders `beginLevelIntro()`
   (→ `loadLevel`) **before** `setupTitleScreen()` (→
   `resetStatsUponDeath`, `gamemixin.cpp:594-603`), so the title-reset
   zeroing would otherwise leave Paul at 0 bombs until his next level
   load. Both sites converge on 3.
3. **Paul's per-level floor.** In `loadLevel()` after `resetStats()`
   (`game.cpp:723`): `S_BOMB = std::max(S_BOMB, trait.bombs)` — a no-op
   for every other hunter (floor 0); for Paul it guarantees ≥ 3 at each
   level start while preserving carried surplus (D3 ruled: top-up).
   Covers progression, revive (`MODE_RESTART`), new game and
   timeout restarts through the one chokepoint.
4. **Save/load untouched.** `S_USER`, the stats and `m_lives` are
   already persisted; `load()` restores mid-run state and traits are
   not re-applied (correct — a loaded run keeps its saved numbers).

### 3.3 No serialization change → no `ENGINE_VERSION` bump

No `CActor`/`CMap`/`CLayer` data-structure change, no serializer/deserializer
change, no new stat keys (AGENTS.md BUG-H12 trigger not hit). Traits are
derived at seed time from the already-persisted `S_USER`.

### 3.4 Effect notes (spec magnitudes, not rebalanced here)

- Lisa at internal level 2: first rush incs to 3 → 900 ticks vs the
  default 300 (3×), and she reaches the level cap (5) after 3 rushes
  instead of 5. Duration is the only mechanical knob (`game.cpp:482-484`).
- Alana: revives with 25 % mitigation on normal hits (poison still
  bypasses, spec P8); she can still pick one more shield (cap 2).
- Paul: 3 free bombs per level against cap 9; throws unchanged.
- Annie: one extra death per run (hardcore: 2 lives instead of 1).

## 4. Decisions (all closed 2026-12-27)

- **D1 (Lisa): CLOSED 2026-12-27** — internal `S_SUGAR_LEVEL = 2`, HUD
  displays "Lvl 3" (first rush 900 ticks; level cap after 3 rushes). The
  cube reading (`S_SUGAR = 3`) was rejected: "lv" matches the HUD `Lvl`
  label, not the "YUMMY n/5" cube banner.
- **D2 (Alana): CLOSED** by maintainer clarification 2026-12-27 — revive
  seed (`S_SHIELD = 1` in `resetStatsUponDeath()`), not a per-user cap
  raise. (A cap 2→3 for her alone would need per-user clamps at
  `game.cpp:450`, `:1480` and `:1483` — rejected as plumbing for no
  gameplay gain.)
- **D3 (Paul): CLOSED 2026-12-27** — top-up `max(S_BOMB, 3)`: literal
  "starts with 3" as a floor, keeps the existing carry-across-levels
  design (a carried surplus, e.g. 7, survives into the next level).
- **D4 (Annie): adopted as recommended 2026-12-27 (unopposed)** — lives
  **delta**: "+1 LIFE" stacks on whatever `defaultLives()` is (valstore
  retune, hardcore) — not absolute 6 in the table.
- **D5 (table home): adopted as recommended 2026-12-27 (unopposed)** —
  **hardcoded C++ table**: four fixed shipped hunters; no config for
  values that never change; the §5 sketch's `game.cfg [users]` delta
  parsing is plumbing with no present consumer. Revisit only if hunters
  become moddable.

## 5. Files touched

| File | Change |
|------|--------|
| `src/game.h` | `HunterTrait` struct + `hunterTrait()` + `seedHunterLoadout()` declarations |
| `src/game.cpp` | table + rows; `seedHunterLoadout()`; tail call in `resetStatsUponDeath()`; lives formula in `restartGame()`; bomb floor in `loadLevel()` |
| `src/runtime.cpp` | SELECT_USER handler (`:2341-2349`): `seedHunterLoadout()` + lives re-seed after `setUserID()` |
| `src/engine.cpp` | `drawUserMenu()` label table → `hunterTrait().label` (drops the stale Lisa row) |
| `tests/unit/t_game.cpp` | new seed tests + fallout fixes (§6) |
| `data/game.cfg`, `data/valstore.json` | **untouched** (D5 recommended; no new constants) |

## 6. Test plan

New asserts in `t_game.cpp` (headless, per AGENTS.md one runnable check
per branch):

1. Annie: `setUserID(0)` + `restartGame()` → `lives() == 6`;
   hardcore compose: `setDefaultLives(1)` → `restartGame()` → 2.
2. Lisa: `setUserID(1)` + `resetStatsUponDeath()` → `S_SUGAR_LEVEL == 2`
   (D1 ruled).
3. Alana: `setUserID(2)` + `resetStatsUponDeath()` → `S_SHIELD == 1`.
4. Paul: `setUserID(3)` + `resetStatsUponDeath()` → `S_BOMB == 3`;
   carry floor: `S_BOMB = 5` survives `loadLevel()`; `S_BOMB = 0` → 3.
5. Revive spends lives: `killPlayer()` → `restartLevel()` → lives stays
   decremented (loadout seed must not refund).
6. Unknown userID (e.g. 4): all-zero row, `hunterTrait()` safe.
7. Stale-user fix: Lisa run → `setUserID(3)` (Paul) →
   `seedHunterLoadout()` → `S_SUGAR_LEVEL == 0`, `S_BOMB == 3`.

Fallout audit (headless default `S_USER = 0` = Annie, so her +1 changes
lives expectations): `t_game.cpp:883-898` (livesBefore / restartGame /
setLives restore), `t_engine.cpp:404`/`:924` (savedLives),
`t_gamemixin.cpp:589` (`setUserID(1)` — Lisa; check sugar-meter asserts
after, `:764` restores the id), `t_gamemixin.cpp:988-999` (lives draw).
Update expectations where the new behavior is intended; keep every test
restoring `S_USER`/lives it touches.

Verification loop (AGENTS.md): `cmake -B build && cmake --build build`,
full `ctest --test-dir build` green before claiming verified; clang-format
(Microsoft style) on touched files; check `docs/compliance/` modules
covering lives/sugar/shield/bomb seeding and refresh their checkpoint
rows **after** the tests pass (never before).

## 7. Out of scope

- Weaknesses (the §5 deferred idea — only if playtesting shows one
  hunter dominating).
- cfg-driven traits / JSON-tunable trait values (D5) — add `ID_HUNTER_*`
  valstore constants only if the maintainer wants them tunable.
- Save-format changes, `ENGINE_VERSION` bumps (§3.3).
- Balance rebalance of the spec magnitudes (§3.4 notes only).
