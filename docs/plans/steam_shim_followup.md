# Follow-up plan: steam_shim (post-bridge)

Continues `docs/plans/archive/steam_steam.md` (implemented 2026-12; bridge +
`steam_shim_linux` / `steam_shim_mingw` build and packaging targets landed).
Build recipe and verification ladder live in `docs/briefs/steam_shim.md`.

State at handoff: Linux path fully verified including a live handshake
(`Connected to Steam as: cfrankb` from the packaged `setup/` dir). Wine gets
`result=1: Could not determine Steam client install directory` — expected with
no Windows Steam client in the prefix. All work uncommitted.

## P0 — gate the bridge on real Windows

- [ ] Run packaged `setup/` (from `packages/bin/makesetup.sh steam_shim_mingw`)
      on a Windows box with the Steam client running.
      Expect `Connected to Steam as: <name>`; any failure will print
      `result=N: <Valve text>` naming the exact handshake stage.
- [ ] Same run, exercise achievements: appid 480 (Spacewar) has backend
      achievements/stats but **Cloud Saves are not enabled** for it — cloud
      calls are expected to fail there, not a shim bug.

## P1 — commit and identity

- [x] Commit the change set (stage by concern; leave unrelated repo dirt out):
      `external/steam_shim/` (currently untracked — must be added),
      `CMakeLists.txt`, `src/steam_helper.cpp`, `src/main.cpp`,
      `bin/build.sh`, `packages/bin/makesetup.sh`, docs.
      Done 2026-12-15: landed in `7c63e4a`; every listed path verified tracked.
- [ ] When the official AppID exists: set `-DSTEAM_APP_ID=<id>` in the
      `steam_shim_*` runners (or a toolchain default) and replace
      `packages/steam/steam_appid.txt` (currently `480`). Legacy code's 1172620
      stays untouched.
- [ ] Configure Steamworks backend for the real AppID: achievement/stats
      definitions (needed before P2 is testable), rich-presence edit, and
      Cloud Saves toggle + `.utf` include/exclude rules before shipping saves.

## P2 — engine consumers (the shim exports exist; nothing calls them yet)

Only the lifecycle + identity path is wired (`steam_helper.cpp` init/shutdown).
Add thin engine-side adapters in `src/steam_helper.cpp` *when a game feature
needs them*, each mapping to existing shim exports:

- [ ] Achievements: game event → `steam_shim_unlock_achievement()`.
- [ ] Cloud saves: route an existing savegame file through
      `steam_shim_file_write/read/exists` with a local-disk fallback when
      `!steam_shim_init()` succeeded (offline / no-steam builds unchanged).
- [ ] Rich presence: per-level status string via
      `steam_shim_set_rich_presence("status", ...)`.
- [ ] Wire `steam_shim_run_callbacks()` into the main loop **when** the first
      consumer needs call-result/callback delivery (still unwired by design).

## P3 — CI coverage

- [ ] Add a `steam_shim_linux` job alongside `.github/workflows/steam-linux.yml`
      (same steamrt sniper container + private SDK checkout). Offline success
      signal: build OK + binary logs `result=2: Cannot create IPC pipe...`.
- [ ] Optional: cross-job for `steam_shim_mingw` + `objdump -p` assertion that
      `cs3-runtime.exe` imports only `steam_shim_*` and zero `steam_api64`.

## P4 — deferred surface (add only when a caller exists)

- [ ] Leaderboards (`ISteamUserStats` Find/Upload scores).
- [ ] UGC/Workshop (`ISteamUGC`), which also needs callback/call-result plumbing
      in the shim — first non-trivial (non-passthrough) shim extension.
- [ ] Remote players/friends lists, auth tickets, ownership/DLC checks
      (`ISteamApps`), networking/P2P, voice. None wrapped; extension pattern is
      cpp + header + `.def` in lockstep (see brief).

## Known non-issues / decisions parked

- Legacy `-DUSE_STEAM_SHIM=OFF` direct-link path is preserved per AGENTS.md
  compatibility rule even though its `steam_mingw` variant is broken (vendored
  SDK ships no `steam_api64.def`). Retire-or-repoint it only with maintainer
  sign-off.
- Steam-on-Wine for deeper prefix testing: unsupported/flaky, deliberately
  skipped.
- Emscripten/wasm: shim not applicable; `STEAM_BUILD` stays off there.
