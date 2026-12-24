# Engine UI-drawing divergence audit — base vs EngineHW vs EngineSW

- Date: 2026-12-24
- Status: **pending maintainer rulings** for F1–F9, F12, F16. **F10 + F13 + F18 fixed
  2026-12-24** per maintainer ruling (see per-finding notes); everything else untouched by
  the audit itself (read-only).
- Tree state: run against the tree *including* the same-day round-2 fixes (HW/SW glyph-decoder
  unification via `BitmapFont8x8::glyphSlot`, `Engine::drawUI` baseY, scores-prompt centering,
  diamond cap). "Intentional #10" below verifies the glyphSlot fix.
- Scope exclusions honored per maintainer rulings (listed at the end so they are not re-reported).

## Round-2 cross-reference (chat findings not in the F1–F18 numbering)

- Round-2 "drawLevelIntro event reset divergence" = **F9** below.
- SW `m_fontData` is never populated in production (declared `gamemixin.h:272`, no filler in
  `src/`) → SW text draws nothing outside tests; known renderer-split WIP state. Not covered below.
- `drawLevelIntro` centering uses `strlen` size_t chains (same unsigned-wrap family as the
  scores-prompt bug) — identical in both backends, longest string fits the 320-px logical width;
  theoretical only. Left alone.

---

All verifications are complete. No files were modified (read-only throughout).

Scope: per-screen UI drawing in `src/engine.cpp`, `src/engine_hw.cpp`, `src/engine_sw.cpp`
(+ shared `font8x8.h`, `runtime.cpp` dispatch). Logical resolutions assumed: 320×240, 400×300,
512×384, 640×360 (`MIN_WIDTH_FULL=320`).

Confidence tags: **certain** = proven by code path; **likely** = strong inference;
**needs-ruling** = divergence is real but which side is "right" is a product decision.

---

## F1. `drawScores` scale policy completely diverged — **certain** (top finding)

Two independent scale policies for the same screen.

**Base** `src/engine.cpp:516-548`:

```cpp
int fullWidth = SCALE2X * getWidth();
if (fullWidth > 900) scaleX = 4; else if (fullWidth > 640) scaleX = 3;   // :519-527
scaleY = 2;                                                              // :529
const bool is4_3 = (getWidth() * 3 == getHeight() * 4);                  // :533
const int headerScaleX = is4_3 ? scaleX : scaleX / 2;                    // :534-535
...
y += headerScaleY + 1;                                                   // :544  (gap after '=')
const int scoreScaleX = is4_3 ? scaleX / 2 : std::max(1, scaleX / 4);    // :547-548
```

**SW** `src/engine_sw.cpp:1425-1458,1477-1478`:

```cpp
if (getWidth() > 450) scaleX = 4; else if (getWidth() > 350) scaleX = 3; // :1427-1434
if (getHeight() >= 450) scaleY = 3;                                      // :1435-1438 (dead, excluded)
if (getHeight() >= 350) scaleY = 3; else if (getHeight() >= 300) scaleY = 2; // :1439-1446
...
drawFont(bitmap, x, y * FONT_SIZE, t, WHITE, BLACK, scaleX, scaleY);     // :1453  header: NO is4_3 halving
y += scaleY;                                                             // :1458  NO +1 gap
drawFont(bitmap, 1, y * FONT_SIZE, t, color, BLACK, scaleX / 2, scaleY / 2); // :1477 rows, no floor
```

HW has no override → runs the base body (HW `drawFont` ignores bgcolor, transparent).

**Symptom per resolution** (FONT_SIZE=8; y measured in 8-px rows):

| Rez | Base | SW | Delta |
|---|---|---|---|
| 320×240 (4:3) | header (2,2), rows (1,1), first row y=6 | header (2,2), rows (1,1), first row y=5 | first row + prompt 8 px higher in SW (missing `+1` gap) |
| 400×300 (4:3) | header (3,2), rows (1,1), y=6 | header (3,2), rows (1,1), y=5 | same 8 px offset |
| 512×384 (4:3) | header (4,2)=32×16 px, '=' at 24, rows y=6, rows (2,1) | header (4,3)=32×24 px, '=' at 32, rows y=7, rows (2,1) | SW header 8 px taller; '=' and every row/prompt 8 px lower |
| 640×360 (16:9) | **non-4:3 rule**: header (2,1)=16×8, rows (1,1)=8×8, y=4, prompt y=15 | **no 4:3 rule**: header (4,3)=32×24, rows (2,1)=16×8, y=7, prompt y=18 | worst case: SW header 2× larger each axis, rows 2× larger, whole block ~24 px lower |
| latent w∈(320,350] | scaleX=3 (2w>640) | scaleX=2 (w≤350) | header/row width mismatch band |

**Minimal fix:** delete the SW duplicate —
`EngineSW::drawScores(CFrame &b) { b.fill(BLACK); Engine::drawScores(); }`.
The base body draws through virtual `drawFont(x,y,text,color,scaleX,scaleY)`, whose SW wrapper
(`engine_sw.h:67-70`) already routes to `target()`, and the SW arg order matches. The
`fill(BLACK)` must stay (F13: SW has no other clear). ~55 lines removed. If SW intentionally
wants its own policy, that needs a ruling instead.

## F2. Game-menu overlay exists only in HW — pause menu invisible **and undimmed** under SW — **certain** (fix scope needs-ruling)

**HW** `src/engine_hw.cpp:441-446`:

```cpp
if (m_menus->isMenuActive(MENUID_GAMEMENU))
{
    fazeScreen(0xb0);
    resizeGameMenu();
    drawMenu(*m_menus->get(MENUID_GAMEMENU), -1, (getHeight() - ...->height()) / 2);
}
```

**SW** `src/engine_sw.cpp:531-614`: `drawScreen` ends at `drawTimeout` (:612-613) — no GAMEMENU
block anywhere. Grep confirms `drawMenu(GAMEMENU)` is called only from `engine_hw.cpp:445`.

Symptom (all resolutions): under SW the pause menu is navigable (input live:
`runtime.cpp:2185-2187`) but the scene is not dimmed and nothing is drawn (`drawMenu` is the
Step-3 stub, `engine_sw.cpp:112-115`), and `resizeGameMenu()` (`engine.cpp:632-657`) never runs
under SW.

**Minimal fix:** mirror the block in SW `drawScreen` after `drawTimeout`:
`if (m_menus->isMenuActive(MENUID_GAMEMENU)) { fazeScreen(bitmap, ...); resizeGameMenu(); }` —
dimming works today via SW `fazeScreen`; item rendering waits on the documented drawMenu stub.
Ruling needed on whether SW menus are in Step-3 scope.

## F3. REC!/PLAY recorder indicator: drawn in SW, commented out in HW — and the commented HW code has the colors **swapped** — **certain** (intent needs-ruling)

**SW** `src/engine_sw.cpp:1741-1748` (active):

```cpp
if (m_recorder->isRecording())
    drawFont(bitmap, bx * FONT_SIZE, Y_STATUS, "REC!", WHITE, RED);      // white text, RED bg
else if (m_recorder->isReading())
    drawFont(bitmap, bx * FONT_SIZE, Y_STATUS, "PLAY", WHITE, DARKGREEN);
```

**HW** `src/engine_hw.cpp:508-531`: whole block inside `/* ... */`; the dormant code passes
`SColor::RED, &SColor::WHITE` for REC! — red text on **white** bg, i.e. the inverse of SW even if
restored. (Both bg plates are moot anyway: SW skips bg pixels == 0 → RED bg *is* drawn in SW
since RED≠0; HW would draw its bg plate — see F4.)

Symptom (all resolutions): HW users recording/replaying get no HUD indicator; if the HW block is
ever uncommented verbatim it will not match SW.

**Minimal fix:** either delete the HW block (recorder is a debug feature — ruling) or restore it
with SW-matching colors (`SColor::WHITE` text, `&SColor::RED` / `&SColor::DARKGREEN` bg).

## F4. HUD text backgrounds: HW draws opaque black plates, SW is transparent — **certain** (which is right needs-ruling)

**HW** passes an explicit bg at every HUD text site: `engine_hw.cpp:489, 497, 501, 505` (prompt,
score, DIAMONDS, LIVES) and `:657` (bomb count) — e.g. `:497`:

```cpp
m_font.drawText(m_renderer, tmp, SColor::WHITE, &SColor::BLACK, 0, Y_STATUS * SCALE, SCALE, SCALE);
```

`font8x8.h:154-165` (`drawChar`) fills an opaque `SDL_FRect` per glyph when `bgColor != nullptr`.

**SW** `engine_sw.cpp:1735-1739` calls plain `drawFont(...)` with default `bgcolor = BLACK`; SW
`drawFont` computes `pixColor = bit ? color : bgcolor` and writes only `if (pixColor)`
(`engine_sw.cpp:167,178-179`). `BLACK = RGB(0,0,0) = 0` (`color.h:40`) and `CLEAR = 0`
(`color.h:34`) → **every black bg pixel is skipped**: SW text is always transparent, and an
explicit `BLACK` bg is indistinguishable from `CLEAR`. (Same reason SW's `drawScores` `BLACK` bg
args at `engine_sw.cpp:1453,1457,1477,1485,1498` are no-ops — harmless there because
`fill(BLACK)` at `:1448` provides the canvas.)

Note the default-bg case is *not* a divergence: HW `drawFont` (`engine_hw.cpp:341`,
`const Color /*bgcolor*/`) ignores bg entirely, SW skips it — both transparent. The divergence
exists only at the explicit-bg call sites above.

Symptom (all resolutions): over a busy/bright scene, HW HUD text sits on per-glyph black plates;
SW text floats directly on the scene.

**Minimal fix (pick per ruling):** if the original CDS had plates → HW side is right and SW's
skip-on-zero decoder needs a real "draw black" path (semantic change, bigger). If transparent was
intended → HW: replace `&SColor::BLACK` with `nullptr` at the 5 sites (deletion). Note SW cannot
currently distinguish "caller wants black" from "no bg" — that conflation is the root cause.

## F5. "Lvl %d" sugar text: 6×6 font in SW vs 8×8 in HW — **certain** (minor)

**SW** `src/engine_sw.cpp:1584`: `drawFont6x6(bitmap, x, y, tmp, WHITE, CLEAR);`
**HW** `src/engine_hw.cpp:599-606`: the `drawFont6x6` call is commented out (:599); replaced by
`m_font.drawText(m_renderer, tmp, SColor::WHITE, nullptr, x * SCALE, y * SCALE)` — 8×8 atlas
glyphs, scale 1.

Symptom (all resolutions): identical position (`x = bx*FONT_SIZE`, `y = Y_STATUS + 2 + FONT_SIZE`),
but "Lvl 9" renders 30 px wide in SW vs 40 px in HW; glyph style differs. Bg matches (transparent
both).

**Minimal fix:** pick one font — restore HW's 6×6 path (needs an HW 6×6 blit; the atlas has no
6×6 variant, so likely SW should switch to `drawFont(..., WHITE, CLEAR)` 8×8 to match HW) or
vice versa. One-line change on the chosen side.

## F6. `HEALTHBAR_CLASSIC` config ignored by HW (always hearts); SW classic branch correctly lacks poison-green per spec — **certain** divergence, fix direction needs-ruling

- Config is backend-blind: `runtime.cpp:1941-1945` sets `m_healthBar = HEALTHBAR_HEARTHS /
  HEALTHBAR_CLASSIC` from config.
- **SW** honors both: hearts chain `engine_sw.cpp:1636-1640`
  (`god?WHITE : hurt?PINK : poisoned?GREEN : RED`), classic branch `engine_sw.cpp:1681-1684`.
- **HW** `engine_hw.cpp:901-947` (`drawHealthBar`): hearts only — `m_healthBar`/`HEALTHBAR_CLASSIC`
  never appears in `engine_hw.cpp`.
- Spec check: `docs/spec/gamespec/poison-damage.md:78-84` (P13) mandates the hearts chain and says
  "**The CLASSIC bar is unchanged** — its healthy color is already LIME." → SW's classic branch
  *without* poison-green is **spec-conformant**, not a bug. No spec/plan documents HW being
  hearts-only.

Symptom (all resolutions): a user selecting `healthbar = classic` gets the classic bar under SW
but hearts under HW.

**Minimal fix:** either add the classic branch to HW `drawHealthBar` (mirror
`engine_sw.cpp:1681-1684` geometry), or gate/warn at config-parse time that classic is SW-only.
Ruling needed.

## F7. Hurt "screen shake" legacy shift: active in SW, commented out in HW — **certain** divergence (likely intentional, needs-ruling)

**SW** `src/engine_sw.cpp:543-546`:

```cpp
if (isPlayerHurt)
    for (int i = 0; i < SCREEN_SHAKES; ++i)
        bitmap.shiftLEFT(false);
```

**HW** `src/engine_hw.cpp:380-382`: same three lines commented out.

Context: both backends *do* implement the modern viewport-offset shake via shared `calcShake`
(HW `engine_hw.cpp:1041-1047`, applied at `:1432-1464`; SW `engine_sw.cpp:946-952`, whose comment
says "mirrors EngineHW"). The divergent piece is only the legacy full-frame `shiftLEFT` hurt
flash. `docs/spec/draw_order.md:33` lists "flash/shake" in the ui pass, which weakly supports
shake being desired, but says nothing about the legacy shift.

Symptom (all resolutions): while hurt, SW jitters the whole framebuffer an extra `SCREEN_SHAKES`
px; HW does not.

**Minimal fix:** delete the SW block (HW parity) or restore the HW equivalent — one-line each
way; ruling on which behavior is canonical.

## F8. `flashScreen` semantics: HW additive full-white, SW brightens only lit pixels — **certain** (intent needs-ruling)

**HW** `src/engine_hw.cpp:1535-1549`: `SDL_BLENDMODE_ADD` + white full-screen rect → every pixel
saturates to white (black included).
**SW** `src/engine_sw.cpp:494-501`:

```cpp
for (int i = 0; i < n; ++i)
    if (px[i] & 0xffffff)
        px[i] |= 0xffffff;
```

→ only non-black pixels flash; black stays black.

Symptom (all resolutions): a flash event (e.g. explosion) over a dark scene reads as a full
white-out on HW but as "lit pixels only" on SW.

**Minimal fix:** align SW to HW (`px[i] = 0xffffff` unconditionally) or HW to SW (skip black —
not expressible with a single blended rect; would need a texture pass, so SW-side alignment is
the cheap direction). Ruling on the original CDS behavior.

## F9. `drawLevelIntro` mutates event state in SW only — **certain** divergence (needs-ruling)

**Base** `src/engine.cpp:293-295`:

```cpp
// TODO: revisit
// m_currentEvent = EVENT_NONE;
// m_timer = TICK_RATE;
```

**SW** `src/engine_sw.cpp:1375-1376`: both lines **active** (moved verbatim from CGameMixin in
renderer-split Step 3). Strings/geometry otherwise identical (verified).

Symptom (all resolutions): after a level intro, SW clears the pending event/message and resets
the timer; HW/base leaves them — post-intro event-text persistence can differ between backends.
The base `// TODO: revisit` suggests the mutation was deliberately parked at some point; SW kept
the legacy behavior.

**Minimal fix:** delete the two SW lines (match base) or restore them in base — one-line each
way; ruling needed since it changes event-flow behavior, not just pixels.

## F10. `drawKeys`: HW guards against bogus key tiles, SW dereferences unchecked — **certain** (robustness bug)

**HW** `src/engine_hw.cpp:961-964`:

```cpp
const Tile *tile = m_tileset_tiles.getTile(k);
if (!tile)
    continue; // crafted save with bogus key tile id
```

**SW** `src/engine_sw.cpp:483-486`:

```cpp
if (k)
{
    if (u == CGame::MAX_KEY_STATE)
        drawTileFaz(bitmap, x, y, *tiles[k], 0, COLOR_ALL_WHITE);
```

`CFrameSet::operator[]` returns `nullptr` + LOGW on out-of-range (per
`docs/audits/gamemixin.audit.md:5`: "cluster of unchecked nullptr frame dereferences") →
`*tiles[k]` is a null deref on a crafted/corrupt save.

Symptom: crash (both backends' key rows only draw when `!isFullWidth || m_currentEvent < MSG0`,
`engine_sw.cpp:599-605` / `engine_hw.cpp:419-426`), triggered by save data, not resolution.

**Minimal fix:** add the HW guard to SW: `const CFrame *f = tiles[k]; if (!f) continue;` — 2 lines.

**Fixed 2026-12-24** (ruling: fix now): SW `drawKeys` mirrors the HW guard (`engine_sw.cpp`);
pinned in `test_gamemixin_screens` — a crafted out-of-range key-tile id is skipped instead of
dereferencing null, and a valid key still draws.

## F11. Level-transition shutter overlay is HW-only — **intentional per plan** (listed for completeness)

`engine_hw.cpp:439` calls `drawScreenFx()` (def `:1189`) after all HUD decoration; SW
`drawScreen` has no counterpart. `docs/plans/level-transition-fx-plan.md:172-181` (Step 3)
explicitly scopes the shutter overlay to `EngineHW::drawScreen()`. → Not a bug; note the parity
gap: SW users never see shutter/dissolve transitions.

## F12. Beta touch-UI buttons: drawn in SW, commented out in HW — but hit-testing is backend-blind — **certain** (likely intentional, needs-ruling)

**SW** `src/engine_sw.cpp:609-610`: `if (m_ui.isVisible()) drawUI(bitmap, m_ui);`
**HW** `src/engine_hw.cpp:428-430`:

```cpp
// drawButtons
// if (m_ui.isVisible())
//    drawUI(bitmap, m_ui);
```

`m_ui` shows only with `betaui = true` config (`runtime.cpp:2526-2529`), and mouse handling is
backend-blind (`runtime.cpp:1238-1251` → `whichButton`).

Symptom (all resolutions): with `betaui=true` on the HW backend, invisible buttons still swallow
clicks and inject joystick states — phantom hit regions.

**Minimal fix:** the commented HW line uses a stale 2-arg signature; the current base
`drawUI(CGameUI&)` (`engine.h:164`, body `engine.cpp:986-998`) draws through virtual
`drawRect`/`drawFont` that HW implements → replacing the comment with
`if (m_ui.isVisible()) drawUI(m_ui);` works as-is. Or gate `betaui` to SW at config parse.
Ruling on whether beta-UI is SW-only.

## F13. SW `m_frame` is never cleared per frame — shared base screens render over stale pixels — **certain** (code-path proven; 10-second visual smoke recommended)

- Runtime clears **its own** bitmap every frame: `runtime.cpp:165-170` (`SDL_RenderClear` +
  `bitmap.fill(BLACK)`), but SW does not draw into `m_bitmap`: SW wrappers target `m_frame`
  (`engine_sw.h:60,84-88` → `target()` = `m_sceneTarget ?: m_frame`, `engine_sw.h:179`), and
  `presentFrame` (`engine_sw.cpp:117-135`) streams `m_frame` straight to the texture.
  `setSceneTarget` has no caller in `runtime.cpp`. The base `engine.cpp` contains **no**
  `fill()`/clear at all (grep-verified).
- SW's own screens self-clear: `drawViewPortDynamic` `engine_sw.cpp:965`, `drawLevelIntro`
  `:1358`, `drawHelpScreen` `:1381`, `drawPreScreen` `:1408`, `drawScores` `:1448`.
- **Not cleared under SW:** the shared base screens reached via `runtime.cpp:216-231` —
  `drawLevelSummary` (`:224-225`, base `engine.cpp:322-423`), `drawOptions` (`:216-217`),
  `drawUserMenu` (`:222`), `drawSkillMenu` (`:228`), `drawVirtualKeyboard` (`:230-231`,
  `engine.cpp:971-984`). HW is safe (renderer cleared at `runtime.cpp:166`).

Symptom (all resolutions): under SW, level summary / options / user & skill menus / name-entry
keyboard composite over the **last gameplay frame** still living in `m_frame` (scene + HUD ghosts
behind the text). Title screen (`runtime.cpp:212-213`) has the same stale-frame issue but is
user-deferred.

**Minimal fix:** five one-line SW overrides, e.g.

```cpp
void drawLevelSummary() override { target().fill(BLACK); Engine::drawLevelSummary(); }
```

for `drawLevelSummary`, `drawOptions`, `drawUserMenu`, `drawSkillMenu`, `drawVirtualKeyboard`
(none is currently overridden in `engine_sw.h`, so base bodies run directly today).

**Fixed 2026-12-24** (ruling: fix now): the five base screens are now `virtual` in `engine.h`
(behavior-only; no serialized state touched) and EngineSW overrides each with
`target().fill(BLACK)` before delegating to the base body. EngineHW does not override → no HW
behavior change. Pinned in `test_gamemixin_screens` (virtual keyboard over a dirty frame: target
cleared, UI still drawn). Title screen stale-frame issue remains user-deferred.

## F14. `getEventText` + `message_t` duplicated Engine/CGameMixin — **informational** (in sync today)

`Engine::getEventText` (`engine.cpp:805-969`) vs `CGameMixin::getEventText`
(`gamemixin.cpp:1027-1191`): field-by-field identical for all 14 events; `message_t` structs
identical (`engine.h:334-341` vs `gamemixin.h:248-255`: `scaleX, scaleY, baseY, color, lines[3]`).
Only difference: LOGW wording (`engine.cpp:966` "unhandled event type: 0x%.2x" vs gamemixin
"unhandled event: 0x%.2x"). Structural sync risk only; consolidation is maintainer-gated per
audit. No action.

## F15. `fazeScreen` mechanism differs — **low**

HW `engine_hw.cpp:1520-1533` (alpha-blended black rect over renderer) vs SW
`engine_sw.cpp:1412-1421` (per-pixel bit-shift filter via shared `fazFilter`,
`gamemixin.h:351-357`). Same intent (dim), different math; likely an accepted parity gap of the
renderer split. No action unless pixel-parity is demanded.

## F16. `GRAY` comment disagrees with value — **low**

`src/color.h:54`: `GRAY = RGB(0x88, 0x88, 0x88), // #808080` — comment says `#808080`, value is
`#888888`. All HW `SColor` table entries otherwise match `color.h` (verified). Fix the comment
(or the value, per original palette).

## F17. `drawScroll` asset source differs — **low / informational**

SW draws the message scroll from `m_uisheet` (CFrameSet); HW from `m_tileset_scroll` (TileSet
textures). Geometry identical (48/16 px, `y = h − 48`, verified). Backend-native asset paths;
no action.

## F18. Stale HW comment about the low-HP pulse — **low**

`engine_hw.cpp:362-363`: "Skipped by ruling in the SW renderer (map-editor-only)" — but SW
**implements** the pulse (`engine_sw.cpp:548-564`, comment even says "mirrors EngineHW::drawScreen"),
with identical gate/tint/beat (`0xc80000`-equivalent, 55/25 alpha, /500 ms, `lowHp*4<=lowHpMax`,
god/death opt-out — verified identical). Delete the stale clause.

**Fixed 2026-12-24** (ruling: fix now): clause replaced with "SW mirrors this (engine_sw.cpp)".

---

## Judged INTENTIONAL — do not re-report

1. **HW `SCALE=2` presentation multiply** throughout `engine_hw.cpp` (logical res =
   presentation/2).
2. **SW `drawMenu` / `drawTitlePix` / `drawSplash` stubs** — documented Step-3 stub allowance
   (`engine_sw.cpp:112-115`, `engine_sw.h:71-79`). (F2 is about the *missing overlay/dim/resize
   call*, not the stub itself.)
3. **HW-only `drawScreenFx` shutter** — scoped to HW by `docs/plans/level-transition-fx-plan.md:172-181`
   (= F11).
4. **SW `drawScores` dead first branch `if (h>=450)`** (`engine_sw.cpp:1435-1438`) — excluded by
   ruling, `docs/audits/gamemixin.audit.md:38`.
5. **Title screen** (`drawTitlePix` artwork, `menuBaseY`/scroll, `engine.cpp:1062-1079`) — user
   deferred.
6. **HW missing width guards on bomb meter/keys** — documented (`engine_hw.cpp:624-626`, SDL
   clips); **SW hearts width-cap** (`engine_sw.cpp:1670-1673`) — deliberate.
7. **Low-HP pulse blend mechanism** (HW SDL additive blend vs SW approximation) — documented
   "parity gap 4" (`engine_sw.cpp:548`).
8. **EVENT_SUGAR rect dead condition** cleaned in SW per audit comment — both end DARKGRAY in
   practice.
9. **Recently fixed items**: drawScores prompt centering (`engine.cpp:583-592` /
   `engine_sw.cpp:1490-1498`, now matching) and SW y-advance axis fix — excluded.
10. **Caret/glyph encoding — resolved, no bug**: `font8x8.h:139-144` `glyphSlot` and SW `drawFont`
    (`engine_sw.cpp:150-157`) apply the identical mapping
    (`c >= CHARS_CUSTOM ? c − CHARS_CUSTOM + CHARS_CUSTOM_BASE : c − ' '`, `c < ' '` → slot 0).
    Raw `CHARS_CARET` 0x8a (`chars.h:33`) at `engine.cpp:569`, `engine.cpp:976`,
    `engine_sw.cpp:1476` and raw `CHARS_TRIGHT` 0x87 (`chars.h:30`) at `engine_hw.cpp:300` are
    correct under both backends. `CHARS_HEART` 0x95 (`chars.h:44`) heart indexing
    `(CHARS_HEART−CHARS_CUSTOM+CHARS_CUSTOM_BASE)*FONT_SIZE` matches on both sides.
11. Out-of-scope per instructions: LOGF/USE_QFILE in logger.h, CMap/CLayer version branches,
    clang-format, SDL3 submodule drift.

## Verified identical (no finding)

`drawTimeout`; `drawEventText` (incl. italic shear rule SW `(yy/2)*scaleX` == HW `(row/2)*scaleH`,
`font8x8.h:170-178` vs `engine_sw.cpp:161-163`); `drawScroll` geometry; `drawLevelSummary`/
`drawMenuHeader`/`drawUserMenu`/`drawOptions`/`resizeGameMenu` (shared non-virtual base bodies,
scale-aware centering); `drawUI` base (`engine.cpp:986-998`) vs SW (`engine_sw.cpp:1757-1769`) —
geometry identical (the getWidth-for-Y bug referenced `CGameMixin::drawUI`, which no longer
exists; the live one in `Engine::drawUI` was fixed same-day); low-HP pulse parameters; HW SColor
table vs `color.h` (except F16); bomb meter geometry/shimmer; sugar-cube logic; healthbar/keys
gating (`!isFullWidth || event < MSG0`).

## Spec cross-reference

- `docs/spec/draw_order.md:33` expects "flash/shake, game status, scroll, event text, healthbar,
  keys, ui, menus" in the ui pass — both backends comply except the shake mechanism split (F7)
  and the menu gap (F2); shake itself lives in the viewport pass on both (identical deviation,
  not cross-backend).
- `docs/spec/gamespec/poison-damage.md:78-84` (P13) — code conforms (see F6); the spec's
  attribution "CGameMixin::drawHealthBar" is stale (chain now lives in `EngineSW::drawHealthBar`,
  `engine_sw.cpp:1631`) — doc-only nit.
- No spec rules found governing score-screen scaling, menu styling, or blink rates — F1's
  "correct" policy is undefined by spec, reinforcing the needs-ruling flavor there.
