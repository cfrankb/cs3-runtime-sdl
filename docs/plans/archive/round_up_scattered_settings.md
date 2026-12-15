# find all the settings

gather the following settings 


- freeze timer (e.g. TIME_FREEZE_DELAY)
- stop time timer  
- poison damage, poison decay
- god mode delay
- rage mode delay
- sugar rush base delay

any other related settings


# setting list

All values are read through `getValStore()` (src/valstore.cpp `g_valDefs`
defaults, overridable via `data/valstore.json`). The Original name / Source
columns record where each constant lived before the valstore migration.

| Setting ID | Original name | Value | Source | Description |
|---|---|---|---|---|
| ID_FREEZE_TIMER | FREEZE_TIMER | 80 | src/game.cpp:97 | Freeze powerup duration in ticks (S_FREEZE_TIMER) |
| ID_TIME_FREEZE_DELAY | TIME_FREEZE_DELAY | 120 | src/game.cpp:109 | Stop-time base duration; applied as `(1 + (attr & 0xf)) * value` (game.cpp:271) |
| ID_TIME_STOP_REVERB | TIME_STOP_REVERB | 40 | src/game.cpp:110 | Bell reverb re-ring cadence in freeze ticks (decTimers) |
| ID_GOD_MODE_TIMER | GODMODE_TIMER | 100 | src/game.cpp:93 | God mode duration in ticks (S_GOD_MODE_TIMER) |
| ID_RAGE_TIMER | RAGE_TIMER | 150 | src/game.cpp:96 | Rage mode duration in ticks (S_RAGE_TIMER) |
| ID_SUGAR_RUSH_BASE_DELAY | EXTRASPEED_TIMER | 200 | src/game.cpp:94 | Sugar rush base delay; applied as `value * 1.5 * sugarLevel` (game.cpp:406) |
| ID_POISON_DRAIN | POISON_DRAIN | 2 | src/game.cpp:99 | HP drained from poison pool per drain tick |
| ID_POISON_INTERVAL | POISON_INTERVAL | 6 | src/game.cpp:100 | Ticks between poison drain hits (S_POISON_NEXT) |
| ID_POISON_DEFAULT | POISON_DEFAULT | 32 | src/game.cpp:101 | Poison pool HP queued by a poison tile |
| ID_POISON_TRAP_DAMAGE | POISON_TRAP_DAMAGE | 16 | src/game.cpp:102 | Poison pool HP queued by a poison trap |
| ID_TRAP_DAMAGE | TRAP_DAMAGE | -16 | src/game.cpp:98 | Direct health delta from a trap tile |
| ID_CLOSURE_TIMER | CLOSURE_TIMER | 7 | src/game.cpp:95 | Exit closure duration in ticks; mirrored in tests/unit/t_game.cpp |
| ID_RESPAWN_DELAY | RESPAWN_DELAY | 30 | src/game_ai.cpp:46 | Monster respawn countdown in ticks |
| ID_MAX_SUGAR_RUSH_LEVEL | MAX_SUGAR_RUSH_LEVEL | 5 | src/game.h:93 | Sugar rush level cap (mirrors SUGAR_CUBES, src/engine.h:96) |
| ID_HINT_SILENCE_MIN | HINT_SILENCE_MIN | 120 | src/game.cpp:2296 | Secret-shimmer hint silence lower bound (5 s at 24 Hz) |
| ID_HINT_SILENCE_MAX | HINT_SILENCE_MAX | 600 | src/game.cpp:2297 | Secret-shimmer hint silence upper bound (25 s at 24 Hz; `range()` exclusive) |
| ID_EVENT_COUNTDOWN_DELAY | EVENT_COUNTDOWN_DELAY | 24 | src/engine.h:60 | Event countdown banner hold (`TICK_RATE` = 1 s) |
| ID_MSG_COUNTDOWN_DELAY | MSG_COUNTDOWN_DELAY | 144 | src/engine.h:61 | Event message countdown hold (6 s) |
| ID_TRAP_MSG_COUNTDOWN_DELAY | TRAP_MSG_COUNTDOWN_DELAY | 48 | src/engine.h:62 | Trap message countdown hold (2 s) |
| ID_INTRO_DELAY | INTRO_DELAY | 72 | src/engine.h:58 | Intro sequence delay (3 s) |
| ID_HISCORE_DELAY | HISCORE_DELAY | 120 | src/engine.h:59 | Hi-score screen dwell delay (5 s) |
| ID_MONSTER_TELL_LEAD | MONSTER_TELL_LEAD | 8 | src/game_ai.cpp:48 | Pre-fire YELLOW attack tell lead (~1/3 s); gates SPECIAL1 lunges and monster bullet tells |
| ID_CAST_TELL_TTL | (literal) | 6 | src/game_ai.cpp:247 | Yellow caster-glow tell on bullet casts (no lead — cast tick only) |
| ID_TELEGRAPH_TTL | telegraphTtl | 18 | src/bossdata.cpp:1247,1258 | Warning-marker lead before LIGHTNING_STRIKE / METEOR strikes (per-skill field; 0 = no warning) |

# create new setting file

create or update `data/valstore.json` to contain the list of values

example content
```
{
    
    "ID_FREEZE_TIMER" : {
        "value": 120,
        "origina_name": "TIME_FREEZE_DELAY",
        "description": ""
    },
    ...
}
```


update this file on demand,

# api implementation

|file|purpose|
|-|-|
|src/valstore.h| containt the ID constants and the prototype
|src/valstore.cpp| implement the valstrore interface

```c++
static std::unsorted_map<uint16_t, uint16_t> g_valStore; // id, value
bool loadValStoreFromFile(const std::string &filepathJson);
bool loadValStore(const std::string &jsonData);
uint16_t getValStore(uint16_t id);
```

issue a warning for any constant missing from `valstore.json`.

# linkage

wire up `loadValStore()` in `preloadAsset()`. this ensure the valStore is available immediately.

replace hardcoded constants with `getValStore()` to provide a central authority.

# other candidate constants

please evaluate these constants for transfer

VERDICT 2026-12-13: all 12 transferred to the valstore (IDs below; build
clean, ctest green). Behaviour unchanged: defaults equal the old literals.
Notes: ID_MAX_FACTOR is the damage-formula divisor and is clamped at the
use site to stay > ID_MAX_SHIELDS; ID_DEFAULT_LIVES is only the ctor seed
(game.cfg setDefaultLives still wins); ID_MAX_HEALTH stays the maxHealth()
base the HUD derives from; scores/lives are serialized as plain ints, so
retuning needs no ENGINE_VERSION bump.

| Setting ID | Original name | Value | Source |
|---|---|---|---|
| ID_DEFAULT_PLAYER_SPEED | DEFAULT_PLAYER_SPEED | 3 | src/game.cpp |
| ID_FAST_PLAYER_SPEED | FAST_PLAYER_SPEED | 2 | src/game.cpp |
| ID_MAX_SHIELDS | MAX_SHIELDS | 2 | src/game.cpp |
| ID_MAX_FACTOR | MAX_FACTOR | 4 | src/game.cpp |
| ID_BARREL_TTL | BARREL_TTL | 20 | src/game.cpp |
| ID_ICE_CUBE_DAMAGE | ICE_CUBE_DAMAGE | 16 | src/game_ai.cpp |
| ID_MAX_HEALTH | MAX_HEALTH | 200 | src/game.cpp |
| ID_DEFAULT_HEALTH | DEFAULT_HEALTH | 64 | src/game.cpp |
| ID_DEFAULT_LIVES | DEFAULT_LIVES | 5 | src/game.cpp |
| ID_LEVEL_BONUS | LEVEL_BONUS | 500 | src/game.cpp |
| ID_SCORE_LIFE | SCORE_LIFE | 5000 | src/game.cpp |
| ID_MAX_LIVES | MAX_LIVES | 99 | src/game.cpp |

```
    DEFAULT_PLAYER_SPEED = 3,
    FAST_PLAYER_SPEED = 2,
    MAX_SHIELDS = 2,
    MAX_FACTOR = 4,
    BARREL_TTL = 20,
    ICE_CUBE_DAMAGE = 16,    
    MAX_HEALTH = 200,
    DEFAULT_HEALTH = 64,
    DEFAULT_LIVES = 5,
    LEVEL_BONUS = 500,
    SCORE_LIFE = 5000,
    MAX_LIVES = 99,    
```         