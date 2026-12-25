# Dual-color fonts (ID_TITLE_FONT_DUALCOLOR / ID_ALL_FONT_DUALCOLOR / ID_TITLE_SCROLL_DUALCOLOR / ID_EVENT_TEXT_DUALCOLOR)

Font text can render in two colors: the bottom half keeps the designated
color, the top half is lightened toward white, split by a curvy
per-column boundary. Four toggles in `data/valstore.json` (compiled
default 0 = off, so behavior without the file is unchanged; 1 = on):

- `ID_TITLE_FONT_DUALCOLOR`: main-menu (title screen) item text only.
  HW-only: `EngineSW::drawMenu` is a stub and renders no menu text.
- `ID_ALL_FONT_DUALCOLOR`: extends the effect to every HW font draw —
  menu items of any menu, status bar, prompts, boss names, countdown.
  Excluded: ATTR_MSG message popups (0xf0..0xff, `drawEventText`) and
  the menu shadow passes stay single-color; the SW backend is
  unaffected.
- `ID_TITLE_SCROLL_DUALCOLOR`: the title screen scroller (bottom of the
  screen) on its own. Independent of the all flag: 0 = single color
  even when `ID_ALL_FONT_DUALCOLOR` is on, 1 = dual even when it is
  off. The black shadow pass stays single-color.
- `ID_EVENT_TEXT_DUALCOLOR`: in-game event text popups on their own,
  same independent semantics; ATTR_MSG strings (0xf0..0xff) always
  stay single-color.

Sync points:

- **Rule** lives in `src/color.h`: `dualColorTop()` (lightens toward
  white with a saturation-scaled ratio `5/8 - 1/8 * S`: saturated hues
  like menu yellow/lime/red keep the historical 1/2 tint, desaturated
  ones — the gray family — get a stronger 5/8 step; the old 1/4 floor
  was invisible against black, the Hall of Heroes list read as flat,
  fixed 2026-12-24) and `DUAL_COLOR_CUT[8]` (glyph column ->
  first bottom-half row; one gentle S-wave per 8-px glyph, identical for
  every glyph so the curve reads along the line, both halves keep >= 2
  rows). Single source of truth — renderer and pixel oracle both read
  it. Do not fork the curve or the lighten when extending.
- **Renderer**: `BitmapFont8x8::drawCharDual` (`src/font8x8.h`) draws each
  glyph as two column-slice bands (top band tinted `top`, bottom band
  keeps `bottom`); the trailing `dualTop` param on `drawText` switches a
  whole string into that mode (italic is ignored there; `bgColor` is
  honored — `fillGlyphBg` paints the chip before the slices). SDL3
  snapshots the texture color-mod into the command queue per
  `SDL_RenderTexture` call (`PrepQueueCmdDraw` -> `QueueCmdSetDrawColor`),
  so interleaving color-mod switches between slices is safe on GPU *and*
  software renderers; the SW blit path also de-RLEs static textures for
  partial src rects (`PrepTextureForCopy`).
- **Gates** (all in `src/engine_hw.cpp`, read per draw):
  - `drawMenu`: `dualItems` = (main menu && title flag) || all flag —
    item text, caret and bar options go dual; the two shadow passes stay
    single-color outlines.
  - `fontDualTop()` (file-local): returns the `drawText` dualTop argument
    for every other HW string (generic `drawFont`, status bar, sugar,
    bomb, timeout, boss name) — nullptr when the all flag is off.
    `forced` bypasses the master flag for the per-surface toggles.
    Scratch-backed: drawText consumes it during the call and the draw
    path is single-threaded.
  - `EngineHW::drawFont` takes a `dualMode` tri-state (-1 = follow the
    all flag, 0/1 = override): the title scroller in `src/engine.cpp`
    passes `ID_TITLE_SCROLL_DUALCOLOR` straight through; the title
    screen's blinking "PRESS SPACE TO START" prompt passes 0 (forced
    single-color white + BLACK drop shadow, maintainer ruling
    2026-12-24); every other caller keeps the default. The SW
    override ignores it.
  - `drawEventText`: `ID_EVENT_TEXT_DUALCOLOR` gates event popups on its
    own (forced); `isMsg` (RANGE MSG0..MSGF, the ATTR_MSG strings)
    always stays single-color.
- **Flag**: added per the [valstore-settings.md](valstore-settings.md)
  recipe (enum, `g_valDefs` row, JSON entry, default 0). No serialized
  state touched -> no `ENGINE_VERSION` bump.
- **Tests**: `test_sdl_dualcolor_font` in `tests/unit/t_sdl_smoke.cpp` is
  the pixel oracle: synthetic all-0xFF font on a temp file (no dependency
  on the private `data/bitfont.bin`), `SDL_CreateSoftwareRenderer` on a
  bare surface (no window — see the exception note in
  [sdl-smoke-tests.md](sdl-smoke-tests.md)), `SDL_RenderReadPixels`
  readback; asserts all 64 glyph pixels against `DUAL_COLOR_CUT` /
  `dualColorTop`, plus a single-color regression cell ('B', the flag-off
  contract), a dual-with-bgColor cell ('C', its punched row shows the
  chip -- the status-bar contract) and a background-bleed check. Mutation-checked 2026-12-24:
  swapping the top-slice tint turns the oracle red. `t_valstore` pins the
  compiled defaults (0), the JSON overrides, and the file domains (0/1)
  for all four toggles.

The EngineHW-level gates themselves have no dedicated suite —
`engine_hw.cpp` stays "dedicated coverage pending" in the compliance
checklist; the render rule underneath them is fully oracle-covered.
