# SPECIAL1 Lunge Telegraph Plan — "Behold!" gets a warning

Status: **IMPLEMENTATION COMPLETE — M1 (S1+S2, tests §3.1/§3.3) SHIPPED
2026-12-10; M2 (S3 contact-damage guarantee + §3.2 Chase-contact whiff
case) SHIPPED 2026-12-15**, full ctest 138/138 green. M1: lunge is
preceded by the tell (`scheduleTell` + `m_bossLungeDue` lead-in,
MONSTER_TELL_LEAD = 8 ticks); stale pendings drop outside Chase; cleared
on level load. Remaining: §4 recorder/HW smoke (playtest-gated). The
shipped code diverges from the original design text in three places —
see the §6 addendum (2026-12-15 refresh); the text above is kept
as-designed, not rewritten.
Date: 2026-12-10 (refreshed 2026-12-15).
Requirement: the Beholder's `skill SPECIAL1 rate=10` attack
(`data/bosses/bosses.ini` L120, special1 damage 20) must always be
**preceded by a hint/clue to the player**, using only the hint machinery
that already ships. No new assets, renderers, or audio.

## 0. Problem (measured against current code)

Two SPECIAL1 paths are currently unheralded:

1. **Proximity lunge** (`src/game_ai.cpp` L433–464): on the tick the
   `rng.range(0, rate)` gate passes, the boss snaps to `Attack` state and
   `attack_sound` (Beholder ray) fires *on the same tick*. Zero lead time.
2. **Contact hit-test** (`handleBossHitboxContact`, L276–295): SPECIAL1
   boxes roll their own per-tick rate gate **in any state** — the player
   overlapping the box during `Chase` can eat 20 damage with no tell of
   any kind.

Existing hints available for reuse (combat-cues Tracks A/B, shipped):

| Mechanism | Entry point | Today's users |
|---|---|---|
| Severity tile tint + caster charge-glow | `CGame::scheduleTell(tile, ticks, color, caster)` (`src/game.cpp` L2050) | monster pre-fire tell B2 (`MONSTER_TELL_LEAD = 8`, game_ai L665–668), bullet muzzle glow B3 (L245–246) |
| Severity picker | `telegraphColorFor(damage)` — `>= 12` RED (`gamesfx.h` L166–180) | all tells |
| Audio | `attack_sound` ini field | lunge edge, bullet casts |

Beholder `special1 = 20 >= TELEGRAPH_RED_DAMAGE` → the tell is **RED**.

## 1. Design — delay the lunge behind a tell (one shared fix)

Reused, not rebuilt: `scheduleTell` renders on both SW (25 % tint,
`engine_sw.cpp` L700) and HW (pvfx marker, `engine_hw.cpp` L1231–1260);
`pendingFx()` accessor (`game.h` L203) already exists for tests. The only
new piece is *when* the lunge fires.

### S1 — pending-lunge due table (runtime-only)

`src/game.h` (CGame, next to `m_pendingFx`/`m_secretHints`):

```cpp
std::vector<uint32_t> m_bossLungeDue; // SPECIAL1 lunge due-tick per
                                      // boss index (0 = none); not saved
```

Keyed by boss-list index — already the stable caster handle convention
(`manageBosses` L350–351 comment). Not serialized: same class as
`m_pendingFx` ("telegraph countdowns; not saved"). **No `CActor`/`CMap`/
`CLayer` data change, no `ENGINE_VERSION` bump** (AGENTS.md rule checked).

### S2 — lunge block restructure (`manageBosses`, game_ai L433–464)

Keep the existing conditions and rng consumption order; split "gate" from
"fire":

```cpp
const bossSkill_t *s1 = special1Slot(bd);
uint32_t &due = lungeDueFor(bi);              // grows table to size
if (s1 && s1->rate > 0 &&
    boss.state() != CBoss::BossState::Attack &&
    boss.distance(player) <= boss.data()->distance_attack)
{
    if (due != 0)
    {
        if (ticks >= due)
        {
            due = 0;                          // fall through to fire
        }
        else
            continue_to_next_boss;            // tell still counting down
    }
    else if (rng.range(0, s1->rate) == 0)
    {
        // pre-attack hint (this plan): severity tile tint + caster
        // charge-glow LEAD ticks before the lunge actually fires
        const Pos bw = boss.worldPos();
        scheduleTell(bw.x, bw.y, SPECIAL1_TELL_LEAD,
                     telegraphColorFor(bd->damage_special1),
                     static_cast<int>(bi));
        due = ticks + SPECIAL1_TELL_LEAD;
    }
}
if (s1 && due-fired-edge) { /* unchanged body: setAim, setState(Attack),
                               playSound(attack_sound) */ }
```

Concrete shape is up to the implementer; the invariants are:

- **Gate fires once per lunge**: no second `rng` roll while a tell is
  pending (skip the roll while pending, mirroring the existing
  `state != Attack` skip). Deterministic — no RNG calls added or removed
  outside the gate.
- **`SPECIAL1_TELL_LEAD = 8`** — reuse the `MONSTER_TELL_LEAD` value
  (~1/3 s at 24 Hz, game_ai L48). One shared constant; if boss specials
  need a different beat later, split it then.
- **Stale pending tell drops**: if on the due tick the distance/state
  guard fails, clear `due` and let the gate re-roll later. The tell must
  never precede a lunge by unbounded time.
- Lunge is dropped when `boss.state()` leaves `Chase` handling (existing
  `if/else if` state machine already covers Patrol/Death/Hurt; Hurt during
  the lead-in drops the pending entry on the next pass via the same guard).
- `attack_sound` stays on the **fire** edge (the ray is the strike, not
  the warning) — the RED tile + boss glow carry the warning, matching the
  monster pre-fire B2 pattern where the tell precedes and the shoot sound
  lands on the launch tick.

### S3 — damage guarantee (`handleBossHitboxContact`, game_ai L292)

The lunge is only *half* the fix: without this, SPECIAL1 contact still
free-runs during Chase. Land SPECIAL1 contact hits only from the told
attack window:

```cpp
if (r.type == BossData::SPECIAL1 &&
    (boss.state() != CBoss::BossState::Attack || !special1Ok))
    return; // SPECIAL1 only lands from the telegraphed Attack window
```

With S2, every entry into `Attack` was preceded by the RED tell, so every
SPECIAL1 damage instance is now preceded by a clue — the actual
requirement. MAIN/ATTACK/SPECIAL2 contact, ice-cube and barrel lambdas
are untouched. The rate gate (`special1Ok`) keeps throttling hits *inside*
the window exactly as today.

**Behavior change, intentional**: a SPECIAL1-boxed boss no longer damages
on contact outside its attack animation (Beholder, Arachine). This is the
root-cause fix for the requirement, applied once in the shared function
rather than per-boss data.

### S4 — data: no ini changes

Beholder keeps `skill SPECIAL1 rate=10`, `attack_sound
SOUND_BOSS_BEHOLDER_RAY`, and the legacy `BOSS_FLAG_PROXIMITY_ATTACK`
(compatibility layers stay; see bullet-retire-followups F3 for the flag
mirror question — out of scope).

## 2. Scope note — applies to every SPECIAL1 holder

The lunge/contact code is shared; this telegraphs **Beholder (rate=10)
and Arachine (rate=5)** identically. That is deliberate: fix once where
all SPECIAL1 bosses route through. Arachine's cadence shifts ~8 ticks
later per lunge; expected.

## 3. Tests (`tests/unit/t_game_ai.cpp`)

1. **Tell precedes lunge** (extend the lunge-gate block L1636–1663):
   raise the loop window to `20 + SPECIAL1_TELL_LEAD`; after the managing
   tick that passes the gate, assert `pendingFx()` gains an entry at the
   boss world tile with `telegraphColor == TELEGRAPH_RED`
   (`damage_special1 = 20`) and `glowCaster == bi`, and the boss is still
   `Chase` that tick; `Attack` appears only `>= LEAD` ticks later.
2. **Chase contact whiffs** (extend the contact-gate `cases[]` L1575–1584):
   add a case `state = Chase, rate = 1 → no damage`; the existing
   `Attack`-state cases must pass unchanged (they already park the boss
   in `Attack`, L1600).
3. **No double-schedule**: one pending entry per gate pass (no pending
   tell re-added on ticks while one is live).
4. Run `t_combatcues` (tell pipeline untouched) and full `ctest`.

## 4. Build / verify / docs

- `cmake -B build && cmake --build build`, `ctest --test-dir build`
  (per AGENTS.md); zero pedantic warnings on g++ (MSVC/mingw/zig/clang
  cross-compat: plain std::vector + existing APIs, nothing new).
- Recorder/HW smoke: Beholder and Arachine levels — RED tile tint + boss
  glow visible ~8 ticks before each lunge; ray sound on the strike;
  no damage without a preceding tell.
- Compliance docs: tick the combat-cues telegraph module entry with the
  new hash/checkpoint row only after tests pass (AGENTS.md rule).

## 5. Explicitly skipped (YAGNI)

- Per-boss ini knob for the tell color/lead — `telegraphColorFor` + the
  shared constant cover both shipped SPECIAL1 bosses; add a data field
  when a third boss disagrees.
- Distinct pre-attack sound or windup animation frame — the charge-glow
  + RED tint is the shipped hint vocabulary; supply audio only if
  playtests say the visual tell is missed.
- F3 loader flag mirror (bullet-retire-followups-plan.md) — untouched.

## 6. Addendum — 2026-12-15 refresh (M2 shipped; shipped-code divergences)

M2 landed: the S3 guard in `handleBossHitboxContact` (`src/game_ai.cpp`)
now restricts SPECIAL1 contact to the `Attack` state, and the §3.2
Chase-whiff case was added to the contact-gate `cases[]`
(`tests/unit/t_game_ai.cpp`). Full ctest 138/138 green.

The shipped code diverges from the design text above in three places.
The text is kept as-designed; these notes supersede it:

- **Tell color is YELLOW, not RED** (shipped addendum 2026-12-13): the
  lunge gate calls `scheduleTell(bw.x, bw.y, tellLead, TELEGRAPH_YELLOW,
  bi)` — hardcoded yellow, not `telegraphColorFor(damage_special1)`.
  Per the shipped comment, SPECIAL1 lunges read as the emphasized yellow
  boss flash; only meteor/lightning `SKILL_FX` strikes get the red
  marker. §0's "the tell is RED" and §3.1's `telegraphColor ==
  TELEGRAPH_RED` expectation are stale; the shipped §3.1 test asserts
  YELLOW (`t_game_ai.cpp:2039-2041`).
- **`m_bossLungeDue` is serialized** (contradicts S1's "not saved"): the
  save sections landed with boss-phases M2 (`e7e39ef`,
  `ENGINE_VERSION 0x02010009`; current `0x0201000a`). S1's no-bump claim
  was true at M1 time only.
- **Phase masks gate both paths** (boss-phases plan, not this one): the
  lunge gate (`slotArmed`) and the contact rate gate (`special1Ok`) both
  check `s1->phaseMask` against `1u << (boss.phase() - 1)`.
