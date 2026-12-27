# ESC back-navigation — implementation plan

Status: **IMPLEMENTED 2026-12-27** — approved per the maintainer rulings
(recorded §5) and landed: `escBack()` helper + three call sites in
`CRuntime`, `test_gamemixin_esc_back` (10 pins) in the t_gamemixin suite,
full suite green (160/160). No serialized-state change, no
`ENGINE_VERSION` bump, no renderer diff. Source brief: `esc_back_ui..md`
(kept as the raw maintainer draft).

## 1. Goal (from the brief)

Pressing `ESC` takes the player back to the previous screen, with
previously selected options preserved:

| screen (mode)        | ESC destination                          |
| -------------------- | ---------------------------------------- |
| `MODE_USERSELECT`    | `MODE_TITLE`                             |
| `MODE_SKLLSELECT`    | `MODE_USERSELECT`                        |
| `MODE_OPTIONS` (opened from the in-game menu) | `MODE_PLAY` — game menu reopened (Q1) |
| `MODE_OPTIONS` (opened from the title)       | `MODE_TITLE` |

## 2. Current state (verified 2026-12-27 against `src/`)

- `Key_Escape` (mapped `runtime.cpp:1455`) is consumed in exactly two
  places today:
  - `CGameMixin::manageGamePlay()` `gamemixin.cpp:348` — ESC/START opens
    or closes the game menu during `MODE_PLAY`, gated by
    `m_gameMenuCooldown` (`GAME_MENU_COOLDOWN = 10`, `engine.h:70`).
  - `CRuntime::manageTitleScreen()` `runtime.cpp:2165` — ESC/Space/START
    toggles the main menu; consumption pattern at `:2175-2179`
    (`m_keyStates[..] = 0`, `m_keyRepeters[..] = 1`,
    `m_buttonState[BUTTON_START] = 0`, cooldown armed).
- `manageUserMenu()` / `manageSkillMenu()` / `manageOptionScreen()`
  (`runtime.cpp:2216` / `:2958` / `:2207`) just forward to
  `manageMenu()`, which never reads `Key_Escape` — **ESC is a no-op on
  all three screens today**.
- Entry paths (all inside `CRuntime::manageMenu`):
  - `MODE_USERSELECT`: only from `MENUID_MAINMENU` NEW GAME / SKILL /
    LEVEL items (`:2279-2297`) — deactivates MAINMENU + GAMEMENU,
    `initUserMenu()`, `m_optionCooldown = MAX_OPTION_COOLDOWN` (4).
  - `MODE_SKLLSELECT`: only from `MENUID_USERS` SELECT_USER
    (`:2341-2355`) — `initSkillMenu()` (clear + rebuild +
    `setCurrent(m_skill)`, `:2963-2973`), `loadColorMaps(userID)`,
    `m_optionCooldown = MAX_OPTION_COOLDOWN`.
  - `MODE_OPTIONS`: only from the OPTIONS item of MAINMENU (adds
    "RETURN TO MAIN MENU") or GAMEMENU (adds "RETURN TO GAME")
    (`:2320-2328`); **the origin menu's active state is not touched**;
    `m_optionCooldown = DEFAULT_OPTION_COOLDOWN` (3).
- **Origin invariant for free:** `GAMEMENU` active ⇔ options was opened
  from the game menu. `setupTitleScreen()` deactivates GAMEMENU on every
  title entry (`runtime.cpp:1764`), and the OPTIONS handler never
  touches either menu's active flag. MAINMENU and GAMEMENU are
  mutually exclusive in practice (new-game entry deactivates both;
  gameplay never reactivates MAINMENU). No new origin state needed.
- `CMenu` API: `index()` reads the cursor, `setCurrent(i)` sets it
  (`menu.h:35,41`). Menu objects (items + cursor) survive mode switches;
  only `clear()` / `init*Menu()` / `toggleGameMenu()` reset them.
- Option **values** live in `CRuntime` members behind `CMenuItem`
  pointers (`initOptionMenu` `runtime.cpp:2561`) — they already survive
  any rebuild.
- Held-key mechanics: `keyReflector()` latches `m_keyStates` on every
  SDL event with **no auto-repeat filtering** (`runtime.cpp:1462`,
  `doInput` `:496-500`); `m_keyRepeters` only gates the input-string /
  function-key paths (`gamemixin.cpp:717,831`), not direct
  `m_keyStates[Key_Escape]` reads. So the **destination screen's
  cooldown is the real held-key guard** — identical semantics to
  today's `manageTitleScreen`. Consumption (`state = 0`,
  `repeter = 1` = `KEY_NO_REPETE`, `BUTTON_START = 0`) prevents
  same-tick re-trigger and mirrors `manageTitleScreen:2175-2179`.
- Draw paths: `MODE_PLAY` → `drawScreen()` paints the GAMEMENU overlay
  whenever `isMenuActive(MENUID_GAMEMENU)` (`engine_hw.cpp:484-489`);
  `drawTitleScreen` paints MAINMENU only while active
  (`engine.cpp:1136ff`); `drawUserMenu` / `drawSkillMenu` /
  `drawOptions` paint unconditionally (`engine.cpp:366/562/697`).
- `m_paused` is never set `true` anywhere in `src/` (vestigial; draw
  branches kept per never-remove) — no pause interaction to handle.

## 3. Design (revised per rulings)

One shared private helper + three call sites + two small edits in
`manageMenu`, all in `CRuntime` (`runtime.h` / `runtime.cpp`). No
mixin, renderer, or serializer diff.

### 3.1 `escBack()` helper (Q2: ESC + START)

```cpp
// ESC/START "back" gate for the user/skill/options screens: true when
// back is requested and the option cooldown has drained. Consumes the
// inputs so the destination cannot re-trigger on the same press; a held
// key is guarded by the destination's cooldown, exactly like
// manageTitleScreen (keyReflector re-latches SDL auto-repeat,
// runtime.cpp:1462).
bool CRuntime::escBack()
{
    if (m_optionCooldown ||
        !(m_keyStates[Key_Escape] || m_buttonState[BUTTON_START]))
        return false;
    m_keyStates[Key_Escape] = KEY_RELEASED;
    m_keyRepeters[Key_Escape] = 1; // KEY_NO_REPETE, parity :2177
    m_buttonState[BUTTON_START] = 0; // parity :2179
    return true;
}
```

Space is deliberately **not** a back key here: `manageMenu` treats
Space/Enter/BUTTON_A as *confirm* (`:2272-2275`).

Gating on `m_optionCooldown` (decremented each tick by `manageMenu`)
gives the same "just entered a screen" grace as item navigation.

### 3.2 Call sites (each branch returns before `manageMenu`)

- `manageUserMenu()`:
  `setActive(MENUID_MAINMENU, true); setMode(MODE_TITLE);`
  `m_gameMenuCooldown = GAME_MENU_COOLDOWN;`
  USERSELECT is only ever entered from MAINMENU (§2), so reactivating
  it restores the previous screen *as it was* — menu open, cursor on
  the item that was clicked. No `setupTitleScreen()` (that rebuilds the
  menu and would reset the cursor, violating "preserved").
- `manageSkillMenu()`:
  `m_skillCursorSaved = m_menus->get(MENUID_SKILLS)->index();` (Q3, §3.3)
  `setMode(MODE_USERSELECT); m_optionCooldown = MAX_OPTION_COOLDOWN;`
  (4 — mirrors normal USERSELECT entry `:2296`; the user menu object
  was never cleared, items and cursor intact).
- `manageOptionScreen()` — origin via the §2 invariant:
  - **game origin** (`m_menus->isMenuActive(MENUID_GAMEMENU)`) — Q1:
    `setMode(MODE_PLAY)` **only**. The OPTIONS handler never deactivated
    GAMEMENU (§2), so the menu is still active and `drawScreen()`
    repaints it over the dimmed game (`engine_hw.cpp:484`). The cursor
    sits where OPTIONS was clicked. The "RETURN TO GAME" item keeps its
    existing close-menu behavior (`:2335-2340`) — ESC and the item now
    differ deliberately, per ruling.
  - **title origin**: light RETURN TO MAIN —
    `setActive(MENUID_MAINMENU, true); setMode(MODE_TITLE);`
    (no `setupTitleScreen()`, same preservation reasoning).
  - both: `m_gameMenuCooldown = GAME_MENU_COOLDOWN;`

### 3.3 Skill-highlight preservation (Q3)

Re-entering SKLLSELECT always runs `initSkillMenu()`, which re-snaps the
cursor to `m_skill` (the last *confirmed* skill). To preserve the
transient highlight across the ESC round trip:

- New transient member: `int m_skillCursorSaved = -1;` (protected, next
  to `m_skill` in `runtime.h`). UI state only — never written by
  save/load/recorder serializers, so **no `ENGINE_VERSION` bump** (same
  class as `m_optionCooldown`; verified at implementation that `save()`
  serializes named fields, not the whole object).
- ESC-back from SKLLSELECT saves the cursor (§3.2).
- SELECT_USER handler (`:2352`): after `initSkillMenu()`,
  `if (m_skillCursorSaved >= 0) menu.setCurrent(m_skillCursorSaved);`
  — the saved value is kept (a further ESC-back re-saves it; it always
  mirrors the last skill-menu cursor, so it can never go stale).
- New-game entry block (`:2288-2296`): `m_skillCursorSaved = -1;` —
  every road from anywhere back to character selection passes through
  this block or through SKLLSELECT-ESC (which re-saves), so this single
  clear prevents a stale highlight leaking into a fresh game. No clear
  needed on skill confirmation: after confirming, selection is only
  reachable again via the cleared new-game path.

### 3.4 Cooldown / held-key matrix

Every destination gates its back input on a cooldown armed by the
transition:

| destination          | back-gate reads        | armed to |
| -------------------- | ---------------------- | -------- |
| `MODE_TITLE`         | `m_gameMenuCooldown`   | 10       |
| `MODE_PLAY`          | `m_gameMenuCooldown`   | 10       |
| `MODE_USERSELECT`    | `m_optionCooldown`     | 4 (MAX)  |

A long-held ESC therefore walks back at most one screen per cooldown
window — the same cadence the title screen already has today.

### 3.5 Preservation guarantees

- Option values: member-backed already; navigation never touches them.
- User-menu cursor: the menu object is not cleared on any back path —
  preserved.
- Skill highlight: preserved via §3.3 (ruling Q3).
- Game-menu cursor (Q1 path): GAMEMENU is never rebuilt on the ESC
  path (only `toggleGameMenu()` rebuilds), so the cursor sits where
  OPTIONS was clicked.
- The `resetStats()` / `restartGame()` side effects of entering
  USERSELECT are not undone on the way back — the title screen shows no
  run state, and a fresh NEW GAME re-runs the reset anyway.

## 4. Out of scope / untouched

- **No `ENGINE_VERSION` bump** — no serialized state changes (options
  are session-only, per `../briefs/option-menu-toggle.md`; §3.3's member
  is transient UI state).
- No renderer diff; no `CMap` / `CLayer` / `CActor` changes.
- ESC-closes-gamemu during `MODE_PLAY` already works (toggle path);
  unchanged. The RETURN TO GAME / RETURN TO MAIN MENU items are
  unchanged.
- Android hides the OPTIONS items (`runtime.cpp:2466` and the main-menu
  builder), so `MODE_OPTIONS` is unreachable there; the new code needs
  no platform guards and compiles everywhere. Emscripten keeps a reduced
  options menu — ESC works there too.
- No CI workflow changes (the suite registration below is picked up by
  the existing `t_gamemixin` job).

## 5. Rulings (maintainer, 2026-12-27)

- **Q1 — OPTIONS game-origin destination: reopen the game menu.** ESC
  returns to `MODE_PLAY` with GAMEMENU still active (overlay repainted
  by `drawScreen()`), not the item's close-menu behavior. Implemented in
  §3.2.
- **Q2 — START parity: yes.** The three screens answer
  `BUTTON_START` as "back" alongside ESC, consumed together in
  `escBack()` (§3.1).
- **Q3 — Skill highlight: preserve it too.** Transient cursor survives
  the ESC → USERSELECT → SELECT_USER round trip via the saved-cursor
  member (§3.3).

No open questions remain.

## 6. Test plan

New `test_gamemixin_esc_back()` in `tests/unit/t_gamemixin.cpp` — the
`TestRuntime` harness already exposes `keyState_()` / cooldown
accessors; add `using CRuntime::manageUserMenu / manageSkillMenu /
manageOptionScreen / initSkillMenu;` plus accessors for `*m_menus`,
`m_buttonState`, and `m_skillCursorSaved` (all protected, subclass
pattern). Seed menu items before driving (empty-menu `manageMenu` is
untested territory). Save/restore `game.mode()` around the test (suite
pattern). Pins:

1. USERSELECT → TITLE via ESC: mode changed, MAINMENU reactivated, ESC
   consumed (`keyState == 0`, `repeter == 1`), `m_gameMenuCooldown`
   armed, MAINMENU cursor preserved.
2. Same transition via `BUTTON_START`: button consumed, mode changed.
3. SKLLSELECT → USERSELECT: mode changed, `m_optionCooldown` armed,
   `m_skillCursorSaved` == previous skill cursor index.
4. Q3 round trip end-to-end: skill cursor at 2 → ESC back → confirm a
   user (Space on a SELECT_USER item) → mode SKLLSELECT and skill
   cursor == 2 (not `m_skill`).
5. New-game entry (Space on MAINMENU NEW GAME) clears
   `m_skillCursorSaved`.
6. OPTIONS with GAMEMENU active → `MODE_PLAY`, **GAMEMENU still
   active**, `m_gameMenuCooldown` armed (Q1).
7. OPTIONS with GAMEMENU inactive → `MODE_TITLE`, MAINMENU active.
8. Cooldown gate on all three screens: `m_optionCooldown > 0` + ESC
   latched → no transition.
9. No back input → no transition (falls through to `manageMenu`).
10. Preservation: an options item's value still mirrors its member
    (`m_musicVolume`) after a back-and-forth.

Wiring: declaration in `tests/unit/t_gamemixin.h`, name + entry in the
two `tests/CMakeLists.txt` spots for the `t_gamemixin` suite (list at
`:422ff`, generated-main map at `:455ff`).

## 7. Landing steps

1. Implement §3 (`src/runtime.h` + `src/runtime.cpp`).
2. Land §6 tests; `cmake -B build && cmake --build build`;
   `ctest --test-dir build` — full suite green (baseline per plans
   README #35/#36: 159/159; re-baseline at implementation time and note
   any pre-existing red).
3. `clang-format` check on touched files (`.clang-format`, Microsoft
   style).
4. Compliance: re-run the affected suites, then regenerate
   (`itools/gen_coverage.py`, `itools/gen_compliance.py`) — hashes for
   `src/runtime.cpp` and `tests/unit/t_gamemixin.cpp` move; update the
   `src-checklist.md` rows. Never bump a hash before testing.
5. Valgrind pass on `t_gamemixin` (spec README rule) if the tooling is
   available in the environment.
6. Docs: plans-README section stays as the tracker; suggested commit
   name `feat(ui): ESC/START back-navigation on user/skill/options
   screens` (docs-only edits staged separately, per concern).