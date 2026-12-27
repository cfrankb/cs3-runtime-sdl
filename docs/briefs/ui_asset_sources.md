# UI/UX asset sources (itch.io scan, 2026-12-26)

Inventory of pixel UI/UX packs scanned from itch.io that could be adapted
for this game. Sister file to [vfx_sources.md](vfx_sources.md) (VFX).
Ingestion ritual stands: `docs/ASSET_LICENSES.md` entry (license, source,
attribution, used-by) and **no asset lands in `data/` before the maintainer
picks** — Q6 free-first ruling, `docs/plans/new_powerup.md` 2026-12-24.

## Hard constraints (low resolution)

- Art space is **320×240** (`DEFAULT_WIDTH/HEIGHT`, `src/defaults.h:24-25`);
  the window is a 2× integer upscale (`PIXEL_SCALE = 2`, `src/engine.h:273`).
- Tile grid is **16×16** (`TILE_SIZE`, `src/engine.h:66`); the font is
  **8×8** (`src/font8x8.h`). UI pieces must be designed on a 16px grid
  (icons/hearts 8–16px), 1px outlines, no anti-aliasing, whole-number
  scaling only.
- Recolor target is the `src/theme.h` palette tokens (HUD_COLOR_*,
  MENU_COLOR_*; plan F12). Packs shipping `.gpl`/`.hex` palettes or an
  index/LUT swap are cheapest to match.
- 64px+ elements eat the screen at 320×240 → 32×32-grid and 64/128px-icon
  packs are rejected (see below).
- Existing chrome is code-drawn (P1–P3; see [ui-chrome-patterns.md](ui-chrome-patterns.md))
  plus `data/pixels/uisheet.png` loaded via `m_uisheet`
  (`src/gamemixin.h:270`). New packs either extend that workflow or add a
  sheet through assetman — an engine decision, not an asset one.

## Already covered — do not re-hunt

`new_powerup.md` asset hunt (2026-12-24/25) already lists: Tiny Pixel FX
(CC0), PVFX Foundry (PD), **Game UI Kit FREE 16×16 (michelclauwaert, NYP)**
— hearts ×4 styles, bars, coins & gems, HUD digits, boss bar, toasts, 8
screen transitions, 3 fonts; Free Pixel UI Pack 869 elements
(ArslanEren-Dev); CraftPix free RPG UI; card frames — Ivalpe free sample
(**licence to verify on-page**), IndigoLay $4.99 fallback; wallet icons —
GDM free RPG pixel pack, OGA CC0 currency icons (32×32). Local VFX packs:
[vfx_sources.md](vfx_sources.md).

## New candidates (this scan)

| Pack | Link | Price / licence | AI disclosure | Grid | Covers → game need |
|---|---|---|---|---|---|
| Fantasy UI Borders (Kenney) | https://kenney-assets.itch.io/fantasy-ui-borders | name-your-price, **CC0 1.0** (verified on-page 2026-12-26) | none | check tilesheet at ingestion | 130+ 9-slice window/dialog borders → menu/title/panel chrome at zero licence risk; rated 4.9/24 |
| RPG UI KIT (chunkcraft) | https://chunkcraft.itch.io/free-rpg-ui-kit | free, commercial ok, credit optional, no redistribution | none | 16×16, separate PNGs + 1x/4x sheet | 9-slice panels ×3 (navy/parchment/wood, gold trim), **hearts full/half/empty**, HP/MP/XP bars, 21 icons (coin, gem, **key**, chest, **shield**, potions, clock, hourglass, skull…), inventory slots, 4 cursors, checkbox/radio/slider → HUD hearts row, diamond/key counters, OPTIONS toggles, boss-bar frames |
| Universal 16-Bit UI & HUD Free (Nvisibles) | https://nvisibles.itch.io/universal-16-bit-pixel-art-ui-hud-pack-free | free, no attribution required | AI-assisted (graphics) | 16×16 | HP bars w/ heart icon + stone/wood/gold frames, menu buttons (play/pause/settings/save/exit/map/trophy), **keyboard prompts (WASD/Esc…)**, OK/Cancel, coin & gem counters, parchment dialogue scroll, **level-up ribbon + 3-star reward markers**, toggles/sliders → status/event banners, menu chrome, reward ribbons |
| Cozy Pixel UI & HUD Lite (HappyToonsStudio) | https://happytoonsstudio.itch.io/cozy-pixel-ui-hud-lite | free, credit optional | none | 16×16 | 197 elements: 22 panels (9-slice-friendly), 86 buttons/controls incl. toggles, 75 HUD pieces (bars w/ 8-step fills, hearts, coins, clock badges), ribbon banners, nameplates, 14 cursors + emote bubbles → banner/ribbon chrome, options controls. **Style risk:** cozy warm palette vs the game's arcade-fantasy tone — swatch-test before adopting |
| Pixel UI Free Sampler (offline-desk-tools) | https://offline-desk-tools.itch.io/pixel-ui-free-sampler | free | AI-assisted (code-drawn, human-reviewed) | 16×16, single Slate palette | 50 PNGs + 5 animations: spinner, coin spin, button press, bouncing arrow, **dither screen transition**; panels, bars, checkbox, cursor, dialogue/inventory windows, map markers → the dither fade is a direct candidate for the `level-transition-fx-plan` backlog; recolor Slate → theme.h |
| Ironbound — Dark Fantasy RPG UI (Crowware) | https://crowware.itch.io/ironbound | free, tips optional | AI-assisted (graphics) | icons 16×16; panels larger — verify | 94 components incl. **player & boss bars**, 120 item/status icons, 63 animation strips (delayed damage, cooldowns, loot glints, button presses), Aseprite files + palette + JSON + 9-slice margins → boss HP-bar dressing, hit-flash strips. Dark-fantasy tone matches the boss roster (Mr. Demon / Ghost / Beholder) |
| Pixel Fantasy UI Kit: Stone & Gold + Parchment (Millhouse55) | https://millhouse55.itch.io/pixel-fantasy-ui-kit-stone-gold-parchment | paid (price not verified); **free Lite sample** | none stated | 16px grid, 31-color palette, 1px outline, top-left light | Documented 9-slice margins, 20 buttons × 4 states, tileable bar fills, 64 16×16 icons, **8×8 tintable white font (size-matches font8x8)**, palette `.gpl`/`.hex` + color-swap list, atlas JSON → best-documented adaptation path. Font swap itself is Q3 territory (do not touch font logic) — size reference only |
| Framewright 2 (Cabin Circuit) | https://cabincircuit.itch.io/framewright-pixel-ui-kit | **$2**; free Lite = complete Oakhold theme (88 parts) | procedural code + human review | 9-slice parts (grid unverified) | 6 themes (Oakhold wood/parchment, **Cryptstone dungeon**, Inkline dark-minimal+amber), 528 parts, 143 icons, seam-tested tiling, no font → cheap paid fallback; Cryptstone/Inkline could suit dungeon levels |

## Rejected / one-liners

- **Gridwright 32×32 ornate** — 32px grid too coarse for 320×240 (one
  element = 2 tiles; nearest-neighbor 2× downscale wrecks 1px outlines).
  Already noted in `new_powerup.md` as a paid VFX fallback only.
- **The Honored One TN — Fantasy RPG UI Kit** — 64×64/128×128 icons and
  cursors are too large; AI-assisted.
- **riekahq Soft Modern UI Lite** — modern coral/mint style mismatch;
  AI-drawn.
- **Jadewood UI sampler (jjkittyy)** — cute pastel palette; 15-piece
  sample adds nothing beyond chunkcraft.
- **Juanma Runeframe UI** — price unverified; the palette-swap LUT idea is
  nice but 36 parts × 6 themes is thin; AI-assisted pipeline.
- **Digital Googes Parchment & Slate ($3.49 sale)** — capable paid fallback
  (16×16 + 32×32, 5×7/7×9 fonts) but less documented than Millhouse /
  Framewright; keep as last resort.

## Shortlist (free-first per Q6)

1. **Kenney Fantasy UI Borders** — CC0 chrome, zero licence risk.
2. **chunkcraft RPG UI KIT** — free 16×16 HUD widgets (hearts, key/gem/
   chest icons, toggles) that map 1:1 onto existing HUD slots.
3. **offline-desk-tools sampler** — the dither transition for the
   level-transition-fx backlog.
4. **Nvisibles** — menu buttons, keyboard prompts, reward ribbons (AI
   disclosure noted; maintainer call).

Paid fallbacks **only if the style hunt comes up short** (Q6 rule):
Millhouse Lite sample (free) → Framewright 2 ($2) → Riclmbr *Fantasy Pixel
UI 500 elements* ($4.86+ on winter sale, **CC0 after purchase**, no-AI tag,
16×16). Note: search snippets advertised Riclmbr as CC0-free; the page
itself is pay-what-you-want-above-$4.86 — verified 2026-12-26. Its 60 spell
icons would map neatly onto the reward-card candidates (Resurrect ≈ second
wind, Thorns, Divine/Mana Shield ≈ shield, Potion Poison/Regrowth ≈
antidote, Elixir ≈ alchemy) — only useful if bought; Ivalpe/IndigoLay
remain the card-frame candidates of record.

## Adaptation notes

- 9-slice: use documented margins (16px on 16×16 packs); corners fixed,
  edges/centre repeated. Bar frames + tileable fills → boss HP bar and
  %-heal tier bars (`new_powerup.md` Phase 2).
- Nearest/point filtering, no mipmaps; art stays 1× and the engine's
  `PIXEL_SCALE = 2` does the upscale — never bake 2× exports into `data/`.
- Recolor to `theme.h` tokens rather than adopting pack palettes wholesale;
  prefer single-palette or LUT-swap packs for cheap theme matching.
- Hearts: the game's row is `preloadHearts`-driven (`src/engine_hw.cpp:267`)
  — a full/half/empty set only helps if the health model gains halves;
  today it is whole hearts, so an empty/full pair is the actual need.
- Every ingested pack gets an `docs/ASSET_LICENSES.md` row before use.