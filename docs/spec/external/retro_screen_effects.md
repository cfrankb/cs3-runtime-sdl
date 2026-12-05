# Retro screen-transition and viewport effects (external reference)

Behavioral specification of classic effects for reimplementation on
SDL3. Hardware details (VIC-II registers, raster IRQs, charsets, sprites)
are deliberately omitted; only the observable behavior and the parameters
needed to reproduce it are kept.

**Intended audience: developers and AI agents.**
- Developers: the numbered sequences are the target behavior; every
  "Parameters to tune" list is a config knob to calibrate by feel against
  the originals (see References), not a spec to match exactly.
- AI agents: implement the numbered steps as stated; treat each step's
  invariants (random scatter not wipe/fade, input frozen during
  transition, dead-zone hysteresis) as acceptance criteria. Do not port
  C64-era workarounds (sprite masks, charset cycling, double-buffered
  raster tricks) — SDL3 render-viewport clipping and per-frame blits
  replace them, as noted per section. The "Compliance open items" list
  is the checklist a finished implementation must turn on.

## References (consulted 2026-12-04)

### Maniac Mansion (Lucasfilm Games, 1987)

- Annotated C64 disassembly:
  [pditincho/mm-explained](https://github.com/pditincho/mm-explained)
  (`shutter.asm` — viewport shutter open/close; `render_room.asm` —
  room viewport rendering and scrolling)
- Same project, alternate mirror:
  [commercial-game-sources/maniac_mansion](https://github.com/commercial-game-sources/maniac_mansion)
- pagetable.com, "The Mansion — Technical Aspects" (permalink):
  <https://www.pagetable.com/117> (SCUMM v0 internals, double-buffered
  scroll cost, RLE room graphics)
- "What's on the screen: Maniac Mansion" (VIC-II screen composition):
  <https://www.stum.de/2014-02-10/whats-on-the-screen-maniac-mansion>
- GameSpot, "Building Maniac Mansion" (design intent behind scrolling):
  <https://www.gamespot.com/articles/building-maniac-mansion/1100-6302341>
- Wikipedia: <https://en.wikipedia.org/wiki/Maniac_Mansion>
- C64-Wiki: <https://www.c64-wiki.com/wiki/Maniac_Mansion>

### Boulder Dash (C64, 1984)

- Disassembly docs (v1 build), the authoritative set:
  [henols/c64_games](https://github.com/henols/c64_games/tree/main/boulder_dash)
  — [screen.md](https://github.com/henols/c64_games/blob/main/boulder_dash/v1/docs/screen.md)
  (two screens, scroll, cover/reveal, sparkle, flash),
  [cave_format.md](https://github.com/henols/c64_games/blob/main/boulder_dash/docs/cave_format.md),
  [v1/README.md](https://github.com/henols/c64_games/blob/main/boulder_dash/v1/README.md)
  (main-loop flow: decode cave, cover, uncover),
  [development.md](https://github.com/henols/c64_games/blob/main/boulder_dash/docs/development.md)
  (release lineage)
- Boulder Dash C64 Inside FAQ (engine internals, per-cave animation
  flags): <http://www.gratissaugen.de/erbsen/BD-Inside-FAQ.html>
- C64-Wiki: <https://www.c64-wiki.com/wiki/Boulder_Dash>
- VGMPF, Boulder Dash (C64) (release/audio behavior notes):
  <https://www.vgmpf.com/Wiki/index.php?title=Boulder_Dash_(C64)>
- AtariAge threads on animation technique (charset cycling, scrolling):
  [2005 thread](https://forums.atariage.com/topic/80890-what-technique-does-boulderdash-use-for-animation),
  [2015 thread](https://forums.atariage.com/topic/237074-boulder-dashs-famous-smooth-animation)
- Official site (series context): <https://boulder-dash.com/>

### Gauntlet I & II (C64, Gremlin / U.S. Gold / Mindscape, 1986/1987)

No disassembly exists; these references are contemporary reviews —
lower evidence grade than the two games above.

- C64-Wiki, Gauntlet: <https://www.c64-wiki.com/wiki/Gauntlet> (live
  camera scrolling during play; per-level load jingle)
- C64-Wiki (de), Gauntlet II with Power Play 3/1988 review quoting G1's
  scrolling as the smoother benchmark:
  <https://www.c64-wiki.de/wiki/Gauntlet_II>
- The King of Grabs retrospectives:
  [Gauntlet C64](https://thekingofgrabs.com/2022-03-04/gauntlet-commodore-64),
  [Gauntlet II C64](https://thekingofgrabs.com/2024-07-12/gauntlet-2-commodore-64)
  (pre-level "what's new" intro screens)
- Lemon64 entries: <https://www.lemon64.com/game/gauntlet>,
  <https://www.lemon64.com/game/gauntlet-ii>
- C64-Wiki, "Flip-Screen": neither Gauntlet appears in the catalogue of
  flip-screen transition styles — they scroll instead.

### Demon Stalkers (C64, Micro Forté / EA, 1987) — negative result

No disassembly or documented transition effect found; levels are fixed
21x12 single-screen mazes and stair changes appear to be plain
flip-screen cuts. Kept here so it is not researched again:
- <https://en.wikipedia.org/wiki/Demon_Stalkers>
- <https://www.lemon64.com/game/demon-stalkers-the-raid-on-doomfane>
- <https://gamefaqs.gamespot.com/c64/568302-demon-stalkers/faqs/23103>

### Cross-game

- C64-Wiki, "Flip-Screen" (catalogue of room-transition styles across
  C64 games; useful vocabulary for effect naming):
  <https://www.c64-wiki.com/wiki/Flip-Screen>

## 1. Viewport shutter transition (Maniac Mansion)

Purpose: hide the room swap when the player's character walks from one
room/screen into another.

Model: the play area ("animation window") is a rectangular viewport inside
a fixed UI frame (message line above, menu below). On a room change:

1. **Shutter close:** the viewport is progressively covered by horizontal
   slats (or a single sweep) until the full viewport is blank.
2. **Swap:** while blank, the new room's static background and actor
   positions are blitted into the viewport.
3. **Shutter open:** the cover retracts to reveal the new room.

Parameters to tune (calibration knob):
- Sweep duration: ~0.3–0.5 s each way (original felt roughly one blink).
- Slat count / stripe height: original looked like blinds; a plain
  top-to-bottom wipe is an acceptable simplification.
- Input is frozen during the transition.

SDL3 mapping: two rect fills (or a clip-rect that grows/shrinks) over the
game viewport; swap the scene at the fully-closed frame. No shaders needed.

Note: *within* a room the original scrolls its oversized background
(both axes) to follow the character; the shutter only runs on the room
change itself.

## 2. Cave cover/reveal dissolve (Boulder Dash, cave-to-cave)

Purpose: transition between levels ("dimensions") and between lives.
It is a random salt-and-pixel dissolve, not a wipe or fade.

Model over a cell grid (original: 40x22 cells):

1. **Cover-in (erase old cave):** for N passes (~48), pick one random
   column per screen row and paint that cell with a "cover" tile, until
   the whole view is cover tiles.
2. **Churning cover:** while fully covered, the cover tile animates — its
   bitmap scrolls up one pixel-row per frame — with a noise sound at
   random pitch. This runs while the next cave is generated off-screen.
3. **Reveal (new cave appears):** for M passes (~69), pick one random
   column per cell row and draw the real cell there. Cells pop in
   scattered across the whole screen; the player perceives a random
   sparkle-dissolve into the new cave.
4. **Finalize:** draw all remaining cells in order, start play
   (character digs out of its entry tile).

Parameters to tune:
- Number of passes (speed of dissolve), random-seed source.
- Cover-tile animation speed (pixel rows per frame) and churn sound.

SDL3 mapping: iterate a cell array, `SDL_RenderGeometry`/blits per pass;
cover-tile churn = a small animated texture or per-frame texture offset.
Both passes are `O(passes * rows)` blits — trivial for modern GPUs; cap
passes per frame to keep the original pacing (~2–3 s total).

## 3. Scrolling viewport (Boulder Dash, shared context)

The play window follows the player with smooth sub-tile scrolling; the
map is larger than the window (original: 40x22-cell map, 20x12-cell view).

- Scroll step: 2 pixels per frame at 50 Hz (PAL), i.e. one 8-px tile
  row/column takes ~8 frames. Keep the step a config knob so it can be
  calibrated against feel, not exactness.
- Dead zone: scrolling starts only when the player crosses trigger
  margins near the window edge and stops once they are back near the
  center (original hysteresis: cols 3/9–10/16, rows 4–5/7–8/11).
- Edges clamp: the view stops at the map border; no wrap.

SDL3 mapping: a float camera offset, `SDL_RenderCopy` of the world with
`-offset` as dst origin. The original needed sprites to mask the ragged
partially-scrolled tile row at the window's top edge; in SDL3 just clip
the render viewport to the play area — the mask problem disappears.

## 4. Small companion effects (Boulder Dash)

- **Collect flash:** when the required gem count is reached, flash
  border + background white for ~6 frames (≈120 ms) before the exit
  opens. SDL3: brief `SDL_SetRenderDrawColor` clear override.
- **Bonus-life sparkle:** empty background tiles flicker with random
  1-pixel noise for ~5 s. SDL3: overlay random pixels on background-tile
  regions for a fixed frame count.

## 5. Continuous-scroll dungeon + interstitials (Gauntlet I & II)

Purpose: no designed screen transition — the seamless scrolling camera
*is* the transition. Evidence grade is lower here (reviews, no
disassembly; see References).

Model:
1. Each dungeon is one large playfield; the camera follows the player(s)
   with live scrolling in 4 directions. Doors are gaps in walls, not
   screen boundaries. (Same viewport mechanics as section 3.)
2. Dungeon-to-dungeon: on entering the exit door, the hero walks toward
   the screen edge and off (sprite walk-out; the arcade's corridor zoom
   was not reproduced), then a plain **interstitial screen** introduces
   the next dungeon ("what's new"), then the new dungeon loads/plays.
3. Gauntlet II's scrolling was reviewed as *less* smooth than
   Gauntlet I's — smoothness is a quality knob, not a given.

SDL3 mapping: reuse the section-3 camera; interstitial = one extra
scene state between levels. Nothing to port beyond the walk-off beat,
which is a scripted player animation with input suppressed.

## Compliance open items

> Status 2026-12-05: implemented per `docs/plans/level-transition-fx-plan.md`
> (reveal/hide windows, HW shutter + scatter dissolve, knobs; engine_sw
> deferred). Pure logic verified by `tests/unit/t_screenfx.cpp`; the HW
> overlay needs manual smoke before the render items below are checked.
> Camera items (§3) remain covered by the camera plan, not this change.

- [ ] Shutter close/swap/open sequence runs with input frozen (TBD suite).
- [ ] Cover/reveal dissolve produces scatter-in, not wipe/fade.
- [ ] Viewport scroll uses configurable pixel step + dead-zone hysteresis.
- [ ] All timings/durations exposed as calibration knobs.
- [ ] Multi-screen dungeons use one continuous scroll (no per-room
      transitions), with a walk-off + interstitial between dungeons.
