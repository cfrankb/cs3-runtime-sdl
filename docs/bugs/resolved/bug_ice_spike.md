# ice spike skill shows wrong message

when being by ice_spike skill from boss, text being displayed says "FREEZE TRAP". this is not a freeze trap.

correct behavior: show no message. trigger no event

## Resolution (2026-12-14)

Fixed: `CGame::freezePlayer()` (`src/game.cpp`) no longer queues
`EVENT_FREEZE`; the banner moved to the `ATTR_FREEZE_TRAP` branch of
`manageTrigger()`, so only real freeze traps claim it. The ICE_SPIKE
landing hit now freezes silently (timer + shatter sound only).
Pinned by `tests/unit/t_fx.cpp::test_fx_skill_hit` (skill strike triggers
no FREEZE TRAP event; frozen player is not re-frozen every frame).



