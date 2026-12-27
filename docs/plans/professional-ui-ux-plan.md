# Plan — professional UI/UX pass

Status: **PHASES 1+2 LANDED 2026-12-25 (Q1-Q6 ruled §8); Phase 3
complete — A (pickup pops) `30d9333`, B (damage vignette) + SW
tint-hue fix `33af052`, C (boss phase-break flash) `e8629d7`; Q7 on
hold, Q8-Q10 defaults (§8).**
Source: maintainer direction 2026-12-25 ("it need a professional looking
UI/UX") + eight-screenshot review + code audit of `src/` at HEAD `f838d6e`.
Builds on [../feedback/user-s-digest.md](../feedback/user-s-digest.md) §3
(start prompt, font contrast) — not re-litigated here.
Gates/companions:
[../briefs/dualcolor-title-font.md](../briefs/dualcolor-title-font.md),
[../briefs/option-menu-toggle.md](../briefs/option-menu-toggle.md) (dual
HW/SW rule), [egg-wake-tell-plan.md](archive/egg-wake-tell-plan.md)
(telegraph infra precedent).

## 0. Scope & doctrine

Goal: a consistent, polished retro look. **Professional = consistent, not
modern.** Non-goals: new mechanics, new art pipeline, serialized-state
changes, font-renderer/dualcolor logic changes (Q3 ruling: leave existing
font logic untouched). No `ENGINE_VERSION` bump — pure visuals (hunter traits in §5 are
derived from the already-persisted `S_USER`, so they stay serialization-
free; do not save derived stats — BUG-H12).

Screenshot keys (2026-12-25 review): S1/S2 Beholder fights, S3 stone
corridor, S4 "LEVEL 13" card, S5 character select, S6 title menu,
S7/S8 title variants.

## 1. Findings (screenshot review + code audit)

| # | Finding | Evidence |
|---|---------|----------|
| F1 | Sugar meter shows 8 empty outlined boxes at zero sugar — cryptic, unlabeled | S1 top-right; `engine_hw.cpp:608-631` (empty-outline branch `:627-630`), `engine_sw.cpp` mirror |
| F2 | "Lvl N" under the cubes is the **sugar-rush level** (`S_SUGAR_LEVEL + 1`), not the game level — misread at a glance as "Lv1 1"/game level | `engine_hw.cpp:633-649`, `engine_sw.cpp:1590`; placement is intentional and connected (ruling R1 below) |
| F3 | ~~HUD variable-width jitter~~ **corrected 2026-12-25 (pre-implementation audit): fields are already fixed-width** — score `%.8d`, diamonds/lives `%.2d` capped at 99 — sequential packing does not jitter in normal play. Residual: score > 99,999,999 would widen `%.8d` (precision is a minimum). Fixed-slot rework dropped as YAGNI | `engine_hw.cpp:533-544`, `engine_sw.cpp:1742-1745` |
| F4 | Bomb counter inert at zero ("x0" gray); no dim/bright state language, shimmer only event-driven | S1; `drawBombMeter` `engine_hw.cpp:574`; `bombShimmer` cue exists |
| F5 | Character select is a bare name list — no traits, no controls prompt, no enlarged preview; hunters are purely cosmetic (sprite frame block + per-user colormap) | S5; `drawUserMenu` `engine.cpp:516-521`; menu build `runtime.cpp:2594-2596`; `engine_hw.cpp:797-798`; `loadColorMaps` `runtime.cpp:2843` (`data/colormaps/<Name>.ini`) |
| F6 | Title: no start prompt; menu cursor is a small red arrow; dual-color title font defaults **off** | S6; digest §3; Space already bound `runtime.cpp:1428`; `ID_TITLE_FONT_DUALCOLOR` default 0 |
| F7 | "LEVEL 13" menu item opaque — level-select label unclear | S6 |
| F8 | Chrome inconsistency: Y/N prompts draw raw text while menus have borders | `engine_hw.cpp:525-528`, `engine_sw.cpp:1339` vs `theme.h:10` `MENU_COLOR_BORDER` |
| F9 | Pause is one status line ("PRESS [F4] TO RESUME PLAYING...") while a separate Esc game menu exists — two menu systems, neither feels real | `engine_hw.cpp:495-497` vs `MENUID_GAMEMENU` `engine_hw.cpp:479-484`; pause hotkeys `gamemixin.cpp:707-710` |
| F10 | Boss bar static: name + 3 segments, no phase-break feedback | S1/S2 |
| F11 | Level-card hint system is the best screen in the game ("Eat Fruits => Sugar Rush") — natural onboarding template; extend to first-time mechanics | S4; `data/text/hints.txt` (+ `help.txt`, `credits.txt`); digest §1 (predictability promise — aggro tell lives there, not here) |
| F12 | Color discipline split: `theme.h` centralizes menu colors but HUD/stat colors are hardcoded in both renderers (two sources of truth) | `theme.h:5-10` vs `engine_hw.cpp:537-544` (YELLOW/PURPLE), `engine_sw.cpp:1742-1745` |

## 2. Maintainer rulings recorded (2026-12-25 conversation)

- **R1:** the `Lvl` display stays under the sugar meter — they are
  connected (it *is* the sugar level, F2). The earlier "move/rename"
  suggestion is withdrawn; at most a readability tweak (size/spacing),
  never relocation.
- **R2:** hunters have no characteristics today; trait advice requested
  → proposal in §5, awaiting ruling Q1.

## 3. Design system

1. **Tokens — extend `src/theme.h` into the single source of truth.**
   Menu tokens already live there; formalize: panel fill + border (one
   style), text hierarchy (primary white / secondary light-gray / muted
   dark-gray for hints), stat-family colors (diamonds=yellow, lives=
   purple, HP=red, boss=pink — already in use, centralized per F12).
2. **8px grid.** The font is 8×8 — snap every margin, pad and position to
   multiples of 8. Fixes the floating/cluttered feel (F3, menu spacing).
3. **One `drawPanel()` helper** (border + dark fill) on the Engine base,
   mirrored HW/SW. Used for: Y/N prompts (F8), boss nameplate (F10),
   level card (F11), pause overlay (F9), select detail (F5). Text never
   sits raw on busy backgrounds. Must not break the `drawScreenFx`
   ordering rule — a fully-covered transition window stays plain black
   (`engine_hw.cpp:472-476` comment).
4. **Typography.** Two faces max, both as shipped: display = existing
   title font, UI = font8x8. **Q3 ruling: do not touch existing font
   logic** — `ID_TITLE_FONT_DUALCOLOR` stays 0, no font-renderer
   changes. Scale discipline: titles 2×, headers 1× bright, body/hints
   1× muted.
5. **Motion.** Transitions exist (`transition dissolve`, `shutter_open 8`
   in `data/game.cfg`) — use between *all* screen changes. Menu cursor
   blinks; navigation tick SFX (sfx system shipped).

## 4. Per-screen changes

| Screen | Changes | Findings |
|--------|---------|----------|
| Title | Blinking "CLICK TO START" (relabel to "CLICK OR PRESS [KEY] TO START" dropped per maintainer ruling 2026-12-25; Space already bound), dual-color font (Q3), consistent blinking cursor, version footer | F6 |
| Character select | Trait line under menu for highlighted hunter (gated Q1), controls footer, bigger preview of selection | F5 |
| HUD | Sugar cubes + `Lvl` hidden at zero (Q2/R4), `Lvl` stays put when shown (R1), bombs dimmed at 0 / bright on gain (F4); no layout rework (F3 corrected); counter pop → P3 | F1, F2, F4 |
| Boss bar | **Corrected at P3 review (2026-12-25):** segment pips already ship in both renderers (boss-phases M1: HW `engine_hw.cpp:1573-1580`, SW `engine_sw.cpp:1303-1307`); nameplate panel skipped (Q9 default — bar carries white border + clamped dual-color name; F10 is feedback, not readability); remaining gap = flash on phase break (P3) | F10 |
| Level card | Designed layout on panel style — level no., name, hint; the template for first-time-mechanic hints | F11 |
| Pause | **Ruled (Q4): F4 routes into the existing `MENUID_GAMEMENU`** (dimmed via fazeScreen); lone text line goes away; no dedicated panel | F9 |
| Game over / summary | HALL OF HEROES + level summary exist; apply panel + hierarchy only | F8 |
| "LEVEL 13" item | **Ruled (Q6): `LEVEL SELECT: %.2d`** (`runtime.cpp:1791` format string) | F7 |

## 5. Hunter traits (Q1 ruled: strengths only; P2 shipped the display line, wiring deferred)

Current state: purely cosmetic (§1 F5). But `userID` is already persisted
via `S_USER` (`game.cpp:2804-2808`), and every knob below already exists
in valstore — traits can be **derived from the saved userID at run
start**, no serialization change, no engine-version bump.

| Hunter | Persona hook | Trait (existing knob) |
|--------|--------------|-----------------------|
| Annie (redhead, default) | The rookie | **+1 starting life** (`ID_DEFAULT_LIVES`, `valstore.cpp:69`) — a no-trait default feels strictly worst; this is her identity |
| Lisa (blonde) | Sweet tooth | **Sugar rush ~50% longer** (`ID_SUGAR_RUSH_BASE_DELAY`, `valstore.cpp:42` / level timers) |
| Alana (purple) | Tough | **+1 shield** (`ID_MAX_SHIELDS` 2→3, `valstore.cpp:63`) |
| Paul (cowboy) | Demolitionist | **Starts levels with 3 bombs** and/or safer throws (`ID_BOMB_FUSE_TICKS` `valstore.cpp:74`, `ID_BOMB_THROW_RANGE` `:76`) |

Design notes:

- **Strengths only for now.** Add weaknesses later (Lisa −25% HP via
  `ID_MAX_HEALTH` `valstore.cpp:67`; Alana slower base speed
  `ID_DEFAULT_PLAYER_SPEED` `:61`, 3→4) only if playtesting shows one
  hunter dominating.
- **Wiring sketch (when ruled):** extend `[users]` in `data/game.cfg`
  (~line 93, names only today) with per-user deltas; parse where
  `m_userNames` is filled (`runtime.cpp:1652`) into a parallel delta
  table; apply at run init next to `setUserID()`/`loadColorMaps()`
  (`runtime.cpp:2330-2334`); reset deltas on game-over/restart so
  valstore globals do not leak between runs.
- **Display:** trait line below the select menu (`drawUserMenu`,
  `engine.cpp:516-521`); optionally repeat on the restart screen.
- **P2 landing note (2026-12-25):** the trait line shipped in
  `drawUserMenu` as **display only** — a static index-keyed table
  (Annie/Lisa/Alana/Paul, cfg `[users]` order). The wiring sketch below
  is NOT implemented: valstore has no setter and consumption is
  scattered (`game.cpp:450/484/782`). Flagged to maintainer.

## 6. Phases

- **Phase 1 — tokens + HUD** (LANDED 2026-12-25): theme.h stat-color
  tokens (F12); sugar cubes + `Lvl` hidden at zero (Q2); bomb dim at 0 /
  bright on gain (F4). Files: `theme.h`, `engine_hw.cpp`,
  `engine_sw.cpp`. Findings: F1, F2, F4, F12. Scope adjustments recorded
  at start (ponytail): `drawPanel()` ships with its first P2 consumer
  (prompt panels) instead of unused scaffolding; counter pop deferred to
  P3 (`diamondShimmer`/`livesShimmer` already signal changes);
  fixed-slot rework dropped (F3 corrected). Verification: `t_gamemixin`
  gained a `bombMeter_` harness + Q2/F4 pixel asserts (hidden at zero,
  cube fill + Lvl on gain, bomb dim/white/yellow); `t_engine`,
  `t_gamemixin`, `t_trace` green; the one red suite, `test_game_ai`
  (bomb pickup), fails identically on clean HEAD — pre-existing,
  unrelated, untouched.
- **Phase 2 — chrome** (LANDED 2026-12-25): start prompt keeps
  "CLICK TO START" (relabel dropped per maintainer ruling 2026-12-25)
  with the `>>3` blink + Space parity
  in `doInput()` (F6, digest §3); menu caret blinks at CARET_SPEED
  (HW-only — SW `drawMenu` is a stub) (F6); trait line + controls
  footer on the user menu (Q1, F5); F4 routes into `MENUID_GAMEMENU`
  through the Esc path (Q4, F9 — the pause toggle dies behaviorally;
  its draw branches and the `m_paused && k != Key_F4` gate stay per
  the never-remove rule); dark prompt panels behind the whole msg
  block in both renderers (F8 — new `PANEL_COLOR_FILL` token +
  `Engine::drawPanel()` base helper); title item relabels to
  "LEVEL SELECT: %.2d" (Q6, F7). ~~dualcolor flip~~ dropped per Q3
  (font logic untouched). Findings: F5-F9. Verification: full ctest
  154/155 (`test_game_ai` pre-existing red, untouched); `t_engine`
  prescreen + user-menu goldens and `t_gamemixin` status-panel /
  prescreen-blink / F4 asserts reworked. Patterns written up in
  [../briefs/ui-chrome-patterns.md](../briefs/ui-chrome-patterns.md).
  Gaps flagged to maintainer: traits are display-only (§5);
  `data/text/help.txt:17` still says "F4 Pause Game" (data/ is
  leave-alone). Follow-up (2026-12-25, P3-A tree): the `t_engine`
  prescreen golden (29 glyphs, digest §3) disagreed with the shipped
  14-glyph label — maintainer ruling: keep "CLICK TO START"; golden +
  comments realigned, relabel dropped.
- **Phase 3 — juice** (reviewed 2026-12-25; rulings Q7-Q10 §8):
  sequence **A** pickup pops **(LANDED 2026-12-25, `30d9333`)** —
  no scale pop (fixed-width packing `bx += tx` would overlap the next
  field): `POP_FX = 6` bright-color countdown armed on the shimmer
  gain edges and decayed on `updateNow` frames (`sugarFx` idiom),
  state machine inside `drawGameStatus` in both renderers, GAIN color
  while `(shimmer || pop)`; fields `diamondPop`/`livesPop`/`bombPop`
  in **both** `visualStates_t` structs (`engine.h` + the
  `gamemixin.h` mirror SW aliases), display-only, never serialized.
  `t_gamemixin` gained arm/hold/decay pixel asserts; `t_engine`/
  `t_trace` untouched (status row not golden-pinned; trace is
  logic-only); **B** damage vignette (Q8) **(LANDED 2026-12-25,
  `33af052`)** — `drawHurtVignette()` in both renderers: 2 px red
  border frame, blend `stage * 40 / 255` (Faz 40 → Inv 80 → Flash 120)
  riding the existing `S_PLAYER_HURT` decay (~375 ms), sides inset past
  the top/bottom strips so corners blend once, called after the
  low-health breath in both `drawScreen`s; zero new state;
  `t_gamemixin` exact-pixel asserts. En route the SW tint-hue parity
  bug was found and fixed (ABGR convention —
  `../bugs/resolved/sw-tint-hue-abgr-2026-12-25.md`);
  **C** boss-bar phase-break flash (F10) **(LANDED 2026-12-25,
  `e8629d7`)** — the gauge **outline** blinks yellow/white on a combat
  -phase rise: per-boss-list-index snapshot `bossPhase[]` (0 =
  not-seen sentinel; `phase()` is 1-based, so first sight never
  flashes — plain `ph > snap` would fire) + `bossPhaseFx[]`
  `PHASE_FX = 7` sugarFx-style countdown, fields in **both**
  `visualStates_t` structs under a new `BOSS_FX_MAX = 8`
  (`EngineConst`) cap; edge-detect + decay runs as a pre-pass atop
  `drawBossses` in both renderers so gated/hidden bosses still refresh
  snapshots; outline draws `(fx & 1) ? YELLOW : WHITE`. Shipped data
  arms phases on Mr. Demon (50%) and Beholder (50%/25%) — the flash
  is live, not dormant. `t_gamemixin` synthesized two-threshold boss:
  first-sight silent, arm + yellow, decay beat, re-arm at the next
  threshold, no re-arm at the same phase. Hit-stop on boss impact
  **ON HOLD (Q7)**
  — not in this phase; revisit render-side if impacts read weightless
  after the visual pass. All three items are renderer-local: no
  serialized state, no new stat keys, `t_trace` untouched by
  construction (the trace fixture `tests/in/levels1.mapz` spawns 0
  bosses at any level; nothing here touches logic). Findings: F10
  only (F11 hint expansion is content-side, `data/` leave-alone → no
  P3 code work, Q10).

## 7. Constraints & verification

- **Dual-renderer rule:** every change mirrors in `engine_hw.cpp` +
  `engine_sw.cpp` (option-menu-toggle brief).
- **Goldens:** render diffs touch `tests/unit/t_engine.cpp` (expectFont,
  e.g. `:702`, `:917`), `tests/unit/t_gamemixin.cpp` (pixel asserts,
  e.g. `:971`), `t_trace` — refresh after each phase; `t_trace` must
  stay neutral for logic-free phases.
- **Build/test:** `cmake -B build && cmake --build build`;
  `ctest --test-dir build`.
- **No serialized-state change** → no `ENGINE_VERSION` bump; trait
  derivation must not add save fields (BUG-H12).
- Compliance docs untouched unless a spec module changes (then AGENTS.md
  hash/tally rules apply).

## 8. Questions & rulings (maintainer, 2026-12-25)

- **Q1 ruled:** ratify the §5 table, strengths only (Annie +1 life,
  Lisa sugar +50%, Alana +1 shield, Paul starts with bombs). Weaknesses
  deferred until playtesting shows dominance.
- **Q2 ruled:** hide the sugar cubes **and** the `Lvl` text at zero
  sugar; both appear when sugar > 0 (or while rush FX / extra-speed is
  active). Keeps the R1 pairing intact.
- **Q3 ruled (interpretation flagged):** answer recorded as "do touch
  existing logic", read as **do NOT** touch — `ID_TITLE_FONT_DUALCOLOR`
  stays 0, no font-renderer changes. If the intent was the opposite, the
  flip remains a one-line valstore change (digest §3).
- **Q4 ruled:** F4 pause routes into the existing `MENUID_GAMEMENU`
  (already has RESUME/SAVE/RESET MAP/OPTIONS, `runtime.cpp:2442-2450`);
  no dedicated pause panel.
- **Q5 ruled:** execute phases 1→2→3.
- **Q6 ruled:** title item relabels to `LEVEL SELECT: %.2d`
  (`runtime.cpp:1791`).
- **Q7 ON HOLD (maintainer, 2026-12-25, "put q7 on hold for now"):**
  hit-stop on boss impact deferred — not implemented in P3, kept as a
  backlog candidate. Review evidence: no §1 finding or digest item
  motivates it; the impact moment already carries boss pain sounds
  (combat-cues Track A), blast viewport shake (G1) and the full player
  hurt treatment; the trace golden fixture (`tests/in/levels1.mapz`)
  spawns **0 bosses at any level**, so a logic tick-skip would be
  golden-invisible — shipped unverified. If reopened after the visual
  in-game pass, the safe shape is render-side
  shake on a per-boss hp-drop edge (shares item C's snapshot state); a
  true tick-skip would additionally need a golden-refresh + coverage
  ruling. Clarification (maintainer, 2026-12-26): the player never
  lands direct kicks or punches — all boss/mob damage is environmental
  (blast `game_ai.cpp:1448`, burn `:1246`, ice-cube hitbox overlap
  `:424`; no melee verb exists in `src/`; verb set {move, push, tap,
  hold, drop} per offense-by-proxy.md). The hp-drop edge is therefore
  the only impact frame there is — the safe shape is not just the
  preferred trigger, it is the only sensible one.
- **Q8 default (P3 review 2026-12-25, converged unopposed):** damage
  vignette = red border frame (1-2 px), alpha proportional to the
  existing `S_PLAYER_HURT` stage (Flash→Inv→Faz), riding the existing
  ~375 ms hurt window (stage decays every 3 ticks at `TICK_RATE = 24`,
  `gamemixin.cpp:290-316`); zero new state, mirrored HW/SW. Distinct
  from the low-health breath (1 Hz full-screen wash at ≤ 25% HP,
  `engine_hw.cpp:399-415`) on trigger, geometry and cadence. The
  commented-out HW hurt-shift twin (`engine_hw.cpp:420-422`) stays
  untouched (never-remove).
- **Q9 default (P3 review):** nameplate panel skipped — segment pips
  already ship in both renderers, the bar carries a white border +
  clamped dual-color name; F10's complaint is phase-break feedback, not
  readability. `drawPanel()` remains available if the visual pass
  objects.
- **Q10 default (P3 review):** P3 stays screen-chrome-only; the
  fc-phase2 "phase 3 backlog" (environmental cues, fx-sheet art)
  remains its own track; §0's no-new-art-pipeline stands. F11's hint
  expansion is content-side (`data/text/` leave-alone) — no P3 code
  work.
