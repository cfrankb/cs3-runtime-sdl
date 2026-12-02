# P5 sub-task (D17): player state set enumeration

Done 2026-12-02. This is the "enumerate the state set (idle/run/?) and
map it onto the 8×8 aim block in `m_users`" sub-task the exploration
plan (§ D17 row, "Sub-task before P5") requires before the player half
of P5 can be migrated onto the record core. It is an enumeration, not a
plan; open rulings are listed at the end.

## Where the state machine lives today

One branch chain per backend, logic-identical:

- `EngineSW::player2Frame` (`src/engine_sw.cpp:762`)
- `EngineHW::player2Frame` (`src/engine_hw.cpp:626`)

Frame index (both): `slot + PLAYER_TOTAL_FRAMES * userID` into
`m_users` / `m_tileset_users` (45 slots per user, stride 45 — no slack
for new states without sheet extension).

Phase clock: `m_playerFrameOffset` (`src/gamemixin.cpp:383–409`) —
`+1 & 7` every 3 ticks **while input is held**, reset to 0 on no input,
**always** advances while `isClosure()`, frozen by `isFrozen()`;
serialized in the save (`gamemixin.cpp:837`).

Idle clock: `S_IDLE_TIME` stat — increments each 3-tick block while no
input, reset on input (`gamemixin.cpp:368–372`). Not a frameset phase;
the idle art index is *derived* from the stat.

## The state set (branch priority order — port must preserve it)

| # | state | slot(s)/user | phase source | anim |
|---|-------|--------------|--------------|------|
| 1 | DEAD (`!health()`) | `4*8 + off` = 32..39 | `m_playerFrameOffset` | 8-frame loop |
| 2 | TRAPPED (`!goalCount && isClosure`) | `AIM_DOWN*8 + off` = 8..15 | `off`, always-advance branch | 8-frame loop |
| 3 | IDLE (`aim==DOWN && S_IDLE_TIME > 0x40`) | blink: slot 8 when `idleTime & 0x08 == 0`, else `40 + ((idleTime>>4)&3)` = 40..43 | derived from `S_IDLE_TIME` | 8-phase blink: down-stand 8 ticks, one idle frame 8 ticks, 4-frame cycle |
| 4 | BOAT (`S_BOAT && pu==TILES_SWAMP`) | 44 | — | static |
| 5 | WALK (default) | `aim*8 + off`, aim 0..3 (4 aims only, `joyaim.h`) | `off`, input-gated | 8-frame loop |
| 5a | STAND (alias) | `aim*8 + 0` | offset parked at 0 | static frame 0 |

Sheet budget per user: rows 0..3 walk (0..31, 4 aims × 8), row 4 dead
(32..39, `INDEX_PLAYER_DEAD`), idle 40..43 (`PLAYER_IDLE_BASE`), boat 44
(`PLAYER_BOAT_FRAME`). All 45 slots used; **no room for a new first-class
state** without new art or a wider stride.

## What is NOT a state (stays renderer overlay — D17 ruling)

- Hurt: `COLOR_ALL_WHITE` / `COLOR_INVERTED` / `COLOR_FADE` masks
  (`S_PLAYER_HURT` stages). HW backend expresses the same as `colorMask`
  values incl. `COLOR_POISON`.
- Frozen: grayscale mask **and** a clock gate (`off` stops advancing) —
  in the record model this is a gate on `advance()`, not a state.
- Sugar rush / god / rage / poison: `m_colormaps.*` color maps.
- "run": does not exist as art. Speed boost is the sugarRush colormap
  only — D17's "idle/run/?" answer is: **run needs new art if it is to
  exist at all; today it is a colormap.**

## Proposed state axis for the player record

- Axis values: `WALK` (incl. STAND as phase-clock gate), `DEAD`,
  `TRAPPED`, `IDLE`, `BOAT` — with the aim axis meaningful only for
  WALK/TRAPPED (TRAPPED pins aim=DOWN, IDLE requires aim=DOWN).
- STAND and FROZEN are phase-clock gates inside `advance()`, mirroring
  the input/frozen gates on `m_playerFrameOffset` today — not states.
- IDLE stays bit-identical only if the legacy `0x08` blink + `(>>4)&3`
  derivation is reproduced verbatim (phase derived from a stat, not a
  counting phase — the one place §2.2's "phase always counts up" needs a
  translate rule: `phase = idleTime`, seq list = the derived 8-phase
  pattern).
- Per-user identity: `recId = PLAYER_BASE + userID` (art stride 45),
  same pattern as mob aim-row offsets.
- Anchor: D20 legacy-CActor style — top-left, full-cell 16×16.
- No new art is required for a visually-neutral port of all five states
  (D17 does not require neutrality, but nothing forces non-neutrality
  either).

## Open for maintainer (gates the P5 player migration)

Applied as **bit-exact defaults** when the player half landed (P5a,
2026-12-02, plan §Ordering 4a); the maintainer may still veto any of
them — each default is the zero-diff option, so veto costs a visible
micro-diff note at minimum.

1. Confirm the five-value state set and that STAND/FROZEN are gates, not
   states. — *Applied:* `Engine::PlayerState` uses the five values; the
   STAND (no-input) and FROZEN gates stay in
   `CGameMixin::advancePlayerPhase`.
2. IDLE: keep the legacy blink derivation bit-exact, or model as a clean
   4-frame loop (a visible micro-diff, would need an accepted-diffs note)?
   — *Applied:* bit-exact; the `0x08` blink + `(>>4)&3` derivation is
   reproduced verbatim in `Engine::resolvePlayerFrame` (translate rule:
   phase = `S_IDLE_TIME`).
3. TRAPPED pins `AIM_DOWN` in the frame math while the actor's aim stays
   whatever it was: keep pinning in the seq list (visual-neutral) —
   confirm. — *Applied:* pinned (`AIM_DOWN * PLAYER_FRAMES + phase`).
4. Whether `m_playerFrameOffset` (serialized, P1-style committed state)
   migrates into the record instance `phase` in the same wire bump as the
   P5 record migration or stays a mirrored field. — *Applied:* stays the
   phase source; backends pass their mirrored copy into `resolveFrame`;
   no `ENGINE_VERSION` bump. Revisit when the mcxz records (D23) force
   the wire bump anyway.
