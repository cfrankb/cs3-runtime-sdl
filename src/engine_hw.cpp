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
#include "engine_hw.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unordered_map>
#include "menu.h"
#include "color.h"
#include "chars.h"
#include "game.h"
#include "statedata.h"
#include "gamestats.h"
#include "tilesdata.h"
#include "boss.h"
#include "gamesfx.h"
#include "sfx_private.h" // telegraph marker sheet rows (combat-cues Track V)
#include "attr.h"
#include "valstore.h"
#include "tilesdefs.h"
#include "states.h"
#include "animator.h"
#include "strhelper.h"
#include "assetman.h"
#include "colormap.h"
#include "menumanager.h"
#include "layerdata.h"
#include "gameui.h"
#include "shared/FileMem.h"
#include "shared/FrameSet.h"
#include "theme.h"
#include "animzdata.h"
#include <format>

#define TRACE(...)            \
    if (m_game->level() == 4) \
        LOGI(__VA_ARGS__);

namespace EngineHW_Private
{
    constexpr const int FONT_SIZE = 8;
    constexpr const int SCALE = 2;
    constexpr const float SCALEF = 2;
    constexpr const int SCALE_2X = 4;
    constexpr const float LOGO_SCALE = 0.65;
    namespace SColor
    {
        constexpr SDL_Color WHITE{255, 255, 255, 255};           // #ffffff
        constexpr SDL_Color YELLOW{255, 255, 0, 255};            // #ffff00
        constexpr SDL_Color CYAN{0, 255, 255, 255};              // #00ffff
        constexpr SDL_Color GREEN{0, 255, 0, 255};               // #00ff00
        constexpr SDL_Color PURPLE{255, 0, 255, 255};            // #ff00ff
        constexpr SDL_Color LIGHTGRAY{0xa9, 0xa9, 0xa9, 0xff};   // #a9a9a9
        constexpr SDL_Color DEEPSKYBLUE{0x00, 0xbf, 0xff, 0xff}; // #00bfff
        constexpr SDL_Color BLACK{0x00, 0x00, 0x00, 0xff};       // #000000
        constexpr SDL_Color DARKGREEN{0, 128, 0, 255};           // #008000
        constexpr SDL_Color RED{255, 0, 0, 255};                 // #ff0000
        constexpr SDL_Color RED_BUMP{255, 0, 0, 120};            // locked-door bump flash
        constexpr SDL_Color ORANGE{0xf5, 0x9b, 0x14, 255};       // #f59b14
        constexpr SDL_Color DARKORANGE{0xff, 0x8c, 0x00, 255};   // #ff8c00
        constexpr SDL_Color CORAL{0xff, 0x7f, 0x50, 255};        // #ff7f50
        constexpr SDL_Color PINK{0xff, 0xc0, 0xcb, 255};         // #ffc0cb
        constexpr SDL_Color HOTPINK{0xff, 0x69, 0xb4, 255};      // #ff69b4
        constexpr SDL_Color DEEPPINK{0xff, 0x14, 0x93, 255};     // #ff1493
        constexpr SDL_Color DARKGRAY{0x44, 0x44, 0x44, 255};     // #444444

        auto toSColor = [](const uint32_t c) -> const SDL_Color {
            SDL_Color out;
            out.r = c & 0xFF;
            out.g = (c >> 8) & 0xFF;
            out.b = (c >> 16) & 0xFF;
            out.a = 255;
            return out;
        };
    }

    // Dual-color gate for HW font draws (valstore ID_ALL_FONT_DUALCOLOR):
    // non-zero lightens the top half of every BitmapFont8x8 string toward
    // white (dualColorTop, color.h -- single source of truth). Returns the
    // drawText dualTop argument: nullptr when the flag is off. forced
    // bypasses the master flag for the per-surface toggles (drawFont's
    // dualMode, drawEventText's ID_EVENT_TEXT_DUALCOLOR). Callers that must
    // stay single-color skip the helper: ATTR_MSG message popups
    // (drawEventText) and the menu shadow passes. The pointed-to color is
    // scratch storage rewritten per call; drawText consumes it during the
    // call and the draw path is single-threaded.
    const SDL_Color *fontDualTop(const uint32_t color, const bool forced = false)
    {
        if (!forced && getValStore(ID_ALL_FONT_DUALCOLOR) == 0)
            return nullptr;
        static SDL_Color top{};
        top = SColor::toSColor(dualColorTop(color));
        return &top;
    }
}

using namespace EngineHW_Private;

EngineHW::EngineHW(SDL_Renderer *renderer, SDL_Window *window, const std::vector<std::vector<std::string>> &assetFiles, CAnimator *animator, MenuManager *menus, CGameMixin *mixin, const int width, const int height)
    : m_renderer(renderer)
{
    m_window = window;
    m_width = width;
    m_height = height;
    m_game = CGame::getGame();
    m_animator = animator;
    m_menus = menus;
    m_gameMixin = mixin;
    setAssetFiles(assetFiles);
    preloadAssets();
    setCameraSimulDiagonal(true);
}

EngineHW::~EngineHW()
{
    if (m_textureTitlePix)
        SDL_DestroyTexture(m_textureTitlePix);

    if (m_textureSplash)
        SDL_DestroyTexture(m_textureSplash);
}

bool EngineHW::initGPUDevice()
{
    //    SDL_GPUDevice *device = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, false, nullptr);
    return true;
}

//////////////////////////////////////////////////////////////////////

void EngineHW::preloadAssets()
{
    for (int i = 0; i < LAYER_COUNT; ++i)
    {
        std::string filepath = std::format("{}pixels/layer{}.json", AssetMan::getPrefix(), i);
        // "data/pixels/layer0.json"
        if (!loadTileLayer(filepath, g_layerdata, i * LAYER_TILE_COUNT))
        {
            LOGE("failed to load tile json: %s", filepath.c_str());
        }

        filepath = std::format("{}pixels/layer{}.png", AssetMan::getPrefix(), i);
        if (!m_tileset_layers[i].load(m_renderer, filepath.c_str(), TILE_SIZE, TILE_SIZE))
        {
            LOGE("failed to load tile texture: %s", filepath.c_str());
        }
    }
    validateTileGraph(g_layerdata);
    m_animator->reloadTileData();

    if (!m_font.loadRawFont("data/bitfont.bin"))
    {
        LOGE("cannot load font");
    }
    m_font.buildAtlas(m_renderer);

    // ASSET_FXSHEET is optional (older manifests may lack the row and loadFx
    // guards its own index), so only the original assets are mandatory
    if (m_assetFiles.size() <= ASSET_FXSHEET)
    {
        LOGE("not enought assets defined: %zu (should be %d)", m_assetFiles.size(), MAX_ASSET);
        return;
    }

    if (!m_tileset_tiles.load(m_renderer, AssetMan::getPrefix() + "pixels/" + m_assetFiles[ASSET_TILES][IDX_FILENAME], TILE_SIZE, TILE_SIZE))
        LOGE("failed to load tiles asset");
    if (!m_tileset_animz.load(m_renderer, AssetMan::getPrefix() + "pixels/" + m_assetFiles[ASSET_ANIMZ][IDX_FILENAME], TILE_SIZE, TILE_SIZE))
        LOGE("failed to load animz asset");
    if (!m_tileset_users.load(m_renderer, AssetMan::getPrefix() + "pixels/" + m_assetFiles[ASSET_USERS][IDX_FILENAME], TILE_SIZE, TILE_SIZE))
        LOGE("failed to load users asset");
    if (!m_tileset_scroll.load(m_renderer, AssetMan::getPrefix() + "pixels/" + m_assetFiles[ASSET_UISHEET][IDX_FILENAME], 16, 48))
        LOGE("failed to load uisheet asset");

    LOGI("Creating texture variants");
    const uint32_t colorFilter = fazFilter(FAZ_INV_BITSHIFT);
    m_tileset_users.cacheMask(m_renderer, COLOR_FADE, [colorFilter](uint32_t &color) {
        if (color & ALPHA)
            color = ((color >> FAZ_INV_BITSHIFT) & colorFilter) | ALPHA;
        //
    });

    m_tileset_users.cacheMask(m_renderer, COLOR_INVERTED, [](uint32_t &color) {
        if (color & ALPHA)
            color ^= 0x00ffffff;
        //
    });

    const auto toGrayscale = [](uint32_t &color) {
        if (color & ALPHA)
        {
            uint8_t *c = reinterpret_cast<uint8_t *>(&color);
            const uint16_t avg = (c[0] + c[1] + c[2]) / 3;
            c[0] = c[1] = c[2] = avg;
        } //
    };
    m_tileset_users.cacheMask(m_renderer, COLOR_GRAYSCALE, toGrayscale);
    // actor freeze mechanic (M1): frozen mobs grey out from the tile/animz
    // sheets, so those atlases need the grayscale variant cached too
    m_tileset_tiles.cacheMask(m_renderer, COLOR_GRAYSCALE, toGrayscale);
    m_tileset_animz.cacheMask(m_renderer, COLOR_GRAYSCALE, toGrayscale);

    m_tileset_users.cacheMask(m_renderer, COLOR_ALL_WHITE, [](uint32_t &color) {
        if (color & ALPHA)
            color = WHITE;
        //
    });

    // boss sheets carry their frame rects inside the png's private obLT
    // chunk (plan docs/plans/archive/sheetdata-oblt-removal-plan.md).
    std::vector<tileinfo_t> sheet0Rects;
    if (!m_tileset_sheet0.loadFx(m_renderer, AssetMan::getPrefix() + "pixels/" + m_assetFiles[ASSET_SHEET0][IDX_FILENAME], sheet0Rects))
        LOGE("failed to load sheet0 asset");
    std::vector<tileinfo_t> sheet1Rects;
    if (!m_tileset_sheet1.loadFx(m_renderer, AssetMan::getPrefix() + "pixels/" + m_assetFiles[ASSET_SHEET1][IDX_FILENAME], sheet1Rects))
        LOGE("failed to load sheet1 asset");

    // boss sheet 2: optional like ASSET_FXSHEET (older manifests lack the
    // row); frame rects travel inside the png's private obLT chunk, so
    // there is no g_sheet2_data table to maintain.
    if (m_assetFiles.size() > ASSET_SHEET2)
    {
        std::vector<tileinfo_t> sheet2Rects;
        const std::string sheet2Name =
            AssetMan::getPrefix() + "pixels/" + m_assetFiles[ASSET_SHEET2][IDX_FILENAME];
        if (!m_tileset_sheet2.loadFx(m_renderer, sheet2Name, sheet2Rects))
            LOGW("failed to load boss sheet2 asset: %s", sheet2Name.c_str());
    }

    // fx sheet (pixels/sfx.png): frame rects come from the obLT metadata chunk
    // inside the png; the loader fills g_fxSheet_data (index = imageID).
    // ponytail: environment-dependent (needs the ASSET_FXSHEET manifest row);
    // maintainer enables per environment. Absent sheet => tileCount() == 0 and
    // every drawFx pass no-ops.
    std::string fxSheetName = AssetMan::getPrefix() + "pixels/" + m_assetFiles[ASSET_FXSHEET][IDX_FILENAME];
    if (m_assetFiles.size() > ASSET_FXSHEET &&
        !m_tileset_fx.loadFx(m_renderer, fxSheetName, g_fxSheet_data))
        LOGW("failed to load fx sheet asset: %s", fxSheetName.c_str());
    LOGI("FX loaded: %lu", m_tileset_fx.tileCount());
    m_textureTitlePix = loadTextureAsset(AssetMan::getPrefix() + "pixels/" + m_assetFiles[ASSET_TITLEPIX][IDX_FILENAME]);
    m_textureSplash = loadTextureAsset(AssetMan::getPrefix() + "pixels/" + m_assetFiles[ASSET_SPLASH][IDX_FILENAME]);
    m_textureTitleScreen = loadTextureAsset(AssetMan::getPrefix() + "pixels/" + m_assetFiles[ASSET_TITLESCREEN][IDX_FILENAME]);
    if (!m_textureTitlePix || !m_textureSplash || !m_textureTitleScreen)
        LOGE("one or more title/splash textures failed to load; affected screens will be skipped");

    LOGI("loading boss data");
    if (loadBossData(AssetMan::getPrefix() + "bosses", AssetMan::getPrefix() + "bosses/data"))
    {
        LOGE("failed to load boss data");
    }
    loadFxSkills(AssetMan::getPrefix() + "fx");
    preloadHearts();
}

SDL_Texture *EngineHW::loadTextureAsset(const std::string &filepath)
{
    SDL_Texture *texture = nullptr;
    CFrame *frameTitlePix = getFrame(filepath);
    if (frameTitlePix)
    {
        texture = createTexture(frameTitlePix);
        if (texture)
            SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
        delete frameTitlePix;
    }
    return texture;
}

void EngineHW::drawMenu(CMenu &menu, const int baseX, const int baseY)
{
    m_menus->setLastMenu(&menu, baseX, baseY);
    const int menuID = menu.id();
    const int scaleX = menu.scaleX();
    const int scaleY = menu.scaleY();
    const int paddingY = menu.paddingY();
    const int spacingY = scaleY * FONT_SIZE + paddingY;
    // Dual-color menu items: bottom half keeps the designated color, top
    // half is lightened; the shadow passes below stay single-color.
    // ID_TITLE_FONT_DUALCOLOR covers the main menu alone; ID_ALL_FONT_DUALCOLOR
    // extends the effect to every menu and every other HW font draw (see
    // fontDualTop). HW-only -- the SW drawMenu stub renders no menu text.
    const bool dualItems =
        (menuID == MENUID_MAINMENU && getValStore(ID_TITLE_FONT_DUALCOLOR) != 0) ||
        getValStore(ID_ALL_FONT_DUALCOLOR) != 0;
    for (size_t i = 0; i < menu.size(); ++i)
    {
        const CMenuItem &item = menu.at(i);
        const std::string &text = item.str();
        const int bx = baseX == -1 ? (getWidth() - text.size() * FONT_SIZE * scaleX) / 2 : baseX;
        const bool selected = static_cast<int>(i) == menu.index();
        Color color = selected ? MENU_COLOR_ITEM_SELECTED : MENU_COLOR_ITEM;
        if (item.isDisabled())
        {
            color = GRAY; // was DARKGRAY #444444, too dark on black
            if (menuID == MENUID_MAINMENU)
            {
                color = LIGHTGRAY;
            }
        }
        else if (!selected && menuID == MENUID_MAINMENU)
        {
            color = MAIN_MENU_COLOR_ITEM;
        }
        else if (!selected && menuID == MENUID_OPTIONMENU)
        {
            color = OPTION_MENU_COLOR_ITEM;
        }
        int x = bx;
        const int y = baseY + i * spacingY;
        // blink at the CARET_SPEED cadence (same idiom as the drawScores
        // caret); SW menu drawing is a stub, so the blink is HW-only
        if (static_cast<int>(i) == menu.index() && !menu.isCaretDisabled() && (m_ticks & CARET_SPEED))
        {
            // draw red triangle, tracking the item's x (two glyphs left of
            // the text) instead of a fixed rail: centered menus park their
            // items far from x=32, which left the caret floating in space.
            uint8_t tmp[2];
            tmp[0] = CHARS_TRIGHT;
            tmp[1] = '\0';
            m_font.drawText(m_renderer, (char *)tmp, SColor::toSColor(MENU_COLOR_CURSOR), nullptr, (bx - 2 * FONT_SIZE * scaleX) * SCALE, y * SCALE, scaleX * SCALE, scaleY * SCALE, false, fontDualTop(MENU_COLOR_CURSOR));
            // drawFont(bitmap, bx - 2 * FONT_SIZE * scaleX, y, (char *)tmp, RED, CLEAR, scaleX, scaleY);
        }
        if (item.type() == CMenuItem::ITEM_BAR)
        {
            const int scaleX = 1;
            size_t len = 0;
            for (size_t j = 0; j < item.size(); ++j)
                len += item.option(j).size() + (size_t)(j != 0);

            x = (getWidth() - len * FONT_SIZE * scaleX) / 2;
            for (size_t j = 0; j < item.size(); ++j)
            {
                const Color color = selected && (j == (size_t)item.value()) ? YELLOW : MENU_COLOR_ITEM;
                const std::string option = item.option(j);
                //                drawFont(bitmap, x, y, option.c_str(), BLACK, color, scaleX, scaleY);
                m_font.drawText(m_renderer, option.c_str(), SColor::toSColor(color), nullptr, x * SCALE, y * SCALE, scaleX * SCALE, scaleY * SCALE, false, fontDualTop(color));
                x += (FONT_SIZE + 1) * option.size() * scaleX;
            }
            continue;
        }
        else if (item.role() == MENU_ITEM_SELECT_USER)
        {
            const uint16_t animeOffset = selected ? (m_ticks / 3) & 0x1f : 0;
            // const CFrameSet &users = *m_users;
            // CFrame &frame = *users[PLAYER_TOTAL_FRAMES * item.userData() + PLAYER_DOWN_INDEX + animeOffset];
            // drawTileFaz(bitmap, x, y, frame, 0, selected ? COLOR_NOCHANGE : COLOR_GRAYSCALE);
            const Tile *tile = m_tileset_users.getTile(PLAYER_TOTAL_FRAMES * item.userData() + PLAYER_DOWN_INDEX + animeOffset,
                                                       selected ? COLOR_NOCHANGE : COLOR_GRAYSCALE);
            drawTile(tile, x, y);
            x += 32;
        }
        // drawFont(bitmap, x, y, text.c_str(), color, CLEAR, scaleX, scaleY);
        m_font.drawText(m_renderer, text.c_str(), SColor::toSColor(0), nullptr, x * SCALE + 4, y * SCALE + 4, scaleX * SCALE, scaleY * SCALE);
        m_font.drawText(m_renderer, text.c_str(), SColor::toSColor(0), nullptr, x * SCALE - 4, y * SCALE - 4, scaleX * SCALE, scaleY * SCALE);
        if (dualItems)
        {
            const SDL_Color top = SColor::toSColor(dualColorTop(color));
            m_font.drawText(m_renderer, text.c_str(), SColor::toSColor(color), nullptr, x * SCALE, y * SCALE, scaleX * SCALE, scaleY * SCALE, false, &top);
        }
        else
            m_font.drawText(m_renderer, text.c_str(), SColor::toSColor(color), nullptr, x * SCALE, y * SCALE, scaleX * SCALE, scaleY * SCALE);
    }
}

void EngineHW::drawFont(const int x, const int y, const char *text, Color color, const int scaleX, const int scaleY, const Color /*bgcolor*/, const int dualMode)
{
    // dualMode: -1 follows ID_ALL_FONT_DUALCOLOR, 0/1 override it (the
    // title scroller passes ID_TITLE_SCROLL_DUALCOLOR straight through).
    m_font.drawText(m_renderer, text, SColor::toSColor(color), nullptr, x * SCALE, y * SCALE, scaleX * SCALE, scaleY * SCALE, false, dualMode == 0 ? nullptr : fontDualTop(color, dualMode != 0));
}

void EngineHW::drawScreen()
{
    // TRACE("enter drawScreen");
    const CGame &game = *m_game;

    // draw viewport
    drawViewPortDynamic();

    const int flash = game.statsConst().at(S_FLASH);
    if (flash)
        flashScreen();

    // Low-health pulse (feedback-cues): a dim red breath over the world
    // while health is at or below a quarter of max, so danger reads
    // without watching the heart row. Draw-time only: the phase comes
    // from the wall clock, gameplay/save/replay state is untouched.
    // God mode and death opt out; SW mirrors this (engine_sw.cpp).
    const int lowHp = game.health();
    const int lowHpMax = game.maxHealth();
    if (!game.isGodMode() && lowHp > 0 && lowHpMax > 0 && lowHp * 4 <= lowHpMax)
    {
        const Uint32 beat = SDL_GetTicks() / 500; // ~1 Hz breath
        const SDL_Color red{200, 0, 0, static_cast<Uint8>(beat % 2 ? 55 : 25)};
        SDL_BlendMode oldMode = 0;
        SDL_GetRenderDrawBlendMode(m_renderer, &oldMode);
        SDL_SetRenderDrawBlendMode(m_renderer, SDL_BLENDMODE_BLEND);
        const SDL_FRect full{0, 0, getWidth() * SCALEF, getHeight() * SCALEF};
        drawRect(m_renderer, full, red, true);
        SDL_SetRenderDrawBlendMode(m_renderer, oldMode);
    }

    // P3-B damage vignette (plan §6, Q8 default): see drawHurtVignette()
    drawHurtVignette();

    const int hurtStage = game.statsConst().at(S_PLAYER_HURT);
    const bool isPlayerHurt = hurtStage != CGame::HurtNone;
    //  if (isPlayerHurt)
    //      for (int i = 0; i < SCREEN_SHAKES; ++i)
    //          bitmap.shiftLEFT(false);

    // visual cues
    const visualCues_t visualcues{
        .diamondShimmer = game.goalCount() < m_visualStates.rGoalCount,
        .livesShimmer = game.lives() > m_visualStates.rLives,
        .bombShimmer = game.bombs() > m_visualStates.rBombs,
    };
    m_visualStates.rGoalCount = game.goalCount();
    m_visualStates.rLives = game.lives();
    m_visualStates.rBombs = game.bombs();

    // draw game status
    drawGameStatus(visualcues);

    // draw bottom rect
    const bool isFullWidth = getWidth() >= MIN_WIDTH_FULL;

    if (m_state.m_currentEvent >= MSG0)
    {
        drawScroll();
    }
    else if (m_state.m_currentEvent == EVENT_SUGAR)
    {
        constexpr const float tileSize = TILE_SIZE;
        const SDL_Color bgColor = isFullWidth && m_state.m_currentEvent >= MSG0 ? SColor::WHITE : SColor::DARKGRAY;
        const SDL_Color borderColor = isPlayerHurt              ? SColor::PINK
                                      : visualcues.livesShimmer ? SColor::GREEN
                                                                : SColor::LIGHTGRAY;
        SDL_FRect rect{0, SCALEF * (getHeight() - tileSize), SCALEF * getWidth(), SCALEF * tileSize};
        drawRect(m_renderer, rect, bgColor, true);
        drawRect(m_renderer, rect, borderColor, false);
    }

    // draw current event text
    drawEventText();

    if (!isFullWidth || m_state.m_currentEvent < MSG0)
    {
        // draw Healthbar
        drawHealthBar(isPlayerHurt);

        // draw keys
        drawKeys();
    }

    // drawButtons
    // if (m_ui.isVisible())
    //    drawUI(bitmap, m_ui);

    // draw timeout
    drawTimeout();

    // level transition overlay: painted after every per-level decoration
    // (status HUD, hearts, keys, event text, timeout) so a fully-covered
    // window is a plain black screen — the HUD's thin white elements
    // (hearts row, status text) must not float over the cover
    drawScreenFx();

    if (m_menus->isMenuActive(MENUID_GAMEMENU))
    {
        fazeScreen(0xb0);
        resizeGameMenu();
        drawMenu(*m_menus->get(MENUID_GAMEMENU), -1, (getHeight() - m_menus->get(MENUID_GAMEMENU)->height()) / 2);
    }

    // TRACE("leave drawScreen");
}

// P3-B damage vignette (plan §6, Q8 default): 2 logical px red border
// frame whose blend strength rides the hurt stage (Faz 40 -> Inv 80 ->
// Flash 120 of 255); the stage decays every 3 ticks, so the frame fades
// across the existing ~375 ms hurt window. Mirrored by
// EngineSW::drawHurtVignette. Zero new state; distinct from the
// low-health breath above (full-screen 1 Hz wash).
void EngineHW::drawHurtVignette()
{
    const int hurtStage = m_game->statsConst().at(S_PLAYER_HURT);
    if (hurtStage == CGame::HurtNone)
        return;
    const float b = 2 * SCALEF;
    const float w = getWidth() * SCALEF;
    const float h = getHeight() * SCALEF;
    const SDL_Color red{200, 0, 0, static_cast<Uint8>(hurtStage * 40)};
    SDL_BlendMode oldMode = 0;
    SDL_GetRenderDrawBlendMode(m_renderer, &oldMode);
    SDL_SetRenderDrawBlendMode(m_renderer, SDL_BLENDMODE_BLEND);
    // sides inset past the top/bottom strips: corners blend once
    drawRect(m_renderer, SDL_FRect{0, 0, w, b}, red, true);
    drawRect(m_renderer, SDL_FRect{0, h - b, w, b}, red, true);
    drawRect(m_renderer, SDL_FRect{0, b, b, h - 2 * b}, red, true);
    drawRect(m_renderer, SDL_FRect{w - b, b, b, h - 2 * b}, red, true);
    SDL_SetRenderDrawBlendMode(m_renderer, oldMode);
}

void EngineHW::drawGameStatus(const visualCues_t &visualcues)
{
    CGame &game = *m_game;
    char tmp[32];

    std::string_view msg;
    if (m_state.m_paused)
    {
        msg = "PRESS [F4] TO RESUME PLAYING...";
    }
    else if (m_state.m_prompt == PROMPT_ERASE_SCORES)
    {
        msg = "ERASE HIGH SCORES, CONFIRM (Y/N)?";
    }
    else if (m_state.m_prompt == PROMPT_RESTART_GAME)
    {
        msg = "RESTART GAME, CONFIRM (Y/N)?";
    }
    else if (m_state.m_prompt == PROMPT_LOAD)
    {
        msg = "LOAD PREVIOUS SAVEGAME, CONFIRM (Y/N)?";
    }
    else if (m_state.m_prompt == PROMPT_SAVE)
    {
        msg = "SAVE GAME, CONFIRM (Y/N)?";
    }
    else if (m_state.m_prompt == PROMPT_HARDCORE)
    {
        msg = "HARDCORE MODE, CONFIRM (Y/N)?";
    }
    else if (m_state.m_prompt == PROMPT_TOGGLE_MUSIC)
    {
        msg = m_state.m_musicMuted ? "PLAY MUSIC, CONFIRM (Y/N)?"
                                   : "MUTE MUSIC, CONFIRM (Y/N)?";
    }

    if (!msg.empty())
    {
        // dark panel behind the prompt block (plan F8): logical rect --
        // drawPanel's virtual drawRect calls scale to device pixels
        drawPanel(rect_t{0, Y_STATUS - 1, getWidth(), FONT_SIZE + 2});
        // a non-black bgColor paints the full 8x8 glyph cell (fillGlyphBg):
        // the chips must blend into the panel, BLACK would read as blocks
        const SDL_Color panelBg = SColor::toSColor(PANEL_COLOR_FILL);
        m_font.drawText(m_renderer, msg.data(), SColor::LIGHTGRAY, &panelBg, 2 * SCALE, Y_STATUS * SCALE, SCALE, SCALE, false, fontDualTop(LIGHTGRAY));
    }
    else
    {
        int tx;
        int bx = 0;
        // HUD_COLOR_* tokens (theme.h, plan F12): one palette source for
        // the status row, mirrored by EngineSW::drawGameStatus.
        // P3 pickup pops (docs/plans/professional-ui-ux-plan.md §6):
        // the one-frame shimmer edges arm a countdown (sugarFx idiom:
        // set on the edge frame, decay on updateNow frames); the GAIN
        // color holds while the pop is live. Display-only, never
        // serialized (visualStates_t siblings -- BUG-H12 untouched).
        constexpr int POP_FX = 6;
        const bool updateNow = ((m_ticks >> 1) & 1);
        if (visualcues.diamondShimmer)
            m_visualStates.diamondPop = POP_FX;
        else if (updateNow && m_visualStates.diamondPop)
            --m_visualStates.diamondPop;
        if (visualcues.livesShimmer)
            m_visualStates.livesPop = POP_FX;
        else if (updateNow && m_visualStates.livesPop)
            --m_visualStates.livesPop;
        if (visualcues.bombShimmer)
            m_visualStates.bombPop = POP_FX;
        else if (updateNow && m_visualStates.bombPop)
            --m_visualStates.bombPop;
        tx = snprintf(tmp, sizeof(tmp), "%.8d ", game.score());
        // drawFont(bitmap, 0, Y_STATUS, tmp, WHITE);
        m_font.drawText(m_renderer, tmp, SColor::toSColor(HUD_COLOR_SCORE), &SColor::BLACK, 0, Y_STATUS * SCALE, SCALE, SCALE, false, fontDualTop(HUD_COLOR_SCORE));
        bx += tx;
        const Color diamonds = (visualcues.diamondShimmer || m_visualStates.diamondPop) ? HUD_COLOR_DIAMONDS_GAIN : HUD_COLOR_DIAMONDS;
        tx = snprintf(tmp, sizeof(tmp), "DIAMONDS %.2d ", std::min(game.goalCount(), 99));
        // drawFont(bitmap, bx * FONT_SIZE, Y_STATUS, tmp, visualcues.diamondShimmer ? DEEPSKYBLUE : YELLOW);
        m_font.drawText(m_renderer, tmp, SColor::toSColor(diamonds), &SColor::BLACK, bx * FONT_SIZE * SCALE, Y_STATUS * SCALE, SCALE, SCALE, false, fontDualTop(diamonds));
        bx += tx;
        const Color lives = (visualcues.livesShimmer || m_visualStates.livesPop) ? HUD_COLOR_LIVES_GAIN : HUD_COLOR_LIVES;
        tx = snprintf(tmp, sizeof(tmp), "LIVES %.2d ", game.lives());
        // LIVES stays PURPLE: warm family with the RED HP bar (vital-stat pair).
        // drawFont(bitmap, bx * FONT_SIZE, Y_STATUS, tmp, visualcues.livesShimmer ? GREEN : PURPLE);
        m_font.drawText(m_renderer, tmp, SColor::toSColor(lives), &SColor::BLACK, bx * FONT_SIZE * SCALE, Y_STATUS * SCALE, SCALE, SCALE, false, fontDualTop(lives));
        bx += tx;

        /*
        if (m_recorder->isRecording())
        {
            // drawFont(bitmap, bx * FONT_SIZE, Y_STATUS, "REC!", WHITE, RED);
            m_font.drawText(
                m_renderer,
                "REC!",
                SColor::RED,
                &SColor::WHITE,
                bx * FONT_SIZE * SCALE,
                Y_STATUS * SCALE, SCALE, SCALE);
        }
        else if (m_recorder->isReading())
        {
            // drawFont(bitmap, bx * FONT_SIZE, Y_STATUS, "PLAY", WHITE, DARKGREEN);
            m_font.drawText(
                m_renderer,
                "PLAY",
                SColor::WHITE,
                &SColor::DARKGREEN,
                bx * FONT_SIZE * SCALE,
                Y_STATUS * SCALE, SCALE, SCALE);
        }
                */
        if (getWidth() >= MIN_WIDTH_FULL)
        {
            drawSugarMeter(bx);
            drawBombMeter(bx, visualcues.bombShimmer || m_visualStates.bombPop);
        }
    }
}

void EngineHW::drawSugarMeter(const int bx)
{
    constexpr const SDL_Color sugarColors[] = {
        SColor::RED,
        SColor::DEEPPINK,
        SColor::HOTPINK,
        SColor::ORANGE,
        SColor::PINK,
        SColor::BLACK,
        SColor::BLACK,
        SColor::YELLOW,
    };
    const bool updateNow = ((m_ticks >> 1) & 1);
    const int MAX_FX_COLOR = sizeof(sugarColors) / sizeof(sugarColors[0]) - 1;
    CGame &game = *m_game;
    const int sugar = game.sugar();
    if ((sugar > m_visualStates.rSugar || game.hasExtraSpeed()) &&
        !m_visualStates.sugarFx)
    {
        if (sugar > 0)
            m_visualStates.sugarCubes[(sugar < SUGAR_CUBES ? sugar : SUGAR_CUBES) - 1] =
                MAX_FX_COLOR; // clamp: crafted saves can push S_SUGAR past SUGAR_CUBES
        m_visualStates.sugarFx = MAX_FX_COLOR;
    }
    else if (m_visualStates.sugarFx && updateNow)
    {
        --m_visualStates.sugarFx;
    }
    m_visualStates.rSugar = sugar;
    // Q2 ruling (docs/plans/professional-ui-ux-plan.md §8): cubes and the
    // Lvl readout hide at zero sugar -- the empty outlined boxes read as
    // cryptic furniture. The state machine above still runs while hidden,
    // so rSugar/sugarFx stay live for the next gain.
    if (sugar > 0 || m_visualStates.sugarFx || game.hasExtraSpeed())
    {
        for (int i = 0; i < (int)CGame::MAX_SUGAR_RUSH_LEVEL; ++i)
        {
            const SDL_FRect rect{
                .x = SCALEF * bx * (int)FONT_SIZE + SCALEF * i * 5,
                .y = SCALEF * (Y_STATUS + 2),
                .w = SCALEF * 4,
                .h = SCALEF * 4};
            if (static_cast<int>(i) < sugar || game.hasExtraSpeed())
            {
                if (sugar < SUGAR_CUBES && !game.hasExtraSpeed())
                {
                    const uint8_t &idx = m_visualStates.sugarCubes[i];
                    drawRect(m_renderer, rect, sugarColors[idx], true);
                }
                else
                {
                    drawRect(m_renderer, rect, sugarColors[m_visualStates.sugarFx], true);
                }
            }
            else
            {
                drawRect(m_renderer, rect, SColor::WHITE, false);
            }
        }

        // indicate sugar level
        const int x = bx * (int)FONT_SIZE;
        const int y = Y_STATUS + 2 + (int)FONT_SIZE;
        char tmp[20];
        snprintf(tmp, sizeof(tmp), "Lvl %d", m_game->stats().get(S_SUGAR_LEVEL) + 1);
        // drawFont6x6(bitmap, x, y, tmp, WHITE, CLEAR);
        m_font.drawText(
            m_renderer,
            tmp,
            SColor::WHITE,
            nullptr,
            x * SCALE,
            y * SCALE,
            1.0f,
            1.0f,
            false,
            fontDualTop(WHITE));
    }

    if (updateNow)
    {
        for (int i = 0; i < SUGAR_CUBES; ++i)
        {
            if (m_visualStates.sugarCubes[i])
                --m_visualStates.sugarCubes[i];
        }
    }
}

void EngineHW::drawBombMeter(const int bx, const bool shimmer)
{
    // R15 / Phase 4 (docs/plans/new_feature_bomb.md): the bomb readout
    // continues the status chain right after the sugar cubes -- icon +
    // xN count, same Y_STATUS band. Source-local bitmask drawn in the
    // heart-glyph bit-loop language: the bomb.png sprite is packed in
    // the .obl sheets at TILE_SIZE and has no cheap HUD path. SDL clips
    // off-screen rects, so no width guard (the SW mirror guards
    // bitmap.at, which throws).
    constexpr const uint8_t bombIcon[8] = {
        0x60, // spark
        0x20, // fuse
        0x1E, // body top
        0x3F, // body
        0x3F, // body
        0x3F, // body
        0x1E, // body bottom
        0x00,
    };
    CGame &game = *m_game;
    // F4 ruling (docs/plans/professional-ui-ux-plan.md §8): dim at zero
    // bombs, bright on gain; HUD_COLOR_* tokens (theme.h, F12).
    const Color bombColor = game.bombs() == 0 ? HUD_COLOR_BOMB_EMPTY
                            : shimmer         ? HUD_COLOR_BOMB_GAIN
                                              : HUD_COLOR_BOMB;
    const SDL_Color color = SColor::toSColor(bombColor);
    const int x = bx * (int)FONT_SIZE + (int)CGame::MAX_SUGAR_RUSH_LEVEL * 5 + 2;
    for (uint32_t row = 0; row < FONT_SIZE; ++row)
    {
        for (uint32_t col = 0; col < FONT_SIZE; ++col)
        {
            if (bombIcon[row] & (1 << col))
            {
                const SDL_FRect pix{
                    .x = SCALEF * (x + col),
                    .y = SCALEF * (Y_STATUS + row),
                    .w = SCALEF,
                    .h = SCALEF};
                drawRect(m_renderer, pix, color, true);
            }
        }
    }
    char tmp[8];
    snprintf(tmp, sizeof(tmp), "x%.1d", game.bombs());
    m_font.drawText(m_renderer, tmp, color, &SColor::BLACK, (x + FONT_SIZE) * SCALE, Y_STATUS * SCALE, SCALE, SCALE, false, fontDualTop(bombColor));
}

void EngineHW::drawRect(SDL_Renderer *renderer, const SDL_FRect &rect, const SDL_Color &color, const bool filled)
{
    // Save current draw color
    Uint8 oldR, oldG, oldB, oldA;
    SDL_GetRenderDrawColor(renderer, &oldR, &oldG, &oldB, &oldA);
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    if (filled)
    {
        // filled  rectangle
        SDL_RenderFillRect(renderer, &rect);
    }
    else
    {
        // outlined rectangle
        SDL_RenderRect(renderer, &rect);
    }

    // Restore old draw color
    SDL_SetRenderDrawColor(renderer, oldR, oldG, oldB, oldA);
}

// main-layer tile routing: blank tiles, stripped Annie tiles (the player
// draws from the player actor via player2Frame, P0) and special cases skip;
// everything else is plain or animated via the animator
const Tile *EngineHW::getMainLayerTile(const uint16_t tileID)
{
    const Tile *tile;
    if (tileID == TILES_STOP || tileID == TILES_BLANK || tileID == TILES_ANNIE2 ||
        m_animator->isSpecialCase(tileID))
    {
        // skip blank tiles, stripped player stamps and special cases
        tile = nullptr;
    }
    else
    {
        const uint16_t j = m_animator->at(tileID);
        if (j == CAnimator::NO_ANIMZ)
        {
            // tile = tiles[tileID];
            tile = m_tileset_tiles.getTile(tileID);
        }
        else
        {
            // tile = animz[j];
            tile = m_tileset_animz.getTile(j);
        }
    }
    return tile;
}

// the player's frame selection and hurt/mode tints (was the TILES_ANNIE2
// branch of getMainLayerTile; the player is an actor now, P0 identity detach)
const Tile *EngineHW::player2Frame()
{
    ColorMask colorMask = COLOR_NOCHANGE;
    const CGame &game = *m_game;
    const Tile *tile;
    {
        const int hurtStage = game.statsConst().at(S_PLAYER_HURT);
        if (hurtStage == CGame::HurtFlash)
            colorMask = COLOR_ALL_WHITE;
        else if (hurtStage == CGame::HurtInv)
            colorMask = COLOR_INVERTED;
        else if (hurtStage == CGame::HurtFaz)
            colorMask = COLOR_FADE;
        else
            colorMask = COLOR_NOCHANGE;

        if (m_game->isFrozen() || game.statsConst().at(S_TIME_FREEZE_TIMER))
        {
            // F3: time-stop (bell) rides the freeze grey-out
            colorMask = COLOR_GRAYSCALE;
        }
        else if (m_game->hasExtraSpeed())
        {
            // colorMap = &m_colormaps.sugarRush;
            colorMask = COLOR_SUGARRUSH;
        }
        else if (m_game->isGodMode())
        {
            // colorMap = &m_colormaps.godMode;
            colorMask = COLOR_GODMODE;
        }
        else if (m_game->isRageMode())
        {
            // colorMap = &m_colormaps.rage;
            colorMask = COLOR_RAGE;
        }
        else if (m_game->isPoisoned())
        {
            // colorMap = &m_colormaps.poison;
            colorMask = COLOR_POISON;
        }

        const uint8_t userID = game.getUserID();
        const uint32_t userBaseFrame = PLAYER_TOTAL_FRAMES * userID;
        // state chain + seq select: Engine::resolvePlayerFrame (P5a core)
        tile = m_tileset_users.getTile(resolvePlayerFrame(game, m_state.m_playerFrameOffset) + userBaseFrame,
                                       colorMask);
    }
    return tile;
}

const Tile *EngineHW::calcSpecialFrame(const sprite_t &sprite)
{
    // actor freeze mechanic (M1): grey the sprite; a held frame replaces the
    // live animation math (0xffff = live)
    const ColorMask mask = sprite.frozen ? COLOR_GRAYSCALE : COLOR_NOCHANGE;
    if (RANGE(sprite.attr, ATTR_IDLE_MIN, ATTR_IDLE_MAX))
    {
        return m_tileset_tiles.getTile(sprite.tileID, mask);
    }
    if (sprite.heldAnim != 0xffff)
    {
        return m_tileset_animz.getTile(sprite.heldAnim, mask);
    }
    int saim = 0;
    if (sprite.tileID < TILES_TOTAL_COUNT)
    {
        // safeguard
        saim = sprite.aim;
        const TileDef &def = getTileDef(sprite.tileID);
        if (def.type == TYPE_DRONE)
        {
            saim &= 1;
        }
    }

    if (sprite.tileID == TILES_EGG_WHOLE)
    {
        return m_tileset_animz.getTile(ANIMZ_EGG_HATCH + sprite.frame); // eggs are freeze-immune
    }
    else
    {
        const animzInfo_t &info = m_animator->getSpecialInfo(sprite.tileID);
        return m_tileset_animz.getTile(saim * info.frames + info.base + info.offset, mask);
    }
}

void EngineHW::drawScroll()
{
    constexpr int SCROLL_LEFT = 0;
    constexpr int SCROLL_MID = 1;
    constexpr int SCROLL_RIGHT = 2;
    constexpr int scrollHeight = 48;
    constexpr int partWidth = 16;
    const int y = getHeight() - scrollHeight;

    drawTile(m_tileset_scroll.getTile(SCROLL_LEFT), 0, y);

    for (int x = partWidth; x < getWidth() - partWidth; x += partWidth)
        drawTile(m_tileset_scroll.getTile(SCROLL_MID), x, y);

    drawTile(m_tileset_scroll.getTile(SCROLL_RIGHT), (getWidth() - partWidth), y);
}

void EngineHW::drawEventText()
{
    if (m_state.m_currentEvent != EVENT_NONE)
    {
        const int baseY = getHeight() - 4;
        const message_t message = getEventText(baseY);
        // The valstore ID_SCROLL_TEXT_ITALIC setting slants only the scroll
        // text: map message strings (ATTR_MSG 0xf0..0xff); other event
        // popups stay regular. ID_EVENT_TEXT_DUALCOLOR gates the dual
        // treatment for event popups on its own (0 = single color even
        // when ID_ALL_FONT_DUALCOLOR is on); ATTR_MSG strings always stay
        // single-color.
        const bool isMsg = RANGE(m_state.m_currentEvent, MSG0, MSGF);
        const bool italic = getValStore(ID_SCROLL_TEXT_ITALIC) != 0 && isMsg;
        const bool dual = !isMsg && getValStore(ID_EVENT_TEXT_DUALCOLOR) != 0;
        const size_t maxLines = sizeof(message.lines) / sizeof(message.lines[0]);
        for (size_t i = 0; i < maxLines; ++i)
        {
            const auto &line = std::move(message.lines[i]);
            if (line.size() == 0)
                break;
            const int x = (getWidth() - line.size() * FONT_SIZE * message.scaleX) / 2;
            const int y = message.baseY - FONT_SIZE * message.scaleY + i * 10;
            m_font.drawText(m_renderer, line.c_str(), SColor::toSColor(message.color), nullptr, x * SCALE, y * SCALE, SCALE * message.scaleX, SCALE * message.scaleY, italic, dual ? fontDualTop(message.color, true) : nullptr);
        }
    }
}

void EngineHW::drawTimeout()
{
    const CMap *map = &m_game->getMap();
    const CStates &states = map->statesConst();
    const uint16_t timeout = states.getU(TIMEOUT);
    if (timeout)
    {
        char tmp[16];
        snprintf(tmp, sizeof(tmp), "%.2d", timeout - 1);
        const bool lowTime = timeout <= 15;
        const bool urgent = timeout <= 5; // F4: red flash under five seconds
        const int scaleX = !lowTime ? 3 : 5;
        const int scaleY = !lowTime ? 4 : 5;
        const int x = getWidth() - scaleX * FONT_SIZE * strlen(tmp) - FONT_SIZE;
        const int y = 2 * FONT_SIZE;
        Color color = lowTime && (m_ticks >> 3) & 1 ? ORANGE : YELLOW;
        if (urgent && (m_ticks >> 2) & 1)
            color = RED;
        m_font.drawText(m_renderer, tmp, SColor::toSColor(color), nullptr, x * SCALE, y * SCALE, SCALE * scaleX, SCALE * scaleY, false, fontDualTop(color));
    }
}

void EngineHW::preloadHearts()
{
    LOGI("preloadHearts");

    // heap: TileSet::load() takes ownership and deletes m_frame in its destructor
    CFrame *bitmap = new CFrame((FONT_SIZE + 1) * FONT_SIZE, 3 * FONT_SIZE);

    // typed params, not auto: generic lambda triggers a GCC-11 ICE (tsubst_copy)
    auto drawHeart = [bitmap, this](int bx, int by, int health, Color color) {
        //      const uint8_t *heart = getCustomChars() + (CHARS_HEART - CHARS_CUSTOM) * FONT_SIZE;
        const uint8_t *heart = m_font.rawData() + (CHARS_HEART - CHARS_CUSTOM + CHARS_CUSTOM_BASE) * FONT_SIZE;
        for (uint32_t y = 0; y < FONT_SIZE; ++y)
        {
            for (uint32_t x = 0; x < FONT_SIZE; ++x)
            {
                const uint8_t bit = heart[y] & (1 << x);
                if (bit)
                    bitmap->at(bx + x, by + y) = x < (uint32_t)health ? color : BLACK;
            }
        }
    };

    for (int i = 0; i <= (int)FONT_SIZE; ++i)
    {
        drawHeart(i * FONT_SIZE, 0, i, RED);
        drawHeart(i * FONT_SIZE, FONT_SIZE, i, PINK);
        drawHeart(i * FONT_SIZE, FONT_SIZE * 2, i, WHITE);
    }

    m_tileset_hearts.load(m_renderer, bitmap, FONT_SIZE, FONT_SIZE);

    // poison green (docs/plans/poison-damage-plan.md phase 5): the heart
    // rows are solid color glyphs built above -- bake a fixed RED->GREEN
    // mask variant; no colormap data involved
    m_tileset_hearts.cacheMask(m_renderer, COLOR_POISON, [](uint32_t &color) {
        if (color == RED)
            color = GREEN;
    });
}

void EngineHW::drawHealthBar(const bool isPlayerHurt)
{
    constexpr const int RED_HEARTS = 0;
    constexpr const int PINK_HEARTS = FONT_SIZE + 1;
    constexpr const int WHITE_HEARTS = PINK_HEARTS * 2;

    uint32_t baseID = RED_HEARTS;
    if (m_game->isGodMode())
    {
        baseID = WHITE_HEARTS;
    }
    else if (isPlayerHurt)
    {
        baseID = PINK_HEARTS;
    }

    // poison green (docs/plans/poison-damage-plan.md phase 5): tint the
    // red-heart row via the baked [poison] colormap variant instead of a
    // fourth asset row; lowest priority, mirrors the SW chain
    const ColorMask colorMask = !m_game->isGodMode() && !isPlayerHurt && m_game->isPoisoned()
                                    ? COLOR_POISON
                                    : COLOR_NOCHANGE;

    // draw health bar
    CGame &game = *m_game;
    int step = FONT_SIZE;
    const int maxHealth = game.maxHealth() / 2 / FONT_SIZE;
    int health = game.health() / 2;
    int bx = 2;
    int by = getHeight() - 12;
    // "HP" label mirrors the heart-row state color (god/hurt/poison chain)
    const Color hpLabel = game.isGodMode()    ? WHITE
                          : isPlayerHurt      ? PINK
                          : game.isPoisoned() ? GREEN
                                              : RED;
    drawFont(bx, by, " HP ", hpLabel);
    bx += 4 * FONT_SIZE;
    for (int i = 0; i < maxHealth; ++i)
    {
        auto hearts = health > 0 ? std::min(health, static_cast<int>(FONT_SIZE)) : 0;
        const Tile *tile = m_tileset_hearts.getTile(hearts + baseID, colorMask);
        if (tile)
            drawTile(tile, bx, by);
        bx += FONT_SIZE;
        health -= step;
    }
}

void EngineHW::drawKeys()
{
    CGame &game = *m_game;
    const int y = getHeight() - TILE_SIZE;
    int x = getWidth() - TILE_SIZE;
    const CGame::userKeys_t &keys = game.keys();
    for (size_t i = 0; i < CGame::MAX_KEYS; ++i)
    {
        const uint8_t &k = keys.tiles[i];
        const uint8_t &u = keys.indicators[i];
        if (k)
        {
            // add visual sfx for key pickup
            const Tile *tile = m_tileset_tiles.getTile(k);
            if (!tile)
                continue; // crafted save with bogus key tile id
            SDL_Texture *texture = tile->texture;
            if (u == CGame::MAX_KEY_STATE)
            {
                // all white
                SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_MOD); // multiply blend
                SDL_SetTextureColorMod(texture, 255, 255, 255);      // make RGB = 1.0
                SDL_SetTextureAlphaMod(texture, 255);                // keep alpha as is
                drawTile(tile, x, y);
                SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
            }
            else if (u)
            {
                // fade in
                uint8_t mod = 2 << u;
                SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
                SDL_SetTextureColorMod(texture, mod, mod, mod);
                // SDL_SetTextureAlphaMod(texture, mod);
                drawTile(tile, x, y);
                SDL_SetTextureColorMod(texture, 255, 255, 255);
                //   SDL_SetTextureAlphaMod(texture, 255);
            }
            else
            {
                // normal
                drawTile(tile, x, y);
            }
            x -= TILE_SIZE;
        }
    }
    if ((m_ticks >> 1) & 1)
        game.decKeyIndicators();
}

// combat-cues B3: pendingFx charge-glow lookups. pendingFx holds only the
// handful of live windups, so a linear scan per sprite is fine.
// ponytail: bucket by tile if windups ever get numerous.
static const CGame::pendingFx_t *glowAtTile(const std::vector<CGame::pendingFx_t> &pending,
                                            const int tx, const int ty)
{
    for (const CGame::pendingFx_t &p : pending)
        if (p.glowColor != TELEGRAPH_NONE && p.glowCaster < 0 && p.tileX == tx && p.tileY == ty)
            return &p;
    return nullptr;
}

static const CGame::pendingFx_t *glowForBoss(const std::vector<CGame::pendingFx_t> &pending,
                                             const int idx)
{
    for (const CGame::pendingFx_t &p : pending)
        if (p.glowColor != TELEGRAPH_NONE && p.glowCaster == idx)
            return &p;
    return nullptr;
}

// boss-phases M4b addendum: locked teleport tell (tileX >= 0) whose
// silhouette window is showing at the landing tile
static const CGame::pendingFx_t *silhouetteForBoss(
    const std::vector<CGame::pendingFx_t> &pending, const int idx)
{
    for (const CGame::pendingFx_t &p : pending)
        if (p.effectId == CGame::TELEPORT_TELL && p.tileX >= 0 && p.glowCaster == idx)
            return &p;
    return nullptr;
}

void EngineHW::drawViewPortDynamic()
{
    const CMap *map = &m_game->getMap();
    // HW keeps its own state sources (EngineState snapshot + Engine view
    // size); only the math is shared with the SW pass (dynamic viewport plan
    // Step 1).
    const viewGeometry_t g = calcViewGeometry(m_state.m_cx, m_state.m_cy,
                                              getWidth(), getHeight(),
                                              map->width(), map->height());

    // screen shake (feedback-cues phase 1, G1): deterministic offset from
    // camera-clock parity (Engine::calcShake, shared with the SW pass)
    int sx = 0, sy = 0;
    calcShake(m_game->statsConst().at(S_SHAKE_MAGNITUDE),
              m_game->statsConst().at(S_SHAKE_TIMER),
              m_game->statsConst().at(S_TIME_TAKEN), sx, sy);
    m_viewShakeX = sx;
    m_viewShakeY = sy;

    const int layerCount = (int)map->layerCount();
    std::vector<overlay_t> overlays;
    for (int i = layerCount - 1; i >= 0; --i)
    {
        const CLayer *layer = map->getLayer(i);
        if (!layer)
            continue;
        // per-layer visible extents (dynamic viewport plan Step 3): replaces
        // the per-row edge breaks
        const int visCols = std::min(g.viewCols, layer->width() - g.mx);
        const int visRows = std::min(g.viewRows, layer->height() - g.my);
        int py = (g.oy ? -g.halfOffset : 0) + sy;
        for (int y = 0; y < visRows; ++y)
        {
            int px = (g.ox ? -g.halfOffset : 0) + sx;
            for (int x = 0; x < visCols; ++x)
            {
                const uint16_t tileID = layer->at(x + g.mx, y + g.my);
                drawViewPortInner(overlays, layer, tileID, px, py);
                px += TILE_SIZE;
            }
            py += TILE_SIZE;
        }
    }

    /////////////////////////////////////////////////////////////////////////////
    // player and plain-tile actors (crushers, boulders, bullets, ghosts,
    // vamps, barrels...) are no longer stamped in the main layer (P0): they
    // draw here, holding the old tile-pass slot below fx-back; special-case
    // mobs and sfx keep the overlay slot below.

    std::vector<sprite_t> sprites;
    gatherActors(sprites, *m_game, m_game->getMap(), g.cols, g.rows,
                 {.mx = g.mx, .ox = g.ox, .my = g.my, .oy = g.oy});

    const CActor &player = m_game->playerConst();
    // P3: gather/draw on the world-px draw position (transit may trail the
    // committed cell one tile, same rule as gatherActors)
    const bool playerInView =
        player.isWithin(g.mx, g.my, g.mx + g.cols + g.ox, g.my + g.rows + g.oy) ||
        ((player.pxDrawX() >> 4) >= g.mx && (player.pxDrawX() >> 4) <= g.mx + g.cols + g.ox &&
         (player.pxDrawY() >> 4) >= g.my && (player.pxDrawY() >> 4) <= g.my + g.rows + g.oy);
    if (playerInView)
    {
        if (const Tile *tile = player2Frame())
        {
            int px, py;
            spritePxOrigin(g, player.pxDrawX(), player.pxDrawY(), px, py);
            px += sx;
            py += sy;
            drawTile(tile, px, py);
        }
    }

    for (const auto &sprite : sprites)
    {
        if (m_animator->isSpecialCase(sprite.tileID))
            continue; // special cases draw after fx-back below
        // actor freeze mechanic (M1): hold the frame on screen, grey it out
        const ColorMask mask = sprite.frozen ? COLOR_GRAYSCALE : COLOR_NOCHANGE;
        const uint16_t j = sprite.heldAnim != 0xffff
                               ? sprite.heldAnim
                               : m_animator->at(sprite.tileID);
        const Tile *tile = j == CAnimator::NO_ANIMZ
                               ? m_tileset_tiles.getTile(sprite.tileID, mask)
                               : m_tileset_animz.getTile(j, mask);
        if (!tile)
            continue; // BUG-C8 guard mirrors the tile pass
        int px, py;
        spritePxOrigin(g, sprite.x, sprite.y, px, py);
        px += sx;
        py += sy;
        drawTile(tile, px, py);
        // charge glow (combat-cues B3): windup tells pulse the shooter sprite
        if (const CGame::pendingFx_t *glow =
                glowAtTile(m_game->pendingFx(), sprite.x >> 4, sprite.y >> 4))
            drawGlowBlit(tile, px, py, glow->glowColor, glow->ticks);
    }

    // fx view origin g.fxLeft/g.fxTop: spec R2, see calcViewGeometry
    // (shake: the origin is subtracted in drawFx, so shifting it by -s
    // moves the content by +s; covers the scheduled red-tile telegraph)
    drawFx(false, g.fxLeft - sx, g.fxTop - sy);

    for (const auto &sprite : sprites)
    {
        // special case animations
        if (!m_animator->isSpecialCase(sprite.tileID))
            continue; // plain actors drew above fx-back
        const Tile *tile = calcSpecialFrame(sprite);
        if (!tile)
            continue; // BUG-C8 guard mirrors the SW pass
        int px, py;
        spritePxOrigin(g, sprite.x, sprite.y, px, py);
        px += sx;
        py += sy;
        drawTile(tile, px, py);
        if (const CGame::pendingFx_t *glow =
                glowAtTile(m_game->pendingFx(), sprite.x >> 4, sprite.y >> 4))
            drawGlowBlit(tile, px, py, glow->glowColor, glow->ticks);
    }

    drawFx(true, g.fxLeft - sx, g.fxTop - sy);

    for (const auto &overlay : overlays)
        drawTile(overlay.tile, overlay.x + sx, overlay.y + sy);

    // draw Bosses
    drawBossses(m_state.m_cx, m_state.m_cy, g.maxCols * CBoss::BOSS_GRANULAR_FACTOR, g.maxRows * CBoss::BOSS_GRANULAR_FACTOR);
    // generic ambient particule fx (particle-fx-plan.md): frontmost, glued
    // to the shaking viewport
    drawParticuleFx(sx, sy);
    m_viewShakeX = 0;
    m_viewShakeY = 0;

    // locked-door bump flash (feedback-cues phase 1, A2): parity-tick blink
    // (6-tick timer -> ~3 visible paints), glued to the shaking viewport
    if (m_game->statsConst().at(S_BUMP_TIMER) && (m_ticks & 1))
    {
        const int bx = m_game->statsConst().at(S_BUMP_X);
        const int by = m_game->statsConst().at(S_BUMP_Y);
        if (bx >= g.mx && bx < g.mx + g.viewCols &&
            by >= g.my && by < g.my + g.viewRows)
        {
            const int px = (bx - g.mx) * TILE_SIZE + (g.ox ? -g.halfOffset : 0) + sx;
            const int py = (by - g.my) * TILE_SIZE + (g.oy ? -g.halfOffset : 0) + sy;
            const SDL_FRect cell{px * SCALEF, py * SCALEF,
                                 SCALEF * (int)TILE_SIZE, SCALEF * (int)TILE_SIZE};
            SDL_BlendMode oldMode;
            SDL_GetRenderDrawBlendMode(m_renderer, &oldMode);
            SDL_SetRenderDrawBlendMode(m_renderer, SDL_BLENDMODE_BLEND);
            drawRect(m_renderer, cell, SColor::RED_BUMP, true);
            SDL_SetRenderDrawBlendMode(m_renderer, oldMode);
        }
    }
}

// Generic ambient particule fx (particle-fx-plan.md): stateless tick-derived
// positions in screen space, frontmost, glued to the shaking viewport.
// Filled rects only -- no art asset.
void EngineHW::drawParticuleFx(const int sx, const int sy)
{
    const ParticuleFxDef *def = getParticuleFxDef(m_game->particuleFx());
    if (!def)
        return;
    const int viewW = getWidth();
    const int viewH = getHeight();
    for (uint16_t i = 0; i < def->count; ++i)
    {
        int px, py;
        uint8_t ph, dim;
        const ParticuleFxDef &row = particuleFxRow(*def, i);
        particuleFxPos(row, i, m_ticks, viewW, viewH, px, py, ph, dim);
        const SDL_Color color = SColor::toSColor(particuleFxShade(row, dim));
        const SDL_FRect rect{(px + sx) * SCALEF, (py + sy) * SCALEF,
                             SCALEF * row.w, SCALEF * ph};
        drawRect(m_renderer, rect, color, true);
    }
}

// level transition overlay (docs/plans/level-transition-fx-plan.md Steps
// 3-4): MM-style shutter slats or BD-style scatter dissolve over the
// playfield, driven by the mixin's frozen-window countdown. Game-unit
// coords scaled by SCALEF, same convention as drawTile; the field cover
// spans the full logical view and is painted after the HUD passes so a
// covered window is a plain black screen (see drawScreen).
void EngineHW::drawScreenFx()
{
    const ScreenFx fx = screenFx();
    if (fx == FX_NONE || m_state.m_countdown <= 0)
        return;
    const bool closing = m_state.m_fxClosing;
    const int total = screenFxTicks(!closing);
    if (total <= 0)
        return;
    const int elapsed = total - m_state.m_countdown;
    const int W = getWidth();
    const int H = getHeight();

    if (fx == FX_SHUTTER)
    {
        // blinds: prog/total = covered fraction (grows closing, shrinks opening)
        const int slats = screenFxSlats(); // >= 1 (knob clamped)
        const int prog = closing ? elapsed : total - elapsed;
        for (int s = 0; s < slats; ++s)
        {
            const int y0 = (H * s) / slats;
            const int y1 = (H * (s + 1)) / slats;
            const int coverH = (int)((int64_t)(y1 - y0) * prog / total);
            if (coverH <= 0)
                continue;
            // closing sweeps downward, opening retracts upward
            const int y = closing ? y0 : y1 - coverH;
            const SDL_FRect rect{0, (float)(y * SCALEF),
                                 (float)(W * SCALEF), (float)(coverH * SCALEF)};
            drawRect(m_renderer, rect, SColor::BLACK, true);
        }
        return;
    }

    // FX_DISSOLVE: screen-grid scatter (same full-view extent as the
    // shutter cover, so edge tiles can never leak through); the per-cell
    // pass index comes from the per-row permutations (fx-local seed =
    // level, never g_randomz). Window ticks map linearly onto the cols
    // discrete steps so the configured window length alone controls pacing.
    const int rows = std::max(1, (H + (int)TILE_SIZE - 1) / (int)TILE_SIZE);
    const int cols = std::max(1, (W + (int)TILE_SIZE - 1) / (int)TILE_SIZE);
    const int level = m_game->level();
    if (rows != m_fxRows || cols != m_fxCols || level != m_fxLevel)
    {
        // ponytail: rebuilds on a mid-window resize; one stale frame is
        // invisible at these sizes
        m_fxRows = rows;
        m_fxCols = cols;
        m_fxLevel = level;
        buildFxPermutations(rows, cols, (uint32_t)level * 7919u + 12345u,
                            m_fxCoverPass, m_fxRevealPass);
    }

    bool churn = false;
    int pass = 0;
    if (closing)
    {
        const int coverTicks = screenFxDissolveCoverTicks(); // >= 1 (knob clamped)
        churn = elapsed >= coverTicks;
        pass = (int)((int64_t)std::min(elapsed, coverTicks) * cols / coverTicks);
    }
    else
    {
        pass = (int)((int64_t)elapsed * cols / total);
    }

    if (churn)
    {
        // fully covered hold: plain black; optional cover-tile stand-in
        // (scrolling dark rows), off by default
        const SDL_FRect full{0, 0, (float)(W * SCALEF), (float)(H * SCALEF)};
        drawRect(m_renderer, full, SColor::BLACK, true);
        if (screenFxChurnAnim())
        {
            const int off = (int)(m_ticks & 3);
            for (int y = off; y < H; y += 4)
            {
                const SDL_FRect line{0, (float)(y * SCALEF), (float)(W * SCALEF), SCALEF};
                drawRect(m_renderer, line, SColor::DARKGRAY, true);
            }
        }
        return;
    }

    const std::vector<uint16_t> &pattern = closing ? m_fxCoverPass : m_fxRevealPass;
    if (pattern.size() < (size_t)rows * cols)
        return; // BUG-C8-style guard: no pattern for this geometry yet
    for (int row = 0; row < rows; ++row)
    {
        for (int col = 0; col < cols; ++col)
        {
            const int p = pattern[(size_t)row * cols + col];
            // closing: cell is covered once its pass arrived;
            // opening: cell stays covered until its reveal pass arrives
            const bool covered = closing ? (p < pass) : (p >= pass);
            if (!covered)
                continue;
            const SDL_FRect cell{SCALEF * (col * (int)TILE_SIZE),
                                 SCALEF * (row * (int)TILE_SIZE),
                                 SCALEF * (int)TILE_SIZE, SCALEF * (int)TILE_SIZE};
            drawRect(m_renderer, cell, SColor::BLACK, true);
        }
    }
}

void EngineHW::drawGlowBlit(const Tile *tile, const int x, const int y, const uint8_t color,
                            const int ttl, const SDL_FlipMode flip)
{
    // charge glow: additive re-blit of the actor's own texture (HUD-key
    // blend-mod pattern); blink period = remaining windup ticks, so the
    // pulse accelerates as the strike lands. Addendum 2026-12-13: YELLOW is
    // now the sole bullet/special1 warning — Stellar-Blade-style hard pulse:
    // gold-white tint, fixed fast 2-tick beat, near-full on-phase doubled
    // (two additive blits stack).
    SDL_Texture *texture = tile->texture;
    SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_ADD);
    const bool yellow = (color == TELEGRAPH_YELLOW);
    SDL_SetTextureColorMod(texture, 255, yellow ? 236 : 64, yellow ? 150 : 64);
    const bool on = yellow ? ((m_ticks >> 1) & 1)
                           : ((m_ticks / std::max(ttl, 1)) & 1);
    SDL_SetTextureAlphaMod(texture, yellow ? (on ? 0xF0 : 0x50) : (on ? 0x80 : 0x30));
    drawTile(tile, x, y, flip);
    if (yellow && on)
        drawTile(tile, x, y, flip);                        // stacked blit doubles the on-phase
    SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND); // tiles draw in BLEND
    SDL_SetTextureColorMod(texture, 255, 255, 255);
    SDL_SetTextureAlphaMod(texture, 255);
}

void EngineHW::drawFx(const bool front, const int viewLeft, const int viewTop)
{
    if (m_tileset_fx.tileCount() == 0 && m_tileset_animz.tileCount() == 0)
        return;
    const fxView_t view{viewLeft, viewTop, viewLeft + getWidth(), viewTop + getHeight()};
    std::vector<fxDraw_t> draws;
    m_game->getFxToDraw(view, front, draws);
    for (const auto &draw : draws)
    {
        if (draw.telegraphColor != TELEGRAPH_NONE)
        {
            // telegraph marker (combat-cues Track V): severity-tinted pvfx
            // target-mark loop (red/yellow sheet rows) centred on the target
            // tile, drawn under the fx frame
            const uint16_t base = draw.telegraphColor == TELEGRAPH_YELLOW
                                      ? FX_TARGET_MARK_YELLOW_BASEID
                                      : FX_TARGET_MARK_RED_BASEID;
            const Tile *mark = m_tileset_fx.getTile(
                static_cast<uint16_t>(base + ((m_ticks >> 2) % FX_TARGET_MARK_RED_FRAMES)));
            if (mark)
            {
                const int px = draw.ox * TILE_SIZE + TILE_SIZE / 2 - viewLeft -
                               static_cast<int>(mark->rect.w) / 2;
                const int py = draw.oy * TILE_SIZE + TILE_SIZE / 2 - viewTop -
                               static_cast<int>(mark->rect.h) / 2;
                drawTile(mark, px, py);
            }
            else
            {
                // sheet predates the marker bake: 25% severity-colour rect
                SDL_BlendMode oldMode;
                SDL_GetRenderDrawBlendMode(m_renderer, &oldMode);
                SDL_SetRenderDrawBlendMode(m_renderer, SDL_BLENDMODE_BLEND);
                const SDL_FRect rect{static_cast<float>((draw.ox * TILE_SIZE - viewLeft) * SCALE),
                                     static_cast<float>((draw.oy * TILE_SIZE - viewTop) * SCALE),
                                     static_cast<float>(TILE_SIZE * SCALE),
                                     static_cast<float>(TILE_SIZE * SCALE)};
                const SDL_Color color =
                    draw.telegraphColor == TELEGRAPH_YELLOW ? SDL_Color{255, 255, 0, 64}
                                                            : SDL_Color{255, 0, 0, 64};
                drawRect(m_renderer, rect, color, true);
                SDL_SetRenderDrawBlendMode(m_renderer, oldMode);
            }
            continue; // hint-only entry: no fx frame yet
        }
        // classic sfx hosts index the animz tileset (FxSheet); everything
        // else the sfx.png tileset
        const Tile *tile = draw.sheet == FX_SHEET_ANIMZ
                               ? m_tileset_animz.getTile(draw.frameID)
                               : m_tileset_fx.getTile(draw.frameID);
        if (!tile)
            continue;
        // logical px: drawTile applies SCALE (spec R2)
        drawTile(tile, draw.x - static_cast<int>(tile->rect.w) / 2 - viewLeft,
                 draw.y - static_cast<int>(tile->rect.h) / 2 - viewTop);
    }
}

void EngineHW::drawBossses(const int mx, const int my, const int sx, const int sy)
{
    auto printRect = [](const rect_t &rect, const std::string_view &name) {
        LOGI("%s (%d, %d) w:%d h: %d", name.data(), rect.x, rect.y, rect.width, rect.height);
    };

    (void)printRect;

    constexpr int GRID_SIZE = 8;
    constexpr int PHASE_FX = 7; // P3-C: flash countdown; odd = lit

    // bosses are drawn on a 8x8 grid overlayed on top of the regular 16x16
    // grid; index iteration: the boss-list index keys charge-glow entries
    const std::vector<CBoss> &bosses = m_game->bosses();
    // P3-C phase-break flash (docs/plans/professional-ui-ux-plan.md §6 F10):
    // snapshot each boss's combat phase before the draw loop, so gated and
    // hidden bosses still refresh their snapshot; a rise across a
    // `phase switch at` threshold arms a sugarFx-style countdown (set on the
    // arm frame, decayed on updateNow frames) that blinks the gauge outline.
    // The boss-list index keys the slots, capped at BOSS_FX_MAX.
    // Mirror of EngineSW::drawBossses.
    const bool updateNow = ((m_ticks >> 1) & 1);
    for (size_t bi = 0; bi < bosses.size() && bi < static_cast<size_t>(BOSS_FX_MAX); ++bi)
    {
        const int ph = bosses[bi].phase();
        const int8_t snap = m_visualStates.bossPhase[bi];
        // 0 = not-seen sentinel: phase() is 1-based, first sight never flashes
        if (snap != 0 && ph > snap)
            m_visualStates.bossPhaseFx[bi] = PHASE_FX;
        else if (updateNow && m_visualStates.bossPhaseFx[bi])
            --m_visualStates.bossPhaseFx[bi];
        m_visualStates.bossPhase[bi] = static_cast<int8_t>(ph);
    }
    // one static hp bar at a time (plan docs/plans/new_boss_hp_bar_style.md
    // §3b): frame-local ownership, decided in collection order below
    bool staticBarTaken = false;
    for (size_t bi = 0; bi < bosses.size(); ++bi)
    {
        const CBoss &boss = bosses[bi];
        // don't draw hidden bosses (Corpses stay drawn: show_corps)
        if (boss.isHidden())
            continue;

        TileSet *tileset = nullptr;
        if (boss.data()->sheet == 0)
        {
            tileset = &m_tileset_sheet0;
        }
        else if (boss.data()->sheet == 1)
        {
            tileset = &m_tileset_sheet1;
        }
        else if (boss.data()->sheet == 2)
        {
            tileset = &m_tileset_sheet2;
        }
        else
        {
            LOGE("invalid sheet: %d", boss.data()->sheet);
            continue;
        }

        const int num = boss.currentFrame();
        const Tile *tile = tileset->getTile(num);
        if (!tile)
            continue;

        // static-bar ownership (plan new_boss_hp_bar_style §3b): the first
        // living static boss in collection order owns the screen-fixed bar;
        // Death/Corpse release it so the next living static boss takes over
        // (ruling 2026-12-27); later static bosses fall back to the default
        // boss-riding layout. Bosses skipped above (hidden, bad sheet/frame)
        // never reach here and never take ownership.
        const bool staticBar =
            !staticBarTaken && boss.data()->hp_bar_style == BossData::HP_BAR_STATIC &&
            boss.state() != CBoss::BossState::Death && boss.state() != CBoss::BossState::Corpse;
        staticBarTaken = staticBar;

        // shared draw plan: aims-3 mirror anchor + rects + cull
        // (Engine::planBossDraw, identity_reconciliation.md §2.2 gather)
        const bossDraw_t draw =
            planBossDraw(boss, (int)tile->rect.w, (int)tile->rect.h, mx, my, sx, sy, staticBar);

        if (draw.visible)
        {
            if (draw.mirrored)
                boss.warnAsymAnchor((int)tile->rect.w, GRID_SIZE);
            const int x = draw.bRect.x - draw.sRect.x;
            const int y = draw.bRect.y - draw.sRect.y;
            // draw boss (shake offset via m_viewShakeX/Y, set around
            // drawViewPortDynamic; HUD-style extras below stay stable)
            drawTile(tile, x + m_viewShakeX, y + m_viewShakeY,
                     draw.mirrored ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE);
            // charge glow (combat-cues B3): skill windup / bullet muzzle cast
            if (const CGame::pendingFx_t *glow =
                    glowForBoss(m_game->pendingFx(), static_cast<int>(bi)))
                drawGlowBlit(tile, x + m_viewShakeX, y + m_viewShakeY, glow->glowColor,
                             glow->ticks,
                             draw.mirrored ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE);
        }

        // boss-phases M4b addendum: teleport-arrival silhouette. A locked
        // teleport tell (tileX >= 0) previews the boss at the landing tile,
        // flashing red/yellow on a hard 2-tick beat, until the jump.
        if (const CGame::pendingFx_t *sil =
                silhouetteForBoss(m_game->pendingFx(), static_cast<int>(bi)))
        {
            const hitbox_t &hb = boss.data()->anchorBox();
            // the preview rides the body like the sprite cell (plan
            // arachine-pivot-anchor-plan.md §3)
            const hitbox_t d = boss.aimAnchorShift(boss.getAim());
            const int gran = boss.getGranularFactor();
            const int bx = sil->tileX * gran;
            const int by = sil->tileY * gran;
            const int bLeft = GRID_SIZE * (bx - hb.x + d.x);
            int silX = (draw.mirrored ? GRID_SIZE * (2 * bx + hb.width + 2 * d.x) - bLeft
                                      : bLeft) -
                       static_cast<int>(draw.sRect.x);
            const int silY = GRID_SIZE * (by - hb.y + d.y) - static_cast<int>(draw.sRect.y);
            if (silX + static_cast<int>(tile->rect.w) > 0 && silY + static_cast<int>(tile->rect.h) > 0 &&
                silX < static_cast<int>(draw.sRect.width) && silY < static_cast<int>(draw.sRect.height))
                drawGlowBlit(tile, silX + m_viewShakeX, silY + m_viewShakeY,
                             ((sil->ticks >> 1) & 1) ? TELEGRAPH_YELLOW : TELEGRAPH_RED,
                             sil->ticks,
                             draw.mirrored ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE);
        }

        // draw_walkbox debug overlay (bosses.ini): green outline of the
        // canMove probe box; the renderer clips off-view rects
        if (draw.wbVisible)
        {
            const SDL_FRect wb{
                (draw.wbRect.x - draw.sRect.x) * SCALEF,
                (draw.wbRect.y - draw.sRect.y) * SCALEF,
                draw.wbRect.width * SCALEF,
                draw.wbRect.height * SCALEF};
            drawRect(m_renderer, wb, SColor::GREEN, false);
        }

        // skip drawing the healthbar and name
        if (!boss.data()->show_details)
            continue;

        // Hp Rect: the fill width keys off the drawn gauge width (64px
        // default, 192px static) so both styles share one formula
        const float hpRatio = (float)boss.maxHp() / draw.hRect.width;
        // static-bar first-sight latch (plan docs/plans/new_boss_hp_bar_style.md
        // §3c, sw mirror): the fixed bar stays hidden until the sprite first
        // comes into view, then stays up while the boss walks off-camera
        // ("always present" after introduction, ruling 2026-12-27). Slots
        // past BOSS_FX_MAX are untrackable: those bars keep the ungated
        // always-present behavior.
        if (bi < static_cast<size_t>(BOSS_FX_MAX) && draw.visible)
            m_visualStates.bossSeen[bi] = 1;
        const bool seen =
            bi >= static_cast<size_t>(BOSS_FX_MAX) || m_visualStates.bossSeen[bi] != 0;
        if (draw.hpVisible && (!staticBar || seen))
        {
            const float x = draw.hRect.x - draw.sRect.x;
            const float y = draw.hRect.y - draw.sRect.y;
            if (hpRatio <= 0.0f) // boss data with maxHp()==0: skip gauge (hp()/hpRatio would be inf)
                continue;
            // draw Boss Name: glyph scale matches the score line; the
            // static style frames the name ":: Boss Name ::" (ruling
            // 2026-12-27) and centers it on the bar (same screen center,
            // plan new_boss_hp_bar_style §3), the default keeps the bare
            // name at the bar's clamped x so the (now 2x-wide) name never
            // runs past the window edge. Name first (shadow pass under the
            // main pass), gauge over it: the bar paints over the shadow's
            // +2/+2 overlap on its top row (ruling 2026-12-27)
            char nameBuf[32]; // MAX_NAME_LENGTH 16 + ":: "/" ::" + NUL
            const char *nameStr = boss.name();
            if (staticBar)
            {
                snprintf(nameBuf, sizeof(nameBuf), ":: %s ::", boss.name());
                nameStr = nameBuf;
            }
            const float nameW = static_cast<float>(std::strlen(nameStr)) * static_cast<float>(FONT_SIZE);
            const float nxC = staticBar ? x + (static_cast<float>(draw.hRect.width) - nameW) / 2.0f
                                        : x;
            const float nx = std::clamp(nxC, 0.0f, std::max(0.0f, static_cast<float>(draw.sRect.width) - nameW));
            // static style: 2px breathing room between name and gauge
            // (ruling 2026-12-27); default keeps the name flush on the bar
            const float nameY = y - static_cast<float>(FONT_SIZE) - (staticBar ? 2.0f : 0.0f);
            // BLACK drop-shadow pass at +2/+2 (title-scroller precedent,
            // dualcolor-title-font brief); stays single-color under dual
            // glyphs
            m_font.drawText(m_renderer, nameStr, SColor::toSColor(BLACK),
                            nullptr, (nx + 2.0f) * SCALE, (nameY + 2.0f) * SCALE, SCALE, SCALE, false, nullptr);
            m_font.drawText(m_renderer, nameStr, SColor::toSColor(boss.data()->color_name),
                            nullptr, nx * SCALE, nameY * SCALE, SCALE, SCALE, false,
                            fontDualTop(boss.data()->color_name));

            // gauge over the name: bg, fill, phase ticks, outline
            SDL_FRect rect{x * SCALEF, y * SCALEF, draw.hRect.width * SCALEF, draw.hRect.height * SCALEF};
            SDL_FRect rectH{x * SCALEF, y * SCALEF, static_cast<int>(boss.hp() / hpRatio) * SCALEF, draw.hRect.height * SCALEF};
            // low-hp shift: the same 25% rule as the player low-health pulse
            const Color barColor = boss.hp() * 4 <= boss.maxHp() ? RED : boss.data()->color_hp;
            drawRect(m_renderer, rect, SColor::BLACK, true);
            drawRect(m_renderer, rectH, SColor::toSColor(barColor), true);
            // phase boundary ticks: 1-unit dark marks at each `phase switch
            // at` threshold (boss-phases plan); integer grid math keeps them crisp
            for (int i = 0; i < boss.data()->phaseCount; ++i)
            {
                const int txi = draw.hRect.x + draw.hRect.width * boss.data()->phasePct[i] / 100 - draw.sRect.x;
                drawRect(m_renderer, SDL_FRect{static_cast<float>(txi) * SCALEF, y * SCALEF, SCALEF, draw.hRect.height * SCALEF},
                         SColor::toSColor(DARKGRAY), true);
            }
            // P3-C: the phase-break flash blinks the outline yellow/white
            // (fx odd = lit); WHITE otherwise
            const uint8_t phaseFx =
                bi < static_cast<size_t>(BOSS_FX_MAX) ? m_visualStates.bossPhaseFx[bi] : 0;
            drawRect(m_renderer, rect, SColor::toSColor((phaseFx & 1) ? YELLOW : WHITE), false);
        }
    }
}

void EngineHW::fazeScreen(int str)
{
    // save default
    SDL_BlendMode oldMode = 0;
    SDL_GetRenderDrawBlendMode(m_renderer, &oldMode);

    SDL_SetRenderDrawBlendMode(m_renderer, SDL_BLENDMODE_BLEND);
    SDL_Color color{0, 0, 0, static_cast<Uint8>(str)}; // default: 0xef
    SDL_FRect rect{0, 0, getWidth() * SCALEF, getHeight() * SCALEF};
    drawRect(m_renderer, rect, color, true);

    // restore
    SDL_SetRenderDrawBlendMode(m_renderer, oldMode);
}

void EngineHW::flashScreen()
{
    // save default
    SDL_BlendMode oldMode;
    SDL_GetRenderDrawBlendMode(m_renderer, &oldMode);

    SDL_SetRenderDrawBlendMode(m_renderer, SDL_BLENDMODE_ADD);
    SDL_SetRenderDrawColor(m_renderer, 255, 255, 255, 255);

    SDL_FRect rect{0, 0, getWidth() * SCALEF, getHeight() * SCALEF};
    SDL_RenderFillRect(m_renderer, &rect);

    // restore
    SDL_SetRenderDrawBlendMode(m_renderer, oldMode);
}

void EngineHW::updateColorMaps(const ColorMaps &colormaps)
{
    // update colodMasks
    m_tileset_users.cacheMask(m_renderer, COLOR_SUGARRUSH, [&colormaps](uint32_t &color) {
        const auto &colorMap = colormaps.sugarRush;
        if (auto it = colorMap.find(color); it != colorMap.end())
            color = it->second; //
    });

    m_tileset_users.cacheMask(m_renderer, COLOR_GODMODE, [&colormaps](uint32_t &color) {
        const auto &colorMap = colormaps.godMode;
        if (auto it = colorMap.find(color); it != colorMap.end())
            color = it->second; //
    });

    m_tileset_users.cacheMask(m_renderer, COLOR_RAGE, [&colormaps](uint32_t &color) {
        const auto &colorMap = colormaps.rage;
        if (auto it = colorMap.find(color); it != colorMap.end())
            color = it->second; //
    });

    m_tileset_users.cacheMask(m_renderer, COLOR_POISON, [&colormaps](uint32_t &color) {
        const auto &colorMap = colormaps.poison;
        if (auto it = colorMap.find(color); it != colorMap.end())
            color = it->second; //
    });
}

void EngineHW::drawRect(const rect_t &rect, const Color &color, const bool fill)
{
    const SDL_FRect drect{SCALEF * rect.x, SCALEF * rect.y, SCALEF * rect.width, SCALEF * rect.height};
    drawRect(m_renderer, drect, SColor::toSColor(color), fill);
}

SDL_Texture *EngineHW::createTexture(CFrame *frame)
{
    SDL_PropertiesID texProps = SDL_CreateProperties();
    SDL_SetNumberProperty(texProps, SDL_PROP_TEXTURE_CREATE_WIDTH_NUMBER, frame->width());
    SDL_SetNumberProperty(texProps, SDL_PROP_TEXTURE_CREATE_HEIGHT_NUMBER, frame->height());
    SDL_SetNumberProperty(texProps, SDL_PROP_TEXTURE_CREATE_FORMAT_NUMBER, SDL_PIXELFORMAT_ABGR8888);
    SDL_Texture *texture = SDL_CreateTextureWithProperties(m_renderer, texProps);
    SDL_DestroyProperties(texProps);

    if (!texture)
        return nullptr;

    int pitch = frame->width() * sizeof(uint32_t); // 4 bytes per pixel
    if (!SDL_UpdateTexture(texture, nullptr, frame->getRGB().data(), pitch))
    {
        std::cerr << "SDL_UpdateTexture failed: " << SDL_GetError() << "\n";
    }
    return texture;
}

CFrame *EngineHW::getFrame(const std::string &filepath)
{
    CFrame *frame = nullptr;
    auto set = std::make_unique<CFrameSet>();
    data_t data = AssetMan::read(filepath);
    if (!data.empty())
    {
        LOGI("reading %s", filepath.c_str());
        CFileMem mem;
        mem.replace(data.data(), data.size());
        if (set->extract(mem))
        {
            LOGI("extracted: %ld", set->getSize());
        }
        if (set->size())
            frame = set->removeAt(0);
    }
    else
    {
        LOGE("can't read: %s", filepath.c_str());
    }
    return frame;
}

int EngineHW::drawTitlePix(int offsetY)
{
    (void)offsetY;
    const size_t QUAD_COUNT = 4;
    if (ASSET_TITLESCREEN >= m_assetFiles.size())
        return 0;
    const float width = SCALEF * getWidth();
    const float height = SCALEF * getHeight();

    std::vector<float> quad;
    const auto &fields = m_assetFiles[ASSET_TITLESCREEN];
    for (size_t i = 1; i < fields.size() && quad.size() < QUAD_COUNT; ++i)
        quad.push_back(std::atof(fields[i].c_str()));

    SDL_FRect src_low = {};
    SDL_FRect *src = nullptr;
    if (quad.size() == QUAD_COUNT)
    {
        src_low = {
            quad[0], //(float)284,
            quad[1], //(float)26,
            quad[2], //(float)824,
            quad[3], //(float)619,
        };
        if (width <= 1024)
            src = &src_low;
    }

    SDL_FRect dst = {
        (float)0,
        (float)0,
        width,
        height,
    };

    SDL_RenderTexture(m_renderer, m_textureTitleScreen, src, &dst);
    return 0;
}

void EngineHW::drawSplash()
{
#define _F(_x_) static_cast<float>(_x_)
    const auto texture = m_textureSplash;
    if (!texture)
    {
        LOGW("drawSplash: no splash texture loaded; skipping");
        return;
    }
    const int h = getHeight() * SCALE;
    const int w = getWidth() * SCALE;
    const float logoH = LOGO_SCALE * _F(h); // scaled logo

    const float scaleY = _F(logoH) / _F(texture->h);
    const int x = (w - texture->w * scaleY) / 2;
    const int y = (h - logoH) / 2;
    SDL_FRect dst = {
        (float)x,
        (float)y,
        (float)(texture->w) * scaleY,
        (float)(texture->h) * scaleY,
    };

    const float brFactor = 255.f / 12;
    const int cur = SPLASH_DURATION - m_state.m_countdown;
    const float step = cur % 12;
    const int phase = cur / 12;
    float alphaMod = 0;

    switch (phase)
    {
    case 0:
        alphaMod = 0;
        break;
    case 1: // fade iu
        alphaMod = brFactor * step;
        break;
    case 2:
    case 3:
        alphaMod = 255;
        break;
    case 4: // fade out
        alphaMod = 255 - brFactor * step;
        break;
    case 5:
        alphaMod = 0;
        break;
    }

    SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
    SDL_SetTextureAlphaMod(texture, alphaMod);
    SDL_SetRenderDrawColorFloat(m_renderer, 0, 0, 0, 255);
    SDL_RenderClear(m_renderer);
    SDL_RenderTexture(m_renderer, texture, nullptr, &dst);
}