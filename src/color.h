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

using pixel_t = uint32_t;

#ifndef RGB
inline constexpr pixel_t RGB(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) noexcept
{
    return (uint32_t(a) << 24) | (uint32_t(b) << 16) | (uint32_t(g) << 8) | uint32_t(r);
}
#endif

// @enum
enum Color : uint32_t
{
    CLEAR = 0,
    ALPHA = 0xff000000,
    WHITE = RGB(0xff, 0xff, 0xff),          // #ffffff
    YELLOW = RGB(0xff, 0xff, 0x00),         // #ffff00
    PURPLE = RGB(0xff, 0x00, 0xff),         // #ff00ff
    DARKPURPLE = RGB(0x4a, 0x45, 0x98),     // #4a4598
    BLACK = RGB(0x00, 0x00, 0x00),          // #000000
    GREEN = RGB(0x00, 0xff, 0x00),          // #00ff00
    DARKGREEN = RGB(0x00, 0x80, 0x00),      // #008000
    LIME = RGB(0xbf, 0xff, 0x00),           // #bfff00
    BLUE = RGB(0x00, 0x00, 0xff),           // #0000ff
    MIDBLUE = RGB(0x00, 0x00, 0x80),        // #000080
    LIGHTBLUE = RGB(0x55, 0x55, 0xFF),      // #5555FF
    BRIGHTBLUE = RGB(0x88, 0x88, 0xFF),     // #8888FF
    BRIGHTBLUE2 = RGB(0x70, 0x70, 0xFF),    // #7070FF
    CYAN = RGB(0x00, 0xff, 0xff),           // #00ffff
    RED = RGB(0xff, 0x00, 0x00),            // #ff0000
    DARKRED = RGB(0x80, 0x00, 0x00),        // #800000
    DARKBLUE = RGB(0x00, 0x00, 0x44),       // #000044
    DARKGRAY = RGB(0x44, 0x44, 0x44),       // #444444
    GRAY = RGB(0x88, 0x88, 0x88),           // #808080
    LIGHTGRAY = RGB(0xa9, 0xa9, 0xa9),      // #a9a9a9
    LIGHTSLATEGRAY = RGB(0x77, 0x88, 0x99), // #778899
    ORANGE = RGB(0xf5, 0x9b, 0x14),         // #f59b14
    DARKORANGE = RGB(0xff, 0x8c, 0x00),     // #ff8c00
    CORAL = RGB(0xff, 0x7f, 0x50),          // #ff7f50
    PINK = RGB(0xff, 0xc0, 0xcb),           // #ffc0cb
    HOTPINK = RGB(0xff, 0x69, 0xb4),        // #ff69b4
    DEEPPINK = RGB(0xff, 0x14, 0x93),       // #ff1493
    OLIVE = RGB(0x80, 0x80, 0x00),          // #808000
    MEDIUMSEAGREEN = RGB(0x3C, 0xB3, 0x71), // #3CB371
    SEAGREEN = RGB(0x2E, 0x8B, 0x57),       // #2E8B57
    BLUEVIOLET = RGB(0x8A, 0x2B, 0xE2),     // #8A2BE2
    DEEPSKYBLUE = RGB(0x00, 0xBF, 0xFF),    // #00BFFF
    LAVENDER = RGB(0xE6, 0xE6, 0xFA),       // #E6E6FA
    DARKSLATEGREY = RGB(0x2F, 0x4F, 0x4F),  // #2F4F4F
    BROWN = RGB(150, 75, 0),                // rgb(150, 75, 0)
    RED_BROWN = RGB(165, 42, 42),           // rgb(165, 42, 42)
    PALE_BROWN = RGB(152, 117, 84),         // rgb(152, 117, 84)
    DARK_BROWN = RGB(101, 67, 33),          // rgb(101, 67, 33)
    DARK_BROWN2 = RGB(86, 43, 0),           // rgb(86, 43, 0)
};

// Dual-color fonts (valstore ID_TITLE_FONT_DUALCOLOR / ID_ALL_FONT_DUALCOLOR):
// a glyph splits along a curvy per-column boundary -- the bottom half keeps
// the designated color, the top half is lightened toward white. One source of
// truth for every consumer (BitmapFont8x8 column slices on HW, the pixel
// oracle in t_sdl_smoke); change here, they all follow.
// The mix ratio scales with saturation: fully saturated hues (menu yellow,
// lime, red) keep the historical 1/2 tint; desaturated colors (the gray
// family) get a stronger 5/8 step -- a 1/4 step on gray was invisible
// against black (the Hall of Heroes list read as flat), and the top half
// still keeps the same hue because lightening toward white never shifts
// gray. White stays white: no headroom to lighten.
inline constexpr pixel_t dualColorTop(pixel_t c) noexcept
{
    const uint32_t r = (c >> 16) & 0xffu;
    const uint32_t g = (c >> 8) & 0xffu;
    const uint32_t b = c & 0xffu;
    const uint32_t mx = r > g ? (r > b ? r : b) : (g > b ? g : b);
    const uint32_t mn = r < g ? (r < b ? r : b) : (g < b ? g : b);
    if (mx == 0)
        return c; // pure black has no headroom to lighten
    // ratio = 5/8 - 1/8 * (mx - mn) / mx = (4*mx + mn) / (8*mx), in integers
    const uint32_t num = 4 * mx + mn;
    const auto lighten = [&](uint32_t v) noexcept { return v + ((255u - v) * num) / (8u * mx); };
    return (c & ALPHA) | (lighten(r) << 16) | (lighten(g) << 8) | lighten(b);
}

// Glyph column -> first bottom-half row (rows above the cut take
// dualColorTop). One gentle S-wave per 8-px glyph, identical for every
// glyph so the curve reads along the line; both halves always keep >= 2
// rows.
inline constexpr int DUAL_COLOR_CUT[8] = {3, 2, 2, 3, 5, 6, 6, 5};
