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
#include "color.h" // RGB() for the particule fx shade helper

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
    ParticuleFx_Snow, // 1
    ParticuleFx_Rain, // 2
    // backlog shipped 2026-12-27 (plan §2 sketches) -- append-only past here
    ParticuleFx_Leaves,    // 3
    ParticuleFx_Ash,       // 4
    ParticuleFx_Embers,    // 5 -- rising
    ParticuleFx_Bubbles,   // 6 -- rising
    ParticuleFx_Dust,      // 7
    ParticuleFx_Fireflies, // 8 -- the blink case (blinkPeriod)
    ParticuleFx_Snow2,     // 9 -- mix row: half snow, half ash
    ParticuleFx_Rain2      // 10 -- drizzle: gentler rain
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
    // Per-particle jitter knobs, appended last: pre-jitter 10-value
    // initializers zero-fill -> the uniform pre-jitter look, exactly.
    // All seed-derived from i (stateless, time-invariant per particle).
    uint8_t vyJit;           // fall-speed jitter amplitude, px/tick (0 = uniform speed)
    uint8_t hJit;            // streak-length jitter amplitude, px (0 = fixed h)
    uint8_t shadeJit;        // darkening amplitude, 0..255 (0 = full brightness)
    uint8_t blinkPeriod = 0; // blink cycle in ticks (0 = never blinks)
    // Mix (appended last, NSDMI nullptr): odd-index particles draw with
    // these params instead (particuleFxRow) -- exact 50/50 at even count.
    const ParticuleFxDef *mix = nullptr;
};

const ParticuleFxDef *getParticuleFxDef(ParticuleFx fx);

// Stateless position: particle i at tick t in a viewW x viewH viewport
// (screen space). Pure function of (i, t, view) -- no PRNG, no seed table,
// no state to clear on level change; the modulo wrap is the respawn edge.
// Sway is an integer triangle wave in [-swayAmp, +swayAmp], phase-offset
// per particle so flakes do not sway in sync. viewW/viewH must be > 0.
// Jitter outputs (seed-derived, time-invariant per particle): effective
// streak height h (clamped to 1..255) and darkening dim in 0..shadeJit.
// Zero jitter fields reproduce the uniform pre-jitter look exactly.
// Blink (blinkPeriod > 0): drawn iff the per-particle phase sits in the on
// half of its cycle; the off half degenerates h to 0 -- a zero-area rect
// draws nothing in either backend, so the pass stays renderer-generic.
inline void particuleFxPos(const ParticuleFxDef &def, const uint32_t i,
                           const uint64_t t, const int viewW, const int viewH,
                           int &x, int &y, uint8_t &h, uint8_t &dim)
{
    const uint64_t seed = (uint64_t)i * 0x9E3779B9u + 0x1234567u;
    // second mix: jitter channels from disjoint high bit ranges
    const uint64_t jit = (seed + 0x165667b1u) * 0x9E3779B97F4A7C15ull;
    int64_t vy = def.vy;
    if (def.vyJit)
        vy +=
            (int)((jit >> 13) % (uint64_t)(2 * def.vyJit + 1)) - (int)def.vyJit;
    int ph = def.h;
    if (def.hJit)
        ph +=
            (int)((jit >> 29) % (uint64_t)(2 * def.hJit + 1)) - (int)def.hJit;
    if (ph < 1)
        ph = 1;
    else if (ph > 255)
        ph = 255;
    h = (uint8_t)ph;
    dim = def.shadeJit
              ? (uint8_t)((jit >> 45) % (uint64_t)(def.shadeJit + 1))
              : 0;
    if (def.blinkPeriod)
    {
        const uint64_t bph = (t + (uint64_t)i * 37u) % def.blinkPeriod;
        if (bph >= (uint64_t)((def.blinkPeriod + 1) / 2))
            h = 0;
    }
    int64_t px = (int64_t)(seed % (uint32_t)viewW) + (int64_t)t * def.vx;
    int64_t py = (int64_t)((seed >> 13) % (uint32_t)viewH) + (int64_t)t * vy;
    if (def.swayAmp && def.swayPeriod)
    {
        const int64_t half = def.swayPeriod;
        const int64_t phs = (int64_t)((t + i * 31u) % (uint64_t)(half * 2));
        const int64_t tri = phs < half ? phs : half * 2 - phs; // [0, half]
        px += tri * 2 * (int64_t)def.swayAmp / half - (int64_t)def.swayAmp;
    }
    x = (int)(((px % viewW) + viewW) % viewW);
    y = (int)(((py % viewH) + viewH) % viewH);
}

// Per-particle shade: scale RGB by (256 - dim) / 256; dim = 0 is exact,
// dim = 255 is black. Renderers feed the result to Color / SDL_Color.
inline constexpr uint32_t particuleFxShade(const ParticuleFxDef &def,
                                           const uint8_t dim)
{
    const uint16_t f = 256 - dim;
    return RGB((uint8_t)((def.r * f) >> 8), (uint8_t)((def.g * f) >> 8),
               (uint8_t)((def.b * f) >> 8));
}

// Mix row selection: even-index particles draw with def's own params, odd
// with *def->mix -- the shared seed stream (i differs) keeps the two halves
// at distinct positions. Non-mix rows (mix == nullptr) always return def.
inline const ParticuleFxDef &particuleFxRow(const ParticuleFxDef &def,
                                            const uint16_t i)
{
    return (def.mix && (i & 1)) ? *def.mix : def;
}