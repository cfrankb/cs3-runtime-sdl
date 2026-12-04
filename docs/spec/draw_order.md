# draw order

this is expected drawing order (game mode)

- layers in reverse order (2, 1, 0)
- fx back
- player
- monsters (actors) + special-case mob actors
- fx front
- overlays
- bosses
- ui

## implementation sequence (both backends, `drawViewPortDynamic`)

**Known contradiction (open):** the backends draw the player and the plain
actors **before** fx-back; the list above expects them **after** it (fx-back
under player/actors, not over them). Both backends deviate identically — the
placement is the P0 "old tile-pass slot" and is pinned bit-exact by the
viewport/screen suites, so correcting it is a deliberate behavior change
(not yet scheduled; code untouched per maintainer instruction 2026-12-02).

| # | pass | vs list | notes |
|---|------|---------|-------|
| 1 | layers, `layerCount-1 .. 0` | ok | Foreground-type layer tiles deferred to the overlays pass |
| 2 | player | **early** — list places it after fx-back | drawn before fx-back, so back-layer fx covers the player |
| 3 | plain actors (crushers, boulders, bullets, ghosts...) | **early** — list places them after fx-back | hold the old tile-pass slot below fx-back |
| 4 | fx back | ok | includes telegraph hint tints |
| 5 | special-case mob actors | ok | `isSpecialCase` tiles (`calcSpecialFrame` dialect); list's one actors line covers plain (row 3) + these |
| 6 | fx front | ok | |
| 7 | overlays | ok | deferred Foreground layer tiles |
| 8 | bosses | ok | hp gauge and name ride the boss slot |
| 9 | ui | ok | flash/shake, game status, scroll, event text, healthbar, keys, ui, menus |
