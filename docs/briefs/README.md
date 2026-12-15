# Briefs

Short how-to procedure notes for recurring tasks in this codebase.
Consult this directory's entries before re-deriving a process.

- [ipath.md](ipath.md) — adding a new `IPath` pathfinding algorithm.
- [boss-hitboxes.md](boss-hitboxes.md) — how boss hitboxes, the de-facto
  walkbox and boss collision work (current state + pending addendum).
- [valstore-settings.md](valstore-settings.md) — recording a scattered
  engine constant in `data/valstore.json`.
- [automators.md](automators.md) — automator chains: forward/reverse
  `next`/`back` stepping, trigger model, and the `automator_t`
  serialized-field version-bump ritual.
- [sdl-smoke-tests.md](sdl-smoke-tests.md) — headless SDL testing via dummy
  drivers: the t_sdl_smoke pattern, skip guards, and the traps (icon-key
  directory read, workspace slash drop, GAMEPAD_REMOVED nullptr).
- [gcov-per-function.md](gcov-per-function.md) — per-function coverage from
  gcc 16 gcov: why `-f` text is unusable, the `-j` JSON pattern, prefix-only
  noise filtering, vendored `/src/` path pollution.

More briefs to be added as recurring tasks show up.

Agents should ALWAYS update this README.md file when adding new briefs.