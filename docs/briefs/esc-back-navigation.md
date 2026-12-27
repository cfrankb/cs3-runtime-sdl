# ESC/START back-navigation on UI screens

Pattern landed 2026-12-27 (`docs/plans/archive/esc-back-ui-plan.md`):
ESC — and gamepad START, consumed together — takes the player back from
USERSELECT → TITLE, SKLLSELECT → USERSELECT, and OPTIONS → MODE_PLAY
(when opened from the in-game menu) or MODE_TITLE (from the title).
Recipe for adding back-navigation to another screen:

1. **Gate helper** — `CRuntime::escBack()` (`src/runtime.cpp`): false
   while `m_optionCooldown` is set; otherwise consumes `Key_Escape`
   (`m_keyStates = 0`, `m_keyRepeters = KEY_NO_REPETE`) *and*
   `BUTTON_START` and returns true. The destination's cooldown is the
   held-key guard — `keyReflector` re-latches SDL auto-repeat, so
   polling the key state alone re-triggers every tick. Space is
   deliberately *not* a back key: `manageMenu` treats it as confirm.
2. **Call site** — top of the screen's `manage*()` function, before the
   `manageMenu()` fall-through: set the destination mode, arm the
   cooldown the destination consumes (`m_gameMenuCooldown =
   GAME_MENU_COOLDOWN` landing on title/game-menu-managed screens,
   `m_optionCooldown = MAX_OPTION_COOLDOWN` landing on a menu screen —
   `manageMenu` drains that one), `return`. One tick, one transition.
3. **Origin is free** when a menu-active-flag invariant exists:
   OPTIONS uses `MENUID_GAMEMENU` active == opened from the game (Q1
   ruling). Do not add an origin member while such a signal exists.
4. **Preservation** — never call the destination's `setup*Screen()` on
   the way back; it rebuilds the menu and resets the cursor. Reactivate
   the surviving menu object instead (`setActive(MENUID_MAINMENU,
   true)` — items and cursor persist). Transient state the destination
   init overwrites (the skill cursor: `initSkillMenu()` rebuilds) is
   saved on the way out (`m_skillCursorSaved`) and restored right after
   init; a fresh entry (new game) clears it back to -1.
5. **No `ENGINE_VERSION` bump**: menu/cursor/cooldown state is
   session-only, never serialized (AGENTS.md rule covers
   savegame/recorder/wire records only).

Testing (headless, `test_gamemixin_esc_back` in
`tests/unit/t_gamemixin.cpp`): seed every menu you drive —
`CMenu::current()` is UB on an empty menu — then drive single
`mainLoop()` ticks and pin mode, menu-active flags, cursor index,
input consumption and cooldown arming. `TestRuntime` exposes the
protected surface via using-declarations. Menu items bind to
`CRuntime` members through pointers, so a `left()` on a real options
item proves the binding survived a round trip.
