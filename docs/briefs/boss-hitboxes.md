# Brief: Boss hitboxes, walkboxes and collision

Audience: AI agents + users. Describes how boss boxes work **today**.
The walkbox/hurtbox plan (`docs/plans/arachine-hurtbox-walkbox-plan.md`)
is partly implemented — §6 tracks what is in the tree and what is still
open. Related: `docs/briefs/boss-skill-recipe.md`,
`docs/spec/gamespec/boss-aims.md`, `docs/spec/gamespec/boss-skills.md`.

## 1. Only bosses have boxes

`CActor` (players, monsters, bullets) has **no hitbox members** — actors are
one-tile entities and monster "collision" is grid identity
(`CGame::findMonsterAt`). All rect boxes live on `CBoss`
(`src/boss.h`) / `bossData_t` (`src/bossdata.h`).

Box types (`src/bossdata.h`):

- `hitbox_t {int x, y, width, height, type}` (:130) — coordinates in
  **half-tiles** (boss space, `BOSS_GRANULAR_FACTOR = 2`, `src/boss.h`).
  Non-negative by data contract (maintainer ruling 2026-11-18).
- `BossData::HitBoxType {MAIN, ATTACK, SPECIAL1, SPECIAL2, WALK, ANCHOR}`
  (:85) — the addendum slots plus `WALK` (walkbox-only box, never scores a
  hit) and `ANCHOR` (type 5, append-only: placement marker whose centre is
  the body pivot for the per-aim anchor strategy, read via
  `CBoss::frameAnchorBox`; never scores a hit, never walks — plan
  docs/plans/arachine-pivot-anchor-plan.md). `CBoss::aimAnchorShift(aim)`
  derives the per-aim placement shift `frameAnchorBox(UP) −
  frameAnchorBox(aim)`; placement sites (sprite cell, authored boxes,
  `canMove` footprint, walkbox overlay, teleport silhouette) add it to the
  anchor formula, so the body pivot holds one world point across aims.
  Zero without ANCHOR data (bit-identical no-op).
- `sprite_hitbox_t {spriteID, count, hitboxes[MAX_HITBOX_PER_FRAME]}` (:139),
  cap `MAX_HITBOX_PER_FRAME = 8` (:51; raised 4 → 8, maintainer ruling
  2026-12-15, arachine plan D1); overflow is clamped with a LOGW.
- `bossData_t::hitbox` (:251) — **the primary hitbox**. It is
  quadruple-duty: draw anchor (`Engine::planBossDraw`, `src/engine.cpp`,
  pinned by `t_engine.cpp::test_engine_boss_draw_plan`), always-on MAIN
  hurtbox, motion footprint (`canMove`), and bullet-spawn offset basis
  (`handleBossBullet`, `src/game_ai.cpp`).
- Per-type damage: `bossData_t::damage / damage_attack / damage_special1 /
  damage_special2`, dispatched by `CBoss::damage(HitBoxType)`
  (`src/boss.cpp:486`).

## 2. Where boxes come from (loaded, never serialized)

1. **Primary box**: `hitbox x, y, w, h[, type]` line in
   `data/bosses/bosses.ini`. A missing line now LOGEs (still defaults to
   `{0,0,0,0}`, degenerate anchor hazard — every boss should declare one).
2. **Per-frame boxes**: JSON files named on the animation sequence lines
   (`moving 5 data/ARACHINE_WALK.json` ...). `readHitboxJson` derives the
   frame id from `frame.{width,height,cols}` grid math; **`type == 0`
   MAIN entries are legal and carried** (plan §1, 2026-12-11) — they are
   *additive* to the injected primary box, not duplicates of it. `type 4`
   `WALK` entries are also carried into the frame table for walkbox
   derivation, and `type 5` `ANCHOR` entries for pivot placement (plan
   arachine-pivot-anchor-plan §4-5; arachine masters ship them — the
   2026-12-16 sheet re-export merged the `_modified` generation into
   `ARACHINE_{WALK,ATTACK}.json` and the runtime copies).
   `readHitboxFile` keys entries into `g_hitboxes` by
   `sheet * SHEET_SPACER(1000) + frameID`; lookup via
   `getHitboxes(sheet, frameID)` (`src/bossdata.h`).
3. fx-skill boxes reuse the same JSON loader (`loadFxSkills`); WALK- and
   ANCHOR-type boxes are dropped there (fx skills have no walkboxes or
   placement markers).
4. **Walkbox**: optional `walkbox` ini line (mode keyword, or a static
   rect `x, y, w, h` in the same 8px grid units as the `hitbox` line —
   with a zero-size/missing `hitbox` the walkbox itself is the primary
   anchor). For COMBINED/CUSTOM, `loadBossData` walks the boss's
   sequence frames once and derives per-frame + per-aim-family margin
   quads (`bossData_t::walkQuads`, `walkQuad_t {key, left, top, right,
   bottom}` in half-tiles relative to the anchor box; frame key =
   `sheet*1000 + frameID`, aggregate key = `-(aimSlot+1)`).

None of this is on the savegame wire: `CBoss::read/write` carry
`{type, framePtr, x, y, hp, state, speed, aim, path}` only — box changes
need **no** `ENGINE_VERSION` bump.

## 3. How collision uses them

Single funnel: `CBoss::testHitbox1(map, testCb, actionCb)`
(`src/boss.cpp`). It injects the primary box as MAIN at `(m_x, m_y)`,
then appends `getHitboxes()` for the current frame, offset relative to the
main box anchor (`c.x - hbMain.x`) — WALK- and ANCHOR-type authored boxes
are skipped and never score a hit; authored MAIN boxes co-exist with the injected
anchor box; on aims-3 mirrored aims each authored box is reflected
`x -> -x - width`; mirrored and unmirrored placements alike ride the
per-aim anchor shift (`aimAnchorShift`, zero without ANCHOR data). Result:
per-frame boxes are **additive to** (not replacements for) the MAIN box. Consumers:

- Boss→player contact damage: `CGame::handleBossHitboxContact`
  (`src/game_ai.cpp:268`); SPECIAL1 contact rate-gated by a declared
  SPECIAL1 skill slot; ICE_DAMAGE flag handling; barrel ignition.
- Explosions→boss: `blastRadius` (`src/game_ai.cpp`), excludes SPECIAL1.

Motion: `CBoss::canMove` gates every tile the moving footprint newly
covers. In `WALKBOX_NORMAL` (no ini line) the footprint is
**`hitbox.width/height`** with the legacy arithmetic bit-identical.
Pathfinding (`src/ai_path.cpp`) probes `canMove` per candidate node.
`warnAsymAnchor` (`src/boss.cpp`) warns when the main box is off-center
in its frame under aims-3 mirroring.

**Per-frame WALK boxes take precedence** (ruling 2026-12-16): when the
frame the aim draws carries a `WALK` (type 4) box, that box REPLACES the
mode-derived footprint — `CBoss::frameWalkBox(aim, out)` resolves the
first WALK box of the frame (aim-aware slot, like `currentFrame()`),
anchor-relative (`c.xy - anchor.xy`; mirrored aims reflect about the
anchor centre x, the `testHitbox1` formula), and `canMove` probes it
instead of the mode switch. Frames without a WALK box (attack/idle/
damaged sequences) fall back to the mode-derived footprint. The
`draw_walkbox` overlay applies the same rule (`Engine::planBossDraw`).

**Walkbox modes are implemented** (plan §4, 2026-12-11):
`bossData_t::walkboxMode` ∈ `WALKBOX_NORMAL | COMBINED | STATIC | CUSTOM`
(`src/bossdata.h`), set from the ini `walkbox` line. NORMAL keeps the
legacy primary-hitbox footprint bit-identically. STATIC replaces it with an
anchor-relative rect (`walkbox x, y, w, h` in the hitbox line's 8px grid
units). COMBINED/CUSTOM
keep the hitbox footprint and add per-aim-family margin quads derived once
at load (`walkQuad_t`, keyed by frame or aggregate aim slot, resolved by
`CBoss::walkQuadFor`); COMBINED stages come from per-frame MAIN boxes,
CUSTOM from type-4 `WALK` boxes (loader keeps WALK in the frame table,
`testHitbox1` never scores it as a hit). On a mirrored-horizontal aim the
quad's left/right margins swap (the twin frame's art is flipped). A
degenerate static rect (w or h < 1) or unknown mode token LOGEs/LOGWs and
falls back to NORMAL.

Anchor model: the walkbox edges alone decide legality, and the walkbox (or
the hitbox when it is the walkbox) sits at the same offset from the boss
position in **every frame and aim** — a static rect is constant cell
geometry and is never mirrored. The one exception is the per-frame WALK
box above: it moves with the frame art and mirrors with the aim (it
replaces the footprint, it does not shift the anchor — the sprite cell
stays put, ruling 2026-12-16, keeping the 2026-12-11 anchor-swing fix
intact). Cases: *hitbox only* (default, bosses
0xb0–0xb3) = hitbox+walkbox+anchor in one rect; *walkbox only* (zero-size
hitbox, e.g. Arachine today) = the rect alone is walkbox+anchor, per-frame
secondary boxes don't move it; *both* = hitbox is the primary hurtbox, the
walkbox is the anchor. Debug overlay: the per-boss `draw_walkbox true`
ini key (`bossData_t::showWalkbox`, default off) makes both renderers
outline the `canMove` probe box in green; `Engine::planBossDraw` computes
it as `bossDraw_t::wbRect`/`wbVisible` from the same mode switch (keep the
two in sync). In the walkbox-only case `m_x/m_y` sit at the
authored rect's origin (the same point `anchorBox()` places the cell at),
so `canMove` probes `[m, m+w) x [m, m+h)` — the authored `x, y` are
hitbox-line-relative and must not be re-added on top (fixing this shifted
the Arachine movement box 16px down-right of the drawn box and stopped it
short of walls — regression 2026-12-11). Only the derived
combined/custom margin quads
(art-space stages from per-frame MAIN/WALK boxes) swap left/right on a
mirrored aim. The same anchor choice lives in one accessor,
`bossData_t::anchorBox()` (hitbox line, else the static walkbox when the
hitbox is zero-size): it places the sprite and mirror flip in
`Engine::planBossDraw` and offsets authored per-frame boxes in
`CBoss::testHitbox1`, so a walkbox-only boss keeps one stable draw anchor
in every frame instead of swinging by the per-frame art padding. The same
centre is the AI range origin: `CBoss::facingTo` aims the proximity lunge
and `CBoss::distance` measures lunge/chase/pursuit range from the
`anchor-box centre`, not the corner `worldPos()` (a corner quadrant test
pointed Arachine's lunge DOWN past a player beside the sprite's left
edge — fix 2026-12-11, `test_boss_facing`; a corner range origin let
int-truncated diagonals admit dead tiles past the UP boxes' reach —
100% lunge whiff, fix 2026-12-16, `test_boss_distance`). Both belong
to the ini `distance_marker` package (2026-12-16 scoping ruling — the
global rollout broke bosses tuned against the legacy reads):
`anchor` runs both off `CBoss::tileAlignedPos()` — the half-tile phase
of `m` floored to the tile-snapped body — so patrol/chase drift cannot
shift the centre a whole tile (an odd-x drift pushed guard-adjacent
`d` from 4 to 5 and flipped `facingTo` UP→LEFT, whiffing every lunge —
fix 2026-12-16 phase 2, `test_boss_park_guard`), and enables the
player-tile corner guard (`wouldEnterPlayerTile`, the 2026-12-05
CActor `isPlayerThere` ruling extended to the boss branch): a chasing
boss never parks on the player tile — parked corners froze the chase
into a statue (standing-on-goal 2026-11-18 + greedy zero-direction).
`corner` (the default, absent key) keeps the legacy behaviour:
`distance` reads the raw corner origin, `facingTo` keeps the raw-m
centre, parking allowed. Only `[Arachine]` ships `anchor`. Data
convention: `hitbox 0, 0, 0, 0` in the ini states "no primary hitbox"
explicitly (no load error). Mirror flips reflect about the anchor-box
**centre** (`boss.x + width/2` in boss half-tiles; the anchor rect spans
`[boss, boss + width)`), matching the frame-centred art convention the
plan §7 `warnAsymAnchor` condition tests — the old formula reflected about
the anchor *origin* and swung the whole frame sideways on every aim flip.

## 4. Arachine data state

`data/bosses/bosses.ini [Arachine]` declares `hitbox 0, 0, 0, 0` — the
data convention for **no primary hitbox (skipped)**, so the boss runs in
the walkbox-only case: the `walkbox 2, 2, 14, 8` STATIC rect is walkbox
and anchor. Both the retired `hitbox 6, 4, 6, 8` and the walkbox share
centre cell 9, which is also the centre of the 144 px (18 half-tile)
Arachine frames — the centre-axis mirror above therefore flips the sprite
in place. Data rewritten 2026-12-16: `ARACHINE_WALK.json` carries a
per-frame type-4 `WALK` box on every walk frame (UP `{4,3,10,8}` /
`{5,3,9,8}`, DOWN `{4,2,10,8}`, LR `{2,3,13,9}` / `{3,3,13,9}` half-
tiles) plus additive type-0 MAIN body boxes — the WALK box drives the
movement footprint (§3 precedence rule), the MAIN boxes ride
`testHitbox1`. `ARACHINE_ATTACK.json` carries the types 0/1/2 attack
boxes plus, from the 2026-12-16 re-export, a per-frame type-4 `WALK` box
(16 boxes over the 15 frames) and one type-5 `ANCHOR` box per frame (the
`aimAnchorShift` feed, plan arachine-pivot-anchor §4); the hurt sequence
references `ARACHINE_DAMAGED.json`, and IDLE carries no boxes.

## 5. Tests pinning current behavior

- `tests/unit/t_boss.cpp` — `test_boss()`, `test_boss_aims3()` (mirrored
  per-frame box reflection via `g_hitboxes` stub swap),
  `test_boss_hitbox_types()` (authored MAIN additive with injected box,
  WALK never hits), `test_boss_facing()` (lunge quadrants from the
  anchor-box centre, drift-invariant aim; legacy `corner` marker keeps
  the raw drifted centre), `test_boss_distance()` (lunge/chase range
  from the anchor-box centre, drift-invariant centre; `corner` marker
  reads the raw corner origin), `test_boss_park_guard()` (player-tile
  guard geometry; `corner` marker guards nothing),
  `test_boss_frame_walkbox()` (anchor-relative
  placement, mirrored reflection, first-WALK-wins, false fallbacks).
- `tests/unit/t_bossdata.cpp` — negative-coord rejection,
  `MAX_HITBOX_PER_FRAME` clamp, type-0 MAIN carry-through (fx fixture,
  flipped 2026-12-11), `test_bossdata_walkbox` (mode parsing, static-rect
  and margin-quad derivation), frame bleed tests, `distance_marker`
  parsing (shipped Arachine loads `anchor`, Beholder keeps the `corner`
  default, a garbage value falls back to `corner` with a warning).
- `tests/unit/t_game_ai.cpp` — contact damage, bullet spawn offsets,
  `boss park toggle` scenario (`anchor` marker chase converges to
  tile-adjacency, never parks on the player tile; `corner` marker
  legacy parks on the player tile),
  `boss walkbox modes` scenario (static smaller-than-anchor rect,
  negative-edge rejection, static rect constant under mirrored aims,
  walkbox-only rect gating motion at the anchor origin, Arachine-numbers
  rect taking exactly its clearance in down-steps, combined frame-stage
  and aggregate-fallback margins, frame WALK box overriding the mode
  footprint and the non-WALK fallback).
- `tests/unit/t_engine.cpp` — main box as draw anchor; `draw_walkbox`
  overlay pins including the per-frame WALK box case (unmirrored and
  mirrored).

## 6. Proposed changes status

`docs/plans/archive/boss-hitbox-addendum.md` +
`docs/plans/arachine-hurtbox-walkbox-plan.md`: plan §1 (type-0 MAIN legal),
§3 (test flips) and §4 (`walkbox` ini option + modes) implemented
2026-12-11; the per-frame WALK-box precedence rule landed 2026-12-16
together with the Arachine data rewrite (per-frame type-4 boxes in
`ARACHINE_WALK.json`, `walkbox 2, 2, 14, 8`). §2 shipped 2026-12-15 (D1:
cap 4 → 8). §5's blocker cleared: the ini drives Arachine walkbox-only
and the whole suite is green on the rewritten data (ctest 145/145,
2026-12-16). Check those plans before further "fixing" the Arachine data
state or box semantics.
