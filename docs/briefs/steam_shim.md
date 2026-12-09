# Brief: Steamworks C-ABI Shim — build-from-scratch recipe

Distilled from the `external/steam_shim/` implementation (see
`docs/plans/archive/steam_steam.md`, follow-ups in `docs/plans/steam_shim_followup.md`).
Target: a game engine that must support a **Linux native** build and a **Linux-hosted
MinGW `g++` Windows cross-compile**, without Valve's headers ever being compiled by
MinGW GCC.

## Why this exists (the two blockers)

1. `steam_api.h` and friends are MSVC-centric; compiling them with MinGW `g++` (or
   linking the engine directly against `steam_api64.dll` via a dlltool import lib)
   produced binaries that died in the `SteamAPI_Init` handshake (historical failure,
   2025). `SteamAPI_Init()`/`SteamAPI_InitEx()` are **header-inline C++** that perform
   interface-version negotiation and drive the `steamclient` handshake — that code must
   be compiled by a compiler Valve's headers like (MSVC or clang), not by MinGW GCC.
2. Fix: one shared library (`steam_shim.dll` / `libsteam_shim.so`) includes
   `steam/steam_api.h`; the engine includes only `steam_shim.h` (pure C: `stdint.h`,
   `stdbool.h`). The C boundary is ABI-neutral, so the shim may be built with any
   toolchain that can eat the headers.

## Files (all hand-written, checked into `external/steam_shim/`)

| File | Role |
|---|---|
| `steam_shim.h` | `extern "C"` API, plain C types. `SHIM_API` = `__declspec(dllexport/dllimport)` on Windows, `__attribute__((visibility("default")))` elsewhere. |
| `steam_shim.cpp` | `#define STEAM_SHIM_EXPORTS` **before** including its own header, then `#include "steam/steam_api.h"`. Only file allowed to include Valve headers. |
| `steam_shim.def` | Hand-written export list for the MinGW import lib. No `gendef` needed — the names are known, unmangled, `extern "C"`. |

Current surface: lifecycle (`restart_if_necessary`, `init`, `get_last_error`,
`run_callbacks`, `shutdown`), identity (`steam_id`, `persona_name`), rich presence,
achievements/stats (`ISteamUserStats`), cloud files (`ISteamRemoteStorage`).

Implementation rules that matter:

- Every call guards `g_steam_initialized && Interface()` and returns a neutral value.
- Init uses the inline `SteamAPI_InitEx(&errMsg)` (not `SteamAPI_Init()`) and copies the
  `SteamErrMsg` into a static buffer surfaced via `steam_shim_get_last_error()`. Valve's
  handshake failure text is the single most useful diagnostic there is.
- SDK v013 (`STEAMUSERSTATS_INTERFACE_VERSION013`): `RequestCurrentStats()` is gone —
  own-user stats/achievements load automatically at init; `RequestUserStats(CSteamID)`
  is only for *other* users and is async.
- Pointers returned into Steam-owned strings (`GetPersonaName`,
  `GetAchievementDisplayAttribute`, `GetFileNameAndSize`) are only valid while Steam is
  initialized — document that in the header.

## Linux native build

```sh
g++ -std=c++17 -shared -fPIC -I <sdk>/public -o libsteam_shim.so steam_shim.cpp \
    -Wl,-rpath,'$ORIGIN' -L <sdk>/redistributable_bin/linux64 -lsteam_api
```
Link the engine `-lsteam_shim` with `-Wl,-rpath,$ORIGIN`; ship `libsteam_api.so` and
`steam_appid.txt` next to the binary.

## Windows cross-build (from Linux, no MSVC install)

`zig c++ -target x86_64-windows-msvc` **cannot work** (zig provides no MSVC CRT/libc for
msvc targets). Use the **gnu** target instead — zig bundles clang + mingw-w64 CRT/libc++,
clang compiles Valve's headers fine, and its lld links the MSVC-format
`steam_api64.lib`:

```sh
zig c++ -std=c++17 -shared -target x86_64-windows-gnu \
    -I <sdk>/public -o steam_shim.dll steam_shim.cpp \
    <sdk>/redistributable_bin/win64/steam_api64.lib
```

The shim's GNU-CRT flavor is irrelevant to consumers because the exported boundary is
pure C (`bool`/`uint64_t`/`int32_t`/`const char*`; x86-64 calling convention is shared).

Import lib for the MinGW-compiled engine (no `gendef`):

```sh
x86_64-w64-mingw32-dlltool -d steam_shim.def -l libsteam_shim.a -D steam_shim.dll
```

Ship alongside the `.exe`: `steam_shim.dll`, `steam_api64.dll`, `libwinpthread-1.dll`
(ordinary mingw runtime dep, `packages/bin/makesetup.sh` already copies it),
`steam_appid.txt`.

## CMake wiring gotchas (top-level `CMakeLists.txt`, `USE_STEAM_SHIM` branch)

- `add_custom_command(OUTPUT ...)` for the `.dll` and `.a` is **not enough** — the
  Makefile generator needs an owning target:
  `add_custom_target(gen ... DEPENDS <importlib>)` + `add_dependencies(<exe> gen)`,
  else: `No rule to make target 'libsteam_shim.a'`.
- MinGW path is custom commands (zig invoked explicitly); Linux / clang-msvc paths use
  a normal `add_library(steam_shim SHARED ...)`.
- POST-build copy shim + redist + `steam_appid.txt` into `$<TARGET_FILE_DIR:...>`.
- Keep the AppID as a cache var (`STEAM_APP_ID`, default `480`) — no official AppID yet.
- Preserve the legacy direct-link path under `-DUSE_STEAM_SHIM=OFF` (AGENTS.md
  compatibility rule).

## Verification ladder (run in this order)

1. `grep -rn "steam_api" src/` — the only hit must be the legacy `#else` branch of
   `src/steam_helper.cpp`.
2. `objdump -p cs3-runtime.exe | grep steam_shim` — exe imports only `steam_shim_*`
   C symbols, **zero** `steam_api64` imports.
3. Offline launch: engine logs Valve's own stage error (`result=1: Could not determine
   Steam client install directory`, `result=2: Cannot create IPC pipe...`). Errors this
   specific prove the shim is executing real handshake code.
4. Wine (no Windows box needed): `wine ./cs3-runtime.exe` must load `steam_shim.dll`
   without `c0000139` entry-point errors and reach the same log lines. Needs
   `libwinpthread-1.dll` next to the exe.
5. Live: Steam client running + `steam_appid.txt` next to the **binary** (not just the
   cwd — SteamAPI looks beside the executable). Expect
   `Connected to Steam as: <name>` and exercise achievements/cloud/rich-presence
   exports. Note appid 480 (Spacewar) is Valve's SDK test app; Cloud Saves require the
   app's backend to have them enabled.

## Extending the shim

Three synchronized edits, nothing else: add the wrapper in `steam_shim.cpp` (follow the
guard pattern), declare it in `steam_shim.h`, list the name in `steam_shim.def`.
Deliberately *not* wrapped yet: leaderboards, UGC/Workshop, networking/P2P, voice,
auth tickets — add when a caller exists.
