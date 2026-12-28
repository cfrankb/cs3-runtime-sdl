# Specifications

- [ipath-implementations.md](ipath-implementations.md) — current `IPath`
  pathfinding algorithms (inventory, guarantees, wiring); keep it current
  when adding an algorithm (procedure:
  [../briefs/ipath.md](../briefs/ipath.md)).
- [external/retro_screen_effects.md](external/retro_screen_effects.md) —
  behavioral spec of Maniac Mansion shutter and Boulder Dash
  cover/reveal + smooth-scroll effects for SDL3 reimplementation.
- [ipath-algorithm-candidates.md](ipath-algorithm-candidates.md) —
  evaluation of proposed `IPath` additions (verdicts + adoption order;
  not state-of-the-world).
- [tiledef-data-format.md](tiledef-data-format.md) —
  evaluation: hardcoded `tileDefs` table vs runtime JSON (verdict: keep
  the constexpr table; revisit triggers + adoption checklist;
  not state-of-the-world).
- [gamespec/particle-fx.md](gamespec/particle-fx.md) —
  ambient particule FX (snow/rain + leaves/ash/embers/bubbles/dust/
  fireflies/snow2/rain2), state-of-the-world: `PARTICLE_FX`
  map-state carrier, descriptor table, stateless tick-derived position
  math, HW/SW front passes; future-effect backlog in the shipped plan §2
  (archive).

## tests

rules

- run unit tests after all implementations to avoid regressions

- use `itools/gen_coverage.py` and `gen_compliance.py` to update compliance documentation and test coverage.

- tests must be wired to the github-ci workflows 

- use valgrind to validate there are no memory leaks
