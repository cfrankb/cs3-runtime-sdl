# Recording a scattered setting in data/valstore.json

`data/valstore.json` is the ledger of tunable engine constants (timers,
damage values, caps). It is a catalog only — the engine does not load it
yet. Update it whenever a constant in the plan's families is added,
retuned, or removed.

Families tracked: freeze / stop-time timers, god mode, rage mode, sugar
rush base delay, poison (damage/decay/pool), trap damage, closure and
respawn delays, sugar level cap, hint/cue delays (hint silence bounds,
countdown/intro/hiscore dwell), attack hints/tells (tell lead, telegraph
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
   [../plans/round_up_scattered_settings.md](../plans/round_up_scattered_settings.md)
   in sync, or drop the table and let the JSON be canonical.
4. Watch mirrored copies in tests (`tests/unit/t_game.cpp` duplicates
   `CLOSURE_TIMER`, `EXPECTED_VERSION`) — a value change there means the
   JSON row changes too.

Do not wire the JSON into the engine until a runtime-override need is
actually specified.
