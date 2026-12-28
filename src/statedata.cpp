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
// calibrate on a real map, not on paper.
static const ParticuleFxDef g_snowDef = {96, 0, 1, 2, 2, 6, 96, 0xff, 0xff, 0xff};
static const ParticuleFxDef g_rainDef = {128, 1, 5, 1, 3, 0, 0, 0xb0, 0xc4, 0xde};

const ParticuleFxDef *getParticuleFxDef(ParticuleFx fx)
{
    switch (fx)
    {
    case ParticuleFx_Snow:
        return &g_snowDef;
    case ParticuleFx_Rain:
        return &g_rainDef;
    case ParticuleFx_None:
    default:
        return nullptr;
    }
}
