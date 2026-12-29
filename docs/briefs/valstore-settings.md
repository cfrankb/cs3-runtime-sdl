# Recording a scattered setting in data/valstore.json

`data/valstore.json` is the ledger of tunable engine constants (timers,
damage values, caps). The C++ side is `src/valstore.{h,cpp}`: `ValStoreId`
enum + `loadValStore()/loadValStoreFromFile()/getValStore()`, pre-seeded
with engine defaults (suite: `tests/unit/t_valstore.cpp`).
`CGameMixin::init()` loads `data/valstore.json` before `preloadAssets()`,
and the gameplay code (game.cpp, game_ai.cpp, gamemixin/runtime delays)
reads `getValStore()` as the central authority; the compiled defaults are
the fallback when the file is absent. Update the JSON whenever a constant
in the plan's families is added, retuned, or removed — a constant missing
from the file warns and keeps its default.

Families tracked: freeze / stop-time timers, god mode, rage mode, sugar
rush base delay, poison (damage/decay/pool), trap damage, closure and
respawn delays, sugar level cap, hint/cue delays (hint silence bounds,
countdown/intro/hiscore dwell), per-type event banner holds (sign message /
hazard / announcement / powerup / default, mapped by `eventHoldId()` in
`src/gamemixin.cpp`), attack hints/tells (tell lead, telegraph
ttl). Primary sources: the anonymous `enum` in
`src/game.cpp` (`GamePrivate`) and `EngineConst` in `src/engine.h`; also
`src/game_ai.cpp`, `src/game.h`.

Recipe:

1. Key the entry `ID_<UPPER_SNAKE>` matching the stat/setting it drives
   (e.g. `ID_FREEZE_TIMER` -> `S_FREEZE_TIMER`).
2. Fields, in order: `value` (current literal in code), `original_name`
   (the C++ constant), `source` (file path), `description` (units =
   game ticks unless stated; note any applied formula, e.g.
   `value * 1.5 * sugarLevel`).
3. Keep the table in
   [../plans/archive/round_up_scattered_settings.md](../plans/archive/round_up_scattered_settings.md)
   in sync, or drop the table and let the JSON be canonical.
4. Watch mirrored copies in tests (`tests/unit/t_game.cpp` duplicates
   `CLOSURE_TIMER`, `EXPECTED_VERSION`) — a value change there means the
   JSON row changes too.

5. New setting: add the `ID_...` to the `ValStoreId` enum, the
   `{id, name, default}` row in `g_valDefs` (src/valstore.cpp), and the
   matching `data/valstore.json` entry. Replace the hardcoded literal at
   its gameplay use site with `getValStore(ID_...)` (signed values go
   through `int16_t`); the valstore default must equal the old literal so
   behaviour without the file is unchanged. Font-style settings (e.g.
   `ID_SCROLL_TEXT_ITALIC`) are read at the draw site and must be rendered
   by **both** backends with the same shear rule — see
   [option-menu-toggle.md](option-menu-toggle.md).

6. Display/presentation operators follow the same recipe:
   `ID_FULLSCREEN_OPERATOR` (0 = soft borderless, 1 = hardware videomode,
   `src/runtime.cpp`) is read at its use site, its {0,1} domain is pinned
   in `t_valstore.cpp`, and a platform that cannot honour it (WASM)
   degrades to soft with a warning.

When a stored constant feeds a savegame/recorder value, the wire format
itself is unchanged (only the number differs), so no `ENGINE_VERSION`
bump is needed — the data-structure rule in AGENTS.md is not triggered by
retuning.

## Warning: `data/` is a symlink to the live data repo

`data/` -> `/home/cfrankb/toolkit/gcc/cs3-data-private` — a **separate
git repo** where assets and configs are committed independently. Edits
to `data/valstore.json` start uncommitted there. Every file operation
follows the symlink: on 2026-12-29 an `rm` of a "scratch copy" inside a
copied tree (whose `data/` was still the symlink) deleted the **live**
`valstore.json`; it was restored from data-repo commit `e3e17be` and the
pending `ID_TELEPORT_TIMER` entry re-appended by hand. Check
`readlink data` before any destructive operation touching `data/`, and
re-point or dereference the symlink first when copying the tree for
scratch experiments.
