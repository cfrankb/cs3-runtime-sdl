# user-s feedback digest — CreepSpread III UX/balance review

Source: [user-s.txt](user-s.txt) — four reviewers (user-s, Helisek20,
Maria.. [ANC], israel). Consumed 2026-12-24 against `src/` at HEAD.
All file:line cites verified at consumption time.

**Headline finding:** the #1 complaint ("ghosts seem randomized") is not
a bug — monster AI is fully deterministic (`src/game_ai.cpp:867-869`
patrol is a "pure function of tick, no RNG"; wall-hug wander is a table
scan, `src/actor.cpp:345-366`; the only RNG in AI is boss teleport /
hit-rate gates). The problem is what israel diagnosed: the game does
not communicate that patterns are predictable. `data/text/hints.txt`
already promises "Monsters Paths Are Predictable" — the engine never
demonstrates it.

## 1. Monsters read as random / "pop out when triggered" — highest value, small diff

Monsters idle-patrol, then the instant the player crosses `def.range`
(ghost `range=7`, `src/tilesdata.cpp:251`) they snap into chase with
**no transition tell** (`src/game_ai.cpp:915-946`). Shooters already get
a pre-fire tell (`scheduleTell(..., TELEGRAPH_YELLOW, ...)`,
`game_ai.cpp:924-931`); aggro/direction changes get nothing. Eggs hatch
on a timer with no pre-hatch cue (`game_ai.cpp:1441-1464`). The sudden
patrol→chase snap is what all three reviewers felt as "random" /
"annoying pop-out" (also the strawberry complaint — there is no
distance-triggered spawner; `range` is an aggro radius, and the
"pop-out" mobs are egg hatches + aggro snaps).

**Recommend:** short aggro tell (blink/"!" or the existing
`FX_TARGET_MARK`, already live in both renderers per plans #25) when
`handleMonsterV3` crosses the range gate, plus an egg pre-hatch wobble.
Wake growls already exist in `data/game.cfg` (`monster_6.ogg`
"idle-monster wake growl") — verify they fire on the transition so
audio+visual land together. Reuses shipped telegraph infra; purely
additive FX (low risk to `t_trace` goldens, but re-run them).

## 2. Difficulty: "even easy is hard", curve front-loaded

`S_SKILL` only scales **survivability** — damage taken/healed, max
health, boss HP, extra-life threshold (`src/game.cpp:1407/1422/2776`,
`src/boss.cpp:602`). Enemy speed, aggro range, monster count and the
level timer are **identical on every difficulty**. The timer is per-map
`TIMEOUT` content in `data/levels.mapz` (`src/statedata.cpp:24`,
countdown in `src/gamemixin.cpp:1226-1273`), not code.

**Recommend (cheapest first):**

- **Content pass, no engine change:** retune early-map `TIMEOUT` values
  and monster density in levels 1–3; Maria's "onboard in low-stakes
  areas" is map authoring (`levels.mapz` is authored externally —
  `tileDefs` is owned by the mcxz tool per plans #2).
- **Engine lever, only if content alone doesn't land:** scale aggro
  `range` and/or timer by skill. Caveat to rule on first: AI behavior
  would become skill-dependent, interacting with the recorder /
  determinism harness (`t_trace` goldens are skill-agnostic today).
  Needs a maintainer decision on recorder faithfulness (same open
  question as camera plan #7 Step 4).

## 3. Main menu: "didn't know how to start" + font contrast

There is **no "press space to start" anywhere** — the pre-screen says
"CLICK TO START" (`src/engine.cpp:235-241`), title start is mouse click
or gamepad A. Helisek20 found text at the bottom because that's the
**credits scroller** (`data/text/credits.txt`,
`src/runtime.cpp:1304-1310`). The dual-color title font
(`ID_TITLE_FONT_DUALCOLOR`) exists but **defaults to 0 = off**
(`docs/briefs/dualcolor-title-font.md`).

**Recommend:**

- Blinking, centered "CLICK OR PRESS [KEY] TO START" under the main
  menu items — and actually bind Space as an equivalent start key so
  the suggestion is true (`SDLK_SPACE` already handled in
  `src/runtime.cpp:1428`).
- Flip `ID_TITLE_FONT_DUALCOLOR` to 1 in `data/valstore.json` —
  one-line, zero-code contrast fix for "plain font vs background"
  (HW backend only; `EngineSW::drawMenu` is a stub).

## 4. Web build: fullscreen bug + "movement feels different"

`webfullscreen true` already exists in `data/game.cfg`, and
`toggleFullscreen()` already uses the HARD strategy "REQUIRED for
itch.io" (`src/runtime.cpp:2050-2073`) — but there's **no on-screen
prompt**, and fullscreen needs a user gesture, so first-time web
players think it's broken. The movement-feel difference is likely
**by design**: the draw-rate policy targets 12fps on web with a
headroom governor upgrading to 24fps (`docs/briefs/draw-rate-policy.md`)
vs always-24 on desktop.

**Recommend:** one-time "CLICK FOR FULLSCREEN" overlay on web until
fullscreen is achieved (reuse the existing `PROMPT_*` draw pattern;
`notifyExitFullScreen()` already exists to re-prompt after ESC). For
the fps gap: raise the governor's upgrade threshold or expose current
fps in a debug option — at minimum document that web-12fps is
intentional so future reports don't read as regressions.

## 5. Chute / hazard signposting

`TYPE_CHUTE` is a **level-ender trap**, not a movement aid — step on
it, whirlpool FX + "DROP TO LEVEL n" banner, respawn on the same tile
position next level (`src/game.cpp:419-427, 1516-1532`). There is no
slide/momentum tile in the engine (`src/sprtypes.h` vocabulary:
swamp, icecube, boulder, pushover…). Maria's "chute boundary"
complaint maps to chute/hazard tiles having **no visible trigger
footprint** — the trigger is a single invisible tile step.

**Recommend:** tileset-art pass — entry trims/arrows/frame highlight
on `chute.png` and hazard tiles so the trigger zone is visible at
rest. Content work; the environmental-cues system (plans #12,
implemented) is the natural home. "Buffer stopping tiles before fast
chute sequences" is pure level authoring. **Open question:** her
"momentum/overshoot/carried speed" language matches no engine mechanic
— ask her which build/tile she meant before building anything for it.

## 6. Installer blocked by antivirus

`packages/data/win32/cs3-setup.nsi` produces an **unsigned** NSIS exe
(solid LZMA — a classic Defender/SmartScreen false-positive combo),
distributed via GameJolt. Not a code fix: (a) offer a portable ZIP as
the primary download, (b) code-signing cert (OV now requires an
HSM/cloud token, ~$100–400/yr; EV clears SmartScreen reputation
faster), (c) submit the false positive to Microsoft's portal.
Cheap immediate win: the ZIP.

## 7. "Special abilities per character?" — answer: none exist

Character select is **cosmetic only**: it loads a palette
(`loadColorMaps`, `src/runtime.cpp:2843-2864`,
`data/colormaps/<Name>.ini`). All four characters (Annie/Lisa/Alana/
Paul, `data/game.cfg [users]`) play identically. Helisek20's retention
instinct is right — "try each character" is a free replay hook the
game currently can't deliver. If pursued: a small per-character
passive table (speed/luck/score) is the minimal version; whether it
needs the `ENGINE_VERSION` bump ritual depends on where the modifier
is stored (serialized player state → yes; runtime-only config → no).
Feature-sized — park behind the verdict on #1/#2.

## 8. "Can't find the thrill, everything is fast-paced"

Design-level, partially answered by #2: the game has real peaks
(Sugar Rush fruit streaks, God Mode, extra lives — wired in
`data/game.cfg` sounds / `S_SUGAR`) but no valleys between them.
Cheapest fixes are the ones above (readable monster patterns → player
feels in control → can enjoy the pace; easier early levels → the pace
becomes a choice). Avoid adding more speed.

## Priority (value ÷ effort, israel's lens)

| # | Change | Where | Cost |
|---|--------|-------|------|
| 1 | Aggro/egg telegraph tell | engine (`game_ai.cpp`) | small |
| 2 | Start prompt + bind Space + dualcolor toggle on | engine + `valstore.json` | trivial |
| 3 | Web fullscreen one-time prompt | engine (emscripten only) | small |
| 4 | Early-level rebalance (TIMEOUT/density/onboarding) | content (`levels.mapz`) | authoring |
| 5 | Chute/hazard tile signposting art | content (tileset) | authoring |
| 6 | Portable ZIP + code signing | distribution | money/ops |
| 7 | Skill-scaled aggro/timer | engine | **needs recorder ruling first** |
| 8 | Per-character passives | engine | feature-sized, park |

## Governance notes before any of this ships

- AI/serialized-state changes trigger the `ENGINE_VERSION` +
  `t_trace` golden regen ritual (AGENTS.md / plans #10).
- `tileDefs` and level content live in external tools (mcxz /
  cs3-map-edit) — items #4/#5 are coordination tasks, not in-repo
  commits.
- Item #7 is blocked on the recorder-faithfulness ruling (shared with
  camera plan #7 Step 4, plans README decision-queue item 7).

# instructions

- maintainer picks which priority rows to execute
- each executed row spins off its own plan in `docs/plans/`
  (README procedure: new numbered section + blob hash)
- resolve the Maria "momentum" open question (§5) before content work
- wait for maintainer verdict and instructions

# status

Consumed 2026-12-24: digest with feasibility, cost and priority is in
this file. Awaiting maintainer verdict on which rows to execute.

2026-12-24: maintainer ruled M1 (onboarding quick wins) first, scoped
to the start-prompt sub-item. **Done:** blinking "PRESS SPACE TO
START" on the title screen (`src/engine.cpp` `drawTitleScreen`) —
level-summary blink cadence `(m_ticks >> 3) & 1`; hidden while the
main menu is open (Space already toggles it via
`manageTitleScreen`, `src/runtime.cpp`). First ruling: single-color
grey, screen-centered; same-day taste iterations (grey → white →
grey → white on color; centered → 48px → 32px above the scroller on
y) settled on **WHITE with a BLACK drop shadow** (the scroller's
+2/+2 double-draw idiom) at **32px above the title scroller**
(`getHeight() - FONT_SIZE*2 - 32`); still `dualMode 0` single-color.
Pinned in `t_engine` (title block: menu-open hides prompt even on
blink-on phase, blink on/off, shadow +2/+2 offset relation, WHITE,
1x2 + x-centered + y-above-scroller + dual 0); mutation-checked
(offset +2→+3 goes red, revert green). Final same-day ruling:
**after the main menu has been displayed, never show the prompt
again** — implemented as a one-way latch `Engine::m_titleMenuShown`
(`src/engine.h`), armed inside `drawTitleScreen` when the menu branch
runs, gating the prompt branch; not serialized, no ENGINE_VERSION
bump. Pinned by the title block's new order: prompt visible → menu
shown (arms latch) → menu closed on blink-on phase → prompt stays
retired. Build clean, ctest 155/155.
Remaining M1 rows (flip `ID_TITLE_FONT_DUALCOLOR`, web fullscreen
prompt) await instruction. No plan file spun off for a sub-item this
small — say so if the paper trail is wanted.

2026-12-24 (later): M2 row #1 **egg half ruled** — no hatch
telegraph VFX; instead the existing TELEGRAPH_YELLOW Stellar-Blade
tell on the egg tile at the wake edge, 1/4 s (6 ticks), once per egg
(re-arm clause proven moot — the wake edge consumes the wait attr;
maintainer confirmed "once at wake edge"). Plan:
`docs/plans/archive/egg-wake-tell-plan.md` (README §30).

2026-12-24 (shipped): egg half implemented per plan — one call site
in `game_ai.cpp`'s wake block (`scheduleTell` YELLOW tile glow +
file-local `EGG_WAKE_TELL_TICKS = 6`) and `t_game_ai::testEggWakeTell`
pins (far / wake / no-repeat / egg-only-control), mutation-checked
(duration 6→5 red, call deleted red, restored). Zero renderer diff,
no serialized state, no ENGINE_VERSION. Build clean, ctest 155/155,
`t_trace` goldens neutral; compliance regen (game_ai.cpp hash bumped
post-test). Plan archived (README §30). Row #1's monster aggro-tell
half remains unruled.
