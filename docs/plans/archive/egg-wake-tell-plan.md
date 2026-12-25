# Egg wake signal — M2 #1 (egg half)

Status: **SHIPPED 2026-12-24** (ruling received 2026-12-24, "do not
write code yet"; go-ahead same day; archived per AGENTS.md).
Source: user-s feedback digest §1 / priority row #1, egg half
(`docs/feedback/user-s-digest.md`).

## Ruling (maintainer, 2026-12-24, verbatim)

> no egg hatch telegraph vfx. eggs short yellow signal (stellar blade
> style) when egg is approaching the hatch radius. this signal lasts
> 1/4 of a second and doesn't repeate [sic] until the player has level
> [leave] the area and returned

Latch follow-up (same day, Q&A): the maintainer was shown that the
re-arm clause cannot apply to a once-per-egg edge and chose
**"once at wake edge"** — one-shot per egg, no re-arm state.

## Code reality (verified 2026-12-24, HEAD `2cc6239`)

Egg lifecycle. Whole egg is the only egg actor (rotten egg is
`TYPE_WALLS` ground decor, cracked is `TYPE_BACKGROUND` —
`src/tilesdata.cpp:340-345`):

1. **Sleep** — wait attr on the map cell (`ATTR_IDLE_MIN..MAX`
   0xe0..0xe9, `src/attr.h:39-40`); the monster loop skips the actor
   while the attr is set (`src/game_ai.cpp:771-788`). Wake radius =
   `(attr & 0xf) + 1` tiles (max 10 at attr 0xe9).
2. **Wake edge** — first tick with the player within radius: attr
   cleared (**once per egg, ever**), egg-specific growl
   `SOUND_MONSTER_WAKE` (`game_ai.cpp:781-782`), `FX_WAKE_PUFF`,
   then `continue` (the egg idles that tick).
3. **Hatch** — post-wake, `handleEgg` (`game_ai.cpp:1441-1464`)
   advances the crack frame every 4 ticks (egg `speed=4`,
   `tilesdata.cpp:341`; `speeds[]` gating `game_ai.cpp:751-754`);
   `ANIMZ_EGG_HATCH_LEN = 0x08` (`src/animzdata.h:332`) → hatches
   8 × 4 = **32 ticks ≈ 1.3 s** after waking: baby dragon actor +
   `TILES_EGG_CRACKED` ground + `SOUND_EGG_HATCH`.

"Hatch radius" exists nowhere in code or docs (grep 2026-12-24) —
the wake radius is the only radius an egg has; the ruling's trigger
maps onto the wake edge (confirmed with the maintainer).

## Why the latch clause is moot (analysis behind the ruling)

- **Structural (decisive):** the wake edge consumes the attr
  (`m_map.setAttr(pos, 0)`); the idle block can never re-enter for
  that egg again, at any later time. A tell scheduled there fires
  exactly once per egg, period — no timing assumption needed.
- **Temporal (secondary):** even a re-armable latch (the rejected
  option B) would need the player to exit the radius and re-enter
  inside the egg's ~1.3 s post-wake life — conceivable only for small
  radii, and after hatching the actor is no longer an egg. Option B
  would also need per-egg state (new `CActor` member = serialized
  change → `ENGINE_VERSION` bump + `t_trace` goldens) for a window
  that is structurally or practically dead.

The maintainer ruled option A ("once at wake edge") 2026-12-24; the
leave-and-return clause is recorded here as **moot, not implemented**.

## Signal spec

- **What:** the existing `TELEGRAPH_YELLOW` tell → the
  Stellar-Blade-style hard pulse (gold-white 255,236,150, fixed
  2-tick beat, on-phase alpha 0xF0, HW blit doubled; SW mirror
  `addGlowBlit`) — combat-cues addendum 2026-12-13
  (`docs/plans/combat-cues-implementation-plan.md:479-482`),
  `src/engine_hw.cpp:1348+`, `src/engine_sw.cpp:748+`. **Zero
  renderer diff:** both backends already draw it and it is
  oracle-pinned (`t_combatcues::test_tell_pipeline`,
  `t_gamemixin_glow_blit`).
- **Where:** the egg's tile, `glowCaster = -1` (tile glow, no caster
  — same shape as the shooter pre-fire tell, `game_ai.cpp:924-931`).
- **When:** the wake edge only — the tick the player first enters the
  radius, so growl + puff + pulse land together (audio+visual
  together, per digest §1).
- **Duration:** 1/4 s = **6 ticks** at `TICK_RATE = 24`
  (`src/engine.h:53`). Web 12fps paint → 3 paints, visible.

## Non-goals (explicit)

- No hatch telegraph VFX — wobble / `FX_TARGET_MARK` rejected by the
  ruling. The existing wake puff + growl stay (pre-existing wake
  feedback, not a hatch telegraph).
- The monster **aggro tell** (row #1's other half: `handleMonsterV3`
  range-gate crossing) is **not ruled** — out of scope here.
- No valstore knob: the duration is ruling-fixed → file-local
  constexpr. (`ID_MONSTER_TELL_LEAD` is a valstore because it was
  tuned; promote only if taste shifts.)
- No `CActor`/`CMap`/`CLayer` data-structure change, no serializer
  touch → **no `ENGINE_VERSION` bump**. `m_pendingFx` is transient
  (dropped on level reset, `src/game.cpp:720`); FX-only additive —
  combat-cues precedent: "No serialized-state change; no
  ENGINE_VERSION touch."

## Change (one call site + one constant)

`src/game_ai.cpp`, wake-edge block (771-788) — the egg branch gains
the tell. Diff sketch (braces per Microsoft clang-format):

```cpp
m_map.setAttr(pos.x, pos.y, 0);
if (actor.tileID() == TILES_EGG_WHOLE)
{
    playSound(SOUND_MONSTER_WAKE);
    // Egg wake signal (maintainer ruling 2026-12-24): 1/4 s yellow
    // tell on the egg tile as the player crosses the wake radius;
    // once per egg -- this attr clear is the only edge.
    scheduleTell(pos.x, pos.y, EGG_WAKE_TELL_TICKS, TELEGRAPH_YELLOW, -1);
}
else
    playSound(SOUND_MONSTER_WAKE2);
spawnFx(FX_WAKE_PUFF, pos.x, pos.y);
```

Constant: file-local in `src/game_ai.cpp` beside the other tell
constants (top-of-file block, `g_monsterVoices` ~:67):

```cpp
// Egg wake signal duration: 1/4 s at TICK_RATE 24 -- maintainer
// ruling 2026-12-24 (M2 #1, egg half). Not a valstore: ruling-fixed.
constexpr int EGG_WAKE_TELL_TICKS = 6;
```

## Determinism / recorder

The wake edge is pre-existing deterministic behavior (map attr +
player distance). `scheduleTell` is a pure queue append keyed on tick
+ position — same class as the combat-cues B2 shooter tell
("deterministic (recorder-safe)", `game_ai.cpp:924-926`). Nothing new
is serialized. `t_trace` goldens: re-run per digest governance
("purely additive FX (low risk to `t_trace` goldens, but re-run
them)"); expect golden-neutral — if a golden moves, stop and
investigate before committing.

## Tests (pin the ruling)

New test function in `tests/unit/t_game_ai.cpp` modeled on the
existing wake-edge harness `testIdleAttr` (:138-172 —
`spawn(tileOf(TYPE_EGG), TYPE_EGG, 5, 5, AIM_UP)`,
`map.setAttr(5, 5, ATTR_IDLE_MIN + 1)` = radius 2,
`g_game->manageMonsters(TICKS_ALL)`, `g_game->player().move(5, 7)`),
registered alongside it. Four pins:

1. **Far:** egg + wait attr, player 8 tiles away → tick → attr
   intact, no new `g_game->pendingFx()` entry.
2. **Wake:** player moves into radius → tick → exactly one new
   pendingFx entry: `glowColor == TELEGRAPH_YELLOW`, `tileX == 5`,
   `tileY == 5`, `ticks == 6` (assertion pattern:
   `t_game_ai.cpp:2731`, `t_combatcues.cpp:280-291`).
3. **No repeat:** tick again, player still in radius → entry count
   unchanged (attr cleared; the wake block cannot re-enter) — pins
   "doesn't repeate".
4. **Egg-only control:** `TYPE_MONSTER` wake at the same radius → no
   tell entry (the ruling covers eggs; the monster aggro tell is
   unruled).

Re-run: `t_game_ai`, `t_combatcues`, `t_gamemixin`, `t_trace`, then
full `ctest`. No new renderer tests — the YELLOW envelope is already
oracle-covered.

**Mutation check** (repo convention, cf. dualcolor brief 2026-12-24):
set `EGG_WAKE_TELL_TICKS` to 5, and separately delete the call →
pin 2 must go red → restore. Performed 2026-12-24: both mutations
red ("ticks 5; want ... 6" / "0 pending entries ... want 1"),
restored green.

## Post-ship checklist

- [x] Build clean, no new warnings (g++/clang pedantic per AGENTS.md)
- [x] Full ctest green incl. the new pins (155/155)
- [x] `t_trace` goldens neutral (or investigated)
- [x] `python3 itools/gen_compliance.py` after tests (`game_ai.cpp`
      hash; never bump before testing)
- [x] Digest status line updated (M2 #1 egg half shipped; aggro half
      still unruled)
- [x] This plan moved to `docs/plans/archive/` + README §30 tombstone
      per AGENTS.md when fully implemented
- [x] Commit suggestion (stage by concern; never auto-commit):
      `feat(ai): egg wake signal — 1/4 s yellow tell at the wake edge`
      over `src/game_ai.cpp`, `tests/unit/t_game_ai.cpp`, compliance
      regen, this plan + README section.

## Definition of done

The egg's first player approach paints the Stellar-Blade yellow pulse
on the egg tile for exactly 6 ticks (1/4 s), once per egg, alongside
the existing growl + puff; monsters and all other wakes unchanged;
no serialized state, no `ENGINE_VERSION`, no renderer diff.
