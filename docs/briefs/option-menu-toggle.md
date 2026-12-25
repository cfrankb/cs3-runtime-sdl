# Adding a toggleable option to the OPTIONS menu

Options are session-only (nothing is persisted; volumes reset every launch).
Settings that do not need live toggling belong in `data/valstore.json`
instead — see [valstore-settings.md](valstore-settings.md); the scroll-text
italic style (`ID_SCROLL_TEXT_ITALIC`) is such a setting, read at the draw
site, not a menu item. Three sync points for a real menu toggle, all
patterned after the existing volume items:

1. **Role + backing member** (`src/runtime.h`): add `MENU_ITEM_<NAME>` to the
   role enum (before `MENUBAR_OPTIONS`, which resets to 0) and an
   `int m_<name> = <default>;` member next to `m_musicVolume`. The Engine's
   parallel enum in `src/engine.h` is vestigial (engine.cpp never reads
   roles) — leave it alone.
2. **Menu item** (`CRuntime::initOptionMenu`, `src/runtime.cpp`): a two-state
   toggle is `CMenuItem("LABEL: %s", {"OFF_VALUE", "ON_VALUE"}, &m_<name>)`
   with `.setRole(MENU_ITEM_<NAME>)`. Place platform-independent items before
   the `#if !defined(__EMSCRIPTEN__) && !defined(__ANDROID__)` block so web/
   mobile builds see them too.
3. **Apply-on-change** (`CRuntime::manageMenu`): `oldValue` is captured
   before left/right mutate the item, so append
   `else if (item.role() == MENU_ITEM_<NAME> && oldValue != item.value())`
   to the value-change chain and push the effect (engine setter, SDL call,
   ...). The chain runs for every menu, options included. The backends don't
   see CRuntime members: give the effect a home the backend can reach
   (an `Engine`-base member + setter both `EngineHW` and `EngineSW` inherit,
   or a `getValStore()` read at the use site).

Font-style effects (italic et al.) must be implemented **twice with the same
rule**: `BitmapFont8x8::drawChar` (HW, one `SDL_RenderTexture` per glyph row,
shear `row/2 * scaleH`) and `EngineSW::drawFont` (SW, per-pixel
`+ (yy/2) * scaleX`). Change one, change both. The shear is applied at the
draw site (e.g. `drawEventText`), never inside the generic font API callers —
default parameter stays `false`/regular.

No `ENGINE_VERSION` bump: options are not serialized state (the AGENTS.md
rule covers savegame/recorder/wire records only).

Testing: SW pixel oracles live in `tests/unit/t_gamemixin.cpp`
(`installFixture` fills fontData with 0xff, so every glyph is a solid 8x8
block — shear/offset assertions are exact pixel checks; the
`test_gamemixin_screens` drawEventText block pins the valstore-driven
italic shear and its MSG0..MSGF-only scope). Menu dispatch screens are
covered by `tests/unit/t_engine.cpp` (mock backend records drawFont/drawMenu
calls). HW glyph rendering has no pixel oracle; the `sdl-smoke-tests.md`
dummy-driver path only proves it doesn't crash.
