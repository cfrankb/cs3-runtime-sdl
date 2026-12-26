# SW blendTint call sites tinted the wrong hue (ARGB hex vs ABGR pixels)

Resolved 2026-12-25 (found during P3-B vignette work, fixed same day).

## Symptom

Three `EngineSW::blendTint` call sites passed raw hex tints written in
the ARGB convention — breath `0xc80000` and door-deny `0xff0000` as
"red", telegraph `0xffff00` as "yellow" — but the canonical pixel
layout is `0xAABBGGRR` (SDL `ABGR8888`, little-endian memory
R,G,B,A; `src/color.h` `RGB()`, pinned by
`docs/audits/Frame.cpp.audit.md` Notes): bits 16-23 are **blue**.
The low-health breath and door-deny blink therefore washed **blue**
in the SW/Qt path while HW rendered red (`SDL_Color{200,0,0}` breath,
`RED_BUMP{255,0,0,120}`), and the telegraph "yellow" tint pulled
toward cyan (`ColorMod(255, …)` on the HW side is red-dominant).

## Root cause

`blendTint` lerps channels positionally (correct), but its locals were
named `tr/tg/tb` reading bits 16-23 as "red", and its doc comment said
"tint (0xRRGGBB)" — teaching the wrong convention at every call site.
The `t_gamemixin` blend tests pinned the positional maths with
hue-labeled comments ("toward red", "hw RED_BUMP"), so they stayed
green through the mismatch.

## Fix

- Call-site constants corrected to ABGR (`src/engine_sw.cpp`):
  breath `0x0000c8`, door deny `0x0000ff`, telegraph yellow `0x00ffff`
  / red `0x0000ff`.
- `blendTint` locals renamed `bb/gg/rr` (results `nb/ng/nr`), doc
  comment rewritten to state the `0xAABBGGRR` layout and the
  red-200-is-`0x0000c8` rule. Names only — zero behaviour change in
  the helper.
- `t_gamemixin` blend asserts re-computed for the corrected tints
  (red 1/4 `0xff603057`, yellow 1/4 `0xff606f57`, breath `0xffe6e6f9`,
  bump `0xff000078`); the new P3-B vignette asserts pin red-in-low-byte
  end-to-end (exact `0xff00001f/3e/5e` pixels per hurt stage).

## Verification

Build clean; full ctest 154/155 (sole red `test_game_ai`, pre-existing
and unrelated). clang-format clean on all touched hunks.