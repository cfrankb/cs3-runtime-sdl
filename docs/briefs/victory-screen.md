# Terminal banner modes (YOU WIN recipe)

How `MODE_YOU_WIN` was wired (docs/plans/archive/you_win.md), as the recipe
for any future terminal banner mode (a mode that shows a headline, ends the
run, and funnels to the Hall of Heroes or the title screen).

Sync points — a banner mode touches all of these or it half-works:

1. **Trigger contract** — `CGame::nextLevel()` (game.cpp) returns `bool`:
   `true` = victory. On victory it does *not* wrap `m_level`; the level stays
   on the final index so `rankUserScore()` (gamemixin.cpp) records
   `level() + 1` = the level actually played. UUID targets
   (NEXT/CHUTE_LEVEL_UUID) always take precedence and never trigger victory.
2. **Mixin flow** — `CGameMixin::nextLevel()` (gamemixin.cpp): on victory skip
   `beginLevelIntro()`/`openMusicForLevel()`; `setMode(MODE_YOU_WIN)` +
   `changeMoodMusic(mode)` + `startCountdown(COUNTDOWN_INTRO)` and return.
   Guard `runPendingSwitch()` PENDING_CHUTE: if the mode became
   `MODE_YOU_WIN`, do not override it with the chute banner.
3. **mainLoop** (gamemixin.cpp): add the mode to the countdown group
   (HISCORES/LEVEL_INTRO/RESTART/GAMEOVER/YOU_WIN/CHUTE/TIMEOUT) and to the
   terminal branch condition next to `MODE_GAMEOVER` — the shared body
   (score qualification, `ID_HISCORE_DELAY` dwell, `MODE_HISCORES`, Android
   name entry, `restartGame()` → title when not recording) comes for free.
4. **Banner, both backends** — `Engine::drawLevelIntro` (engine.cpp) and
   `EngineSW::drawLevelIntro` (engine_sw.cpp) are mirror implementations:
   text case, `headline` flag (3x scale when it fits), and the hint-line
   exclusion (terminal screens carry no gameplay hint, like GAMEOVER).
5. **Paint dispatch** — the `switch (m_game->mode())` in runtime.cpp must
   route the mode to `drawLevelIntro()`; an unlisted mode paints nothing.
6. **Music** — `CRuntime::changeMoodMusic` (runtime.cpp): one
   `openMusic(m_config["<theme>_key"])` branch; add the key to
   `data/game.cfg` `[config]` *and* `setup/data/game.cfg`, and to the
   `music_used` list in `packages/bin/compliance.py` (else the attribution
   report prints "not referenced in config"). Missing key degrades safely:
   `openMusic("")` returns early.

Test pins:

- `t_game.cpp` `testNextLevelUUID` cases 5/5b: victory keeps the final level
  and returns `true`; mid-archive returns `false`.
- `t_engine.cpp` `test_engine_screens`: banner text, `scaleX == 3`, and
  `fonts.size() == 1` (hint skipped) at 320 px.
- `t_gamemixin.cpp` intros table row (solid-`0xff` glyph fixture makes any
  in-span pixel probe safe) + `test_gamemixin_you_win` flow test. Trap:
  suites run with cwd = source root, so `loadScores()` would read the repo's
  real `hiscores-cs3.dat` — pre-set `scoresLoaded_()` to skip it and rank
  against the zero-initialized board.

No serialized state changes → no `ENGINE_VERSION` bump (behavior-only,
AGENTS.md rule).