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

#include "engine.h"
#include <SDL3/SDL.h>
#include "tileset_tex.h"
#include "font8x8.h"
#include "colormap.h"
#include "layerdata.h"
#include "layer.h"

class CMenu;
class CFrame;
class Tile;
class CAnimator;
class CGameMixin;

class EngineHW : public Engine
{

public:
    EngineHW(SDL_Renderer *renderer, SDL_Window *, const std::vector<std::vector<std::string>> &assetFiles, CAnimator *, MenuManager *, CGameMixin *, const int width, const int height);
    ~EngineHW();

    // Engine interface surface only (renderer split Step 5); getWidth()/
    // getHeight() come from the Engine base.

    // override
    void drawScreen() override;
    void updateColorMaps(const ColorMaps &colormaps) override;
    void drawFont(const int x, const int y, const char *text, const Color color = WHITE, const int scaleX = 1, const int scaleY = 1, const Color /*bgcolor unused: immediate-mode has no glyph background*/ = BLACK, const int dualMode = -1) override;
    void drawMenu(CMenu &menu, const int baseX, const int baseY) override;
    void drawRect(const rect_t &rect, const Color &color, const bool fill) override;
    void drawSplash() override;

    void presentFrame() override { SDL_RenderPresent(m_renderer); }

private:
    // no EngineHW subclasses exist: the entire backend detail layer is
    // private (renderer split Step 5). fazeScreen/drawTitlePix override
    // base virtuals and stay callable through Engine&; the scene twins are
    // backend-local (renderer re-cut: scene set is not on Engine).
    bool initGPUDevice(); // compat: no callers today (kept per maintainer rule)
    void drawGameStatus(const visualCues_t &visualcues);
    void drawSugarMeter(const int bx);
    void drawBombMeter(const int bx, const bool shimmer);
    void drawHurtVignette();
    void drawRect(SDL_Renderer *renderer, const SDL_FRect &rect, const SDL_Color &color, const bool filled);

    void drawViewPortDynamic();
    // level transition overlay (level-transition-fx plan Steps 3-4)
    void drawScreenFx();
    void drawFx(const bool front, const int viewLeft, const int viewTop);
    // charge-glow additive re-blit (combat-cues plan B3)
    void drawGlowBlit(const Tile *tile, const int x, const int y, const uint8_t color,
                      const int ttl, const SDL_FlipMode flip = SDL_FLIP_NONE);
    void drawBossses(const int mx, const int my, const int sx, const int sy);
    // generic ambient particule fx front pass (particle-fx-plan.md)
    void drawParticuleFx(const int sx, const int sy);
    void drawScroll();
    void drawEventText();
    void drawTimeout();
    void preloadHearts();
    void drawHealthBar(const bool isPlayerHurt);
    void fazeScreen(int str) override;
    void flashScreen();
    void drawKeys();
    const Tile *getMainLayerTile(const uint16_t tileID);
    // player frame + tints, drawn from the player actor (P0 identity detach)
    const Tile *player2Frame();
    const Tile *calcSpecialFrame(const sprite_t &sprite);
    SDL_Texture *createTexture(CFrame *frame);
    CFrame *getFrame(const std::string &filename);
    SDL_Texture *loadTextureAsset(const std::string &filepath);

    // dissolve scatter cache (level-transition-fx plan Step 4): per-cell
    // pass indices for the current window geometry + level
    int m_fxRows = 0;
    int m_fxCols = 0;
    int m_fxLevel = -1;
    std::vector<uint16_t> m_fxCoverPass;
    std::vector<uint16_t> m_fxRevealPass;

    // screen shake offset (feedback-cues phase 1, G1): render-local, set
    // around drawViewPortDynamic so drawBossses can apply it too
    int m_viewShakeX = 0;
    int m_viewShakeY = 0;

    // overloaded
    void preloadAssets();
    int drawTitlePix(int offsetY) override;

    enum
    {
        MUSIC_VOLUME_STEPS = 1 + (ISound::MAX_VOLUME / 10),
        MUSIC_VOLUME_MAX = ISound::MAX_VOLUME,
    };

    inline void drawTile(const Tile *tile, const int x, const int y,
                         const SDL_FlipMode flip = SDL_FLIP_NONE)
    {
        if (!tile) // blank/special tiles: getMainLayerTile legitimately returns nullptr
            return;
        constexpr const float SCALE = 2;
        SDL_FRect dst = {
            (float)x * SCALE,
            (float)y * SCALE,
            tile->sw, //  tile->rect.w * SCALE,
            tile->sh, // tile->rect.h * SCALE
        };
        if (flip == SDL_FLIP_NONE)
            SDL_RenderTexture(m_renderer, tile->texture, &tile->rect, &dst);
        else
            SDL_RenderTextureRotated(m_renderer, tile->texture, &tile->rect, &dst,
                                     0.0, nullptr, flip);
    }

    struct overlay_t
    {
        const Tile *tile;
        const int x;
        const int y;
    };

    inline void drawViewPortInner(std::vector<overlay_t> &overlays, const CLayer *layer, const uint16_t tileID, const int px, const int py)
    {
        if (tileID == 0)
            return;

        const Tile *tile = nullptr;
        if (layer->baseID() == 0)
        {
            tile = getMainLayerTile(tileID);
        }
        else if (tileID)
        {
            const uint16_t refID = m_animator->getLayerTile(tileID);
            if (refID && refID < TOTAL_TILE_COUNT)
            {
                const uint8_t layerID = refID >> 8;
                tile = m_tileset_layers[layerID].getTile(refID & 0xff);
                const layerdata_t &data = getLayerTileDef(refID);
                if (data.tileType == LayerTileType::Foreground)
                    overlays.emplace_back(overlay_t{tile, px, py});
            }
        }
        if (tile)
        {
            drawTile(tile, px, py);
        }
    }

    constexpr inline uint32_t fazFilter(const int bitShift) const
    {
        return (0xff >> bitShift) << 16 |
               (0xff >> bitShift) << 8 |
               0xff >> bitShift;
    }

    enum
    {
        ASSET_TILES,
        ASSET_ANIMZ,
        ASSET_USERS,
        ASSET_SHEET0,
        ASSET_SHEET1,
        ASSET_UISHEET,
        ASSET_TITLEPIX,
        ASSET_LAYERS0,
        ASSET_SPLASH,
        ASSET_TITLESCREEN,
        ASSET_FXSHEET, // append-only: manifest indices must not shift
        ASSET_SHEET2,  // boss sheet 2 (arachine); optional row, append-only
        MAX_ASSET,
        IDX_FILENAME = 0,
        MAX_LAYERS = 4
    };

    SDL_Renderer *m_renderer;
    SDL_Window *m_window;
    SDL_Texture *m_textureTitlePix = nullptr;
    SDL_Texture *m_textureTitleScreen = nullptr;
    SDL_Texture *m_textureSplash = nullptr;
    TileSet m_tileset_tiles;
    TileSet m_tileset_animz;
    TileSet m_tileset_users;
    TileSet m_tileset_scroll;
    TileSet m_tileset_hearts;
    TileSet m_tileset_sheet0;
    TileSet m_tileset_sheet1;
    TileSet m_tileset_sheet2;
    TileSet m_tileset_fx;
    // TileSet m_tileset_layers0;
    TileSet m_tileset_layers[MAX_LAYERS];
    BitmapFont8x8 m_font;
};