# revisit the boss hp bar

create a toggle in boss to switch between the two styles of the hp bar. this setting is set per boss

```
hp_bar_style default  # default (current version)
hp_bar_style static    # new version
```

`static` had fixed position cerntered on the screen and always present. it uses a style similar to Stellar Blade with the boss name on top also centered.

validate `hp_bar_style`. 

errors:
- unknown value
- duplicated style (boss) 


# instructions

- consume the document
- raise any questions
- discuss with maintainer
- wait for approval.
- don't write code yet

# implementation plan

Status: **implemented 2026-12-27 incl. §3c rulings (first-sight gate,
+4px lowering, +2/+2 name shadow, name-over-gauge draw order, static
`:: Name ::` template, 2px static name gap) — build clean, full ctest
green (159/159)**.
Open: manual in-game eyeball of the HW static bar, name shadow/template/
gap and draw order (no headless HW pixel oracle) and the spawnMonsters
collection warning (manual smoke; a two-static-boss map fixture is not
cheap).

Reading of the request: `hp_bar_style` is a per-boss `bosses.ini` key (the
syntax block is ini-line style); "toggle in boss" = the per-boss switch
between the two render styles, **not** an OPTIONS menu item (that would be
docs/briefs/option-menu-toggle.md territory — flag if wrong). Ritual:
docs/briefs/bosses-ini-key.md (field → parse → tokenizer → consumers →
tests → compliance). Enum-key precedents: `distance_marker` (corner|anchor),
`walkbox` mode keywords.

## 0. Current state (default style)

- `bossData_t` (src/bossdata.h:266): `show_details`, `color_hp`,
  `color_name`, `hpbar_off_x/y` (healthbar_offset), `phasePct/phaseCount`.
- Shared plan: `Engine::planBossDraw()` (src/engine.cpp:97) computes
  `bossDraw_t.hRect` — a 64×8 block (MAX_HP_GAUGE × HP_BAR_HEIGHT) above
  the sprite cell, shifted by healthbar_offset, top-edge-pinned below the
  score line (y ≥ sRect.y + Y_STATUS + 2·FONT_SIZE, engine.cpp:148),
  clamped horizontally to the camera window; `hpVisible` = show_details ∧
  sprite visible ∧ not Death/Corpse ∧ block overlaps window
  (engine.cpp:163).
- Painters mirror (brief ui-chrome-patterns rule 1): engine_hw.cpp:1622
  and engine_sw.cpp:1319 — black bg, hp fill (`color_hp`; RED at ≤25%),
  phase-boundary ticks (DARKGRAY), phase-break flash outline, name one
  FONT_SIZE above the bar at the bar's x (clamped to window).
- Shipped `data/bosses/bosses.ini` carries **no** `hp_bar_style` yet
  (checked 2026-12-27; untracked private asset repo, brief rule: leave it
  untouched unless a boss is named). Absent key must reproduce today's
  behavior bit-exactly; the feature ships dark until a boss opts in.
- No `ENGINE_VERSION` bump: `bossData_t` is ini-derived static data, never
  serialized, and no `CBoss`/`CActor`/`CMap`/`CLayer` member changes
  (brief step 5).

## 1. Data model — src/bossdata.h

- `BossData::HpBarStyle : uint8_t { HP_BAR_DEFAULT, HP_BAR_STATIC }`
  next to `DistanceMarker` (append-only enum convention).
- `bossData_t`: `BossData::HpBarStyle hp_bar_style = BossData::HP_BAR_DEFAULT;`
  with the usual "static ini data, never serialized" comment. In-class
  default keeps hand-built test structs valid.

## 2. Parse + validate — src/bossdata.cpp

- **Tokenizer**: add `hp_bar_style` to the scalar-key `if`-chain
  (line ~1216, next to `distance_marker`) — one chain entry, no dedicated
  branch; otherwise the unknown-field warning fires and the value never
  lands (brief step 3). Missing value → the chain's existing LOGW.
  A duplicated line in one section silently last-wins through the flat
  fields map: accepted, because the maintainer redefined "duplicated
  style (boss)" as the **runtime** one-static-bar rule (§3b), not a
  parse-time duplicate-key check.
- **`BossAccum::build()`** (next to `show_details`, line ~683):
  `get("hp_bar_style")`; absent → default. `default` → HP_BAR_DEFAULT,
  `static` → HP_BAR_STATIC, anything else → **LOGW + fall back to
  default** (ruling Q6; walkbox/mirror garbage convention — the load
  continues). This is the "unknown value" error from the request.

## 3. Render — src/engine.cpp + both backends

- `planBossDraw()` branches on `bd.hp_bar_style`:
  - **static**: `hRect` = screen-fixed — x centered in `sRect`
    (`sRect.x + (sRect.width - HP_BAR_STATIC_WIDTH)/2`), y the top-pin
    floor lowered 4px (`sRect.y + Y_STATUS + 2·FONT_SIZE + 4`, ruling
    2026-12-27): name row +12..20 (2px gap to the bar, §3c), bar
    +22..30, clear of the score band.
    `hpVisible` drops the camera-cull terms ("always present": no
    sprite-visible/overlap gate — the bar stays up while the boss walks
    off-camera) but keeps the `show_details` master gate (ruling Q2) and
    Death/Corpse hiding, plus the first-sight gate (§3c).
    `healthbar_offset` ignored (ruling Q5: fixed position).
  - **Reference placement** (screenshot 2026-12-27, Stellar Blade boss
    "Abaddon", `~/Downloads/Abaddon.jpg`): the HP bar sits **top-center** —
    boss name centered directly above a wide segmented bar, just under the
    screen's top edge. Matches the implemented static layout (hRect centered
    in `sRect` at the top-pin floor, name centered on the same center). The
    reference bar is proportionally narrower (~⅓ of screen width) than the
    pinned 192px constant (60% of 320px); the constant stays per ruling Q4.
  - **default**: untouched, bit-exact.
- New `HP_BAR_STATIC_WIDTH = 192` (ruling Q4; single constant, not
  per-boss) next to `MAX_HP_GAUGE` in engine.cpp; margins (320−192)/2 =
  64px. **Fill math keys off the drawn gauge width**: the backends'
  `hp/hpRatio` with `hpRatio = maxHp/MAX_HP_GAUGE` (engine_hw.cpp:1627,
  engine_sw.cpp:1325) becomes `hp * hRect.width / maxHp` so both styles
  share one formula. Phase ticks already compute off `draw.hRect.width`
  (engine_hw.cpp:1644, engine_sw.cpp:1351) — unchanged.
- Backends (engine_hw.cpp:1622, engine_sw.cpp:1319): gauge internals
  unchanged (black bg, fill colors, low-hp RED, phase ticks, flash
  outline); only the **name placement** branches: static frames the
  name `:: Boss Name ::` (§3c) and centers it on the screen center
  (same center as the bar) instead of the bar's clamped x.

## 3c. First-sight gate, name shadow, draw order, name template (rulings 2026-12-27)

- **First-sight gate**: the static bar is **hidden until the boss sprite
  first comes into view**, then latches on and stays up while the boss
  walks off-camera again ("always present" reads as *after introduction*).
  Latch: `visualStates_t::bossSeen[BOSS_FX_MAX]` (display-only, never
  serialized — no `ENGINE_VERSION` bump; mirrored in gamemixin.h). Each
  backend's draw loop sets `bossSeen[bi] = 1` from `draw.visible` and
  gates the name+gauge block on `(!staticBar || seen)` **same frame**, so
  the bar appears the moment the sprite does. Slots past `BOSS_FX_MAX`
  are untrackable: those bars keep the ungated always-present behavior.
  Known ceiling: like the phase sentinels the latch is not reset when
  `m_bosses` is recollected (spawnMonsters / save-load), so a reused slot
  can show the bar from frame 1 on a later map.
- **Name drop shadow, both styles**: single-color BLACK pass at +2/+2
  under the main pass (title-scroller precedent,
  dualcolor-title-font.md brief; shadow stays single-color under dual
  glyphs — HW passes no `dualTop`, SW relies on drawFont's per-glyph
  clipping for the +2 offset; maintainer ruling 2026-12-27 chose +2/+2
  over a tighter +1/+1).
- **Draw order, both styles (ruling 2026-12-27)**: per boss the passes
  run **name shadow → name → gauge**. The gauge paints last so its
  bg/fill/ticks/outline cover the shadow's +2/+2 overlap on the gauge
  top rows (the old name-last order left BLACK shadow notches on the
  outline). HW and SW mirrored — SW previously drew the name after the
  gauge like HW did.
- **Name template, static only (ruling 2026-12-27)**: the static style
  frames the drawn name `:: Boss Name ::` — draw-site
  `snprintf(nameBuf, ":: %s ::", boss.name())` into a 32-byte stack
  buffer (MAX_NAME_LENGTH 16 + 6 template chars + NUL); the default
  style keeps the bare name. Width, centering and the window clamp all
  key off the templated string, so the framed name centers on the bar
  exactly like the bare name did.
- **Static name gap (ruling 2026-12-27)**: the static style lifts the
  name 2px off the gauge (`nameY = y - FONT_SIZE - 2`, both backends;
  name rows +12..19, shadow +14..21, bar top +22); the default style
  keeps the name flush. Side effect: the +2/+2 shadow no longer touches
  the gauge in static style; the name-over-gauge draw order stays
  uniform across both styles anyway.

## 3b. One static bar at a time (ruling Q1)

"there shouldn't be more than one static hp_bar at a time. only display
the first. raise warning when bosses are collected."

- **Collection warning** — `CGame::spawnMonsters()` (game.cpp:1029-1046,
  the `m_bosses.emplace_back` site): when the collected boss declares
  `HP_BAR_STATIC` and an earlier collected boss already does, LOGW
  naming both (data-authoring heads-up). Collection-order scan; bosses
  per level are few. Warning fires at collection only — the save-load
  path (game.cpp:1892) re-resolves `m_bossData` by type and stays quiet.
- **Runtime ownership** — per frame, in the draw loop's `m_bosses`
  order (collection order): the first static-style boss that is alive
  (not Death/Corpse) and passes `show_details` owns the static bar;
  frame-local `bool staticBarTaken` in each backend's `drawBossses`
  (mirrored, brief ui-chrome-patterns rule 1). If the owner dies, the
  next living static boss takes over on the following frame (ruling:
  "next living one takes over" — "at a time" read literally).
- **Losers fall back to default style** (ruling): a later static boss
  draws its bar boss-riding (default layout, offsets + culling intact),
  keeping hp feedback; still only one *static* bar on screen.
- Ownership needs the cross-boss order, so `planBossDraw()` (per-boss,
  stateless) can't decide it alone: the backend computes the effective
  layout flag before planning (static owner → static hRect; otherwise
  default hRect). Mechanism **settled at code time**: an extra defaulted
  `planBossDraw(..., bool staticBar = false)` parameter — each backend
  keeps a frame-local `staticBarTaken` and passes
  `style == HP_BAR_STATIC && !taken && alive`; planBossDraw branches on
  the flag alone, so a losing static boss plans the default layout.
  Existing call sites (incl. tests) keep the default; the default-style
  path stays bit-exact.

## 4. Tests (brief step 6) — landed

- `tests/unit/t_bossdata.cpp` (hostile-fixture pattern: `tests/out/<dir>`
  + `loadBossData(dir, dir)`): StyleStatic → HP_BAR_STATIC; StyleDefault,
  StyleBad (garbage token), StyleNoValue (bare key) and the absent case
  (MarkerBad) → HP_BAR_DEFAULT.
- `tests/unit/t_engine.cpp` (top-pin pattern extended): static plan pins
  the centered 192×8 hRect (x = 104, y = 102 in the 40-tile test window,
  incl. the +4 lowering), the cull exemption (off-camera boss keeps
  hpVisible), the loser layout (staticBar=false → 64px default block),
  the show_details master gate and Death/Corpse hiding.
- `tests/unit/t_gamemixin.cpp` (SW, outline-corner pixel oracle on a
  320×240 window): owner-alive layout (fixed bar at (64, 22), loser's
  default gauge above its sprite, no default block on the owner), death
  takeover (owner killed → next living static boss carries the fixed
  bar, its default gauge gone) and the §3c first-sight gate (hidden
  off-camera before sight → latches on the first on-camera frame → stays
  up off-camera again). The name shadow, `:: Name ::` template, static
  name gap and draw-order refinements have no pixel oracle (glyph-level,
  not geometry): manual in-game eyeball, both backends.
- spawnMonsters collection warning: manual smoke only (see status).
- No new test binary: `tests/CMakeLists.txt` untouched.

## 5. Docs + compliance (brief step 7)

- `cmake -B build && cmake --build build`, `ctest --test-dir build`.
- `python3 itools/gen_compliance.py` (never bump hashes before tests).
- `data/bosses/bosses.ini` untouched (no boss named in the request);
  feature ships dark until a boss opts in.
- Briefs: bosses-ini-key.md already covers keyword-enum keys
  (`distance_marker`); optionally note the runtime one-bar rule there
  after landing. No new recipe.

## 6. Rulings (maintainer, 2026-12-27)

- **Q1 "duplicated style (boss)"** = runtime rule, not a parse check:
  at most one static bar at a time; the first (collection order)
  displays; LOGW when a second static boss is **collected**
  (`spawnMonsters`). → §3b.
- **Q2** `show_details` stays the master gate: false hides the static
  bar too; "always present" = ignores camera/off-screen culling only.
- **Q3** Placement: top-center under the score HUD (Stellar-Blade-like:
  name centered on top, bar centered below).
- **Q4** Static gauge width: **192px** (single constant).
- **Q5** `healthbar_offset` ignored by the static style.
- **Q6** Unknown token: LOGW + fall back to `default`; load continues.
- **Q7 (follow-up)** Extra static bosses alive in the same level fall
  back to the **default style** bar (hp feedback kept), not nothing.
- **Q8 (follow-up)** If the first static boss dies, the next living
  static boss takes the bar over ("at a time" read literally).
- Noted defaults (unobjected): Death/Corpse hides the static bar;
  "toggle in boss" read as a per-boss ini key, not an OPTIONS menu item.