# Draw-rate policy (desktop 24fps / web 12→24fps)

How `src/main.cpp` splits the 24Hz logic tick from the viewport draw
rate. Policy set by the maintainer 2026-12-23.

- **Logic**: both platforms run `loop_handler` at 24Hz behind a 41ms
  gate (`TICK_RATE_24HZ`, hoisted to file scope). Desktop: `while` loop
  + `SDL_Delay(1)`. Web: `emscripten_throttled_entry` on rAF, same gate.
- **Desktop paints every tick** → 24fps display. If the hardware cannot
  keep up, the gate degrades naturally (tick work overruns 41ms → ticks
  run slower). No governor needed there.
- **Web targets 12fps paint** (`g_paintToggle` paints every other tick).
  A small governor in `loop_handler` upgrades to 24fps paint
  (`g_webFastDraw`) after 24 consecutive paint ticks finish within
  `WEB_HEADROOM_MS` (30ms), and drops back after 24 consecutive ticks
  blow the 41ms budget. Work is measured per tick with `SDL_GetTicks`,
  so rAF slot quantization (50ms @60Hz, ~42ms @120Hz) cannot fool it.
- **Calibration knobs** (marked `ponytail:` in the code):
  `WEB_HEADROOM_MS` and the two 24-tick runs. Retune on real devices if
  the paint rate oscillates.
- **Verification**: `cmake --build build` + `ctest --test-dir build`
  (desktop), and `cmake --build build/ems` for the wasm path — the only
  way the `__EMSCRIPTEN__` branches get compiled (emcc lives in
  `/usr/lib/emscripten`). Governor behavior on real devices is not
  covered by CI.

History: the 12Hz web paint toggle came in with 3aed2f7
("reimplemented the emscripten drawing loop correctly"); desktop also
painted at 12Hz until the 2026-12-23 policy change.