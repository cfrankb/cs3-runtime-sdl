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
#include <SDL3/SDL.h>
#include <cstdint>
#include <vector>
#include <fstream>
#include <iostream>
#include <filesystem>
#include "chars.h"
#include "color.h"

class BitmapFont8x8
{
public:
    BitmapFont8x8() = default;
    ~BitmapFont8x8() { destroy(); }

    // Load raw font file: up to CHARS × FONT_SIZE bytes (128 glyphs × 8
    // bytes, 8x8 bits). Missing or oversized files degrade to false — the
    // engine logs and keeps going with a blank atlas (finding 3, fixed).
    bool loadRawFont(const char *filename)
    {
        std::error_code ec;
        const auto size = std::filesystem::file_size(filename, ec);
        if (ec)
        {
            std::cerr << "Could not stat font: " << filename << " (" << ec.message() << ")\n";
            return false;
        }
        if (size > sizeof(m_rawData))
        {
            std::cerr << "Font file too large: " << filename << " (" << size << " bytes)\n";
            return false;
        }
        std::ifstream f(filename, std::ios::binary);
        if (!f)
        {
            std::cerr << "Could not open font: " << filename << "\n";
            return false;
        }
        // f.read(reinterpret_cast<char *>(raw), sizeof(raw));
        f.read(reinterpret_cast<char *>(m_rawData), static_cast<std::streamsize>(size));
        return f.good();
    }

    // Build 128x128 atlas texture
    bool buildAtlas(SDL_Renderer *renderer)
    {
        destroy();
        if (!renderer)
            return false;

        const int W = COLS * FONT_SIZE;
        const int H = ROWS * FONT_SIZE;

        // RGBA8888 pixels
        std::vector<uint32_t> pixels(W * H, 0);

        // Fill atlas: 16x16 grid of 8x8 glyphs
        for (int ch = 0; ch < CHARS; ++ch)
        {
            int gx = (ch % COLS) * FONT_SIZE;
            int gy = (ch / COLS) * FONT_SIZE;
            for (int row = 0; row < FONT_SIZE; ++row)
            {
                uint8_t bits = m_rawData[ch][row];
                for (int col = 0; col < FONT_SIZE; ++col)
                {
                    bool on = bits & (1 << col);
                    if (on)
                    {
                        int px = gx + col;
                        int py = gy + row;
                        uint32_t rgba = 0xFFFFFFFF; // white pixel
                        pixels[py * W + px] = rgba;
                    }
                }
            }
        }

        // Create texture
        SDL_PropertiesID props = SDL_CreateProperties();
        SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_WIDTH_NUMBER, W);
        SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_HEIGHT_NUMBER, H);
        SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_FORMAT_NUMBER, SDL_PIXELFORMAT_RGBA8888);

        m_texture = SDL_CreateTextureWithProperties(renderer, props);
        SDL_DestroyProperties(props);

        if (!m_texture)
        {
            std::cerr << "Texture creation failed: " << SDL_GetError() << "\n";
            return false;
        }

        SDL_SetTextureScaleMode(m_texture, SDL_SCALEMODE_NEAREST);

        SDL_SetTextureBlendMode(m_texture, SDL_BLENDMODE_BLEND);
        if (!SDL_UpdateTexture(m_texture, nullptr, pixels.data(), W * 4))
        {
            std::cerr << "SDL_UpdateTexture failed: " << SDL_GetError() << "\n";
            destroy();
            return false;
        }

        return true;
    }

    void destroy()
    {
        if (m_texture)
        {
            SDL_DestroyTexture(m_texture);
            m_texture = nullptr;
        }
    }

    // Atlas slot for one text byte: bytes at or above CHARS_CUSTOM are raw
    // glyph codes (chars.h), everything else is ASCII offset from ' ', and
    // control bytes render as space like the software decoder (audit
    // 111-116). Both backends must map the same byte to the same slot: the
    // HW path used to subtract ' ' from every byte, so CHARS_CARET decoded
    // one glyph early and the keyboard caret drew as CHARS_BUTTERFLY.
    static int glyphSlot(unsigned char c)
    {
        if (c < ' ')
            return 0;
        return c >= CHARS_CUSTOM ? c - CHARS_CUSTOM + CHARS_CUSTOM_BASE : c - ' ';
    }

    // Draw a single glyph at (x,y). italic = slant each glyph row right by
    // row/2 pixels: one RenderTexture per row, because shearing the atlas
    // itself would bleed glyphs into their neighbours' cells.
    void drawChar(SDL_Renderer *r, unsigned char c, float x, float y, float scaleH = 1.0f, float scaleV = 1.0f, const SDL_Color *bgColor = nullptr, bool italic = false)
    {
        if (!m_texture)
            return;

        if (bgColor)
            fillGlyphBg(r, bgColor, x, y, scaleH, scaleV);

        int sx = (c % COLS) * FONT_SIZE;
        int sy = (c / COLS) * FONT_SIZE;

        if (italic)
        {
            for (int row = 0; row < FONT_SIZE; ++row)
            {
                SDL_FRect rowSrc{(float)sx, (float)(sy + row), FONT_SIZE, 1};
                SDL_FRect rowDst{x + (row / 2) * scaleH, y + row * scaleV, static_cast<float>(FONT_SIZE) * scaleH, scaleV};
                SDL_RenderTexture(r, m_texture, &rowSrc, &rowDst);
            }
            return;
        }

        SDL_FRect src{(float)sx, (float)sy, FONT_SIZE, FONT_SIZE};
        SDL_FRect dst{x, y, static_cast<float>(FONT_SIZE) * scaleH, static_cast<float>(FONT_SIZE) * scaleV};

        SDL_RenderTexture(r, m_texture, &src, &dst);
    }

    // Dual-color glyph (valstore ID_TITLE_FONT_DUALCOLOR /
    // ID_ALL_FONT_DUALCOLOR): column slices above/below the curvy
    // DUAL_COLOR_CUT boundary -- the top slice is tinted `top`, the bottom
    // slice keeps `bottom`. One color-mod switch per half; not combined
    // with italic (dual mode ignores it).
    void drawCharDual(SDL_Renderer *r, unsigned char c, float x, float y, float scaleH, float scaleV, const SDL_Color &bottom, const SDL_Color &top)
    {
        if (!m_texture)
            return;

        const int sx = (c % COLS) * FONT_SIZE;
        const int sy = (c / COLS) * FONT_SIZE;

        SDL_SetTextureColorMod(m_texture, top.r, top.g, top.b);
        for (int col = 0; col < FONT_SIZE; ++col)
        {
            const int cut = DUAL_COLOR_CUT[col];
            if (cut <= 0)
                continue;
            SDL_FRect src{(float)(sx + col), (float)sy, 1, (float)cut};
            SDL_FRect dst{x + col * scaleH, y, scaleH, cut * scaleV};
            SDL_RenderTexture(r, m_texture, &src, &dst);
        }
        SDL_SetTextureColorMod(m_texture, bottom.r, bottom.g, bottom.b);
        for (int col = 0; col < FONT_SIZE; ++col)
        {
            const int cut = DUAL_COLOR_CUT[col];
            if (cut >= FONT_SIZE)
                continue;
            SDL_FRect src{(float)(sx + col), (float)(sy + cut), 1, (float)(FONT_SIZE - cut)};
            SDL_FRect dst{x + col * scaleH, y + cut * scaleV, scaleH, (FONT_SIZE - cut) * scaleV};
            SDL_RenderTexture(r, m_texture, &src, &dst);
        }
    }

    // Draw string left-to-right. A non-null dualTop switches every glyph to
    // drawCharDual (bottom half = `color`, top half = *dualTop); italic is
    // ignored in that mode, bgColor is honored (the chip is painted before
    // the slices, so status-bar strings keep their backgrounds).
    void drawText(SDL_Renderer *r, const char *text, const SDL_Color color, const SDL_Color *bgColor, float x, float y, float scaleH = 1.0f, float scaleV = 1.0f, bool italic = false, const SDL_Color *dualTop = nullptr)
    {
        SDL_SetTextureColorMod(m_texture, color.r, color.g, color.b);
        SDL_SetTextureAlphaMod(m_texture, color.a);
        float cx = x;
        while (*text)
        {
            unsigned char c = *text++;
            if (c == '\n')
            {
                y += static_cast<float>(FONT_SIZE) * scaleV;
                cx = x;
                continue;
            }
            if (dualTop)
            {
                if (bgColor)
                    fillGlyphBg(r, bgColor, cx, y, scaleH, scaleV);
                drawCharDual(r, static_cast<unsigned char>(glyphSlot(c)), cx, y, scaleH, scaleV, color, *dualTop);
            }
            else
                drawChar(r, static_cast<unsigned char>(glyphSlot(c)), cx, y, scaleH, scaleV, bgColor, italic);
            cx += static_cast<float>(FONT_SIZE) * scaleH;
        }
    }

    const uint8_t *rawData()
    {
        return m_rawData[0];
    }

private:
    // Opaque chip behind one glyph cell: drawChar's bgColor, also painted by
    // drawText before drawCharDual so dual strings keep glyph backgrounds.
    void fillGlyphBg(SDL_Renderer *r, const SDL_Color *bg, float x, float y, float scaleH, float scaleV)
    {
        // Save current draw color
        Uint8 oldR, oldG, oldB, oldA;
        SDL_GetRenderDrawColor(r, &oldR, &oldG, &oldB, &oldA);
        SDL_SetRenderDrawColor(r, bg->r, bg->g, bg->b, bg->a);
        SDL_FRect bgRect{x, y, static_cast<float>(FONT_SIZE) * scaleH, static_cast<float>(FONT_SIZE) * scaleV};
        // SDL_RenderFillRect accepts SDL_FRect* in SDL3
        SDL_RenderFillRect(r, &bgRect);
        // Restore old draw color
        SDL_SetRenderDrawColor(r, oldR, oldG, oldB, oldA);
    }

    enum
    {
        COLS = 16,
        ROWS = 16,
        FONT_SIZE = 8,
        CHARS = 128
    };
    uint8_t m_rawData[CHARS][FONT_SIZE]{};
    SDL_Texture *m_texture = nullptr;
};
