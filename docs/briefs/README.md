# Briefs

Short how-to procedure notes for recurring tasks in this codebase.
Consult this directory's entries before re-deriving a process.

- [ipath.md](ipath.md) — adding a new `IPath` pathfinding algorithm.
- [boss-hitboxes.md](boss-hitboxes.md) — how boss hitboxes, the de-facto
  walkbox and boss collision work (current state + pending addendum).
- [bosses-ini-key.md](bosses-ini-key.md) — ritual for adding a per-boss
  scalar key to `data/bosses/bosses.ini` (field, parse, tokenizer,
  consumers, tests, compliance).
- [valstore-settings.md](valstore-settings.md) — recording a scattered
  engine constant in `data/valstore.json`.
- [option-menu-toggle.md](option-menu-toggle.md) — adding a toggleable
  option to the OPTIONS menu: role/member/item/apply sync points, the
  Engine-base setter pattern, and the dual HW/SW font-shear rule.
- [esc-back-navigation.md](esc-back-navigation.md) — ESC/START back
  navigation on UI screens: the `escBack()` gate, destination-cooldown
  held-key guard, free origin via menu-active flags, cursor/highlight
  preservation, and the headless test pattern.
- [dualcolor-title-font.md](dualcolor-title-font.md) — dual-color fonts
  (ID_TITLE_FONT_DUALCOLOR / ID_ALL_FONT_DUALCOLOR): the color.h rule,
  the column-slice renderer, the HW gates (menu, fontDualTop, ATTR_MSG
  exclusion), and the surface-renderer pixel oracle.
- [automators.md](automators.md) — automator chains: forward/reverse
  `next`/`back` stepping, trigger model, and the `automator_t`
  serialized-field version-bump ritual.
- [sdl-smoke-tests.md](sdl-smoke-tests.md) — headless SDL testing via dummy
  drivers: the t_sdl_smoke pattern, skip guards, and the traps (all four
  coverage-plan findings fixed 2026-12-15; kept as history).
- [gcov-per-function.md](gcov-per-function.md) — per-function coverage from
  gcc 16 gcov: why `-f` text is unusable, the `-j` JSON pattern, prefix-only
  noise filtering, vendored `/src/` path pollution.
- [draw-rate-policy.md](draw-rate-policy.md) — 24Hz logic vs draw rate:
  desktop always paints 24fps, web targets 12fps with a headroom governor
  that upgrades to 24fps; calibration knobs and the wasm build check.
- [ui-chrome-patterns.md](ui-chrome-patterns.md) — UI chrome since P2:
  the HW/SW mirror rule, the `drawPanel()` surface trap, the font
  bgColor chip trap, coordinate conventions, blink cadences, and the
  golden refresh sites.
- [ui_asset_sources.md](ui_asset_sources.md) — itch.io pixel UI/UX scan
  (2026-12-26): low-res constraints (320×240 art space, 16px grid, 8×8
  font), verified free/paid candidates mapped to game UI needs, rejected
  list, shortlist under the Q6 free-first rule, adaptation + ingestion
  notes. Sister file to vfx_sources.md (untracked, local inventory).
- [lowres-ui-adaptation.md](lowres-ui-adaptation.md) — recipe for decimating
  hi-res UI strips into 320×240/640×480 binary-alpha variants: HW blend vs
  SW alpha-test contract, Bayer-dither fades, `bin/gen_lowres_ui.py`.
- [victory-screen.md](victory-screen.md) — terminal banner modes (YOU WIN
  recipe): trigger contract, both-backend banner mirror, mainLoop terminal
  branch, paint dispatch, theme config key, and the test pins (including
  the `hiscores-cs3.dat` cwd trap).

- [trace-golden.md](trace-golden.md) — the byte-pinned `t_trace` golden:
  what the wire hash covers (animator dead slots, `unordered_map`
  insertion order, tile-ID clamping), the "identical hash =
  byte-neutral fix" diagnostic tell, and the scratch-tree bisect
  recipe.

More briefs to be added as recurring tasks show up.

Agents should ALWAYS update this README.md file when adding new briefs.