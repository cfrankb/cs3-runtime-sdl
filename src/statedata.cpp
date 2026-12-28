/*
    cs3-runtime-sdl
    Copyright (C) 2025 Francois Blanchette

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/
#include "statedata.h"
#include <list>

#define DEF(x) {#x, x}

const std::list<KeyOption> g_keyOptions = {
    DEF(TIMEOUT),
    DEF(POS_ORIGIN),
    DEF(POS_EXIT),
    DEF(MAP_GOAL),
    DEF(PAR_TIME),
    DEF(AUTHOR),
    DEF(YEAR),
    DEF(MSG0),
    DEF(MSG1),
    DEF(MSG2),
    DEF(MSG3),
    DEF(MSG4),
    DEF(MSG5),
    DEF(MSG6),
    DEF(MSG7),
    DEF(MSG8),
    DEF(MSG9),
    DEF(MSGA),
    DEF(MSGB),
    DEF(MSGC),
    DEF(MSGD),
    DEF(MSGE),
    DEF(MSGF),
    {"USERDEF1", STATE_USERDEF1},
    {"USERDEF2", STATE_USERDEF2},
    {"USERDEF3", STATE_USERDEF3},
    {"USERDEF4", STATE_USERDEF4},
    DEF(ALIAS),
    {"UUID", STATE_UUID},
    DEF(NOTES),
    DEF(MUSIC),
    DEF(NEXT_LEVEL_UUID),
    DEF(CHUTE_LEVEL_UUID),
    DEF(PARTICLE_FX),
    DEF(PRIVATE),
};

const std::list<KeyOption> &getKeyOptions()
{
    return g_keyOptions;
}

// Generic ambient particule fx rows (particle-fx-plan.md): tuning knobs --
// calibrate on a real map, not on paper. Jitter is seed-derived per flake/
// drop: rain = fast thin streaks with a wide spread; snow = slow puffy
// flakes, gentler speed/length/shade variation (base vy keeps every flake
// falling -- a zero-speed flake would hover and sway forever).
static const ParticuleFxDef g_snowDef = {96, 0, 2, 2, 2, 6, 96, 0xff, 0xff, 0xff, 1, 1, 48};
static const ParticuleFxDef g_rainDef = {128, 1, 5, 1, 3, 0, 0, 0xb0, 0xc4, 0xde, 2, 1, 64};
// Backlog rows (plan §2 sketches, shipped 2026-12-27). Falling rows keep
// base vy - vyJit >= 1 so no flake hovers (a zero-speed falling particle
// sways in place forever); embers/bubbles rise (negative vy); dust lets
// vyJit exceed vy for per-seed mixed-sign drift; fireflies hover on
// purpose -- blink (blinkPeriod > 0, off half degenerates h to 0) plus
// gentle sway is the whole effect.
static const ParticuleFxDef g_leavesDef = {32, 0, 2, 2, 2, 10, 120, 0x80, 0x90, 0x30, 1, 1, 32};
static const ParticuleFxDef g_ashDef = {48, 0, 2, 1, 1, 0, 0, 0x9a, 0x9a, 0x9a, 1, 0, 16};
static const ParticuleFxDef g_embersDef = {32, 0, -2, 1, 1, 2, 48, 0xff, 0x5a, 0x1e, 1, 0, 96};
static const ParticuleFxDef g_bubblesDef = {24, 0, -2, 1, 1, 4, 72, 0x90, 0xe0, 0xff, 1, 0, 32};
static const ParticuleFxDef g_dustDef = {32, 1, 1, 1, 1, 0, 0, 0x8a, 0x8a, 0x8a, 2, 0, 64};
static const ParticuleFxDef g_firefliesDef = {16, 1, 0, 1, 1, 3, 100, 0xcc, 0xff, 0x33, 1, 0, 0, 90};
// Snow2 (user request 2026-12-27): mix row -- snow params on even indices,
// ash on odd (particuleFxRow); even count => exact 50/50 while falling.
static const ParticuleFxDef g_snow2Def = {96, 0, 2, 2, 2, 6, 96, 0xff, 0xff, 0xff, 1, 1, 48, 0, &g_ashDef};
// Rain2 (user request 2026-12-27): drizzle -- half rain's density, slower
// fall, shorter uniform streaks, no slant, gentler shade ramp; keeps the
// per-drop speed jitter (1..3 px/tick, never hovering).
static const ParticuleFxDef g_rain2Def = {64, 0, 2, 1, 2, 0, 0, 0xb0, 0xc4, 0xde, 1, 0, 32};

const ParticuleFxDef *getParticuleFxDef(ParticuleFx fx)
{
    switch (fx)
    {
    case ParticuleFx_Snow:
        return &g_snowDef;
    case ParticuleFx_Rain:
        return &g_rainDef;
    case ParticuleFx_Leaves:
        return &g_leavesDef;
    case ParticuleFx_Ash:
        return &g_ashDef;
    case ParticuleFx_Embers:
        return &g_embersDef;
    case ParticuleFx_Bubbles:
        return &g_bubblesDef;
    case ParticuleFx_Dust:
        return &g_dustDef;
    case ParticuleFx_Fireflies:
        return &g_firefliesDef;
    case ParticuleFx_Snow2:
        return &g_snow2Def;
    case ParticuleFx_Rain2:
        return &g_rain2Def;
    case ParticuleFx_None:
    default:
        return nullptr;
    }
}
