# next level modified
   

if state `NEXT_LEVEL_UUID` then the next level in sequence will be the level designated by that UUID unless that UUID is unknown or invalid.


if state `CHUTE_LEVEL_UUID` then the chute target level in sequence will be the level designated by that UUID unless that UUID is unknown or invalid.


# implementation

Status: PLANNED — no code yet. Verified against `src/` at HEAD `5415c6f` (2026-12-26).

## Current flow (verified)

- Every level advance funnels through `CGame::nextLevel()` (`src/game.cpp:732`):
  sequential `++m_level` with wrap to 0 at the archive end. Callers:
  - `CGameMixin::runPendingSwitch()` — `PENDING_NEXT` (normal exit) and
    `PENDING_CHUTE` (chute exit, then `MODE_CHUTE`);
  - `CRuntime::manageLevelSummary()` → `CGameMixin::nextLevel()` (summary resume).
  One choke point — the change lands entirely inside `CGame::nextLevel()`.
- A chute transition is identifiable at that moment: `m_gameStats->get(S_CHUTE)`
  is still 1 (set on chute-tile touch, `game.cpp:425`; only cleared by
  `resetStats()` inside the *next* `loadLevel()`).
- Per-map identity: the `STATE_UUID` string state (`statedata.h:37`). The
  current level's states are readable via `m_map.states()` (`loadLevel()`
  copies the archive map, states included). Archive maps expose
  `statesConst()` (`map.h:111`).
- `CStates::setS(k, "")` erases the key and `getS()` returns `""` when
  absent (`states.cpp:29-56`) → "state present" ≡ non-empty string; no
  empty-string special case needed.

## Design

1. **Helper** — `CGame` private: `int levelIndexForUUID(const std::string &uuid) const`.
   Null-archive guard; linear scan of `m_mapArch` comparing
   `at(i)->statesConst().getS(STATE_UUID)`; first match wins; `-1` when the
   uuid is empty or unmatched. `LOGW` on a non-empty unmatched uuid
   (unknown → fallback is logged, never fatal).
2. **`CGame::nextLevel()`** — pick the override key by transition type:
   `S_CHUTE != 0 ? CHUTE_LEVEL_UUID : NEXT_LEVEL_UUID`, read from
   `m_map.states()`. If `levelIndexForUUID()` resolves (`>= 0`) →
   `m_level = idx`; otherwise keep the existing sequential + wrap logic.
   The two `addPoints()` lines stay untouched.
3. **`statedata.cpp`** — add `DEF(NEXT_LEVEL_UUID)` and `DEF(CHUTE_LEVEL_UUID)`
   to `g_keyOptions` (the enum values already exist). Labels feed the
   mapzutil report (`itools/mapzutil/src/main.cpp:98`) and the
   `t_statedata` duplicate/name checks cover the new rows for free.

## Decisions (defaults — reject any in review)

- **D1** Chute transitions consult `CHUTE_LEVEL_UUID` only; normal transitions
  consult `NEXT_LEVEL_UUID` only. A level carrying both keys uses the right
  one per transition type.
- **D2** "Unknown or invalid" = empty/absent state or no archive map carries
  the uuid → sequential fallback (+ `LOGW` for the non-empty case). A
  self-referencing uuid resolves to the current level — the author's choice,
  not rejected.
- **D3** Exact, case-sensitive string compare. Runtime `getUUID()`
  (`shared/helper.cpp:60`) emits lowercase v4; authors copy from the same
  source.
- **D4** Duplicate `STATE_UUID` values in an archive → lowest index wins.

## Non-goals / serialization

- No `CMap`/`CActor`/`CLayer` member changes; the new state keys ride the
  existing generic `CStates` read/write → **no `ENGINE_VERSION` bump**
  (AGENTS.md rule: behavior-only member-function changes).
- No savegame/recorder format change (`m_level` persists as today).
- No config knob, no editor UI work (mapzutil is report-only here).

## Steps

1. `src/statedata.cpp`: two `DEF` lines.
2. `src/game.h`: declare the private helper.
3. `src/game.cpp`: helper + `nextLevel()` override branch.
4. Tests (below); wire the new test name into `tests/CMakeLists.txt`
   (`t_game` suite list) per the existing `add_test_suite` pattern.
5. `cmake -B build && cmake --build build`, `ctest --test-dir build`;
   then compliance doc refresh (coverage/checklist hashes) per AGENTS.md.

# tests

New `testNextLevelUUID()` in `tests/unit/t_game.cpp`, modeled on
`testLevelBounds()` (same fixture style: singleton `CGame::getGame()`,
save/restore level/mode/arch; synthetic `CMapArch` of three
`CMap(MAP_SIZE, MAP_SIZE)` maps — no `.mapz` needed).

Fixture: inject `STATE_UUID` = `"uuid-a"/"uuid-b"/"uuid-c"` into maps 0/1/2;
`setMapArch` + `setLevel(0)` + `loadLevel(CGame::MODE_IDLE)` so `m_map`
carries the injected states; drive transitions with `nextLevel()`.

Cases:

1. `NEXT_LEVEL_UUID` on level 0 → `"uuid-c"` → `level() == 2` (jump).
2. Backwards jump: from level 1, uuid → `"uuid-a"` → `level() == 0`.
3. Unknown uuid string → sequential fallback (0 → 1).
4. No state at all → sequential (pins current behavior).
5. Wrap preserved: at the last index with absent/unknown uuid → `0`.
6. Chute (`stats().set(S_CHUTE, 1)` first, reset after):
   a. `CHUTE_LEVEL_UUID` → designated target;
   b. both keys present → chute key wins (D1);
   c. only `NEXT_LEVEL_UUID` present → sequential (chute key absent).
7. Duplicate `STATE_UUID` across maps → lowest index wins (D4).

`t_statedata` needs no new case: its uniqueness/name checks run over
`g_keyOptions` automatically once the two `DEF` rows land.

## Done criteria

- Build clean (no pedantic warnings), full `ctest` green.
- Compliance docs (`docs/compliance/`) refreshed with the new SHA256s *after*
  the test run.
- Plan moved to `docs/plans/archive/` + README tombstone per AGENTS.md.
