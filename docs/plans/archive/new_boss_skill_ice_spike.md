# new boss skill: ice spike

Status: **Implemented** (2026-12-13).

create a new boss skill: `ice_spike`
 - reuse freeze trap mechanic — `bossSkillDef_t::freeze_on_hit` calls the
  shared `CGame::freezePlayer()` on a landing hit (the `ATTR_FREEZE_TRAP`
  path now calls the same helper); applied only when a hitbox registers, so a
  dodged strike never freezes. `damage = 0`: the strike never hurts
- reuse ice spike fx and sound — `effectId = FX_ICE_SPIKES`,
  `SOUND_FREEZE_SHATTER` rides `freezePlayer()`
- telegraph with red marker — `telegraphTtl = 18`; with no damage to derive
  the severity from, the row declares `.telegraphColor = TELEGRAPH_RED`
- skill sits in the same tiers as `lightning` and `meteor` — third `SKILL_FX`
  row of `g_skillDefs`, hitboxes in `data/fx/ICE_SPIKE.json` (boxes on the
  last 3 frames of the 6-frame run: 3/4 s telegraph + 3/4 s lead-in)

add skill example to `Beholder` wirth rate of 4 — `skill ICE_SPIKE rate=4`
(shipped `data/bosses/bosses.ini` + the in-repo `setup/data` copy)

Verified: `test_fx_skill_hit` extended (freeze-on-hit, damage-free connect,
never-freeze-on-miss) and `testBossSkillCast` (derived vs declared tell
color); full `ctest` suite green (135/135).
