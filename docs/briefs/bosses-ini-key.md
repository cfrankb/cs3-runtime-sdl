# Adding a bosses.ini key

Recurring ritual for a new per-boss scalar key in `data/bosses/bosses.ini`
(e.g. `show_corps`, `draw_walkbox`, `distance_marker`). Reference
implementation: `show_corps` (2026-12-16).

**Check the real `data/bosses/bosses.ini` FIRST** — it is the shipped
artifact (untracked, private asset repo) and may already carry the key.
`show_corps true` sat in the Beholder/Arachine rows while the first
implementation parsed a differently-named `hide_corps`: the data loaded
with `Warning: unknown field` and the feature did nothing. The code's key
name must match the data's, not the other way round.

1. **Field**: add to `bossData_t` in `src/bossdata.h` with an in-class
   default matching the legacy behavior when the key is absent. Comment the
   semantics + "static ini data, never serialized" when it is load-only.
2. **Parse**: in `BossAccum::build()` (`src/bossdata.cpp`), read via
   `get("key")` next to the sibling bools. The ini bool convention is
   opt-in (`== "true" || == "1"`, absent = false/legacy); warn (`LOGW`) on
   garbage only when a wrong value would be silently dangerous.
3. **Parser**: add the key to the scalar-key `if`-chain in the ini line
   tokenizer (`src/bossdata.cpp`, `item == "..." || ...`) or unknown-field
   warnings will fire and the value never lands.
4. **Consumers**: grep for the state/predicate the key feeds
   (`isDone()`/`isHidden()`/`sustainDamage()` gates, `manageBosses`
   skips, renderers) and update every site — a new `BossState` value must
   be handled in *all* `switch`/predicate consumers, not just the one the
   ticket names.
5. **Wire format**: appending an enum value (e.g. `BossState::Corpse`)
   does NOT need an `ENGINE_VERSION` bump (uint8 on the wire, old saves
   load, `checkBound` rejects unknown states in old binaries). Any
   `CActor`/`CMap`/`CLayer`/`CBoss` *member* change does — see AGENTS.md.
6. **Tests**: ini parse fixture in `tests/unit/t_bossdata.cpp` (walkbox
   pattern: `tests/out/<dir>` + `loadBossData(dir, dir)` + `freeBossData()`)
   covering absent/true/1/false tokens; behavior test in `tests/unit/t_boss.cpp`
   with a manual `bossData_t` (no asset repo needed). Register both in
   `tests/CMakeLists.txt` (list + generated main table) and the unit
   headers.
7. **Docs**: rebuild + `ctest --test-dir build`, then
   `python3 itools/gen_compliance.py` (never bump hashes before tests).
   Leave `data/bosses/bosses.ini` untouched unless a boss is named.

## Landed example: `hp_bar_style` (2026-12-27)

Keyword-enum key (`default` | `static`; plan
`../plans/new_boss_hp_bar_style.md`): unknown token → LOGW + fall back
to `default` (load continues — the walkbox/mirror garbage convention);
a duplicated line last-wins silently. The proposed "duplicated style
(boss)" parse error was re-ruled as a **runtime** rule instead: at most
one static bar on screen — the first living static boss in collection
order owns it, later ones fall back to the default gauge, and LOGW
fires when a second static boss is *collected* (`spawnMonsters`).
Ownership is computed per frame in the mirrored backend draw loops
(`drawBossses`), never in the parser.