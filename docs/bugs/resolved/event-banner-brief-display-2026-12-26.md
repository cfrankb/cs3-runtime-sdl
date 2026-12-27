# Event banners displayed only briefly — "EXIT DOOR IS OPENED" (OPEN)

**Status:** RESOLVED (2026-12-26) — per-type banner holds implemented via
`eventHoldId()` + two new valstore IDs; regression test
`test_gamemixin_event_hold`; ctest 159/159 green 2026-12-26. Blink phase
alignment left as an optional follow-up (below).

Bug report 2026-12-26: "investigate why 'message exit door is opened' is only
displayed briefly; other messages have similar issues."

## Symptom

When the exit door opens (last diamond collected / goal bosses done), the
"EXIT DOOR IS OPENED" banner flashes by in well under a second. Other event
banners (TRAP, RAGE !!!, BOAT FOUND, POISON TRAP, SHIELD, EXTRA LIFE, …)
vanish almost as fast.

## Expected

Banners stay on screen long enough to read — in the same league as the map
sign messages (MSG0..MSGF), which hold for 6 s.

## Actual

- Every generic event banner holds for exactly **1.0 s**.
- "EXIT DOOR IS OPENED" additionally blinks, so its text is only *visible*
  for ~0.33–0.67 s of that second, flickering at least once.

## Repro

Play any level, collect the last diamond (or finish the goal bosses): the
bells ring, the door tile flips to `TILES_DOORS_LEAF`
(`src/game.cpp:1549`), and "EXIT DOOR IS OPENED" blinks past in <1 s.
Pick up a boat / step on a trap: same 1–2 s vanish.

## Investigation (2026-12-26)

### Verdict

Not a regression — an inherited tuning value, aggravated for EXIT_OPENED by
an unphased blink. Two causes, both traced end to end:

### Cause 1 (primary, hits every "other message"): 1-second generic hold

The event pipeline:

1. `CGame::checkClosure()` enqueues `EVENT_EXIT_OPENED` once per level
   (`m_exitAnnounced` gate, `src/game.cpp:1538-1544`).
2. `CGameMixin::manageCurrentEvent()` (`src/gamemixin.cpp:1219-1245`) pops
   **one** queued event at a time and holds it for `m_eventCountdown` ticks:

   | event | valstore ID | default | hold @ 24 Hz |
   |---|---|---|---|
   | MSG0..MSGF (map signs) | `ID_MSG_COUNTDOWN_DELAY` | 144 | 6 s |
   | EVENT_TRAP / EVENT_FREEZE | `ID_TRAP_MSG_COUNTDOWN_DELAY` | 48 | 2 s |
   | **everything else** (EXIT_OPENED, SECRET, PASSAGE, EXTRA_LIFE, SUGAR_RUSH, GOD_MODE, RAGE, SHIELD, BOAT, POISON, SUGAR/YUMMY) | `ID_EVENT_COUNTDOWN_DELAY` | **24** | **1 s** |

3. The sim ticks at exactly 24 Hz: `EngineConst::TICK_RATE = 24`
   (`src/engine.h:53`), `loop_handler` runs "EXACTLY 24 times a second"
   (`src/main.cpp:74,91-98`), and `manageCurrentEvent()` runs once per tick
   via `stepGamePlay()` (`src/gamemixin.cpp:406,417`). So 24 ticks = 1.0 s.

History: `EVENT_COUNTDOWN_DELAY = TICK_RATE` dates to the first commits
(`6ea6150`, `src/gamemixin.h:81`) and was carried verbatim through the
EngineConst move (`44bd057`) and the valstore migration (`4185078`,
`src/valstore.cpp:53-55`); shipped `data/valstore.json` also carries 24
(table: `docs/plans/archive/round_up_scattered_settings.md` L40-42). The
brevity is original tuning, not a porting bug — but the 1 s generic hold is
the outlier next to the 6 s sign messages and 2 s trap messages.

### Cause 2 (EXIT DOOR specific): blink not phase-aligned to the display window

The text blinks on the free-running tick clock:

```c++
const char *text = (m_ticks >> 3) & 1 ? "EXIT DOOR IS OPENED" : "";
```

(`src/engine.cpp:966`, the runtime draw copy; mirrored in
`src/gamemixin.cpp:1166`). That is 8 ticks ON / 8 ticks OFF — a 16-tick
(≈0.67 s) cycle. `m_ticks` increments every tick in every mode and is never
reset (`src/gamemixin.cpp:116`), so the 24-tick display window starts at an
**arbitrary blink phase**:

- window 24 ticks vs cycle 16 ticks ⇒ the window **always** contains at
  least one full OFF phase (the banner always flickers),
- visible time = 8–16 ticks depending on phase ⇒ **0.33–0.67 s** of actual
  readable text inside the 1 s window.

That is the literal "only displayed briefly". The blink itself is intended
retro styling, pinned by tests: `tests/unit/t_engine.cpp:321-338`
("EXIT_OPENED blinks and lifts the text by one tile"; `setTicks(8)` →
visible, `setTicks(0)` → blank) and `tests/unit/t_gamemixin.cpp:2002-2016`.
`EVENT_SUGAR_RUSH` color-cycles on the same 8-tick phase
(`src/engine.cpp:880-894`) but its text stays visible.

### Verified non-causes

- **Draw path is innocent:** `drawEventText()` draws every frame while
  `m_currentEvent != EVENT_NONE` (`src/engine_hw.cpp:931-957`,
  `src/engine_sw.cpp:1569`); duration is owned solely by `m_eventCountdown`.
- **Queue serialization only delays the start:** banners show strictly one
  at a time (next pop happens only after the current hold expires,
  `src/gamemixin.cpp:1221-1244`); a backlog (EVENT_SUGAR per fruit,
  EVENT_POISON per hit) postpones EXIT_OPENED's start but not its duration.
- **Level transitions clear banner state** (2026-12-05 fix,
  `docs/bugs/resolved/event-queue-level-switch-2026-12-05.md`): stepping on
  the exit right after the announcement drops the banner with the level —
  correct, but can make the announcement feel even briefer in practice.

### Coverage gap

Nothing pins the hold *duration* today — `t_valstore.cpp:105` pins only the
MSG default from the file, and `t_gamemixin.cpp:2296-2319` only tests the
countdown reset on level switch. That is why the 1 s hold went unnoticed.

## Event inventory and current delays (added 2026-12-26)

Full enumeration feeding the planned per-type regrouping in
`data/valstore.json`. Enum: `src/events.h:19-35` (`EVENT_NONE = 0` …
`EVENT_POISON = 13`); map-sign slots `MSG0..MSGF = 0xf0..0xff`
(`src/statedata.h:43`). All 14 enqueue sites are in `src/game.cpp`; the
delay grouping is `manageCurrentEvent()` (`src/gamemixin.cpp:1228-1239`):
`>= MSG0` → 144, TRAP/FREEZE → 48, every other non-zero event → 24.

| Event | Banner (color, scale) | Trigger (`src/game.cpp`) | Current hold |
|---|---|---|---|
| MSG0..MSGF (0xf0..0xff) | map-state text, ≤3 lines (DARKGRAY, 1×1) | message attr on scrolls/books etc. (:586-589) | 144 = 6 s |
| EVENT_TRAP | "TRAP" (RED, 2×1) | ATTR_TRAP trigger (:538-540) | 48 = 2 s |
| EVENT_FREEZE | "FREEZE TRAP" (WHITE, 2×1) | ATTR_FREEZE_TRAP trigger (:529-535; the ICE_SPIKE boss skill freezes silently and emits no banner) | 48 = 2 s |
| EVENT_POISON | "POISON TRAP" (BLUEVIOLET, 2×1) | `addPoison()` (:1501-1508) ← FLAG_POISON tile (:498), ATTR_POISON_TRAP (:551) | 24 = 1 s |
| EVENT_EXIT_OPENED | "EXIT DOOR IS OPENED" (SEAGREEN, 2×1, **blinks + raised one tile**) | `checkClosure()`, once per level via `m_exitAnnounced` (:1538-1543) | 24 = 1 s |
| EVENT_SECRET | "SECRET !" (CYAN, 2×1) | secret-passage attr range (:567-568) | 24 = 1 s |
| EVENT_PASSAGE | "PASSAGE" (LIGHTGRAY, 2×1) | passage attr range (:569-570) | 24 = 1 s |
| EVENT_EXTRA_LIFE | "EXTRA LIFE" (GREEN, 2×1) | FLAG_EXTRA_LIFE tile (:465-468) | 24 = 1 s |
| EVENT_BOAT | "BOAT FOUND" (BROWN, 2×1) | TILES_BOAT pickup (:455-458) | 24 = 1 s |
| EVENT_SUGAR | "YUMMY n/5" (PURPLE, 2×1) | fruit pickup, except the fruit completing the rush (:440-445) | 24 = 1 s |
| EVENT_SHIELD | "SHIELD n%" (LIME, 2×1) | TILES_SHIELD pickup (:448-452) | 24 = 1 s |
| EVENT_SUGAR_RUSH | "SUGAR RUSH" (ORANGE/LIME color cycle, 2×2) | FLAG_EXTRA_SPEED or sugar maxed (:478-486) | 24 = 1 s |
| EVENT_GOD_MODE | "GOD MODE!" (BLACK, 2×1) | FLAG_GODMODE tile (:471-476) | 24 = 1 s |
| EVENT_RAGE | "RAGE !!!" (DARKORANGE, 2×1) | FLAG_RAGE tile (:488-493) | 24 = 1 s |

Hold = ticks at 24 Hz (`EngineConst::TICK_RATE`, `src/engine.h:53`);
defaults live in `src/valstore.cpp:53-55` and ship in
`data/valstore.json`.

### Type grouping (one delay per type; decided 2026-12-26)

| Type | Events | valstore ID | Hold |
|---|---|---|---|
| Sign messages | MSG0..MSGF | `ID_MSG_COUNTDOWN_DELAY` (existing) | 144 = 6 s (unchanged) |
| Hazards | TRAP, FREEZE, POISON | `ID_TRAP_MSG_COUNTDOWN_DELAY` (existing; POISON joins the group) | 48 = 2 s |
| Discoveries / announcements | EXIT_OPENED, SECRET, PASSAGE, EXTRA_LIFE, BOAT | new `ID_ANNOUNCE_COUNTDOWN_DELAY` | 96 = 4 s |
| Powerup feedback | SUGAR, SHIELD, SUGAR_RUSH, GOD_MODE, RAGE | new `ID_POWERUP_COUNTDOWN_DELAY` | 24 = 1 s (unchanged) |
| **Default (fallback)** | any other non-zero event — none today; future enum additions land here | `ID_EVENT_COUNTDOWN_DELAY` (existing, kept as the default) | 24 = 1 s |

After the regrouping all 13 `Event` enumerators belong to a group; the
default branch is the home for events added later without a grouping
decision.

Notes:

- The grouping fixes an existing inconsistency: EVENT_POISON ("POISON TRAP",
  a hazard) currently gets the generic 1 s while TRAP/FREEZE get 2 s.
- The 4 s announcement hold gives the blinking EXIT_OPENED text ~2-2.7 s of
  visible time over 2+ blink cycles (was 0.33-0.67 s), fixing the reported
  symptom without touching the pinned blink.
- Debatable: EXTRA_LIFE / BOAT are pickups but rare and important → placed
  under Announcements; moving them to Powerup feedback is a one-line branch
  change.

## Implementation plan — per-type banner delays

Chosen approach: the type grouping above, one valstore delay per type;
events not listed in any group fall back to the default
`ID_EVENT_COUNTDOWN_DELAY` (24 ticks = 1 s).

### Steps

1. **`src/valstore.h`** — add two IDs after `ID_TRAP_MSG_COUNTDOWN_DELAY`
   (:48): `ID_ANNOUNCE_COUNTDOWN_DELAY`, `ID_POWERUP_COUNTDOWN_DELAY`.
   Enum values are never persisted (the JSON is keyed by name strings,
   `src/valstore.cpp:101-131`), so mid-enum insertion is safe.

2. **`src/valstore.cpp`** — `g_valDefs` rows after :55:
   `{ID_ANNOUNCE_COUNTDOWN_DELAY, "ID_ANNOUNCE_COUNTDOWN_DELAY", 96}`,
   `{ID_POWERUP_COUNTDOWN_DELAY, "ID_POWERUP_COUNTDOWN_DELAY", 24}`.
   Compiled defaults must equal the shipped JSON values
   (docs/briefs/valstore-settings.md), so behaviour is identical with and
   without the file. Keep the existing `ID_TRAP_MSG_COUNTDOWN_DELAY` and
   `ID_EVENT_COUNTDOWN_DELAY` **names** — JSON keys are name-matched and
   unknown keys are warned + skipped (`src/valstore.cpp:112-116`);
   renaming would break users' existing `valstore.json` files.

3. **`data/valstore.json`** — add both keys, recipe field order
   `value`/`original_name`/`source`/`description` (brief step 2);
   `original_name`: "(new — split from EVENT_COUNTDOWN_DELAY)",
   `source`: `src/gamemixin.cpp`. A catalogued constant missing from the
   file logs "constant missing from json" (`src/valstore.cpp:134-139`),
   so the JSON must ship alongside the code.

4. **`src/gamemixin.{h,cpp}`** — extract the grouping into a pure mapping
   helper and rewire `manageCurrentEvent()`:
   - new `static uint16_t eventHoldId(int event)` in the protected block
     next to `manageCurrentEvent` (`src/gamemixin.h:343`):

     ```c++
     uint16_t CGameMixin::eventHoldId(const int event)
     {
         if (event >= MSG0)
             return ID_MSG_COUNTDOWN_DELAY;
         switch (event)
         {
         case EVENT_TRAP:
         case EVENT_FREEZE:
         case EVENT_POISON:
             return ID_TRAP_MSG_COUNTDOWN_DELAY;
         case EVENT_EXIT_OPENED:
         case EVENT_SECRET:
         case EVENT_PASSAGE:
         case EVENT_EXTRA_LIFE:
         case EVENT_BOAT:
             return ID_ANNOUNCE_COUNTDOWN_DELAY;
         case EVENT_SUGAR:
         case EVENT_SHIELD:
         case EVENT_SUGAR_RUSH:
         case EVENT_GOD_MODE:
         case EVENT_RAGE:
             return ID_POWERUP_COUNTDOWN_DELAY;
         default:
             // unlisted / future events keep the generic default
             return ID_EVENT_COUNTDOWN_DELAY;
         }
     }
     ```

   - the fetch branch of `manageCurrentEvent()`
     (`src/gamemixin.cpp:1228-1239`) collapses to:

     ```c++
     m_currentEvent = m_game->getEvent();
     if (m_currentEvent)
         m_eventCountdown = getValStore(eventHoldId(m_currentEvent));
     ```

     The `if` guard preserves today's EVENT_NONE behaviour (empty queue →
     no countdown, refetch next tick).
   - Why a helper instead of an inline switch: `manageCurrentEvent()`
     only pops from the queue and the sole public enqueue is `addPoison()`
     (`src/game.h:172`), so an inline grouping is untestable for every
     group but poison without heavy fixtures. The pure mapping is the
     smallest testable seam (TestRuntime re-exposes protected members via
     `using`, cf. `manageTimer`, `tests/unit/t_gamemixin.cpp:69`).
   - Behaviour delta vs today: POISON 24→48; EXIT_OPENED / SECRET /
     PASSAGE / EXTRA_LIFE / BOAT 24→96; everything else unchanged
     (MSG 144, TRAP/FREEZE 48, powerups 24, unlisted 24).

5. **`tests/unit/t_valstore.cpp`** — pin both new defaults in the
   compiled-defaults test and in `test_valstore_file` (:96-124 reads the
   shipped `data/valstore.json`).

6. **`tests/unit/t_gamemixin.cpp`** — two layers, registered in the
   suite's test table:
   - *mapping*: `using CRuntime::eventHoldId;` then assert the ID for all
     13 `Event` values, MSG0/MSGF, and an unlisted value (e.g. 0x80 →
     `ID_EVENT_COUNTDOWN_DELAY`).
   - *wiring + duration*: seed the queue through public
     `CGame::addPoison()` (`src/game.h:172`), re-expose
     `manageCurrentEvent` (protected, same `using` pattern), drive once →
     assert `eventCountdown_()` == `getValStore(ID_TRAP_MSG_COUNTDOWN_DELAY)`
     and `event()` == EVENT_POISON; drive until expiry → assert the event
     clears to EVENT_NONE. This pins the hold duration that currently has
     no coverage (see *Coverage gap* above).
   - Existing pins stay untouched: blink tests (`t_engine.cpp:321-338`,
     `t_gamemixin.cpp:2002-2016`) and the level-switch reset test
     (`t_gamemixin.cpp:2300-2323`) — `getEventText()` and the reset paths
     are not modified.

7. **Docs** — the grouping table above; one line in
   `docs/briefs/valstore-settings.md` (Families sentence) naming the
   per-type banner holds; after a green build refresh the SHA256/tally
   rows for the changed files in `docs/compliance/src-checklist.md`
   (valstore.cpp/h at :116-117, gamemixin.cpp) and `src-coverage.md` via
   `itools/gen_compliance.py` — never bump a hash before testing
   (AGENTS.md).

8. **Build & verify (required before "verified")** —
   `cmake -B build && cmake --build build`, then full
   `ctest --test-dir build` (minimum: t_valstore, t_gamemixin, t_engine,
   t_game). No serialized-state change (valstore is runtime config;
   `m_events` is not serialized — it is cleared on load) ⇒ **no
   `ENGINE_VERSION` bump**.

### Optional follow-up (separate change, not needed for this bug)

Blink phase alignment for EXIT_OPENED (flash starts in its ON phase —
window-local counter reset at dequeue, or force the first 8 ticks
visible). It touches the absolute-tick pins in `t_engine.cpp:321-338` /
`t_gamemixin.cpp:2002-2016`, so those tests change together. With the
4 s announcement hold the text is already visible ~2-2.7 s over 2+ blink
cycles; the reported symptom is fixed without it.

## Resolution (2026-12-26)

Implemented exactly per the plan above:

- `src/valstore.h` / `src/valstore.cpp`: `ID_ANNOUNCE_COUNTDOWN_DELAY`
  (default 96 = 4 s) and `ID_POWERUP_COUNTDOWN_DELAY` (default 24 = 1 s).
- `data/valstore.json` (data repo): both keys shipped; the two existing
  countdown descriptions updated to name their groups.
- `src/gamemixin.{h,cpp}`: new protected static `eventHoldId(int)` mapping
  (MSG → sign, TRAP/FREEZE/POISON → hazard, EXIT_OPENED/SECRET/PASSAGE/
  EXTRA_LIFE/BOAT → announcement, SUGAR/SHIELD/SUGAR_RUSH/GOD_MODE/RAGE →
  powerup, anything else → default); `manageCurrentEvent()` fetch branch
  collapsed to `getValStore(eventHoldId(...))`.
- Tests: `t_valstore.cpp` pins both defaults (compiled + file);
  new `test_gamemixin_event_hold` in `t_gamemixin.cpp` pins the mapping
  for all 13 events + MSG0/MSGF + an unlisted value, and drives a queued
  `EVENT_POISON` through `manageCurrentEvent()` to pin the hazard hold
  duration and expiry (closes the coverage gap noted above). Registered
  via `t_gamemixin.h` + `bin/refresh.py` (tests/CMakeLists.txt is
  generated and gitignored).
- Docs: `docs/briefs/valstore-settings.md` Families line; compliance
  checklist regenerated (`itools/gen_compliance.py`) and coverage table
  (`itools/gen_coverage.py`) after the green run.

Verification: `cmake -B build && cmake --build build`, full
`ctest --test-dir build` → **159/159 passed** (incl. `test_gamemixin_event_hold`,
`test_gamemixin_event_reset`, `test_valstore_*`, t_engine blink pins —
all pre-existing pins untouched). No serialized-state change ⇒ no
`ENGINE_VERSION` bump.

Behaviour deltas vs the old tuning: POISON 1 s → 2 s (joins the hazard
group); EXIT_OPENED / SECRET / PASSAGE / EXTRA_LIFE / BOAT 1 s → 4 s;
everything else unchanged.
