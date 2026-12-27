# Low-res UI asset adaptation (hi-res strips → 320×240 / 640×480)

Recipe established 2026-12-26 while adapting the hi-res boss-bar strips
(empty track, red fill, ornate gold frame; sources staged in
`.tmp/staging/src/`, first run: 760×76 → 320×32, `--matte straight`) for
the low-res art space. Generator: `bin/gen_lowres_ui.py`. Staging outputs
go to `.tmp/staging/` (gitignored);
nothing lands in `data/` until the maintainer picks (Q6 rule, see
[ui_asset_sources.md](ui_asset_sources.md)).

## Why binary alpha

The HW renderer alpha-blends; the SW renderer alpha-tests — alpha is on or
off, no gradient transparency. A smooth-alpha asset therefore looks correct
on only one backend: SW turns partial alpha into jaggies or erases faint
pixels outright. Rule for variants: **alpha is exactly {0, 255}**.

- Hard edges: 0 or 255, no anti-aliasing.
- Fades (bevel glow, emblem shine): replace smooth gradients with **ordered
  dither (Bayer 4×4) baked into alpha**. HW blends the dither into a
  translucent-looking texture; SW's alpha-test draws the same pattern. One
  asset, both backends, consistent look.
- The SW alpha-test threshold must be a named constant when the renderer is
  wired; dither density is designed around ~128.

## Hard constraints (inherited from ui_asset_sources.md)

- Art space is **320×240 logical**; the window is a 2× integer upscale
  (`PIXEL_SCALE = 2`). Art stays 1× — never bake 2× exports into `data/`.
- 16 px grid, 1 px outlines, no AA, point filtering, whole-number scaling.
- Recolor to `theme.h` tokens is a separate later step; variants keep source
  hues.
- Ingestion ritual: `docs/ASSET_LICENSES.md` row before use.

## Pipeline (bin/gen_lowres_ui.py)

1. Source must be RGBA with **true alpha**. RGB-on-a-matte sources are not
   guessed at — convert them first.
2. Pick the alpha convention per source: `--matte straight` (default, PNG
   standard) or `--matte black` (source composited over black; un-mattes so
   partial-alpha edges don't darken). Inspect: does RGB stay bright under
   partial alpha (straight) or dim toward transparent (matted)?
3. BOX-downscale RGB and coverage to the target width; height proportional.
4. Alpha: `on = coverage > bayer4 threshold` → 0/255 only.
5. Emit `<stem>_w<N>.png` plus `<stem>_w<N>_preview.png` (strip centered on
   a black 320×240 canvas) for in-context review.

Usage:

```
python3 bin/gen_lowres_ui.py --width 320 --out .tmp/staging SRC.png ...
```

## Open items

- 640×480 pass: same sources with `--width 640`; re-check that 1 px lines
  survive the downscale.
- 9-slice: if the runtime slices strips at draw time, keep end caps at 1:1
  and stretch/tile middles; the bitmap variant is the full-bleed fallback.
- Threshold constant naming in the SW blitter (asset authoring and blitter
  must not drift).