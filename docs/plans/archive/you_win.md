# victory screen

Status: **implemented 2026-12-26** — all six sections below landed, ctest
156/156 green. Two implementation-time additions (§7). Recipe:
`docs/briefs/victory-screen.md`.

## new flow

- add new mode   `MODE_YOU_WIN`  to game.h — **already present** (game.h:90),
  declared but referenced nowhere else yet.
- modify drawlevelintro with new text "YOU WIN" in large yellow font
-  `MODE_YOU_WIN` moves you to the `Hall of Heroes` to record your score if you qualified. recorded level is the final level played.
- `hall of record` to play victory theme. (= the Hall of Heroes screen; the
  theme starts at the banner and carries through the board until the title
  screen resumes the title theme.)
- return to title screen

## implementation plan

Traced 2026-12-26 against the current tree. Every level advance funnels
through `CGameMixin::nextLevel()` (gamemixin.cpp:558) — from the exit
transition (`runPendingSwitch` PENDING_NEXT/PENDING_CHUTE, gamemixin.cpp:540/551)
and from the level-summary continue (runtime.cpp:2920). One hook there covers
all three.

### 1. Victory trigger — `CGame::nextLevel()` (game.cpp:763, game.h:153)

The "final level completed in order" case is exactly the current wrap branch
(`m_level = 0`). Change `void nextLevel()` to `bool nextLevel()`:

- target uuid resolved → jump, return `false` (unchanged).
- not last index → `++m_level`, return `false` (unchanged).
- last index, no target → **do not wrap**; return `true`. `m_level` stays on
  the final level so `rankUserScore()` (gamemixin.cpp:647, records
  `m_game->level() + 1`) writes the level actually played.

Sole production caller is the mixin (gamemixin.cpp:564); tests call it in
t_game.cpp (see §5). No serialized state changes → **no ENGINE_VERSION bump**
(behavior-only, per AGENTS.md).

### 2. YOU WIN banner — both backends

`Engine::drawLevelIntro` (engine.cpp:248) and `EngineSW::drawLevelIntro`
(engine_sw.cpp:1376) are mirror implementations; change both identically:

- switch case: `MODE_YOU_WIN` → `strncpy(t, "YOU WIN", sizeof(t))`.
- headline flag (engine.cpp:282, engine_sw.cpp:1410): add `MODE_YOU_WIN` →
  3x scale when it fits ("YOU WIN" = 7·8·3 = 168 px; fits the 320 px default
  and the 256 px test frame). Yellow is already the banner color.
- hint line (engine.cpp:295, engine_sw.cpp:1424): exclude `MODE_YOU_WIN`
  exactly like `MODE_GAMEOVER` — terminal screens carry no gameplay hint.

### 3. Flow — mixin + mainLoop + paint dispatch

`CGameMixin::nextLevel()` (gamemixin.cpp:558): capture the bool; on victory
skip `beginLevelIntro()`/`openMusicForLevel()` (no level to load — the run is
over) and instead:

```
m_game->setMode(CGame::MODE_YOU_WIN);
changeMoodMusic(CGame::MODE_YOU_WIN);   // victory theme
startCountdown(COUNTDOWN_INTRO);
```

(`CGame::nextLevel()` already banked the level bonus + health into the score
before returning, so the Hall entry qualifies on merit.)

`CGameMixin::mainLoop()` (gamemixin.cpp:124):

- add `case CGame::MODE_YOU_WIN: [[fallthrough]];` to the countdown group
  (gamemixin.cpp:133–141) — the group's top already decrements `m_countdown`
  for every mode except CLICKSTART/TITLE (gamemixin.cpp:117).
- widen the game-over branch condition (gamemixin.cpp:146) to
  `MODE_GAMEOVER || MODE_YOU_WIN`. The shared body then does exactly what the
  plan asks: `!m_hiscoreEnabled` → `restartGame()` (which ends on the title
  screen via `setupTitleScreen()`); else load scores, `rankUserScore()`,
  `m_recordScore = rank != INVALID`, dwell `ID_HISCORE_DELAY`, →
  `MODE_HISCORES` (Hall of Heroes), Android `MODE_NEW_INPUTNAME` block
  unchanged. The existing HISCORES exit (`restartGame()` when not recording,
  gamemixin.cpp:169–176) already returns to the title after the board, so
  "return to title screen" needs no new code.

Paint dispatch (runtime.cpp:187): add `case CGame::MODE_YOU_WIN:` to the
`drawLevelIntro()` group (runtime.cpp:189–197). Without it the switch falls
through and paints nothing.

### 4. Victory theme

- `CRuntime::changeMoodMusic` (runtime.cpp:2928): add
  `MODE_YOU_WIN` → `openMusic(m_config["victory_theme"])`, mirroring
  `gameover_theme`. Missing key → empty string → `openMusic` no-ops (safe).
- `data/game.cfg` `[config]`: `victory_theme   "EdKoo - Victory Theme.ogg"`
  — the file exists in `data/musics/` and `setup/data/musics/` already.
- `packages/bin/compliance.py:46`: add `config["config"]["victory_theme"]` to
  `music_used` so the attribution report keeps tracking it like the other
  two theme keys (else it prints "not referenced in config").

### 5. Tests

1. **t_game.cpp** `testNextLevelUUID` case 5 (lines 1027–1030) pins the old
   wrap: re-pin as victory — `begin(2, false)` → `nextLevel()` returns
   `true`, level stays 2. Add one negative pin (a non-final index returns
   `false`) so the bool contract is tested in both directions.
2. **t_engine.cpp** `test_engine_screens` (after the GAMEOVER block,
   ~line 964): `MODE_YOU_WIN` → `expectFont(0, "YOU WIN", YELLOW, ...)`,
   `scaleX == 3`, `fonts.size() == 1` (hint skipped, mirrors the GAMEOVER
   assertion at 320 px width).
3. **t_gamemixin.cpp** intros table (lines 1305–1312): add
   `{CGame::MODE_YOU_WIN, 1, 80}` — "YOU WIN" at 3x spans x 44–211, y 40–63
   in the 256×104 frame, so the `px(x, 44)` probe hits; the loop's event/
   timer reset assertion holds (SW tail is unconditional).
4. **t_gamemixin.cpp** new victory-flow test: expose `nextLevel` on
   `TestRuntime` (same `using` pattern as `beginLevelIntro`, line 75).
   Synthetic 3-map archive (testNextLevelUUID setup), final level, fixture
   installed, `clearScores()` + `enableHiScore()`:
   - `rt.nextLevel()` → mode `MODE_YOU_WIN`, level still final, score ≥ 500
     (level bonus banked by `CGame::nextLevel()`).
   - drain `rt.mainLoop()` (bounded loop, `ID_INTRO_DELAY` = 72) →
     `MODE_HISCORES`, `scoreRank_() != INVALID`, and
     `scoreAt_(scoreRank_()).level == final + 1` — pins "recorded level is
     the final level played".
   - second instance with hi-scores disabled → drain → `MODE_TITLE`
     (restartGame leg). Stop before the name-entry swamp: the desktop
     `inputPlayerName()` completion path is existing GAMEOVER-shared code.

### 6. Docs & compliance ritual (post-implementation)

- New brief `docs/briefs/victory-screen.md` (mode flow + both-backend banner
  mirror rule) + one line in `docs/briefs/README.md`. No existing brief covers
  this (checked 2026-12-26).
- `cmake -B build && cmake --build build` + `ctest --test-dir build`
  (or `itools/run_tests.py`); flip the `[x]` boxes for the touched files in
  `docs/compliance/src-checklist.md`, then `python3 itools/gen_compliance.py`
  (hashes: game.cpp, gamemixin.cpp, engine.cpp, engine_sw.cpp, runtime.cpp).
  Never bump a hash before testing.
- Move this file to `docs/plans/archive/` once implemented (AGENTS.md rule).
- No CMake refresh needed (no new src/tests files); no spec module lists the
  GameMode enum (checked docs/spec/ + gamespec/).
- Suggested commit: `feat: YOU WIN victory screen -> Hall of Heroes -> title`,
  staging data/game.cfg + compliance.py with the feature, not with doc edits.
- At commit time: check github-ci workflows for deprecated runners/typescript
  modules (AGENTS.md).

### Decisions worth a veto

- **Wrap branch repurposed**: the old "final level → loop to level 1" behavior
  is replaced by victory. It had no other production consumer (the mixin was
  the only caller and always reloaded afterwards). t_game case 5 re-pinned.
- **Title return reuses `restartGame()`** (the codebase's existing
  HISCORES→title mechanism) rather than a bare `setupTitleScreen()` — resets
  run state and matches the game-over leg byte-for-byte.
- **Victory screen skips the hint line** (mirrors GAMEOVER), not specified in
  the original plan; say so if hints should show.

## Implementation addendum (2026-12-26)

Two things the plan did not anticipate, both landed:

1. **PENDING_CHUTE guard** (`runPendingSwitch`, gamemixin.cpp): a chute exit on
   the final level calls `nextLevel()` → victory, then the old code unconditionally
   set `MODE_CHUTE`, clobbering the banner. Added
   `if (m_game->mode() == CGame::MODE_YOU_WIN) break;` after the `nextLevel()`
   call — mode-check rather than the bool return, keeping the mixin signature
   unchanged (the mixin's `nextLevel()` stays `void`).
2. **Null `m_scroll` crash** (runtime.cpp `setupTitleScreen`): the flow test's
   hi-scores-disabled leg drains into `restartGame()` → `setupTitleScreen()`,
   which memsets `m_scroll` — a buffer only `CRuntime::init()`/window-resize
   ever allocates, so a headless runtime segfaulted. Root-cause fix: call the
   existing `resizeScroller()` (delete-if-set + allocate + fill) instead of
   assuming the buffer is live; also removes the duplicated memset. The real
   desktop path is unchanged (resizeScroller on an allocated buffer is a
   realloc).

Verification: `cmake -B build && cmake --build build` clean (no warnings),
`ctest --test-dir build` **156/156** — including `test_gamemixin_you_win`
(banner mode + level stays final + bonus banked → HISCORES with
`level == 3`; disabled leg → MODE_TITLE) and the re-pinned
`t_game`/`t_engine`/intros-table cases. Compliance hashes regenerated after
green tests; `src-checklist.md` gamemixin note updated (mainLoop terminal
branch now covered headlessly).