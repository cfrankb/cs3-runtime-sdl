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
#pragma once
#include <cstdint>
#include <list>
#include <string>

enum StateValue : uint16_t
{
    TIMEOUT = 0x01,
    POS_ORIGIN = 0x02,
    POS_EXIT = 0x03,
    MAP_GOAL = 0x04,
    PAR_TIME = 0x05,
    YEAR = 0x06,
    PARTICLE_FX = 0x7e,
    PRIVATE = 0x7f,
    STATE_USERDEF1 = 0x80, // 'USERDEF1/2' are winuser.h macros
    STATE_USERDEF2,
    STATE_USERDEF3,
    STATE_USERDEF4,
    ALIAS,
    STATE_UUID, // 'UUID' would clash with the Windows rpcdce.h typedef
    NOTES,
    MUSIC,
    NEXT_LEVEL_UUID,
    CHUTE_LEVEL_UUID,
    AUTHOR = 0xc0,
    MSG0 = 0xf0,
    MSG1,
    MSG2,
    MSG3,
    MSG4,
    MSG5,
    MSG6,
    MSG7,
    MSG8,
    MSG9,
    MSGA,
    MSGB,
    MSGC,
    MSGD,
    MSGE,
    MSGF
};

enum StateType
{
    TYPE_X,
    TYPE_U,
    TYPE_S,
};

struct KeyOption
{
    std::string display;
    uint16_t value;
};

const std::list<KeyOption> &getKeyOptions();

enum ParticuleFx
{
    ParticuleFx_None, // particule fx off (default)
    ParticuleFx_Snow,
    ParticuleFx_Rain,
};

// Generic ambient particule fx (docs/plans/archive/particle-fx-plan.md):
// one descriptor row per effect; the renderer pass is generic over rows.
// Enum values are quasi-serialized (authored map content in the PARTICLE_FX
// state): append new effects past the last value, never renumber.
struct ParticuleFxDef
{
    uint16_t count;     // particles on screen
    int16_t vx, vy;     // px per tick; +vy falls, -vy rises
    uint8_t w, h;       // particle size in px (1x1 dot .. 1x3 streak)
    uint8_t swayAmp;    // horizontal sway amplitude, px (0 = none)
    uint8_t swayPeriod; // sway period in ticks (0 = none)
    uint8_t r, g, b;    // color (renderers map to Color / SDL_Color)
};

const ParticuleFxDef *getParticuleFxDef(ParticuleFx fx);

// Stateless position: particle i at tick t in a viewW x viewH viewport
// (screen space). Pure function of (i, t, view) -- no PRNG, no seed table,
// no state to clear on level change; the modulo wrap is the respawn edge.
// Sway is an integer triangle wave in [-swayAmp, +swayAmp], phase-offset
// per particle so flakes do not sway in sync. viewW/viewH must be > 0.
inline void particuleFxPos(const ParticuleFxDef &def, const uint32_t i,
                           const uint64_t t, const int viewW, const int viewH,
                           int &x, int &y)
{
    const uint64_t seed = (uint64_t)i * 0x9E3779B9u + 0x1234567u;
    int64_t px = (int64_t)(seed % (uint32_t)viewW) + (int64_t)t * def.vx;
    int64_t py = (int64_t)((seed >> 13) % (uint32_t)viewH) + (int64_t)t * def.vy;
    if (def.swayAmp && def.swayPeriod)
    {
        const int64_t half = def.swayPeriod;
        const int64_t ph = (int64_t)((t + i * 31u) % (uint64_t)(half * 2));
        const int64_t tri = ph < half ? ph : half * 2 - ph; // [0, half]
        px += tri * 2 * (int64_t)def.swayAmp / half - (int64_t)def.swayAmp;
    }
    x = (int)(((px % viewW) + viewW) % viewW);
    y = (int)(((py % viewH) + viewH) % viewH);
}