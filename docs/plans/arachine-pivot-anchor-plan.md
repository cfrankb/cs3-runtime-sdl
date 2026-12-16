# Arachine pivot anchor — findings & per-aim anchor strategy

Status: **ANALYSIS + DATA LANDED; placement wiring NOT implemented** (2026-12-16).
Maintainer reports the pivot anchor is placed wrong for Arachine: the body
anchor is fixed across frames, but the body parts (abdomen/cephalothorax mass)
do not align frame-to-frame / aim-to-aim. Walkbox feature
(`arachine-hurtbox-walkbox-plan.md`) is ruled **not** the issue.

Rulings from the maintainer (2026-12-16):

1. Per-aim WALK boxes differ in size (UP 10×8 vs LR 13×9 half-tiles); a turn
   must be judged with the **target** aim's box, never the current aim's.
2. Devise a strategy so the anchor sits where the abdomen pivots 90° —
   estimates per direction requested first, **no code changes** for the
   strategy itself.
3. Create a new hitbox type `ANCHOR`; add per-animation pivot anchors to the
   walk and attack JSON data. Masters untouched; save as `*_modified.json`.

## 1. Turn legality — verified, no defect found

Every movement/turn decision site passes the **target** aim, and
`CBoss::canMove(aim)` resolves the frame through `aimSlot(aim)`
(`src/boss.cpp`, `frameWalkBox`), i.e. the target block's box:

- `CActor::findNextDir` → `canMove(newAim)` (`src/actor.cpp:359`)
- chase steps → `canMove(AIM_RIGHT/LEFT/UP/DOWN)` toward the player
  (`src/game_ai.cpp:203-215`)
- path following → `canMove(g_steps[i].dir)` (`src/ai_path.cpp:212,300,408`)
- patrol → `canMove(random target)` (`src/boss.cpp:602`)

A RIGHT turn is therefore already probed with the RIGHT block's WALK box at
the current `m_framePtr` — the box the sprite shows right after the turn.
The UP box never feeds a RIGHT-turn judgment. The `draw_walkbox` overlay
uses `getAim()` (display only — correct). Pinned by
`t_boss.cpp::test_boss_frame_walkbox` (aim-aware slot) and the type-separation
pin in `test_boss_frame_anchor`.

## 2. Measurements — body mass is not cell-centred per block

Sprite cells are 144×112 px = 18×14 half-tiles (grid 8 px). Body centroid
per frame from the loose red mask (alpha ≥ 40, r > 80, r > 1.35·g,
r > 1.35·b) over `ARACHINE_WALK.png` / `ARACHINE_ATTACK.png`:

### Walk (5-frame blocks; block mean in bold)

| frame | centroid px | | frame | centroid px | | frame | centroid px |
|---|---|---|---|---|---|---|---|
| f0 | (72.1, 52.3) | | f5 | (68.6, 36.3) | | f10 | (53.8, 45.3) |
| f1 | (70.3, 54.7) | | f6 | (69.4, 38.7) | | f11 | (52.8, 43.8) |
| f2 | (69.0, 53.6) | | f7 | (71.7, 41.0) | | f12 | (53.8, 43.9) |
| f3 | (66.1, 51.6) | | f8 | (72.6, 38.1) | | f13 | (51.4, 42.4) |
| f4 | (65.8, 50.3) | | f9 | (74.3, 35.1) | | f14 | (52.6, 43.6) |
| **UP** | **(68.7, 52.5)** | | **DOWN** | **(71.3, 37.8)** | | **LR** | **(52.9, 43.8)** |

### Attack (block means)

| block | centroid px | half-tiles |
|---|---|---|
| UP (f0-4) | (70.5, 69.3) | (8.8, 8.7) |
| DOWN (f5-9) | (71.6, 40.4) | (8.9, 5.0) |
| LR (f10-14) | (52.2, 52.9) | (6.5, 6.6) |

Per-block body centroids (half-tiles, 18×14 cell):

| aim | walk px | walk ht | abdomen-only ht (strict mask) |
|---|---|---|---|
| UP | (68.7, 52.5) | (8.6, 6.6) | (8.7, 6.3) |
| DOWN | (71.3, 37.8) | (8.9, 4.7) | (9.1, 3.4) |
| RIGHT | (52.9, 43.8) | (6.6, 5.5) | (6.1, 4.8) |
| LEFT | mirrored: (91.1, 43.8) | (11.4, 5.5) | (11.9, 4.8) |

The LR art carries its body mass ~2 half-tiles left of cell centre; the DOWN
art ~2 tiles high. With the anchor fixed at (2,2) for all aims, a UP→RIGHT
turn swings the body ~2 tiles horizontally, ~1 tile vertically — the visible
jump on turns.

## 3. Strategy — per-aim placement anchor (ESTIMATE, not implemented)

Keep `m` (grid position, collision origin) untouched; make the placement
anchor aim-dependent so the body pivot lands at one fixed world point across
aims:

    a_aim = a_UP + (pivot_aim − pivot_UP)        // solve with UP pinned at (2,2)

The sprite cell is drawn at `m − a_aim`; the per-frame WALK/MAIN boxes and
the static fallback rect must use the **same** transform
(`world = m + (c − a_aim)`; today's walkbox-only "no-shift" special case is
just that formula with `a = (2,2)` and must be generalised, or static rects
and per-frame boxes disagree on turns).

| aim | anchor (ht) | derivation |
|---|---|---|
| UP | (2, 2) | pinned baseline — unchanged |
| DOWN | (2, 0) | (2,2) + round((8.9−8.6, 4.7−6.6)) |
| RIGHT | (0, 1) | (2,2) + round((6.6−8.6, 5.5−6.6)) |
| LEFT | (5, 1) | mirror of RIGHT about cell centre 9; never authored |

Uncertainty: ±1 half-tile (hand-drawn art, mask thresholds; body-centroid vs
abdomen-only pivot differ by ≤1 ht except DOWN-y). Half-tile quantisation
leaves ≤4 px residual pivot drift. LEFT is always derived by mirroring.

Consequences to sign off before wiring:

- `anchorBox()` becomes aim-dependent → silhouette/telegraph placement (its
  other consumers) rides the body per aim — presumably wanted, confirm.
- Footprint position becomes aim-dependent at the same `m` (the body swings
  on turns — that is the point); turn legality still uses the target aim's
  box (§1).
- The mirror reflection formula keeps working (reflection centre is
  anchor-independent), but its anchor terms pick up per-aim values.
- Walk vs attack pivots differ per animation (attack poses differ); a
  walk→attack state change still moves the body. Cross-state pivot stability
  would be a separate ruling.

## 4. ANCHOR hitbox type (landed 2026-12-16)

- `BossData::HitBoxType::ANCHOR = 5` (append-only; `src/bossdata.h`).
  Semantics: **placement marker** — box centre = body pivot. Never damages
  (`testHitbox1` skips it like WALK), never walks, never feeds fx skills
  (`loadFxSkills` drops it like WALK). Counts toward
  `MAX_HITBOX_PER_FRAME = 8` like all frame boxes (walk 3→4 per frame;
  attack fits except f13, which already overflows — see §5).
- Loader: `readHitboxJson` passes types through unvalidated — type 5 needs
  no loader change; boxes key into the frame table like any other.
- Accessor: `CBoss::frameAnchorBox(aim, out)` (`src/boss.cpp`) — first
  ANCHOR box of the aim-drawn frame wins, anchor-relative placement and
  mirrored-aim reflection identical to `frameWalkBox`. False when the frame
  carries no ANCHOR box.
- Pins: `t_boss.cpp::test_boss_frame_anchor` (placement, mirror,
  first-wins, type separation from `frameWalkBox`, fallbacks) and
  `test_boss_hitbox_types` (ANCHOR never produces hits).

## 5. `*_modified.json` data (landed 2026-12-16)

Masters (untouched):
`/home/cfrankb/toolkit/gcc/private_tools/sheet/out/arachine/ARACHINE_{WALK,ATTACK}.json`.
Modified copies **alongside the masters**: `ARACHINE_WALK_modified.json`,
`ARACHINE_ATTACK_modified.json`. One ANCHOR box per frame (type 5,
16×16 px = 2×2 ht, centre on the block-mean pivot rounded to the ht grid;
constant across a block so the pivot does not jitter with the walk cycle):

| anim | block | pivot ht (centre) | anchor box ht | anchor box px offset |
|---|---|---|---|---|
| walk | UP f0-4 | (9, 7) | (8, 6, 2, 2) | (64, 48) |
| walk | DOWN f5-9 | (9, 5) | (8, 4, 2, 2) | (64, 32) |
| walk | LR f10-14 | (7, 5) | (6, 4, 2, 2) | (48, 32) |
| attack | UP f0-4 | (9, 9) | (8, 8, 2, 2) | (64, 64) |
| attack | DOWN f5-9 | (9, 5) | (8, 4, 2, 2) | (64, 32) |
| attack | LR f10-14 | (7, 7) | (6, 6, 2, 2) | (48, 48) |

Derivation: block-mean centroid px → /8 → round → centre ht → box ht =
(centre − 1) → px = ht × 8 → sheet-absolute `x = col·144 + offX` (the
`readHitboxJson` grid math). LEFT never authored — mirrored at runtime.

**Exception — attack f13:** the master `ARACHINE_ATTACK.json` already carries
**9 boxes on frame 13** (> `MAX_HITBOX_PER_FRAME = 8`), so `loadBossData`
already truncates one box there at load time (LOGW) — pre-existing, unrelated
to the anchors. The f13 anchor was **skipped** rather than appended as the
box that would get dropped. Trim the f13 data or raise the cap (maintainer
ruling) before promoting the attack `_modified` file.

Deployment note: the runtime reads `data/bosses/data/*.json` (symlink to
`cs3-data-private`); the `_modified` files sit on the authoring side next to
the masters. Promote (copy/rename over the runtime copies) only after the
placement wiring is ruled and implemented — until then the game ignores
type-5 entries except as inert frame-table data.

## 6. Open items

1. Ruling on the pivot definition (body centroid vs abdomen-only vs waist
   joint) — tables shift ≤1 ht either way.
2. Ruling on the §3 per-aim anchor table; then wire: per-aim `anchorBox()`
   (or a placement offset), generalise the static-rect transform, keep
   `frameWalkBox`/`frameAnchorBox` in sync.
3. Cross-animation (walk↔attack) pivot stability — separate ruling.
4. Re-measure after any art re-export; the sheet tool regenerates the
   masters and would drop the appended ANCHOR entries.
5. `ARACHINE_ATTACK.json` frame 13 overflows `MAX_HITBOX_PER_FRAME` (9
   boxes) — pre-existing load-time truncation; trim the data or raise the
   cap, then backfill the f13 anchor.