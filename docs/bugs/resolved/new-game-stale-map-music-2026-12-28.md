# New Game after in-game-menu restart plays the wrong music (RESOLVED)

Bug report 2026-12-28: "plays the wrong music when the game restarted.
Replicate: when you select New Game from the Main Menu the music is
correct. Select New Game from the game menu, start a new game again and
this time the music is incorrect."

## Symptom

1. Boot → Main Menu → NEW GAME → user/skill select → level 0 starts with
   the correct level-0 track.
2. Progress to level N. Open the in-game menu (ESC/START) → NEW GAME
   (returns to the title screen). Main Menu → NEW GAME again.
3. The new run starts on level 0 but plays the track that belonged to
   level N — the level the player was on when they picked NEW GAME from
   the game menu.

## Expected

Every new game starts with the music of the level the new run actually
starts on (`m_startLevel`, normally level 0).

## Root cause

`CRuntime::openMusicForLevel(int i)` (`src/runtime.cpp:1624`) ignores its
parameter whenever the **currently loaded** map carries a `MUSIC` state:

```cpp
const CMap &map = m_game->getMap();                       // whatever is loaded NOW
const std::string metaMusic = map.statesConst().getS(StateValue::MUSIC);
const std::string filename =
    metaMusic.empty() ? m_musicFiles[i % m_musicFiles.size()] : metaMusic;
```

`i` (the level to start) is only used for the fallback; the track is read
from `m_game->getMap()`, which is the map copy loaded by the last
`CGame::loadLevel()` (`src/game.cpp:683`, `m_map = *levelMap`).
`CGame::setLevel()` (`src/game.cpp:984`) only sets `m_level` — it does
**not** load the map.

The menu new-game path calls the music opener **before** the level is
loaded (`src/runtime.cpp:2453-2458`, MENU_ITEM_SKILLGROUP handler):

```cpp
openMusicForLevel(m_startLevel);          // reads MUSIC from the STALE map
...
beginLevelIntro(CGame::MODE_LEVEL_INTRO); // loadLevel() swaps in the new map
```

So:

- **Run 1 (fresh boot):** `CRuntime::init()` → `CGameMixin::init()`
  (`src/gamemixin.cpp:610`) already ran `beginLevelIntro()` →
  `loadLevel()`, so the loaded map is the boot level's map. With the
  default `m_startLevel` the stale map and the target level coincide →
  correct track. (Latent variant: booting with `-l k` then choosing
  "START LV: j≠k" is wrong the same way.)
- **Run 2 (via game menu):** the in-game menu NEW GAME only calls
  `setupTitleScreen()` (`src/runtime.cpp:2372-2375`); the loaded map is
  still level N's. The second new game sets `m_level = m_startLevel` but
  never reloads the map before opening music → `metaMusic` is level N's
  track → opened and played. `beginLevelIntro()` then loads level 0's
  map, but nothing re-opens the music.

Every shipped map carries a `MUSIC` state (track names are embedded in
`data/levels.mapz`), so `metaMusic` is never empty and the fallback path
never runs — the stale read always wins.

Correctly-ordered callers (for contrast):

- `CGameMixin::nextLevel()` — `src/gamemixin.cpp:581-582`:
  `beginLevelIntro()` first, `openMusicForLevel(m_game->level())` after.
- `CRuntime::load()` — `src/runtime.cpp:1600`: after `loadFromFile()`.
- `CGameMixin::playbackGame()` — `src/gamemixin.cpp:1039`: map already loaded.

## History

- `14b6de7` ("transit point") introduced the `metaMusic` read from the
  currently loaded map; before it, `openMusicForLevel()` was purely
  `m_musicFiles[i % n]` and the parameter meant something.
- The SKILLGROUP handler's open-music-before-load order dates back to
  `73c58b8` / `9094fc8` and was harmless until then.

## Fix (root cause, not symptom)

`CRuntime::openMusicForLevel(i)` (`src/runtime.cpp`) now honours `i`: the
map is resolved from the archive (`m_maparch->at(i)`, which already
null-guards a negative/out-of-range index), falling back to the loaded map
when no archive is set or the index is outside it. One change fixes the
SKILLGROUP path and every future caller; the correctly-ordered callers
(nextLevel/load/playbackGame) are unaffected because there the archive map
== the loaded map. The smaller alternative (swapping the two lines in the
SKILLGROUP handler to mirror `nextLevel()`) was rejected: it leaves the
broken contract in the shared function.

Behavior-only change to member functions — no serialized state touched, no
ENGINE_VERSION bump.

## Verification

`cmake -B build && cmake --build build` clean; `ctest --test-dir build`:
166/166 passed (2026-12-28). Regression test: `test_runtime()` gained a
fake-IMusic block asserting `openMusicForLevel(0/1)` opens the archive
map's track while the loaded map carries a different ("stale") one, and
that an out-of-range index falls back to the loaded map
(`tests/unit/t_runtime.cpp`). Verified non-vacuous: with the fix reverted
the test fails with `music: level 0 opened data/musics/stale.xm` — the
reported symptom.

## Status

RESOLVED — fixed and regression-tested 2026-12-28.
