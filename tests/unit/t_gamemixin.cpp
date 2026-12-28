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
#include <cstring>
#include <filesystem>
#include <string>
#include <unordered_map>
#include "t_gamemixin.h"
#include "../../src/runtime.h"
#include "../../src/menu.h"
#include "../../src/menumanager.h"
#include "../../src/engine_sw.h"
#include "../../src/game.h"
#include "../../src/gamestats.h"
#include "../../src/states.h"
#include "../../src/statedata.h"
#include "../../src/events.h"
#include "../../src/actor.h"
#include "../../src/logger.h"
#include "../../src/shared/Frame.h"
#include "../../src/shared/FrameSet.h"
#include "../../src/shared/FileMem.h"
#include "../../src/map.h"
#include "../../src/maparch.h"
#include "../../src/animator.h"
#include "../../src/tilesdata.h"
#include "../../src/tilesdefs.h"
#include "../../src/animzdata.h"
#include "../../src/attr.h"
#include "../../src/valstore.h"
#include "../../src/chars.h"
#include "../../src/colormap.h"
#include "../../src/colormasks.h"
#include "../../src/boss.h"
#include "../../src/bossdata.h"
#include "../../src/gamesfx.h"

namespace fs = std::filesystem;

namespace
{
// CRuntime is default-constructible headless (see t_runtime); the mixin
// members under test are protected, so expose them through a subclass.
class TestRuntime : public CRuntime
{
public:
    TestRuntime()
    {
        // the headless host provides its own SW implementation object
        // (renderer split Step 7: hosts inject the scene backend).
        m_sw = std::make_unique<EngineSW>(*this);
        // pixel oracles call the concrete backend directly (renderer re-cut)
    }

    using CRuntime::clearScores;
    using CRuntime::eventHoldId;
    using CRuntime::getEventText;
    using CRuntime::manageCurrentEvent;
    using CRuntime::manageTimer;
    using CRuntime::moveCamera;
    using CRuntime::nextLevel;
    using CRuntime::rankUserScore;
    using CRuntime::INVALID;
    using CRuntime::MAX_SCORES;

    // Phase E: draw / input / save entry points
    using CRuntime::beginLevelIntro;
    using CRuntime::calcSpecialFrame;
    using CRuntime::cameraSpeed;
    using CRuntime::centerCamera;
    using CRuntime::clearKeyStates;
    using CRuntime::enableHiScore;
    using CRuntime::handleFunctionKeys;
    using CRuntime::handleFunctionKeys_Game;
    using CRuntime::handleFunctionKeys_General;
    using CRuntime::handleInputString;
    using CRuntime::handlePrompts;
    using CRuntime::read;
    using CRuntime::setSkill;
    using CRuntime::startCountdown;
    using CRuntime::whichButton;
    using CRuntime::write;

    // constants used by the fixture and assertions
    using CRuntime::CARET_SPEED;
    using CGameMixin::FONT_SIZE; // CRuntime shadows FONT_SIZE privately
    using CRuntime::GAME_MENU_COOLDOWN;
    using CRuntime::HEALTHBAR_CLASSIC;
    using CRuntime::HEALTHBAR_HEARTHS;
    using CRuntime::INDEX_PLAYER_DEAD;
    using CRuntime::INTRO_DELAY;
    using CRuntime::KEY_NO_REPETE;
    using CRuntime::KEY_REPETE_DELAY;
    using CRuntime::PLAYER_BOAT_FRAME;
    using CRuntime::PLAYER_DOWN_INDEX;
    using CRuntime::PLAYER_IDLE_BASE;
    using CRuntime::PLAYER_TOTAL_FRAMES;
    using CRuntime::TICK_RATE;
    using CRuntime::TILE_SIZE;
    using CRuntime::Y_STATUS;
    using CRuntime::Key_0;
    using CRuntime::Key_9;
    using CRuntime::Key_A;
    using CRuntime::Key_BackSpace;
    using CRuntime::Key_Enter;
    using CRuntime::Key_Escape;
    using CRuntime::Key_F1;
    using CRuntime::Key_F2;
    using CRuntime::Key_F3;
    using CRuntime::Key_F4;
    using CRuntime::Key_F9;
    using CRuntime::Key_F10;
    using CRuntime::Key_F11;
    using CRuntime::Key_F12;
    using CRuntime::Key_N;
    using CRuntime::Key_Period;
    using CRuntime::Key_Space;
    using CRuntime::Key_Y;
    using CRuntime::PROMPT_ERASE_SCORES;
    using CRuntime::PROMPT_HARDCORE;
    using CRuntime::PROMPT_LOAD;
    using CRuntime::PROMPT_NONE;
    using CRuntime::PROMPT_RESTART_GAME;
    using CRuntime::PROMPT_SAVE;
    using CRuntime::PROMPT_TOGGLE_MUSIC;
    using CRuntime::sprite_t;
    using CRuntime::cameraContext_t;
    using CRuntime::visualCues_t;
    // esc-back-ui pins (docs/plans/archive/esc-back-ui-plan.md §6): menu roles,
    // cooldown caps and the gamepad back button
    using CRuntime::BUTTON_START;
    using CRuntime::DEFAULT_OPTION_COOLDOWN;
    using CRuntime::MAX_OPTION_COOLDOWN;
    using CRuntime::MENU_ITEM_MUSIC_VOLUME;
    using CRuntime::MENU_ITEM_NEW_GAME;
    using CRuntime::MENU_ITEM_OPTIONS;
    using CRuntime::MENU_ITEM_SELECT_USER;

    int &event() { return m_currentEvent; }
    int &eventCountdown_() { return m_eventCountdown; }
    int &timer() { return m_timer; }
    uint32_t &ticks() { return m_ticks; }
    int &camX() { return m_cx; }
    int &camY() { return m_cy; }
    hiscore_t &scoreAt(int i) { return m_hiscores[i]; }
    int width_() { return getWidth(); }
    int height_() { return getHeight(); }

    CAnimator *animator_() { return m_animator; }
    std::vector<uint8_t> &fontData() { return m_fontData; }
    std::unique_ptr<CFrameSet> &tiles_() { return m_tiles; }
    std::unique_ptr<CFrameSet> &animz_() { return m_animz; }
    std::unique_ptr<CFrameSet> &users_() { return m_users; }
    std::unique_ptr<CFrameSet> &sheet0_() { return m_sheet0; }
    std::unique_ptr<CFrameSet> &fxSheet_() { return m_fxSheet; }
    std::unique_ptr<CFrameSet> &sheet1_() { return m_sheet1; }
    std::unique_ptr<CFrameSet> &uisheet_() { return m_uisheet; }
    std::unique_ptr<CFrameSet> &layerTiles_() { return m_layerTiles; }
    CGameUI &ui_() { return m_ui; }
    Prompt &prompt_() { return m_prompt; }
    bool &paused_() { return m_paused; }
    int &cooldown_() { return m_gameMenuCooldown; }
    int &musicMuted_() { return m_musicMuted; }
    int &playerFrameOffset_() { return m_playerFrameOffset; }
    int &healthRef_() { return m_healthRef; }
    int &countdown_() { return m_countdown; }
    int &healthBar_() { return m_healthBar; }
    bool &recordScore_() { return m_recordScore; }
    bool &hiscoreEnabled_() { return m_hiscoreEnabled; }
    bool &scoresLoaded_() { return m_scoresLoaded; }
    int &scoreRank_() { return m_scoreRank; }
    uint8_t &keyState_(int k) { return m_keyStates[k]; }
    uint8_t &keyRepeter_(int k) { return m_keyRepeters[k]; }
    visualStates_t &visual_() { return m_visualStates; }
    ColorMaps &colormaps_() { return m_colormaps; }
    void sugarMeter_(CFrame &bitmap, int bx) { sw().drawSugarMeter(bitmap, bx); }
    void bombMeter_(CFrame &bitmap, int bx, bool shimmer) { sw().drawBombMeter(bitmap, bx, shimmer); }

    EngineSW &sw() { return *m_sw; }

    // esc-back-ui pins (docs/plans/archive/esc-back-ui-plan.md §6): menu manager,
    // saved skill cursor, option cooldown and gamepad buttons
    MenuManager &menus_() { return *m_menus; }
    int &skillCursorSaved_() { return m_skillCursorSaved; }
    int &optionCooldown_() { return m_optionCooldown; }
    uint8_t &buttonState_(int b) { return m_buttonState[b]; }

    std::unique_ptr<EngineSW> m_sw;
};

bool checkMessage(TestRuntime &rt, int eventId, const std::string &line,
                  Color color, int baseY, const char *what)
{
    rt.event() = eventId;
    const auto msg = rt.getEventText(baseY);
    if (msg.lines[0] != line || msg.color != color || msg.baseY != baseY)
    {
        LOGE("test_gamemixin: %s: got '%s' color %d baseY %d", what,
             msg.lines[0].c_str(), (int)msg.color, msg.baseY);
        return false;
    }
    return true;
}

// --- Phase E fixture -------------------------------------------------------
// Solid-colour frames make every draw path deterministic: one known pixel
// colour per frame index. The font data is filled with 0xff so every glyph
// (including custom chars) renders as a solid FONT_SIZE block.
constexpr uint32_t solidColor(int i, int seed)
{
    const uint32_t r = 1 + (i * 7 + seed * 11) % 255;
    const uint32_t g = 1 + (i * 13 + seed * 17) % 255;
    const uint32_t b = 1 + (i * 29 + seed * 23) % 255;
    return 0xff000000u | (b << 16) | (g << 8) | r;
}

constexpr uint32_t fazFilter_(int shift)
{
    return (0xff >> shift) << 16 | (0xff >> shift) << 8 | 0xff >> shift;
}

constexpr uint32_t fadedColor(uint32_t c, int shift)
{
    return ((c >> shift) & fazFilter_(shift)) | 0xff000000u;
}

constexpr uint32_t grayColor(uint32_t c)
{
    uint32_t avg = ((c >> 16) & 0xff) + ((c >> 8) & 0xff) + (c & 0xff);
    avg /= 3;
    return (c & 0xff000000u) | avg * 0x010101u;
}

std::unique_ptr<CFrameSet> solidSet(int count, int w, int h, int seed)
{
    auto set = std::make_unique<CFrameSet>();
    for (int i = 0; i < count; ++i)
    {
        auto *frame = new CFrame(w, h);
        std::vector<uint32_t> rgb(w * h, solidColor(i, seed));
        frame->setRGB(rgb);
        set->add(frame);
    }
    return set;
}

void installFixture(TestRuntime &rt)
{
    // (0xFF - CHARS_CUSTOM + CHARS_CUSTOM_BASE + 1) glyph slots * FONT_SIZE
    rt.fontData().assign((0xff - 0x80 + 0x5f + 1) * TestRuntime::FONT_SIZE, 0xff);
    rt.tiles_() = solidSet(256, 16, 16, 1);
    rt.animz_() = solidSet(512, 16, 16, 2);
    rt.users_() = solidSet(TestRuntime::PLAYER_TOTAL_FRAMES * 4, 16, 16, 3);
    rt.uisheet_() = solidSet(3, 16, 48, 4);
    rt.layerTiles_() = solidSet(256, 16, 16, 7);
    rt.sheet0_() = solidSet(1024, 16, 16, 5);
    rt.sheet1_() = solidSet(1024, 16, 16, 6);
}

uint32_t px(const CFrame &f, int x, int y)
{
    return f.getPixelsConst()[(size_t)y * f.width() + x];
}

int nonBlack(const CFrame &f, int x0, int y0, int x1, int y1)
{
    int count = 0;
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x)
            if (px(f, x, y) != BLACK)
                ++count;
    return count;
}

bool fail(const char *what)
{
    LOGE("test_gamemixin: FAILED %s", what);
    return false;
}
}

// --- Phase E: drawing primitives -------------------------------------------
bool test_gamemixin_primitives()
{
    TestRuntime rt;
    installFixture(rt);
    CFrame bmp(64, 64);

    // 0xff glyph bytes => solid 8x8 block per char
    bmp.fill(BLACK);
    rt.sw().drawFont(bmp, 0, 0, "A", WHITE);
    if (px(bmp, 0, 0) != WHITE || px(bmp, 7, 7) != WHITE ||
        px(bmp, 8, 0) != BLACK || px(bmp, 0, 8) != BLACK)
        return fail("drawFont solid block");

    bmp.fill(BLACK);
    rt.sw().drawFont(bmp, 4, 4, "A", YELLOW, BLACK, 2, 3);
    if (px(bmp, 4, 4) != YELLOW || px(bmp, 19, 27) != YELLOW ||
        px(bmp, 20, 4) != BLACK || px(bmp, 4, 28) != BLACK)
        return fail("drawFont scale 2x3");

    // italic: every glyph row slants right by row/2 px (row 7 -> +3),
    // matching the HW renderer's per-row shear
    bmp.fill(BLACK);
    rt.sw().drawFont(bmp, 0, 0, "A", WHITE, BLACK, 1, 1, true);
    if (px(bmp, 0, 0) != WHITE || px(bmp, 7, 0) != WHITE || px(bmp, 8, 0) != BLACK ||
        px(bmp, 2, 7) != BLACK || px(bmp, 3, 7) != WHITE || px(bmp, 10, 7) != WHITE ||
        px(bmp, 11, 7) != BLACK)
        return fail("drawFont italic shear");

    // custom glyph (>= CHARS_CUSTOM) reads at +CHARS_CUSTOM_BASE offset
    bmp.fill(BLACK);
    rt.sw().drawFont(bmp, 0, 0, "\x80\xFF", RED);
    if (px(bmp, 0, 0) != RED || px(bmp, 8, 0) != RED)
        return fail("drawFont custom chars");

    // drawFont6x6: 6x6 block per char, no scaling
    bmp.fill(BLACK);
    rt.sw().drawFont6x6(bmp, 1, 1, "AB", CYAN);
    if (px(bmp, 1, 1) != CYAN || px(bmp, 6, 6) != CYAN ||
        px(bmp, 7, 1) != CYAN || px(bmp, 12, 6) != CYAN ||
        px(bmp, 13, 1) != BLACK || px(bmp, 0, 1) != BLACK)
        return fail("drawFont6x6 blocks");

    // right edge: clipped STOP, negative x: rows skipped entirely
    bmp.fill(BLACK);
    rt.sw().drawFont6x6(bmp, 60, 1, "ABC", WHITE);
    if (px(bmp, 60, 1) != WHITE || px(bmp, 63, 1) != WHITE)
        return fail("drawFont6x6 right clip");
    bmp.fill(BLACK);
    rt.sw().drawFont6x6(bmp, -2, -2, "A", WHITE);
    if (nonBlack(bmp, 0, 0, 64, 64) != 0)
        return fail("drawFont6x6 negative-x skips rows");

    // drawRect fill vs outline
    bmp.fill(BLACK);
    const rect_t r{.x = 2, .y = 2, .width = 4, .height = 4};
    rt.sw().drawRect(bmp, r, RED, true);
    if (px(bmp, 2, 2) != RED || px(bmp, 5, 5) != RED || px(bmp, 6, 2) != BLACK)
        return fail("drawRect fill");
    bmp.fill(BLACK);
    rt.sw().drawRect(bmp, r, RED, false);
    if (px(bmp, 2, 2) != RED || px(bmp, 3, 3) != BLACK)
        return fail("drawRect outline");

    // BUG-1: overflowing drawFont/drawRect clip instead of writing past the
    // bitmap (previously heap corruption / SIGSEGV)
    bmp.fill(BLACK);
    rt.sw().drawFont(bmp, 60, 62, "ABCDEF", WHITE);
    rt.sw().drawRect(bmp, rect_t{.x = 62, .y = 62, .width = 64, .height = 64}, RED, true);
    if (px(bmp, 62, 62) != RED || px(bmp, 63, 63) != RED)
        return fail("drawRect clipped overflow not drawn");
    bmp.fill(BLACK);
    rt.sw().drawRect(bmp, rect_t{.x = -8, .y = -8, .width = 16, .height = 16}, RED, false);
    if (px(bmp, 7, 0) != RED || px(bmp, 0, 7) != RED || px(bmp, 7, 7) != RED ||
        px(bmp, 0, 0) != BLACK)
        return fail("drawRect negative origin not clipped");

    // drawTile full-blit (const overload)
    CFrame &tile5 = *rt.tiles_()->operator[](5);
    const uint32_t c5 = solidColor(5, 1);
    bmp.fill(BLACK);
    rt.sw().drawTile(bmp, 16, 0, tile5, false);
    if (px(bmp, 16, 0) != c5 || px(bmp, 31, 15) != c5 || px(bmp, 32, 0) != BLACK)
        return fail("drawTile full");

    // drawTile rect overload: sub-rect + transparent skip + color masks
    CFrame patch(16, 16);
    const uint32_t patchColor = solidColor(9, 9);
    std::vector<uint32_t> patchRgb(16 * 16, patchColor);
    patchRgb[0] = CLEAR;
    patch.setRGB(patchRgb);
    bmp.fill(BLACK);
    rt.sw().drawTile(bmp, 8, 8, patch, rect_t{.x = 0, .y = 0, .width = 16, .height = 16});
    if (px(bmp, 8, 8) != BLACK)
        return fail("drawTile rect transparent skip");
    if (px(bmp, 9, 8) != patchColor || px(bmp, 8, 9) != patchColor)
        return fail("drawTile rect blit");
    bmp.fill(BLACK);
    rt.sw().drawTile(bmp, 8, 8, patch, rect_t{.x = 4, .y = 4, .width = 8, .height = 8});
    if (px(bmp, 8, 8) != patchColor || px(bmp, 15, 15) != patchColor ||
        px(bmp, 16, 8) != BLACK)
        return fail("drawTile rect offset");

    // flipX (aims-3 boss blit, plan boss-aims3-mirror §4): mirrors about
    // the FULL tile width, so a clipped rect samples the mirrored frame
    // pixels, not a within-rect reversal
    CFrame flipSrc(4, 1);
    std::vector<uint32_t> flipRgb{RED, WHITE, WHITE, WHITE};
    flipSrc.setRGB(flipRgb);
    bmp.fill(BLACK);
    rt.sw().drawTile(bmp, 8, 8, flipSrc, rect_t{.x = 0, .y = 0, .width = 4, .height = 1},
                COLOR_NOCHANGE, nullptr, true);
    if (px(bmp, 8, 8) != WHITE || px(bmp, 10, 8) != WHITE || px(bmp, 11, 8) != RED)
        return fail("drawTile rect flipX");
    bmp.fill(BLACK);
    rt.sw().drawTile(bmp, 8, 8, flipSrc, rect_t{.x = 0, .y = 0, .width = 2, .height = 1},
                COLOR_NOCHANGE, nullptr, true);
    if (px(bmp, 8, 8) != WHITE || px(bmp, 9, 8) != WHITE || px(bmp, 10, 8) != BLACK)
        return fail("drawTile rect flipX clipped");

    struct
    {
        ColorMask mask;
        uint32_t expect;
    } masks[] = {
        {COLOR_FADE, fadedColor(patchColor, 1)},
        {COLOR_INVERTED, patchColor ^ 0x00ffffffu},
        {COLOR_GRAYSCALE, grayColor(patchColor)},
        {COLOR_ALL_WHITE, WHITE},
    };
    for (const auto &m : masks)
    {
        bmp.fill(BLACK);
        rt.sw().drawTile(bmp, 0, 0, patch, rect_t{.x = 1, .y = 0, .width = 4, .height = 4}, m.mask);
        if (px(bmp, 0, 0) != m.expect)
            return fail("drawTile rect colorMask");
    }
    std::unordered_map<uint32_t, uint32_t> cmap{{patchColor, 0xff010203u}};
    bmp.fill(BLACK);
    rt.sw().drawTile(bmp, 0, 0, patch, rect_t{.x = 1, .y = 0, .width = 4, .height = 4},
                COLOR_NOCHANGE, &cmap);
    if (px(bmp, 0, 0) != 0xff010203u)
        return fail("drawTile rect colorMap");

    // drawTileFaz: bit-shift fade + masks
    bmp.fill(BLACK);
    rt.sw().drawTileFaz(bmp, 0, 0, tile5, 0);
    if (px(bmp, 0, 0) != c5)
        return fail("drawTileFaz shift 0");
    bmp.fill(BLACK);
    rt.sw().drawTileFaz(bmp, 0, 0, tile5, 1);
    if (px(bmp, 0, 0) != fadedColor(c5, 1))
        return fail("drawTileFaz fade");
    bmp.fill(BLACK);
    rt.sw().drawTileFaz(bmp, 0, 0, tile5, 2, COLOR_ALL_WHITE);
    if (px(bmp, 0, 0) != WHITE)
        return fail("drawTileFaz all white");
    bmp.fill(BLACK);
    rt.sw().drawTileFaz(bmp, 0, 0, tile5, 1, COLOR_GRAYSCALE);
    if (px(bmp, 0, 0) != fadedColor(grayColor(c5), 1))
        return fail("drawTileFaz gray+fade");

    // plotLine endpoints
    bmp.fill(BLACK);
    rt.sw().plotLine(bmp, 0, 0, 10, 5, WHITE);
    if (px(bmp, 0, 0) != WHITE || px(bmp, 10, 5) != WHITE || px(bmp, 0, 5) != BLACK)
        return fail("plotLine");

    // fazeScreen: white bit-shifts, alpha forced opaque
    bmp.fill(BLACK);
    bmp.getRGB()[1] = WHITE;
    rt.sw().fazeScreen(bmp, 1);
    if (px(bmp, 1, 0) != 0xff7f7f7fu)
        return fail("fazeScreen");

    // flashScreen: keeps alpha, saturates rgb; skips black
    bmp.fill(BLACK);
    uint32_t *rgba = bmp.getRGB().data();
    rgba[64] = 0x12340000u;
    rgba[65] = 0x00123456u;
    rt.sw().flashScreen(bmp);
    if (px(bmp, 0, 1) != 0x12ffffffu || px(bmp, 1, 1) != 0x00ffffffu ||
        px(bmp, 2, 2) != BLACK)
        return fail("flashScreen");

    return true;
}

// --- combat-cues parity gap 6: software charge-glow re-blit -----------------
bool test_gamemixin_glow_blit()
{
    TestRuntime rt;
    installFixture(rt);
    rt.setWidth(64);
    rt.setHeight(64);
    rt.ticks() = 0; // blink low phase: yellow 0x50, red 0x30
    CFrame sprite(2, 1);
    sprite.fill(0x00000000);
    sprite.at(0, 0) = 0xffe0c040;
    CFrame bmp(64, 64);

    // yellow gold-white tint (255,236,150) at low-phase blink 0x50
    bmp.fill(0xff000000);
    rt.sw().addGlowBlit(bmp, sprite, 0, 0, TELEGRAPH_YELLOW, 8);
    if (px(bmp, 0, 0) != 0xff46370b) // 224*80/255=70, (192*236/255)*80/255=55, (64*150/255)*80/255=11
        return fail("glow yellow add");
    if (px(bmp, 1, 0) != 0xff000000) // transparent sprite pixel leaves dst
        return fail("glow transparent src");

    // red keeps R plus ~1/4 G/B; flipX samples the sprite mirrored
    bmp.fill(0xff101010);
    rt.sw().addGlowBlit(bmp, sprite, 0, 0, TELEGRAPH_RED, 8, true);
    if (px(bmp, 0, 0) != 0xff101010)
        return fail("glow flipX transparent side");
    if (px(bmp, 1, 0) != 0xff3a1913) // +224*48/255=42, +(192>>2)*48/255=9, +(64>>2)*48/255=3
        return fail("glow red flipX add");

    // saturating add with negative destination clip (flipX samples the
    // opaque column into the visible pixel)
    bmp.fill(0xffefffff);
    rt.sw().addGlowBlit(bmp, sprite, -1, 0, TELEGRAPH_YELLOW, 8, true);
    if (px(bmp, 0, 0) != 0xffffffff)
        return fail("glow saturate");
    return true;
}

// --- hw-sw cue parity gap 4: shared blend helper -----------------------------
bool test_gamemixin_blend_tint()
{
    TestRuntime rt;
    installFixture(rt);
    rt.setWidth(8);
    rt.setHeight(8);
    CFrame bmp(8, 8);

    // telegraph parity: red 1/4 keeps the old tintTelegraphTile maths
    // (tint hex is ABGR: red rides the low byte)
    bmp.fill(0xff804020);
    rt.sw().blendTint(bmp, 0, 0, 8, 8, 0x0000ff, 1, 4);
    if (px(bmp, 0, 0) != 0xff603057) // (128*3)/4, (64*3)/4, (32*3+255)/4
        return fail("blend red 1/4");

    // yellow 1/4 keeps R+G
    bmp.fill(0xff804020);
    rt.sw().blendTint(bmp, 0, 0, 8, 8, 0x00ffff, 1, 4);
    if (px(bmp, 0, 0) != 0xff606f57) // (128*3)/4, (64*3+255)/4, (32*3+255)/4
        return fail("blend yellow 1/4");

    // low-health breath: white toward red-200 at alpha 25/255
    bmp.fill(0xffffffff);
    rt.sw().blendTint(bmp, 0, 0, 8, 8, 0x0000c8, 25, 255);
    if (px(bmp, 7, 7) != 0xffe6e6f9) // 255*230/255, 255*230/255, (255*230+200*25)/255
        return fail("blend breath 25/255");

    // door-deny blink: hw RED_BUMP = black toward red at 120/255
    bmp.fill(0xff000000);
    rt.sw().blendTint(bmp, 0, 0, 8, 8, 0x0000ff, 120, 255);
    if (px(bmp, 0, 0) != 0xff000078)
        return fail("blend bump 120/255");

    // transparent pixels stay clean; rect clipping must not crash off-view
    bmp.fill(0x00abcdef);
    rt.sw().blendTint(bmp, -2, -2, 12, 12, 0x0000ff, 1, 4);
    if (px(bmp, 0, 0) != 0x00abcdef)
        return fail("blend transparent kept");
    bmp.fill(0xffffffff);
    rt.sw().blendTint(bmp, 6, -4, 12, 12, 0xff0000, 1, 4); // clipped right/top
    if (px(bmp, 6, 0) != 0xffffbfbf || px(bmp, 7, 7) != 0xffffbfbf ||
        px(bmp, 5, 7) != 0xffffffff)
        return fail("blend rect clip");
    return true;
}

// --- Phase E: tile/sprite -> frame routing ----------------------------------
bool test_gamemixin_frames_routing()
{
    TestRuntime rt;
    installFixture(rt);
    CGame &game = *CGame::getGame();
    // standalone runs start with an empty map: the boat check reads/writes
    // the player's ground cell (ground identity is map-derived, P0)
    CMap &map = game.getMap();
    map.clear();
    map.resize(16, 16, TILES_BLANK, true);
    const auto modeBefore = game.mode();
    const int userIDBefore = game.getUserID();
    const uint16_t puBefore = game.playerConst().getPU();
    game.resetStats(); // isolate from stats leaked by earlier suites
    rt.animator_()->reloadTileData(); // NO_ANIMZ baseline for the main layer

    auto call = [&](uint16_t tileID)
    {
        return rt.sw().tile2Frame(tileID); // plain tiles never tint
    };
    // player draws from the player actor now (P0): player2Frame, no tileID
    auto play = [&]()
    {
        ColorMask mask = COLOR_NOCHANGE;
        std::unordered_map<uint32_t, uint32_t> *map = nullptr;
        return rt.sw().player2Frame(mask, map);
    };

    if (call(TILES_BLANK) || call(TILES_STOP) || call(TILES_ANNIE2))
        return fail("blank/stop/stripped annie not skipped");
    if (call(TILES_ZOMBIE))
        return fail("special case not skipped");
    if (call(TILES_BRICKS) != rt.tiles_()->operator[](TILES_BRICKS))
        return fail("plain tile routing");

    // player (ANNIE2) frame selection
    CFrameSet *users = rt.users_().get();
    game.setUserID(1);
    const int base = TestRuntime::PLAYER_TOTAL_FRAMES * 1;
    rt.playerFrameOffset_() = 2;
    if (game.health() <= 0)
        game.addHealth(100);
    // addHealth() ends with checkClosure(); on this goal-less fixture world
    // that starts a closure which would route ANNIE2 to the down pose.
    game.stats().set(S_CLOSURE, 0);
    game.player().setAim(AIM_UP);

    if (play() != users->operator[](AIM_UP * 8 + 2 + base))
        return fail("annie normal aim");

    // closure: no diamonds left + closure flag -> down pose
    if (game.goalCount() == 0)
    {
        game.stats().set(S_CLOSURE, 1);
        if (play() != users->operator[](AIM_DOWN * 8 + 2 + base))
            return fail("annie closure");
        game.stats().set(S_CLOSURE, 0);
    }

    // idle animation (aim DOWN)
    game.player().setAim(AIM_DOWN);
    game.stats().set(S_IDLE_TIME, 0x41); // bit 3 clear -> down index
    if (play() != users->operator[](TestRuntime::PLAYER_DOWN_INDEX + base))
        return fail("annie idle 0x41");
    game.stats().set(S_IDLE_TIME, 0x58); // bit 3 set -> idle base + ((t>>4)&3)
    const int idleIdx = TestRuntime::PLAYER_IDLE_BASE + ((0x58 >> 4) & 3);
    if (play() != users->operator[](idleIdx + base))
        return fail("annie idle 0x58");

    // boat
    game.player().setAim(AIM_UP);
    game.stats().set(S_IDLE_TIME, 0);
    game.stats().set(S_BOAT, 1);
    CGame::getMap().set(game.player().x(), game.player().y(), TILES_SWAMP);
    if (play() != users->operator[](TestRuntime::PLAYER_BOAT_FRAME + base))
        return fail("annie boat");
    game.resetStats();
    CGame::getMap().set(game.player().x(), game.player().y(), puBefore);

    // dead: health 0 wins the P5a priority chain (INDEX_PLAYER_DEAD row)
    game.addHealth(-game.health(), true); // silent
    if (play() != users->operator[](4 * 8 + 2 + base))
        return fail("annie dead");
    game.stats().set(S_CLOSURE, 0); // fixture world is goal-less; let heal work
    game.addHealth(100);

    // hurt color masks
    game.stats().set(S_PLAYER_HURT, CGame::HurtFlash);
    {
        ColorMask mask = COLOR_NOCHANGE;
        std::unordered_map<uint32_t, uint32_t> *map = nullptr;
        rt.sw().player2Frame(mask, map);
        if (mask != COLOR_ALL_WHITE)
            return fail("hurt flash mask");
        game.stats().set(S_PLAYER_HURT, CGame::HurtInv);
        rt.sw().player2Frame(mask, map);
        if (mask != COLOR_INVERTED)
            return fail("hurt inv mask");
        game.stats().set(S_PLAYER_HURT, CGame::HurtFaz);
        rt.sw().player2Frame(mask, map);
        if (mask != COLOR_FADE)
            return fail("hurt faz mask");
        // freeze wins over hurt
        game.player().freeze(1);
        rt.sw().player2Frame(mask, map);
        if (mask != COLOR_GRAYSCALE || map != nullptr)
            return fail("freeze mask");
        game.resetStats(); // now clears S_PLAYER_HURT / S_BOAT too
    }

    // color maps
    game.stats().set(S_EXTRA_SPEED_TIMER, 1);
    {
        ColorMask mask = COLOR_NOCHANGE;
        std::unordered_map<uint32_t, uint32_t> *map = nullptr;
        rt.sw().player2Frame(mask, map);
        if (map != &rt.colormaps_().sugarRush)
            return fail("sugar rush map");
        game.resetStats();
        game.stats().set(S_GOD_MODE_TIMER, 1);
        rt.sw().player2Frame(mask, map);
        if (map != &rt.colormaps_().godMode)
            return fail("god mode map");
        game.resetStats();
        game.stats().set(S_RAGE_TIMER, 1);
        rt.sw().player2Frame(mask, map);
        if (map != &rt.colormaps_().rage)
            return fail("rage map");
        game.resetStats();
    }

    // dead player: tile2Frame keys off health()==0 (killPlayer only spends lives)
    game.player().setAim(AIM_UP);
    game.addHealth(-1000);
    if (play() !=
        users->operator[](TestRuntime::INDEX_PLAYER_DEAD * 8 + 2 + base))
        return fail("annie dead");
    game.addHealth(1000);

    // calcSpecialFrame
    CFrameSet *tiles = rt.tiles_().get();
    CFrameSet *animz = rt.animz_().get();
    TestRuntime::sprite_t sp{};
    sp.tileID = TILES_ZOMBIE;
    sp.aim = AIM_UP;
    sp.attr = ATTR_IDLE_MIN + 2;
    if (rt.calcSpecialFrame(sp) != tiles->operator[](TILES_ZOMBIE))
        return fail("special idle attr frame");
    sp.attr = 0;
    sp.frame = 3;
    sp.tileID = TILES_EGG_WHOLE;
    if (rt.calcSpecialFrame(sp) != animz->operator[](ANIMZ_EGG_HATCH + 3))
        return fail("egg hatch frame");

    sp.tileID = TILES_ZOMBIE;
    sp.aim = AIM_RIGHT;
    sp.frame = 0;
    {
        const auto info = rt.animator_()->getSpecialInfo(TILES_ZOMBIE);
        const int idx = (int)AIM_RIGHT * info.frames + info.base + info.offset;
        if (rt.calcSpecialFrame(sp) != animz->operator[](idx))
            return fail("zombie special frame");
    }

    // TYPE_DRONE tiles fold the aim to a single bit
    {
        int droneTile = -1;
        for (int t = 0; t < TILES_TOTAL_COUNT; ++t)
            if (getTileDef(t).type == TYPE_DRONE)
            {
                droneTile = t;
                break;
            }
        if (droneTile >= 0)
        {
            sp.tileID = static_cast<uint16_t>(droneTile);
            sp.aim = AIM_DOWN; // &= 1 -> 1
            const auto info = rt.animator_()->getSpecialInfo(droneTile);
            const int idx = 1 * info.frames + info.base + info.offset;
            if (rt.calcSpecialFrame(sp) != animz->operator[](idx))
                return fail("drone aim fold");
        }
    }

    // gatherActors: monsters on special tiles inside the viewport (classic
    // sfx no longer rides this pipeline, C6/P4)
    rt.setWidth(64);
    rt.setHeight(48);
    map.clear();
    map.resize(10, 10, TILES_BLANK, true);
    map.getMainLayer()->set(2, 2, TILES_ZOMBIE);
    map.getMainLayer()->set(5, 5, TILES_ZOMBIE);
    auto &monsters = game.getMonsters();
    monsters.clear();
    monsters.emplace_back(2, 2, TYPE_MONSTERV3); // in viewport, special
    monsters.back().setTileID(TILES_ZOMBIE);     // identity lives in the actor (P0)
    monsters.emplace_back(5, 5, TYPE_MONSTERV3); // out of viewport
    monsters.back().setTileID(TILES_ZOMBIE);

    std::vector<TestRuntime::sprite_t> sprites;
    const TestRuntime::cameraContext_t ctx{0, 0, 0, 0};
    // single shared body (P5c): Engine::gatherActors; the mixin's view
    // geometry here is 64x48 => 4 cols x 3 rows
    Engine::gatherActors(sprites, game, map, 4, 3, ctx);
    monsters.clear();
    if (sprites.size() != 1)
        return fail("gather sprite count");
    // P3 (D30 R3): sprite coords are world px (tile << 4 for idle actors)
    if (sprites[0].tileID != TILES_ZOMBIE || sprites[0].x != 2 * 16 || sprites[0].y != 2 * 16)
        return fail("gather monster sprite");

    game.resetStats();
    game.setUserID(userIDBefore);
    game.setMode(modeBefore);
    return true;
}

// --- Phase E: viewports, camera, overlay widgets ----------------------------
bool test_gamemixin_viewports()
{
    TestRuntime rt;
    installFixture(rt);
    CGame &game = *CGame::getGame();
    CMap &map = game.getMap();
    const uint16_t timeoutBefore = map.statesConst().getU(TIMEOUT);
    rt.animator_()->reloadTileData();
    rt.setWidth(64);
    rt.setHeight(64); // 4x4 tiles
    map.clear();
    map.resize(10, 10, TILES_BLANK, true);
    map.getMainLayer()->set(0, 0, TILES_BRICKS);
    map.getMainLayer()->set(1, 1, TILES_BRICKS_2);
    game.getMonsters().clear();
    game.getFx().clear();
    game.getBosses().clear();
    // the player always draws at their position now (P0): park them in a
    // cell outside every viewport this suite renders
    game.player().setPos(Pos{0, 9});

    CFrame bmp(64, 64);

    // dynamic camera at map origin
    rt.camX() = 0;
    rt.camY() = 0;
    rt.sw().drawViewPortDynamic(bmp);
    if (px(bmp, 8, 8) != solidColor(TILES_BRICKS, 1))
        return fail("viewport origin tile");
    if (px(bmp, 24, 24) != solidColor(TILES_BRICKS_2, 1))
        return fail("viewport second tile");
    if (px(bmp, 48, 48) != BLACK)
        return fail("viewport blank tile");

    // centerCamera follows the player, clamped to map bounds
    game.player().setPos(Pos{0, 0});
    rt.centerCamera();
    if (rt.camX() != 0 || rt.camY() != 0)
        return fail("centerCamera origin");
    game.player().setPos(Pos{9, 9});
    map.getMainLayer()->set(6, 6, TILES_BRICKS_3);
    rt.centerCamera(); // mx = min(9-2, 10-4) = 6
    if (rt.camX() != 12 || rt.camY() != 12)
        return fail("centerCamera clamp");
    rt.sw().drawViewPortDynamic(bmp); // cam (12,12) from centerCamera
    if (px(bmp, 0, 0) != solidColor(TILES_BRICKS_3, 1))
        return fail("viewport scrolled");

    // monster on a special tile routes through calcSpecialFrame
    game.player().setPos(Pos{0, 0});
    rt.camX() = 0;
    rt.camY() = 0;
    map.getMainLayer()->set(2, 2, TILES_ZOMBIE);
    auto &monsters = game.getMonsters();
    monsters.clear();
    monsters.emplace_back(2, 2, TILES_ZOMBIE);
    monsters.back().setTileID(TILES_ZOMBIE); // identity lives in the actor (P0)
    game.rebuildMonsterGrid();
    {
        const auto info = rt.animator_()->getSpecialInfo(TILES_ZOMBIE);
        const int idx = (int)monsters[0].getAim() * info.frames + info.base + info.offset;
        rt.sw().drawViewPortDynamic(bmp);
        if (px(bmp, 32, 32) != solidColor(idx, 2))
            return fail("viewport monster frame");
    }
    monsters.clear();
    game.rebuildMonsterGrid();

    // dynamic camera: even and odd sub-tile offsets
    game.player().setPos(Pos{9, 9}); // keeps map(6,6) content in view
    rt.camX() = 12;
    rt.camY() = 12;
    rt.sw().drawViewPortDynamic(bmp);
    if (px(bmp, 0, 0) != solidColor(TILES_BRICKS_3, 1))
        return fail("dynamic viewport even offset");
    if (px(bmp, 16, 0) != BLACK)
        return fail("dynamic viewport blank");
    // Odd camera offsets (ox=1) probe one column past the window.
    map.getMainLayer()->set(5, 6, TILES_BRICKS_2);
    rt.camX() = 11; // mx = 5, ox = 1: first column half-clipped at x=0
    rt.sw().drawViewPortDynamic(bmp);
    if (px(bmp, 0, 0) != solidColor(TILES_BRICKS_2, 1) ||
        px(bmp, 8, 0) != solidColor(TILES_BRICKS_3, 1))
        return fail("dynamic viewport odd offset");
    map.getMainLayer()->set(5, 6, TILES_BLANK);
    // BUG-3: flush half-pixel window to the map edge: the over-wide half
    // column/row is clipped, map->at(width) is never read (used to throw
    // std::out_of_range).
    map.getMainLayer()->set(9, 9, TILES_BRICKS_2);
    game.player().setPos(Pos{9, 0}); // off the [6..9]² view: the player draws (P0)
    rt.camX() = 13; // mx = 6, ox = 1: x == cols would read at(10)
    rt.camY() = 13;
    bmp.fill(BLACK);
    rt.sw().drawViewPortDynamic(bmp);
    if (px(bmp, 40, 40) != solidColor(TILES_BRICKS_2, 1))
        return fail("dynamic viewport edge tile missing");
    if (px(bmp, 56, 40) != BLACK)
        return fail("dynamic viewport edge half-column drawn");
    map.getMainLayer()->set(9, 9, TILES_BLANK);
    rt.camX() = 12;
    rt.camY() = 12;

    // drawScroll: left/mid/right uisheet parts along the bottom
    bmp.fill(BLACK);
    rt.sw().drawScroll(bmp);
    if (px(bmp, 0, 16) != solidColor(0, 4) || px(bmp, 16, 16) != solidColor(1, 4) ||
        px(bmp, 48, 16) != solidColor(2, 4) || px(bmp, 0, 15) != BLACK)
        return fail("drawScroll");

    // drawTimeout
    rt.setWidth(160);
    map.states().setU(TIMEOUT, 100);
    rt.ticks() = 0;
    bmp.fill(BLACK); // 64 wide but 160 px text would overrun: use wide bitmap
    CFrame wide(160, 64);
    wide.fill(BLACK);
    rt.sw().drawTimeout(wide);
    // "%.2d" of 99, scaleX 3 -> x = 160 - 3*8*2 - 8 = 104
    if (px(wide, 104, 16) != YELLOW)
        return fail("drawTimeout yellow");
    map.states().setU(TIMEOUT, 15); // low time: scale 5, blinks ORANGE
    rt.ticks() = 8;
    wide.fill(BLACK);
    rt.sw().drawTimeout(wide); // x = 160 - 5*8*2 - 8 = 72, text "14"
    if (px(wide, 72, 16) != ORANGE)
        return fail("drawTimeout low-time orange");
    map.states().setU(TIMEOUT, 0);
    wide.fill(BLACK);
    rt.sw().drawTimeout(wide);
    if (nonBlack(wide, 0, 0, 160, 64) != 0)
        return fail("drawTimeout zero no-op");
    map.states().setU(TIMEOUT, timeoutBefore);

    // drawKeys: rightmost first, MAX_KEY_STATE flashes all-white
    auto &keys = CGame::keys();
    memset(keys.tiles, 0, sizeof(keys.tiles));
    memset(keys.indicators, 0, sizeof(keys.indicators));
    keys.tiles[0] = TILES_KEY01;
    keys.indicators[0] = CGame::MAX_KEY_STATE;
    keys.tiles[1] = TILES_KEY02;
    keys.indicators[1] = 1;
    rt.setWidth(64);
    bmp.fill(BLACK);
    rt.ticks() = 0;
    rt.sw().drawKeys(bmp);
    if (px(bmp, 48, 48) != WHITE)
        return fail("drawKeys all-white key");
    if (px(bmp, 32, 48) != fadedColor(solidColor(TILES_KEY02, 1), 1))
        return fail("drawKeys faded key");
    if (px(bmp, 16, 48) != BLACK)
        return fail("drawKeys empty slot");
    rt.ticks() = 2; // (ticks >> 1) & 1 -> indicator decay after drawing
    bmp.fill(BLACK);
    rt.sw().drawKeys(bmp);
    if (keys.indicators[0] != CGame::MAX_KEY_STATE - 1 || keys.indicators[1] != 0)
        return fail("drawKeys indicator decay");
    if (px(bmp, 48, 48) != WHITE) // u was still MAX at draw time: decay runs after
        return fail("drawKeys all-white second frame");
    rt.ticks() = 0; // stop further decay, render the decayed state
    bmp.fill(BLACK);
    rt.sw().drawKeys(bmp);
    if (px(bmp, 48, 48) != fadedColor(solidColor(TILES_KEY01, 1), 4))
        return fail("drawKeys decayed key");
    memset(keys.tiles, 0, sizeof(keys.tiles));
    memset(keys.indicators, 0, sizeof(keys.indicators));

    map.getMainLayer()->set(2, 2, TILES_BLANK);
    return true;
}

// --- Phase E: status bar, health bar, screen composition, UI ----------------
bool test_gamemixin_screen()
{
    TestRuntime rt;
    installFixture(rt);
    CGame &game = *CGame::getGame();
    CMap &map = game.getMap();
    rt.animator_()->reloadTileData();
    map.clear();
    map.resize(10, 10, TILES_BLANK, true);
    map.getMainLayer()->set(0, 0, TILES_BRICKS);
    game.getMonsters().clear();
    game.getFx().clear();
    game.getBosses().clear();
    game.player().setPos(Pos{0, 0});
    if (game.health() <= 0)
        game.addHealth(100);

    // status bar (width < MIN_WIDTH_FULL keeps the sugar meter out)
    rt.setWidth(240);
    rt.setHeight(64);
    CFrame sbmp(240, 64);
    rt.paused_() = true;
    sbmp.fill(BLACK);
    rt.sw().drawGameStatus(sbmp, {});
    if (px(sbmp, 0, 2) != DARKRED)
        return fail("status panel border");
    if (px(sbmp, 2, 2) != LIGHTGRAY)
        return fail("status paused banner");
    rt.paused_() = false;
    rt.prompt_() = TestRuntime::PROMPT_SAVE;
    sbmp.fill(BLACK);
    rt.sw().drawGameStatus(sbmp, {});
    if (px(sbmp, 0, 2) != DARKRED)
        return fail("status panel border");
    if (px(sbmp, 2, 2) != LIGHTGRAY)
        return fail("status prompt banner");
    // PROMPT_SAVE is 25 glyphs from x=2: column 220 is panel fill only
    if (px(sbmp, 220, 5) != DARKSLATEGREY)
        return fail("status panel fill");
    rt.prompt_() = TestRuntime::PROMPT_NONE;
    sbmp.fill(BLACK);
    rt.sw().drawGameStatus(sbmp, {});
    if (px(sbmp, 0, 2) != WHITE)
        return fail("status score color");
    if (px(sbmp, 72, 2) != YELLOW)
        return fail("status diamonds color");
    if (px(sbmp, 168, 2) != PURPLE) // (9 + strlen("DIAMONDS %.2d ")) * 8
        return fail("status lives color");
    // shimmer cues: previous counters differ from the live values
    rt.visual_().rGoalCount = game.goalCount() + 1;
    rt.visual_().rLives = game.lives() - 1;
    const TestRuntime::visualCues_t cues{.diamondShimmer = game.goalCount() < rt.visual_().rGoalCount,
                            .livesShimmer = game.lives() > rt.visual_().rLives};
    sbmp.fill(BLACK);
    rt.sw().drawGameStatus(sbmp, cues);
    if (px(sbmp, 72, 2) != DEEPSKYBLUE)
        return fail("status diamond shimmer");
    if (px(sbmp, 168, 2) != GREEN)
        return fail("status lives shimmer");

    // sugar meter clamps out-of-range S_SUGAR (crafted save) to the last cube
    CGame &gs = *CGame::getGame();
    gs.stats().set(S_SUGAR, 200);
    rt.visual_().rSugar = 0;
    rt.visual_().sugarFx = 0;
    memset(rt.visual_().sugarCubes, 0, sizeof(rt.visual_().sugarCubes));
    CFrame meter(120, 64);
    rt.sugarMeter_(meter, 0);
    auto &cubes = rt.visual_().sugarCubes;
    const size_t lastCube = sizeof(cubes) / sizeof(cubes[0]) - 1;
    if (!rt.visual_().sugarFx || cubes[lastCube] != rt.visual_().sugarFx)
        return fail("S_SUGAR=200 not clamped to last cube");
    for (size_t i = 0; i < lastCube; ++i)
        if (cubes[i] != 0)
            return fail("clamp wrote wrong cube");
    gs.stats().set(S_SUGAR, 0);
    rt.visual_().sugarFx = 0;
    memset(rt.visual_().sugarCubes, 0, sizeof(rt.visual_().sugarCubes));
    rt.visual_().rSugar = 0;

    // Q2 ruling (docs/plans/professional-ui-ux-plan.md §8): cubes + Lvl
    // readout hide at zero sugar; the state machine still ran, so
    // rSugar/sugarFx stay live for the next gain.
    CFrame smeter(64, 24);
    smeter.fill(BLACK);
    rt.sugarMeter_(smeter, 0);
    if (nonBlack(smeter, 0, 4, 24, 8) != 0 || nonBlack(smeter, 0, 12, 40, 20) != 0)
        return fail("sugar meter visible at zero sugar");
    gs.stats().set(S_SUGAR, 1);
    rt.visual_().rSugar = 0;
    rt.visual_().sugarFx = 0;
    memset(rt.visual_().sugarCubes, 0, sizeof(rt.visual_().sugarCubes));
    smeter.fill(BLACK);
    rt.sugarMeter_(smeter, 0);
    if (px(smeter, 0, 4) != YELLOW) // cube 0 fills with the fresh-gain fx color
        return fail("sugar cube missing at sugar=1");
    if (nonBlack(smeter, 0, 12, 40, 20) == 0)
        return fail("Lvl readout missing at sugar=1");
    gs.stats().set(S_SUGAR, 0);
    rt.visual_().rSugar = 0;
    rt.visual_().sugarFx = 0;
    memset(rt.visual_().sugarCubes, 0, sizeof(rt.visual_().sugarCubes));

    // F4 ruling: bomb readout dims at zero, white when carried, bright on gain.
    CFrame bmeter(64, 24);
    game.stats().set(S_BOMB, 0);
    bmeter.fill(BLACK);
    rt.bombMeter_(bmeter, 0, false);
    if (px(bmeter, 32, 2) != DARKGRAY || px(bmeter, 35, 2) != DARKGRAY)
        return fail("bomb meter not dim at zero"); // icon bit + "x0" glyph block
    game.stats().set(S_BOMB, 2);
    bmeter.fill(BLACK);
    rt.bombMeter_(bmeter, 0, false);
    if (px(bmeter, 32, 2) != WHITE || px(bmeter, 35, 2) != WHITE)
        return fail("bomb meter not white when carried");
    bmeter.fill(BLACK);
    rt.bombMeter_(bmeter, 0, true);
    if (px(bmeter, 32, 2) != YELLOW)
        return fail("bomb meter not bright on gain");
    game.stats().set(S_BOMB, 0);

    // P3 pickup pops (docs/plans/professional-ui-ux-plan.md §6): the
    // one-frame shimmer edges arm a countdown (sugarFx idiom) that holds
    // the GAIN color, decays on updateNow frames and releases the base
    // palette at zero.
    rt.visual_().diamondPop = 0;
    rt.visual_().livesPop = 0;
    rt.visual_().bombPop = 0;
    rt.ticks() = 0; // updateNow = ((0 >> 1) & 1) == false: set frame, no decay
    sbmp.fill(BLACK);
    rt.sw().drawGameStatus(sbmp, cues); // diamondShimmer + livesShimmer arm
    if (!rt.visual_().diamondPop || !rt.visual_().livesPop)
        return fail("pickup pop not armed on gain edge");
    if (rt.visual_().bombPop)
        return fail("bomb pop armed without edge");
    if (px(sbmp, 72, 2) != DEEPSKYBLUE || px(sbmp, 168, 2) != GREEN)
        return fail("pickup pop not holding GAIN color");
    rt.visual_().diamondPop = 1;
    rt.visual_().livesPop = 0;
    rt.ticks() = 2; // updateNow = ((2 >> 1) & 1) == true: decay frame
    sbmp.fill(BLACK);
    rt.sw().drawGameStatus(sbmp, {}); // empty cues: pure decay + release
    if (rt.visual_().diamondPop)
        return fail("pickup pop did not decay to expiry");
    if (px(sbmp, 72, 2) != YELLOW || px(sbmp, 168, 2) != PURPLE)
        return fail("pickup pop did not release the base palette");
    // bomb pop reaches the meter through the wide-status call site
    // (bx = score 9 + "DIAMONDS %.2d " 12 + "LIVES %.2d " 9 = 30 chars;
    // icon x = 30 * 8 + 5 * 5 + 2 = 267, "xN" text at 275 -- P1 offsets)
    rt.setWidth(384);
    CFrame wmeter(384, 64);
    wmeter.fill(BLACK);
    game.stats().set(S_BOMB, 2);
    rt.visual_().bombPop = 6;
    rt.ticks() = 0; // no decay: pure consumption
    rt.sw().drawGameStatus(wmeter, {});
    if (px(wmeter, 275, 2) != YELLOW)
        return fail("bomb pop not holding GAIN color");
    game.stats().set(S_BOMB, 0);
    rt.visual_().bombPop = 0;
    rt.setWidth(240);

    // P3-B damage vignette (plan §6, Q8 default): 2 px border frame whose
    // blend strength rides the hurt stage (Faz 40 -> Inv 80 -> Flash 120 of
    // 255). Exact pixels pin the single corner blend (sides inset) and the
    // ABGR red-200 tint (low byte): r = (200*num)/255.
    CFrame vf(240, 64);
    game.stats().set(S_PLAYER_HURT, CGame::HurtNone);
    vf.fill(BLACK);
    rt.sw().drawHurtVignette(vf);
    if (px(vf, 0, 0) != BLACK || px(vf, 239, 63) != BLACK || px(vf, 0, 32) != BLACK)
        return fail("vignette drawn at HurtNone");
    game.stats().set(S_PLAYER_HURT, CGame::HurtFlash); // r = 24000/255 = 94
    vf.fill(BLACK);
    rt.sw().drawHurtVignette(vf);
    if (px(vf, 0, 0) != 0xff00005e || px(vf, 239, 63) != 0xff00005e ||
        px(vf, 0, 32) != 0xff00005e || px(vf, 120, 63) != 0xff00005e)
        return fail("vignette frame not red at Flash");
    if (px(vf, 120, 32) != BLACK || px(vf, 2, 2) != BLACK)
        return fail("vignette bleeds past the 2 px frame");
    game.stats().set(S_PLAYER_HURT, CGame::HurtInv); // r = 16000/255 = 62
    vf.fill(BLACK);
    rt.sw().drawHurtVignette(vf);
    if (px(vf, 0, 0) != 0xff00003e)
        return fail("vignette not dimmer at Inv");
    game.stats().set(S_PLAYER_HURT, CGame::HurtFaz); // r = 8000/255 = 31
    vf.fill(BLACK);
    rt.sw().drawHurtVignette(vf);
    if (px(vf, 0, 0) != 0xff00001f)
        return fail("vignette not dimmest at Faz");
    game.stats().set(S_PLAYER_HURT, CGame::HurtNone);

    // classic health bar
    CFrame hb(240, 64);
    rt.healthBar_() = TestRuntime::HEALTHBAR_CLASSIC;
    hb.fill(BLACK);
    rt.sw().drawHealthBar(hb, false);
    if (px(hb, 4, 52) != WHITE) // outline corner
        return fail("healthbar outline");
    if (px(hb, 5, 53) != LIME)
        return fail("healthbar fill");
    hb.fill(BLACK);
    rt.sw().drawHealthBar(hb, true);
    if (px(hb, 5, 53) != PINK)
        return fail("healthbar hurt color");
    game.stats().set(S_GOD_MODE_TIMER, 1);
    hb.fill(BLACK);
    rt.sw().drawHealthBar(hb, false);
    if (px(hb, 5, 53) != WHITE)
        return fail("healthbar god mode");
    game.resetStats();

    // hearts variant
    if (game.maxHealth() >= 16 && game.health() >= 8)
    {
        rt.healthBar_() = TestRuntime::HEALTHBAR_HEARTHS;
        hb.fill(BLACK);
        rt.sw().drawHealthBar(hb, false);
        if (px(hb, 2, 52) != RED)
            return fail("healthbar heart");
        hb.fill(BLACK);
        rt.sw().drawHealthBar(hb, true);
        if (px(hb, 2, 52) != PINK)
            return fail("healthbar hurt heart");
        rt.healthBar_() = TestRuntime::HEALTHBAR_CLASSIC;
    }

    // drawScreen composition (msg scroll + flash + hurt + UI visible)
    rt.setWidth(112);
    rt.setHeight(104);
    CFrame fbmp(112, 104);
    const int eventBefore = rt.event();
    const uint16_t timeoutBefore2 = map.statesConst().getU(TIMEOUT);
    const std::string msg0Before = map.states().getS(MSG0);
    map.states().setS(MSG0, "ALPHA\nBETA");
    map.states().setU(TIMEOUT, 0);
    rt.event() = MSG0;
    game.stats().set(S_FLASH, 1);
    game.stats().set(S_PLAYER_HURT, CGame::HurtFlash);
    rt.ui_().show();
    rt.sw().drawScreen(fbmp);
    game.stats().set(S_FLASH, 0);
    game.stats().set(S_PLAYER_HURT, CGame::HurtNone);
    if (nonBlack(fbmp, 0, 0, 112, 104) < 100)
        return fail("drawScreen composition empty");

    // EVENT_SUGAR bottom rectangle
    rt.event() = EVENT_SUGAR;
    fbmp.fill(BLACK);
    rt.sw().drawScreen(fbmp);
    if (px(fbmp, 1, 104 - 16 + 1) != DARKGRAY)
        return fail("sugar event rect");
    if (px(fbmp, 0, 104 - 16) != LIGHTGRAY)
        return fail("sugar event border");

    // drawUI button grid (note: drawUI positions by getWidth for both axes)
    const int baseX = 112 - 96 - 8;
    const int baseYdraw = 112 - 64 - 8;
    if (px(fbmp, baseX + 32, baseYdraw) != RED) // border over the white fill
        return fail("drawUI button border");
    if (px(fbmp, baseX + 33, baseYdraw + 1) != WHITE)
        return fail("drawUI button fill");

    // whichButton maps clicks to button ids (uses the correct getHeight)
    if (rt.ui_().buttons().size() != 4)
        return fail("ui button count");
    if (rt.whichButton(rt.ui_(), baseX + 32 + 10, 104 - 64 - 8 + 10) != AIM_UP)
        return fail("whichButton up");
    if (rt.whichButton(rt.ui_(), baseX + 10, 104 - 64 - 8 + 40) != AIM_LEFT)
        return fail("whichButton left");
    if (rt.whichButton(rt.ui_(), 0, 0) != TestRuntime::INVALID)
        return fail("whichButton miss");
    rt.ui_().hide();

    rt.event() = eventBefore;
    map.states().setU(TIMEOUT, timeoutBefore2);
    map.states().setS(MSG0, msg0Before);
    return true;
}

// --- Phase E: full-screen overlays ------------------------------------------
bool test_gamemixin_screens()
{
    TestRuntime rt;
    installFixture(rt); // drawFont needs the synthetic font atlas
    const int widthBefore = rt.width_();
    const int heightBefore = rt.height_();

    // drawScores fixture 304 wide (drawFont now clips, but centred strings
    // are laid out for this width)
    rt.setWidth(304);
    rt.setHeight(208);
    CFrame bmp(304, 208);
    rt.clearScores();
    rt.scoreRank_() = 3;
    rt.recordScore_() = false;
    rt.ticks() = 0;
    rt.sw().drawScores(bmp);
    if (px(bmp, 40, 8) != WHITE || px(bmp, 40, 24) != WHITE)
        return fail("scores header");
    if (px(bmp, 1, 40) != DEEPSKYBLUE) // rows 0/1 blue, 2/3 light
        return fail("scores row 0 color");
    if (px(bmp, 1, 56) != LIGHTGRAY)
        return fail("scores row 2 color");
    if (px(bmp, 1, 64) != CYAN) // ranked row (not recording)
        return fail("scores rank color");
    rt.recordScore_() = true;
    rt.sw().drawScores(bmp);
    if (px(bmp, 1, 64) != YELLOW)
        return fail("scores recording row yellow");
    if (px(bmp, 0, 192) != YELLOW) // "PLEASE TYPE YOUR NAME..." footer
        return fail("scores name prompt");
    rt.ticks() = TestRuntime::CARET_SPEED; // caret branch (glyph appended)
    rt.sw().drawScores(bmp);
    if (px(bmp, 1, 64) != YELLOW)
        return fail("scores caret row");
    rt.recordScore_() = false;
    rt.scoreRank_() = TestRuntime::INVALID;
    rt.sw().drawScores(bmp);
    if (px(bmp, 0, 192) != YELLOW) // "SORRY, YOU DIDN'T QUALIFY." footer
        return fail("scores disqualify footer");

    // vertical cursor advances on the scaleY axis: at 512x384 (scaleX 4,
    // scaleY 3) rows pack tight under the rule and the footer stays on screen
    rt.setWidth(512);
    rt.setHeight(384);
    CFrame sb(512, 384);
    rt.scoreRank_() = 3;
    rt.recordScore_() = false;
    rt.ticks() = 0;
    rt.sw().drawScores(sb);
    if (px(sb, 1, 56) != DEEPSKYBLUE) // row 0 directly below the rule
        return fail("scores row pitch (scaleY axis)");
    rt.recordScore_() = true;
    rt.sw().drawScores(sb);
    // footer shrinks to 1x (608 px > 512) and centres at x=104, y=26
    if (px(sb, 104, 208) != YELLOW)
        return fail("scores footer y");

    // drawHelpScreen: '~' headers, '!' centred lines
    auto &help = rt.helptext();
    help = {"~HEAD", "plain", "!CENTER"};
    rt.setWidth(112);
    rt.setHeight(32);
    CFrame hb(112, 32);
    rt.sw().drawHelpScreen(hb);
    if (px(hb, 0, 0) != YELLOW)
        return fail("help header line");
    if (px(hb, 0, 8) != WHITE)
        return fail("help plain line");
    if (px(hb, 32, 16) != WHITE || px(hb, 0, 16) != BLACK)
        return fail("help centered line");
    help.clear();

    // drawLevelIntro per game mode
    const auto modeBefore = rt.event();
    const int timerBefore = rt.timer();
    CGame &game = *CGame::getGame();
    const auto gameModeBefore = game.mode();
    const int livesBefore = game.lives();
    game.getMap().setTitle("");
    rt.setWidth(256);
    rt.setHeight(104);
    CFrame lb(256, 104);
    struct
    {
        CGame::GameMode mode;
        int lives;
        int x;
    } intros[] = {
        {CGame::MODE_LEVEL_INTRO, 2, 64},   // "LEVEL 01"
        {CGame::MODE_RESTART, 2, 24},       // "LIVES LEFT 02"
        {CGame::MODE_RESTART, 1, 40},       // "LAST LIFE !"
        {CGame::MODE_GAMEOVER, 1, 80},      // "GAME OVER"
        {CGame::MODE_YOU_WIN, 1, 80},       // "YOU WIN"
        {CGame::MODE_TIMEOUT, 1, 40},       // "OUT OF TIME"
        {CGame::MODE_CHUTE, 1, 0},          // "DROP TO LEVEL 01"
    };
    for (const auto &intro : intros)
    {
        game.setMode(intro.mode);
        game.setLives(intro.lives);
        rt.event() = 12345; // reset to EVENT_NONE by drawLevelIntro
        lb.fill(BLACK);
        rt.sw().drawLevelIntro(lb);
        if (px(lb, intro.x, 44) != YELLOW)
            return fail("level intro banner");
        if (rt.event() != EVENT_NONE || rt.timer() != TestRuntime::TICK_RATE)
            return fail("level intro state reset");
    }

    // drawPreScreen: blinking prompt, "CLICK TO START" kept per ruling
    // 2026-12-25 (digest §3 relabel dropped); visible/hidden halves only
    rt.setWidth(320);
    CFrame pb(320, 104);
    rt.ticks() = 8; // (8 >> 3) & 1 -> visible half
    rt.sw().drawPreScreen(pb);
    if (nonBlack(pb, 0, 0, 320, 104) == 0)
        return fail("pre screen text");
    rt.ticks() = 0; // hidden half: the black fill only
    rt.sw().drawPreScreen(pb);
    if (nonBlack(pb, 0, 0, 320, 104) != 0)
        return fail("pre screen blink");

    // drawEventText (bottom-anchored, colour per event)
    const int eventBefore2 = rt.event();
    rt.setWidth(128);
    CFrame eb(128, 104);
    eb.fill(BLACK);
    rt.event() = EVENT_SECRET;
    rt.sw().drawEventText(eb);
    if (px(eb, 0, 104 - 4 - 8) != CYAN) // "SECRET !" scale 2, baseY = h-4
        return fail("event text secret");
    eb.fill(BLACK);
    rt.event() = EVENT_NONE;
    rt.sw().drawEventText(eb);
    if (nonBlack(eb, 0, 0, 128, 104) != 0)
        return fail("event text none");

    // scroll-text italic: valstore ID_SCROLL_TEXT_ITALIC slants the
    // MSG0..MSGF message strings only (fontData is 0xff: solid 8x8 blocks,
    // CLEAR background leaves the BLACK fill). "A" at MSG0: one line,
    // scale 1, y = (104-4) - 8 - 8 = 84, x = (128-8)/2 = 60.
    game.getMap().states().setS(MSG0, "A");
    rt.event() = MSG0;
    eb.fill(BLACK);
    rt.sw().drawEventText(eb);
    if (px(eb, 60, 84) != DARKGRAY || px(eb, 67, 91) != DARKGRAY || px(eb, 68, 91) != BLACK)
        return fail("scroll text regular");
    if (!loadValStore(R"({"ID_SCROLL_TEXT_ITALIC": {"value": 1}})"))
        return fail("loadValStore italic");
    eb.fill(BLACK);
    rt.sw().drawEventText(eb);
    // row 7 slants +3: the glyph now spans x 63..70 at y 91
    if (px(eb, 60, 84) != DARKGRAY || px(eb, 62, 91) != BLACK || px(eb, 63, 91) != DARKGRAY ||
        px(eb, 70, 91) != DARKGRAY || px(eb, 71, 91) != BLACK)
        return fail("scroll text italic shear");
    // scope: non-message events stay regular even with the setting on
    // ("SECRET !" 2x1: row 7 at y 99 starts at x 0 unslanted)
    rt.event() = EVENT_SECRET;
    eb.fill(BLACK);
    rt.sw().drawEventText(eb);
    if (px(eb, 0, 99) != CYAN)
        return fail("secret text must not slant");
    if (!loadValStore(R"({"ID_SCROLL_TEXT_ITALIC": {"value": 0}})"))
        return fail("loadValStore regular");
    rt.event() = eventBefore2;

    // audit F13: shared base screens clear their target before drawing —
    // the virtual keyboard used to composite over stale frame contents.
    // The base body lays out via Engine::getWidth/Height, so resize the
    // engine explicitly (rt.setWidth only moves the mixin).
    rt.setWidth(640);
    rt.setHeight(480);
    rt.sw().resize(640, 480);
    CFrame vb(640, 480);
    vb.fill(RED); // stale-frame garbage
    rt.sw().setSceneTarget(&vb);
    std::string nameBuf = "AB";
    rt.sw().drawVirtualKeyboard("TITLE", nameBuf);
    if (px(vb, 0, 0) != BLACK)
        return fail("virtual keyboard stale frame");
    if (nonBlack(vb, 0, 0, 640, 480) == 0)
        return fail("virtual keyboard drew nothing");
    rt.sw().setSceneTarget(nullptr);

    // audit F10: drawKeys skips a bogus key-tile id instead of dereferencing
    // null (parity: EngineHW::drawKeys). Shrink the fixture tile set so the
    // uint8 id lands out of range; the SW twin reads the mixin dimensions.
    rt.tiles_() = solidSet(200, 16, 16, 1);
    CGame::userKeys_t &keys = CGame::keys();
    const uint8_t tileSave = keys.tiles[0];
    const uint8_t stateSave = keys.indicators[0];
    rt.setWidth(304);
    rt.setHeight(208);
    CFrame kb(304, 208);
    kb.fill(BLACK);
    rt.sw().setSceneTarget(&kb);
    rt.ticks() = 0;      // no decKeyIndicators side effects
    keys.tiles[0] = 255; // >= 200 frames -> CFrameSet::operator[] returns null
    keys.indicators[0] = 0;
    rt.sw().drawKeys(); // must not crash; the bogus key is skipped
    if (nonBlack(kb, 0, 0, 304, 208) != 0)
        return fail("keys bogus tile drew");
    keys.tiles[0] = 5; // valid again: the key row still draws
    rt.sw().drawKeys();
    if (nonBlack(kb, 288, 192, 304, 208) == 0)
        return fail("keys valid tile");
    rt.sw().setSceneTarget(nullptr);
    keys.tiles[0] = tileSave;
    keys.indicators[0] = stateSave;
    rt.tiles_() = solidSet(256, 16, 16, 1);

    game.setMode(gameModeBefore);
    game.setLives(livesBefore);
    rt.event() = static_cast<int>(modeBefore);
    rt.timer() = timerBefore;
    rt.setWidth(widthBefore);
    rt.setHeight(heightBefore);
    return true;
}

// --- Phase E: keyboard input rules -------------------------------------------
bool test_gamemixin_input()
{
    TestRuntime rt;
    CGame &game = *CGame::getGame();
    const auto modeBefore = game.mode();

    // handleInputString: key repeater + charset + backspace + enter
    char buf[10] = {0};
    rt.clearKeyStates();
    rt.keyState_(TestRuntime::Key_A) = 1;
    if (rt.handleInputString(buf, sizeof(buf)) || strcmp(buf, "A") != 0)
        return fail("input first char");
    if (rt.keyRepeter_(TestRuntime::Key_A) != TestRuntime::KEY_REPETE_DELAY)
        return fail("input repeter armed");
    // held key only repeats after KEY_REPETE_DELAY further polls
    for (int i = 0; i < static_cast<int>(TestRuntime::KEY_REPETE_DELAY) - 1; ++i)
        rt.handleInputString(buf, sizeof(buf));
    if (strcmp(buf, "A") != 0)
        return fail("input repeter held");
    rt.handleInputString(buf, sizeof(buf));
    if (strcmp(buf, "AA") != 0)
        return fail("input repeat");
    rt.keyState_(TestRuntime::Key_A) = 0;
    rt.clearKeyStates();

    strcpy(buf, "123456789"); // limit - 1
    rt.keyState_(TestRuntime::Key_A) = 1;
    rt.handleInputString(buf, sizeof(buf));
    if (strcmp(buf, "123456789") != 0)
        return fail("input maxlength");
    rt.keyState_(TestRuntime::Key_A) = 0;
    rt.keyState_(TestRuntime::Key_F1) = 1; // unhandled key: no char, no repeat
    rt.handleInputString(buf, sizeof(buf));
    if (strcmp(buf, "123456789") != 0 || rt.keyRepeter_(TestRuntime::Key_F1) != 0)
        return fail("input unhandled key");
    rt.keyState_(TestRuntime::Key_F1) = 0;

    buf[0] = 0;
    rt.keyState_(TestRuntime::Key_0) = 1;
    rt.keyState_(TestRuntime::Key_9) = 1;
    rt.keyState_(TestRuntime::Key_Period) = 1;
    rt.keyState_(TestRuntime::Key_Space) = 1;
    rt.handleInputString(buf, sizeof(buf));
    if (strcmp(buf, " 09.") != 0) // scan order: Space < Key_0 < Key_9 < Period
        return fail("input charset");
    rt.clearKeyStates();
    rt.keyState_(TestRuntime::Key_BackSpace) = 1;
    rt.handleInputString(buf, sizeof(buf));
    if (strcmp(buf, " 09") != 0)
        return fail("input backspace");
    rt.keyState_(TestRuntime::Key_BackSpace) = 0;
    rt.keyState_(TestRuntime::Key_Enter) = 1;
    if (!rt.handleInputString(buf, sizeof(buf)))
        return fail("input enter");
    rt.clearKeyStates();

    // handleFunctionKeys_Game: prompts, pause, help
    game.setMode(CGame::MODE_PLAY);
    rt.prompt_() = TestRuntime::PROMPT_NONE;
    rt.handleFunctionKeys_Game(TestRuntime::Key_F2);
    if (rt.prompt_() != TestRuntime::PROMPT_RESTART_GAME)
        return fail("F2 prompt");
    rt.prompt_() = TestRuntime::PROMPT_NONE;
    rt.handleFunctionKeys_Game(TestRuntime::Key_F3);
    if (rt.prompt_() != TestRuntime::PROMPT_ERASE_SCORES)
        return fail("F3 prompt");
    rt.handleFunctionKeys_Game(TestRuntime::Key_F9);
    if (rt.prompt_() != TestRuntime::PROMPT_LOAD)
        return fail("F9 prompt");
    rt.handleFunctionKeys_Game(TestRuntime::Key_F10);
    if (rt.prompt_() != TestRuntime::PROMPT_SAVE)
        return fail("F10 prompt");
    rt.handleFunctionKeys_Game(TestRuntime::Key_F11);
    if (rt.prompt_() != TestRuntime::PROMPT_TOGGLE_MUSIC)
        return fail("F11 prompt");
    rt.handleFunctionKeys_Game(TestRuntime::Key_F12);
    if (rt.prompt_() != TestRuntime::PROMPT_HARDCORE)
        return fail("F12 prompt");
    // Q4: F4 routes into the game menu (Esc parity), not a pause flag
    rt.prompt_() = TestRuntime::PROMPT_SAVE;
    rt.cooldown_() = 0;
    if (rt.paused_())
        return fail("paused initial state");
    rt.handleFunctionKeys_Game(TestRuntime::Key_F4);
    if (rt.paused_())
        return fail("F4 pause flag");
    if (rt.prompt_() != TestRuntime::PROMPT_NONE)
        return fail("F4 prompt cleared");
    if (rt.cooldown_() != static_cast<int>(TestRuntime::GAME_MENU_COOLDOWN))
        return fail("F4 game menu cooldown");
    if (rt.keyRepeter_(TestRuntime::Key_F4) != TestRuntime::KEY_NO_REPETE)
        return fail("F4 repeter");
    {
        game.setMode(CGame::MODE_IDLE);
        rt.handleFunctionKeys_Game(TestRuntime::Key_F1);
        if (game.mode() != CGame::MODE_HELP)
            return fail("F1 help mode");
        if (rt.keyRepeter_(TestRuntime::Key_F1) != TestRuntime::KEY_NO_REPETE)
            return fail("F1 repeter");
        rt.keyRepeter_(TestRuntime::Key_F1) = 0;
    }

    // handleFunctionKeys loop: mode dispatch, pause gate, keyup reset
    rt.clearKeyStates();
    game.setMode(CGame::MODE_PLAY);
    rt.keyState_(TestRuntime::Key_F3) = 1;
    rt.handleFunctionKeys();
    if (rt.prompt_() != TestRuntime::PROMPT_ERASE_SCORES)
        return fail("loop F3 prompt");
    rt.prompt_() = TestRuntime::PROMPT_NONE;
    rt.keyState_(TestRuntime::Key_F3) = 0;
    rt.keyState_(TestRuntime::Key_F1) = 1;
    rt.handleFunctionKeys();
    if (game.mode() != CGame::MODE_HELP)
        return fail("loop F1 mode");
    game.setMode(CGame::MODE_PLAY);
    rt.handleFunctionKeys(); // KEY_NO_REPETE blocks the held key
    if (rt.keyState_(TestRuntime::Key_F1) != 1)
        return fail("loop keyup cleared too early");
    rt.keyState_(TestRuntime::Key_F1) = 0; // keyup resets the repeter
    rt.handleFunctionKeys();
    if (rt.keyRepeter_(TestRuntime::Key_F1) != 0)
        return fail("loop keyup repeter reset");
    rt.paused_() = true;
    rt.keyState_(TestRuntime::Key_F3) = 1;
    rt.handleFunctionKeys(); // hotkeys ignored while paused
    if (rt.prompt_() != TestRuntime::PROMPT_NONE)
        return fail("loop pause gate");
    rt.keyState_(TestRuntime::Key_F3) = 0;
    rt.keyState_(TestRuntime::Key_F4) = 1;
    rt.handleFunctionKeys(); // except F4
    if (rt.paused_())
        return fail("loop F4 while paused");
    rt.keyState_(TestRuntime::Key_F4) = 0;
    game.setMode(CGame::MODE_TITLE);
    rt.keyState_(TestRuntime::Key_F3) = 1;
    rt.handleFunctionKeys(); // general mode ignores game hotkeys
    if (rt.prompt_() != TestRuntime::PROMPT_NONE)
        return fail("loop general dispatch");
    rt.clearKeyStates();

    // handlePrompts
    rt.prompt_() = TestRuntime::PROMPT_NONE;
    if (rt.handlePrompts())
        return fail("prompt none");
    rt.prompt_() = TestRuntime::PROMPT_ERASE_SCORES;
    rt.keyState_(TestRuntime::Key_N) = 1;
    if (!rt.handlePrompts() || rt.prompt_() != TestRuntime::PROMPT_NONE)
        return fail("prompt cancel");
    rt.clearKeyStates();
    const int livesBefore = game.lives();
    game.setLives(5);
    rt.prompt_() = TestRuntime::PROMPT_HARDCORE;
    rt.keyState_(TestRuntime::Key_Y) = 1;
    if (!rt.handlePrompts() || game.lives() != 1)
        return fail("prompt hardcore");
    rt.clearKeyStates();
    game.setLives(livesBefore);
    // only the un-mute direction: stopMusic() is null-guarded
    rt.musicMuted_() = 1;
    rt.prompt_() = TestRuntime::PROMPT_TOGGLE_MUSIC;
    rt.keyState_(TestRuntime::Key_Y) = 1;
    rt.handlePrompts();
    if (rt.musicMuted_() != 0)
        return fail("prompt toggle music");
    rt.clearKeyStates();
    rt.prompt_() = TestRuntime::PROMPT_NONE;

    // misc state setters
    rt.enableHiScore();
    if (!rt.hiscoreEnabled_())
        return fail("enableHiScore");
    rt.startCountdown(3);
    if (rt.countdown_() != 3 * TestRuntime::INTRO_DELAY)
        return fail("startCountdown");
    const uint8_t skillBefore = game.skill();
    rt.setSkill(2);
    if (game.skill() != 2)
        return fail("setSkill");
    rt.setSkill(skillBefore);
    const int expectedSpeed = std::max(game.playerSpeed() - 1, 1);
    if (rt.cameraSpeed() != expectedSpeed)
        return fail("cameraSpeed"); // stopRecorder is private and starts stopped: untested

    game.setMode(modeBefore);
    return true;
}

// --- Phase E: boss rendering --------------------------------------------------
bool test_gamemixin_bosses()
{
    constexpr const char *INI_DIR = "data/bosses";
    if (!fs::exists(INI_DIR))
        return true; // data not deployed: skip (same policy as t_boss)
    if (g_bossCount == 0 && loadBossData(INI_DIR, "data/bosses/data") != 0)
        return true;
    // BUG-C8: a frame number outside the sheet is skipped, not dereferenced.
    // Synthesized copy keeps the case independent of real sheet ids:
    // currentFrame() == 0 against an emptied sheet0.
    if (g_bossCount > 0)
    {
        bossData_t synth = g_bossData[0];
        synth.sheet = 0;
        synth.aims = 1;
        synth.moving.base = 0;
        synth.moving.lenght = 1;
        TestRuntime rt;
        installFixture(rt);
        CGame &game = *CGame::getGame();
        auto &bosses = game.getBosses();
        bosses.clear();
        bosses.emplace_back(4, 4, &synth);
        rt.sheet0_() = std::make_unique<CFrameSet>(); // no frames at all
        CFrame bmp(64, 64);
        bmp.fill(BLACK);
        rt.sw().drawBossses(bmp, 0, 0, 8, 8); // pre-fix: nullptr frame deref
        if (nonBlack(bmp, 0, 0, bmp.width(), bmp.height()) != 0)
        {
            bosses.clear();
            return fail("out-of-range boss frame was drawn");
        }
        bosses.clear();
    }

    const bossData_t *data = nullptr;
    for (int i = 0; i < g_bossCount; ++i)
    {
        const bossData_t *d = getBossData(static_cast<uint8_t>(i));
        if (d && (d->sheet == 0 || d->sheet == 1))
        {
            data = d;
            break;
        }
    }
    if (!data)
        return true;

    TestRuntime rt;
    installFixture(rt);
    CGame &game = *CGame::getGame();
    auto &bosses = game.getBosses();
    bosses.clear();

    // place the boss so its grid rect lands fully inside the screen
    const int16_t bx = static_cast<int16_t>(data->hitbox.x + 2);
    const int16_t by = static_cast<int16_t>(data->hitbox.y + 2);
    bosses.emplace_back(bx, by, data);
    CBoss &boss = bosses.back();
    const int num = boss.currentFrame();
    if (num < 0 || num >= 1024)
    {
        bosses.clear();
        return true; // animation beyond the fixture sheet: skip
    }
    const int gridW = data->hitbox.x + 10;
    const int gridH = data->hitbox.y + 10;
    CFrame bmp(gridW * 8, gridH * 8);
    bmp.fill(BLACK);
    rt.sw().drawBossses(bmp, 0, 0, gridW, gridH);
    const CFrame &frame = *(data->sheet == 0 ? rt.sheet0_()->operator[](num)
                                             : rt.sheet1_()->operator[](num));
    const int pxX = (bx - data->hitbox.x) * 8;
    const int pxY = (by - data->hitbox.y) * 8;
    if (px(bmp, pxX, pxY) != frame.getPixelsConst()[0])
        return fail("boss frame pixel");

    // healthbar_offset shifts the gauge block (plan boss-healthbar-offset §4):
    // bar top outline row moves 8px down, into the gap between name and sprite
    {
        bossData_t base = *data;
        base.show_details = true;
        base.hpbar_off_x = 0;
        base.hpbar_off_y = 0;
        bossData_t shifted = base;
        shifted.hpbar_off_x = 8;
        shifted.hpbar_off_y = 8;

        const int barX = pxX;                    // bRect corner
        const int barY = pxY - 10;               // HP_BAR_HEIGHT + HP_BAR_SPACING

        // baseline: bar outline tops out at its corner (outline drawn last)
        bosses.clear();
        bosses.emplace_back(bx, by, &base);
        bmp.fill(BLACK);
        rt.sw().drawBossses(bmp, 0, 0, gridW, gridH);
        if (px(bmp, barX, barY) != WHITE)
        {
            bosses.clear();
            return fail("healthbar baseline corner");
        }

        // shifted (+8,+8): outline corner moves; old corner stays clear
        // (name draws at x >= barX+8, sprite at y >= barY+10)
        bosses.clear();
        bosses.emplace_back(bx, by, &shifted);
        bmp.fill(BLACK);
        rt.sw().drawBossses(bmp, 0, 0, gridW, gridH);
        if (px(bmp, barX + 8, barY + 8) != WHITE || px(bmp, barX, barY) != BLACK)
        {
            bosses.clear();
            return fail("healthbar offset corner not shifted");
        }
        bosses.clear();
    }

    // P3-C phase-break flash (docs/plans/professional-ui-ux-plan.md §6 F10):
    // the gauge outline blinks yellow/white when a boss crosses a
    // `phase switch at` threshold. Shipped ini phases vary per boss;
    // synthesize a two-threshold boss for determinism. Geometry: boss (4,4),
    // zeroed anchor boxes -> bRect (32,32), hRect (32,22,64,8) (top-pin
    // floor 18 and the edge clamp stay inactive); the clipped outline's top
    // row 22 is clear of the name (rows 14-21), the sprite (row 32+) and
    // the 25% tick (x=48). SW-only: EngineHW needs an SDL renderer.
    {
        bossData_t phased = *data;
        phased.sheet = 0;
        phased.aims = 1;
        phased.moving.base = 0;
        phased.moving.lenght = 1;
        phased.show_details = true;
        phased.hpbar_off_x = 0;
        phased.hpbar_off_y = 0;
        phased.hitbox = hitbox_t{};
        phased.walkbox = hitbox_t{};
        phased.phasePct[0] = 50;
        phased.phasePct[1] = 25;
        phased.phaseCount = 2;
        rt.visual_().bossPhase[0] = 0; // fresh not-seen sentinel
        rt.visual_().bossPhaseFx[0] = 0;
        bosses.clear();
        bosses.emplace_back(4, 4, &phased);
        CBoss &phasedBoss = bosses.back();
        CFrame bar(64, 64);
        bar.fill(BLACK);

        // first sight: the sentinel snapshots silently, no flash
        rt.ticks() = 0; // updateNow false
        rt.sw().drawBossses(bar, 0, 0, 8, 8);
        if (rt.visual_().bossPhase[0] != 1 || rt.visual_().bossPhaseFx[0] != 0 ||
            px(bar, 40, 22) != WHITE)
        {
            bosses.clear();
            return fail("first sight armed the phase flash");
        }

        // cross 50%: phase 2 arms the countdown, outline lights yellow
        phasedBoss.setHP(phasedBoss.maxHp() / 2);
        rt.sw().drawBossses(bar, 0, 0, 8, 8);
        if (rt.visual_().bossPhase[0] != 2 || rt.visual_().bossPhaseFx[0] != 7 ||
            px(bar, 40, 22) != YELLOW)
        {
            bosses.clear();
            return fail("phase 2 break did not arm the flash");
        }

        // decay beat (ticks=2 -> updateNow): 7 -> 6, outline back to white
        rt.ticks() = 2;
        rt.sw().drawBossses(bar, 0, 0, 8, 8);
        if (rt.visual_().bossPhaseFx[0] != 6 || px(bar, 40, 22) != WHITE)
        {
            bosses.clear();
            return fail("phase flash decay beat");
        }

        // cross 25%: phase 3 re-arms even mid-decay
        phasedBoss.setHP(phasedBoss.maxHp() / 4);
        rt.ticks() = 0;
        rt.sw().drawBossses(bar, 0, 0, 8, 8);
        if (rt.visual_().bossPhase[0] != 3 || rt.visual_().bossPhaseFx[0] != 7 ||
            px(bar, 40, 22) != YELLOW)
        {
            bosses.clear();
            return fail("phase 3 break did not re-arm the flash");
        }

        // same phase across draws: never re-arms, decay continues
        rt.ticks() = 2;
        rt.sw().drawBossses(bar, 0, 0, 8, 8);
        if (rt.visual_().bossPhaseFx[0] != 6)
        {
            bosses.clear();
            return fail("same phase re-armed the flash");
        }
        bosses.clear();
    }

    // one static hp bar at a time (plan docs/plans/new_boss_hp_bar_style.md
    // §3b, SW mirror): the first living static boss in collection order owns
    // the screen-fixed 192px bar; a later static boss falls back to the
    // default boss-riding gauge; killing the owner hands the fixed bar to
    // the next living static boss (ruling 2026-12-27). Geometry: 320x240
    // window (sx=40, sy=30), zeroed anchor boxes, boss (4,4) -> bRect
    // (32,32); boss (10,10) -> default hRect (80, 70, 64, 8). Static hRect
    // = (0 + (320-192)/2, 0 + Y_STATUS + 2*FONT_SIZE + 4) = (64, 22, 192,
    // 8); the outline top row is the pixel oracle (fresh sentinel -> WHITE).
    {
        bossData_t statA = *data;
        bossData_t statB = *data;
        for (bossData_t *s : {&statA, &statB})
        {
            s->sheet = 0;
            s->aims = 1;
            s->moving.base = 0;
            s->moving.lenght = 1;
            s->show_details = true;
            s->hpbar_off_x = 0;
            s->hpbar_off_y = 0;
            s->hp_bar_style = BossData::HP_BAR_STATIC;
            s->hitbox = hitbox_t{};
            s->walkbox = hitbox_t{};
            s->death.lenght = 1; // keeps setState(Death) from bouncing to Hidden
        }
        rt.visual_().bossPhase[0] = 0; // fresh not-seen sentinels: no flash
        rt.visual_().bossPhase[1] = 0;
        rt.visual_().bossPhaseFx[0] = 0;
        rt.visual_().bossPhaseFx[1] = 0;
        rt.ticks() = 0; // updateNow false: no decay interference
        CFrame wide(320, 240);
        bosses.clear();
        bosses.emplace_back(4, 4, &statA);
        bosses.emplace_back(10, 10, &statB);

        // owner alive: A carries the fixed bar, B falls back to its default
        // gauge above the sprite, A shows no default block
        wide.fill(BLACK);
        rt.sw().drawBossses(wide, 0, 0, 40, 30);
        if (px(wide, 64, 22) != WHITE || px(wide, 80, 70) != WHITE ||
            px(wide, 32, 22) != BLACK)
        {
            bosses.clear();
            return fail("static bar ownership: owner/loser layout");
        }

        // owner dead: the next living static boss takes the fixed bar over;
        // B's default gauge is gone, A shows nothing
        bosses[0].setState(CBoss::BossState::Death);
        wide.fill(BLACK);
        rt.sw().drawBossses(wide, 0, 0, 40, 30);
        if (px(wide, 64, 22) != WHITE || px(wide, 80, 70) != BLACK ||
            px(wide, 32, 22) != BLACK)
        {
            bosses.clear();
            return fail("static bar death takeover");
        }
        bosses.clear();

        // first-sight gate (ruling 2026-12-27): the fixed bar stays hidden
        // until the sprite first comes into view, then latches on and stays
        // up while the boss walks off-camera again
        rt.visual_().bossSeen[0] = 0;
        bosses.clear();
        bosses.emplace_back(2000, 2000, &statA); // off-camera
        wide.fill(BLACK);
        rt.sw().drawBossses(wide, 0, 0, 40, 30);
        if (px(wide, 64, 22) != BLACK)
        {
            bosses.clear();
            return fail("static bar shown before first sight");
        }
        bosses.clear();
        bosses.emplace_back(4, 4, &statA); // first sight: latches same frame
        wide.fill(BLACK);
        rt.sw().drawBossses(wide, 0, 0, 40, 30);
        if (px(wide, 64, 22) != WHITE)
        {
            bosses.clear();
            return fail("static bar did not latch on first sight");
        }
        bosses.clear();
        bosses.emplace_back(2000, 2000, &statA); // off-camera again
        wide.fill(BLACK);
        rt.sw().drawBossses(wide, 0, 0, 40, 30);
        if (px(wide, 64, 22) != WHITE)
        {
            bosses.clear();
            return fail("static bar latched off-camera");
        }
        bosses.clear();
    }

    // off-screen bosses are skipped
    bosses.clear();
    bosses.emplace_back(2000, 2000, data);
    bmp.fill(BLACK);
    rt.sw().drawBossses(bmp, 0, 0, gridW, gridH);
    if (nonBlack(bmp, 0, 0, bmp.width(), bmp.height()) != 0)
        return fail("off-screen boss drawn");

    // hidden (done) bosses are skipped
    bosses.clear();
    bosses.emplace_back(bx, by, data);
    bosses.back().setState(CBoss::Hidden);
    bmp.fill(BLACK);
    rt.sw().drawBossses(bmp, 0, 0, gridW, gridH);
    if (nonBlack(bmp, 0, 0, bmp.width(), bmp.height()) != 0)
        return fail("hidden boss drawn");
    bosses.clear();
    return true;
}

// --- Phase E: savegame roundtrip ----------------------------------------------
bool test_gamemixin_savegame()
{
    TestRuntime rt;
    rt.ticks() = 123;
    rt.playerFrameOffset_() = 7;
    rt.healthRef_() = 8;
    rt.countdown_() = 9;

    // a default (0x0, layerless) game map cannot round-trip through the
    // savegame (see test_runtime): give the map real content first
    if (!CGame::getMap().resize(20, 25, 0, true))
        return fail("map resize");

    // boss-phases plan M2: mid-cast vfx state (pending strikes/tells and
    // told-lunge ticks) must survive the round trip
    CGame &game = *CGame::getGame();
    game.scheduleFx(FX_EXPLOSION, 3, 4, 7, TELEGRAPH_RED, -1);
    game.scheduleTell(5, 6, 9, TELEGRAPH_YELLOW, -1);
    game.bossLungeDue().assign({0u, 42u});

    CFileMem mem;
    if (!mem.open("savegame-test", "rw+"))
        return fail("open memory file");
    if (!rt.write(mem, "tester"))
        return fail("write savegame");

    rt.ticks() = 0;
    rt.playerFrameOffset_() = 0;
    rt.healthRef_() = 0;
    rt.countdown_() = 0;
    if (!mem.seek(0))
        return fail("seek");
    std::string name;
    if (!rt.read(mem, name))
        return fail("read savegame");
    if (name != "tester")
        return fail("savegame name");
    if (rt.ticks() != 123 || rt.playerFrameOffset_() != 7 ||
        rt.healthRef_() != 8 || rt.countdown_() != 9)
        return fail("savegame fields");
    if (game.pendingFx().size() != 2)
        return fail("pending fx not restored");
    const CGame::pendingFx_t &p0 = game.pendingFx()[0];
    if (p0.effectId != FX_EXPLOSION || p0.tileX != 3 || p0.tileY != 4 ||
        p0.ticks != 7 || p0.glowColor != TELEGRAPH_RED || p0.glowCaster != -1)
        return fail("pending fx fields");
    const CGame::pendingFx_t &p1 = game.pendingFx()[1];
    if (p1.effectId != -1 || p1.tileX != 5 || p1.tileY != 6 || p1.ticks != 9 ||
        p1.glowColor != TELEGRAPH_YELLOW)
        return fail("tell-only entry fields");
    if (game.bossLungeDue().size() != 2 || game.bossLungeDue()[0] != 0 ||
        game.bossLungeDue()[1] != 42)
        return fail("lunge due ticks");
    // leave no vfx state behind for later tests in this binary
    for (int i = 0; i < 64 && !game.pendingFx().empty(); ++i)
        game.tickFx();
    game.bossLungeDue().clear();
    game.getFx().clear();
    return true;
}

bool test_gamemixin()
{
    TestRuntime rt;
    CGame &game = *CGame::getGame();

    // ---- rankUserScore -------------------------------------------------
    constexpr int NB_SCORES = TestRuntime::MAX_SCORES;
    rt.clearScores();
    const int score = game.score();

    // score at/below the worst rank: no placement
    for (int i = 0; i < NB_SCORES; ++i)
        rt.scoreAt(i).score = 1000000 + i;
    if (score >= 1000000 + NB_SCORES - 1)
    {
        LOGE("test_gamemixin: accumulated score %d too high for fixture", score);
        return false;
    }
    if (rt.rankUserScore() != TestRuntime::INVALID)
    {
        LOGE("test_gamemixin: low score was ranked");
        return false;
    }

    // descending table: score[j] = score + 500 - 100*j inserts at j == 6
    for (int j = 0; j < NB_SCORES; ++j)
        rt.scoreAt(j).score = score + 500 - 100 * j;
    const int shifted = score + 500 - 100 * 6;
    if (rt.rankUserScore() != 6)
    {
        LOGE("test_gamemixin: expected rank 6 for score %d", score);
        return false;
    }
    if (rt.scoreAt(6).score != score || rt.scoreAt(6).level != game.level() + 1 ||
        rt.scoreAt(6).name[0] != 0 || rt.scoreAt(7).score != shifted)
    {
        LOGE("test_gamemixin: insertion/shift at rank 6 wrong");
        return false;
    }
    rt.clearScores();

    // ---- getEventText --------------------------------------------------
    struct
    {
        int event;
        const char *line;
        Color color;
    } events[] = {
        {EVENT_SECRET, "SECRET !", CYAN},
        {EVENT_PASSAGE, "PASSAGE", LIGHTGRAY},
        {EVENT_EXTRA_LIFE, "EXTRA LIFE", GREEN},
        {EVENT_GOD_MODE, "GOD MODE!", BLACK},
        {EVENT_RAGE, "RAGE !!!", DARKORANGE},
        {EVENT_FREEZE, "FREEZE TRAP", WHITE},
        {EVENT_TRAP, "TRAP", RED},
        {EVENT_BOAT, "BOAT FOUND", BROWN},
    };
    for (const auto &e : events)
    {
        if (!checkMessage(rt, e.event, e.line, e.color, 100, e.line))
            return false;
    }

    // SUGAR RUSH alternates color every 8 ticks
    rt.ticks() = 0;
    if (!checkMessage(rt, EVENT_SUGAR_RUSH, "SUGAR RUSH", ORANGE, 100, "sugar rush low"))
        return false;
    rt.ticks() = 8;
    if (!checkMessage(rt, EVENT_SUGAR_RUSH, "SUGAR RUSH", LIME, 100, "sugar rush high"))
        return false;

    // YUMMY shows the sugar counter
    game.stats().set(S_SUGAR, 3);
    rt.event() = EVENT_SUGAR;
    if (rt.getEventText(100).lines[0] !=
        "YUMMY 3/" + std::to_string(CGame::MAX_SUGAR_RUSH_LEVEL))
    {
        LOGE("test_gamemixin: YUMMY text wrong");
        return false;
    }
    game.stats().set(S_SUGAR, 0);

    // SHIELD percentage
    game.stats().set(S_SHIELD, 2);
    rt.event() = EVENT_SHIELD;
    if (rt.getEventText(100).lines[0] != "SHIELD 50%")
    {
        LOGE("test_gamemixin: SHIELD text wrong");
        return false;
    }
    game.stats().set(S_SHIELD, 0);

    // EXIT DOOR flashes and is raised one tile
    rt.ticks() = 8;
    rt.event() = EVENT_EXIT_OPENED;
    auto msg = rt.getEventText(100);
    if (msg.lines[0] != "EXIT DOOR IS OPENED" || msg.baseY != 100 - 16)
    {
        LOGE("test_gamemixin: EXIT_OPENED on phase wrong");
        return false;
    }
    rt.ticks() = 0;
    if (!rt.getEventText(100).lines[0].empty())
    {
        LOGE("test_gamemixin: EXIT_OPENED off phase not blank");
        return false;
    }
    rt.ticks() = 0;

    // MSG0..MSGF read their text from the map states
    game.getMap().states().setS(MSG0, "alpha\nbeta");
    rt.event() = MSG0;
    msg = rt.getEventText(100);
    if (msg.lines[0] != "alpha" || msg.lines[1] != "beta" || !msg.lines[2].empty() ||
        msg.color != DARKGRAY || msg.scaleX != 1)
    {
        LOGE("test_gamemixin: MSG0 lines wrong");
        return false;
    }

    // empty MSG state string: no abort, blank lines, raised baseY
    game.getMap().states().setS(MSG0, "");
    msg = rt.getEventText(100);
    if (!msg.lines[0].empty() || !msg.lines[1].empty() || !msg.lines[2].empty() ||
        msg.baseY != 100 - 14)
    {
        LOGE("test_gamemixin: empty MSG0 not blank");
        return false;
    }
    game.getMap().states().setS(MSG0, "alpha\nbeta");

    // unhandled event: empty message
    rt.event() = EVENT_NONE;
    if (!rt.getEventText(100).lines[0].empty())
    {
        LOGE("test_gamemixin: EVENT_NONE produced text");
        return false;
    }

    // ---- manageTimer ---------------------------------------------------
    const int timeBefore = game.timeTaken();
    rt.timer() = 5;
    rt.manageTimer();
    if (rt.timer() != 4 || game.timeTaken() != timeBefore)
    {
        LOGE("test_gamemixin: timer did not just decrement");
        return false;
    }

    CStates &states = game.getMap().states();
    const uint16_t timeoutBefore = states.getU(TIMEOUT);

    // expired timer: timeTaken advances, timer reloads, no timeout set
    states.setU(TIMEOUT, 0);
    rt.timer() = 0;
    rt.manageTimer();
    if (rt.timer() != TestRuntime::tickRate() || game.timeTaken() != timeBefore + 1)
    {
        LOGE("test_gamemixin: expired timer did not reload");
        return false;
    }

    // active timeout counts down each expiry (beep path: m_sound is null)
    states.setU(TIMEOUT, 100);
    rt.timer() = 0;
    rt.manageTimer();
    if (states.getU(TIMEOUT) != 99)
    {
        LOGE("test_gamemixin: TIMEOUT 100 did not decrement");
        return false;
    }
    states.setU(TIMEOUT, 15);
    rt.timer() = 0;
    rt.manageTimer();
    if (states.getU(TIMEOUT) != 14)
    {
        LOGE("test_gamemixin: TIMEOUT 15 did not decrement");
        return false;
    }
    states.setU(TIMEOUT, timeoutBefore);

    // ---- moveCamera ----------------------------------------------------
    const int widthBefore = rt.width_();
    const int heightBefore = rt.height_();
    rt.setWidth(160);
    rt.setHeight(160);
    if (!game.getMap().resize(20, 15, 0, true))
    {
        LOGE("test_gamemixin: map resize failed");
        return false;
    }
    // view 10x10 tiles, deadzones 4; camera coords are half-tiles
    struct
    {
        Pos player;
        int cx;
        int cy;
        int dxCam; // expected camera delta, only one axis moves per call
        int dyCam;
    } cases[] = {
        // up-left: vertical branch takes priority
        {{4, 4}, 10, 10, 0, -1},
        // left edge, vertically centred: horizontal branch
        {{4, 14}, 10, 10, -1, 0},
        // down-right: vertical branch takes priority
        {{16, 16}, 8, 8, 0, +1},
        // right edge, vertically centred: horizontal branch
        {{16, 8}, 8, 8, +1, 0},
        // inside both deadzones: camera stays
        {{10, 10}, 10, 10, 0, 0},
    };
    for (const auto &c : cases)
    {
        game.player().setPos(c.player);
        rt.camX() = c.cx;
        rt.camY() = c.cy;
        rt.moveCamera();
        if (rt.camX() != c.cx + c.dxCam || rt.camY() != c.cy + c.dyCam)
        {
            LOGE("test_gamemixin: moveCamera from player(%d,%d): cam (%d,%d) -> (%d,%d)",
                 c.player.x, c.player.y, c.cx, c.cy, rt.camX(), rt.camY());
            return false;
        }
    }
    rt.setWidth(widthBefore);
    rt.setHeight(heightBefore);
    return true;
}

// --- camera movement: clamps, parity and the diagonal toggle -------------
bool test_gamemixin_camera()
{
    TestRuntime rt;
    installFixture(rt);
    CGame &game = *CGame::getGame();
    CMap &map = game.getMap();
    const int widthBefore = rt.width_();
    const int heightBefore = rt.height_();
    rt.setWidth(64);
    rt.setHeight(64); // 4x4 tiles; upper clamp (10 - 4) * 2 = 12
    map.resize(10, 10, TILES_BLANK, true);
    const bool simulBefore = Engine::cameraSimulDiagonal();

    // lower clamps: player at map corner past both dead-zone edges,
    // camera can not step below 0
    game.player().setPos(Pos{0, 0});
    rt.camX() = 0;
    rt.camY() = 0;
    rt.moveCamera();
    if (rt.camX() != 0 || rt.camY() != 0)
        return fail("camera lower clamp");

    // X upper clamp, Y centered (my=6: y = 9-6 = 3 inside dead zone);
    // odd parity mx=5 x=4 steps up into the 12 clamp
    rt.camX() = 11;
    rt.camY() = 12;
    game.player().setPos(Pos{9, 9});
    rt.moveCamera();
    if (rt.camX() != 12 || rt.camY() != 12)
        return fail("camera X upper clamp");

    // Y upper clamp then hold
    rt.camX() = 12;
    rt.camY() = 11;
    rt.moveCamera(); // my=5: y = 4 steps to 12
    if (rt.camY() != 12)
        return fail("camera Y upper clamp");
    rt.moveCamera(); // mx=my=6: inside dead zone, holds at clamp
    if (rt.camX() != 12 || rt.camY() != 12)
        return fail("camera upper clamp hold");

    // centerCamera always lands on even parity
    rt.camX() = 11;
    rt.camY() = 9;
    rt.centerCamera();
    if ((rt.camX() & 1) != 0 || (rt.camY() & 1) != 0)
        return fail("centerCamera parity even");

    // diagonal player movement: off = Y-priority staircase (X stays),
    // on = both axes step
    Engine::setCameraSimulDiagonal(false);
    game.player().setPos(Pos{1, 1});
    rt.camX() = 4;
    rt.camY() = 4; // mx=my=2: x=y=-1 past both upper dead-zone edges
    rt.moveCamera();
    if (rt.camX() != 4 || rt.camY() != 3)
        return fail("camera staircase toggle off");
    rt.camX() = 4;
    rt.camY() = 4;
    Engine::setCameraSimulDiagonal(true);
    rt.moveCamera();
    if (rt.camX() != 3 || rt.camY() != 3)
        return fail("camera simultaneous toggle on");
    Engine::setCameraSimulDiagonal(simulBefore);

    rt.setWidth(widthBefore);
    rt.setHeight(heightBefore);
    return true;
}

// --- extended fx: software renderer draw passes (Phase 3) -------------------
bool test_gamemixin_fx_draw()
{
    TestRuntime rt;
    installFixture(rt);
    CGame &game = *CGame::getGame();
    CMap &map = game.getMap();
    rt.setWidth(64);
    rt.setHeight(64); // 4x4 tiles
    map.clear();
    map.resize(10, 10, TILES_BLANK, true);
    game.getMonsters().clear();
    game.getBosses().clear();
    game.getFx().clear();
    game.getFx().clear();
    // the player always draws at their position now (P0): keep them outside
    // every viewport this suite renders
    game.player().setPos(Pos{0, 9});
    rt.animator_()->reloadTileData();

    // synthetic single-layer entry appended on top of the seeded table
    const size_t saved = g_fxData.size();
    g_fxData.push_back({.id = 0, .sheet = 0, .speed = 1, .flags = FX_ONESHOT,
                        .ttl = 0, .w = 48, .h = 48, .back = {0, 0}, .front = {0, 4},
                        .onEnd = nullptr});
    const int fxId = static_cast<int>(g_fxData.size()) - 1;
    rt.fxSheet_() = solidSet(8, 48, 48, 8);
    const uint32_t frameColor = solidColor(0, 8);

    CFrame bmp(64, 64);
    bool ok = true;

    // camera at origin: 48x48 frame anchored centered on spawn px
    rt.camX() = 0;
    rt.camY() = 0;
    game.spawnFxPx(fxId, 32, 32);
    rt.sw().drawViewPortDynamic(bmp);
    if (px(bmp, 8, 8) != frameColor || px(bmp, 55, 55) != frameColor ||
        px(bmp, 7, 7) != BLACK || px(bmp, 56, 56) != BLACK)
        ok = fail("fx origin bbox centered");
    game.getFx().clear();

    // off-view spawn paints zero pixels
    if (ok)
    {
        game.spawnFxPx(fxId, 300, 300);
        rt.sw().drawViewPortDynamic(bmp);
        if (nonBlack(bmp, 0, 0, 64, 64) != 0)
            ok = fail("fx off-view paints");
        game.getFx().clear();
    }

    // dynamic even parity (cam 12: mx=my=6, ox=oy=0): view origin (96,96)
    if (ok)
    {
        rt.camX() = 12;
        rt.camY() = 12;
        game.spawnFxPx(fxId, 128, 128); // screen center (32,32)
        rt.sw().drawViewPortDynamic(bmp);
        if (px(bmp, 32, 32) != frameColor || px(bmp, 7, 7) != BLACK)
            ok = fail("fx dynamic even parity");
        game.getFx().clear();
    }

    // dynamic odd parity pins the spec R2 origin (5*16 + 8 = 88): a frame
    // centered on screen x=5 is left-clipped and ends at x=28; a flipped
    // origin (80) would paint through x=36
    if (ok)
    {
        rt.camX() = 11; // mx = 5, ox = 1
        game.spawnFxPx(fxId, 93, 128);
        rt.sw().drawViewPortDynamic(bmp);
        if (px(bmp, 0, 32) != frameColor || px(bmp, 28, 32) != frameColor ||
            px(bmp, 33, 32) != BLACK)
            ok = fail("fx dynamic odd parity origin");
        game.getFx().clear();
    }

    g_fxData.resize(saved);
    rt.fxSheet_().reset();
    return ok;
}

// --- BUG 2026-12-05: beginLevelIntro event-state reset ----------------------
// beginLevelIntro() is the funnel for timeout restarts and menu new-games;
// it must reset the host event banner (m_currentEvent) and display countdown
// (m_eventCountdown) or the previous level's banner draws over the new level
// and a stale countdown delays its first event (docs/bugs/
// event-queue-level-switch-2026-12-05.md). No archive is set, so loadLevel()
// fails at its BUG-C7 guard after the reset -- the clears run first.
bool test_gamemixin_event_reset()
{
    TestRuntime rt;
    CGame &game = *CGame::getGame();
    const CGame::GameMode modeBefore = game.mode();
    const int eventBefore = rt.event();
    const int countdownBefore = rt.eventCountdown_();
    const int introBefore = rt.countdown_();

    rt.event() = EVENT_POISON;
    rt.eventCountdown_() = 42;
    rt.beginLevelIntro(CGame::MODE_TIMEOUT);
    bool ok = true;
    if (rt.event() != EVENT_NONE)
        ok = fail("beginLevelIntro stale m_currentEvent");
    else if (rt.eventCountdown_() != 0)
        ok = fail("beginLevelIntro stale m_eventCountdown");

    rt.event() = eventBefore;
    rt.eventCountdown_() = countdownBefore;
    rt.countdown_() = introBefore;
    game.setMode(modeBefore);
    return ok;
}

// --- docs/bugs/resolved/event-banner-brief-display-2026-12-26.md: per-type holds ---
// Layer 1 pins the event type -> valstore ID mapping (eventHoldId); layer 2
// drives the queue through manageCurrentEvent() and pins the actual hold
// duration, which previously had no coverage.
bool test_gamemixin_event_hold()
{
    bool ok = true;

    struct HoldCase
    {
        int event;
        int hold;
    };
    const HoldCase cases[] = {
        {EVENT_TRAP, ID_TRAP_MSG_COUNTDOWN_DELAY},
        {EVENT_FREEZE, ID_TRAP_MSG_COUNTDOWN_DELAY},
        {EVENT_POISON, ID_TRAP_MSG_COUNTDOWN_DELAY},
        {EVENT_EXIT_OPENED, ID_ANNOUNCE_COUNTDOWN_DELAY},
        {EVENT_SECRET, ID_ANNOUNCE_COUNTDOWN_DELAY},
        {EVENT_PASSAGE, ID_ANNOUNCE_COUNTDOWN_DELAY},
        {EVENT_EXTRA_LIFE, ID_ANNOUNCE_COUNTDOWN_DELAY},
        {EVENT_BOAT, ID_ANNOUNCE_COUNTDOWN_DELAY},
        {EVENT_SUGAR, ID_POWERUP_COUNTDOWN_DELAY},
        {EVENT_SHIELD, ID_POWERUP_COUNTDOWN_DELAY},
        {EVENT_SUGAR_RUSH, ID_POWERUP_COUNTDOWN_DELAY},
        {EVENT_GOD_MODE, ID_POWERUP_COUNTDOWN_DELAY},
        {EVENT_RAGE, ID_POWERUP_COUNTDOWN_DELAY},
        {MSG0, ID_MSG_COUNTDOWN_DELAY},
        {MSGF, ID_MSG_COUNTDOWN_DELAY},
        {0x80, ID_EVENT_COUNTDOWN_DELAY}, // unlisted value: generic default
    };
    for (const auto &c : cases)
    {
        if (TestRuntime::eventHoldId(c.event) != c.hold)
            ok = fail("eventHoldId type mapping");
    }

    // layer 2: a queued EVENT_POISON (the only public enqueue path) is
    // fetched with the hazard hold and cleared exactly at expiry
    CGame &game = *CGame::getGame();
    const int poisonBefore = game.stats().get(S_POISON);
    const int poisonNextBefore = game.stats().get(S_POISON_NEXT);
    TestRuntime rt;
    game.clearEvents();
    rt.event() = EVENT_NONE;
    rt.eventCountdown_() = 0;
    game.addPoison(1);
    rt.manageCurrentEvent();
    const int hold = getValStore(ID_TRAP_MSG_COUNTDOWN_DELAY);
    if (rt.event() != EVENT_POISON)
        ok = fail("event hold: poison not fetched");
    else if (rt.eventCountdown_() != hold)
        ok = fail("event hold: wrong hold for hazard");
    else
    {
        for (int i = 0; i < hold - 1 && rt.event() == EVENT_POISON; ++i)
            rt.manageCurrentEvent();
        if (rt.eventCountdown_() != 1)
            ok = fail("event hold: expired early");
        rt.manageCurrentEvent(); // countdown 1 -> 0
        if (rt.eventCountdown_() != 0)
            ok = fail("event hold: countdown not zero at expiry");
        rt.manageCurrentEvent(); // event clears on the tick after expiry
        if (rt.event() != EVENT_NONE)
            ok = fail("event hold: event not cleared at expiry");
    }

    game.stats().set(S_POISON, poisonBefore);
    game.stats().set(S_POISON_NEXT, poisonNextBefore);
    game.clearEvents();
    rt.event() = EVENT_NONE;
    rt.eventCountdown_() = 0;
    return ok;
}

// --- docs/plans/you_win.md: victory flow -------------------------------------
// Clearing the final level (no uuid target) must keep m_level on the final
// index (rankUserScore() records the level actually played), raise the
// MODE_YOU_WIN banner behind a countdown, then route to the Hall of Heroes
// (MODE_HISCORES) with a qualifying score; with hi-scores disabled the same
// expiry must land back on the title screen via restartGame().
// scoresLoaded_ is pre-set so the expiry leg never loadScores()es the repo's
// real hiscores-cs3.dat (suites run with cwd = source root).
bool test_gamemixin_you_win()
{
    CGame &game = *CGame::getGame();
    const CGame::GameMode modeBefore = game.mode();
    const int levelBefore = game.level();
    bool ok = true;

    CMapArch arch;
    for (int i = 0; i < 3; ++i)
        arch.add(std::make_unique<CMap>(12, 12));
    game.setMapArch(&arch);
    CMap &map = game.getMap();
    map.states().clear(); // no uuid targets, no timeout bonus
    game.stats().set(S_CHUTE, 0);
    game.setLevel(2); // final index of the 3-map archive

    // leg 1: qualifying score -> Hall of Heroes records the final level
    {
        TestRuntime rt;
        installFixture(rt);
        rt.clearScores();
        rt.scoresLoaded_() = true; // skip loadScores() (see header comment)
        rt.enableHiScore();
        const int scoreBefore = game.score();
        rt.nextLevel();
        if (game.mode() != CGame::MODE_YOU_WIN)
            ok = fail("you win: banner mode not set");
        else if (game.level() != 2)
            ok = fail("you win: level wrapped off the final index");
        else if (game.score() < scoreBefore + 500)
            ok = fail("you win: level bonus not banked");
        else if (rt.countdown_() <= 0)
            ok = fail("you win: no intro countdown");
        // drain the banner countdown; the widened game-over branch routes
        // to the Hall of Heroes. inputPlayerName() never completes headless,
        // so the flow parks at HISCORES -- exactly where the plan puts it.
        for (int i = 0; i < 200 && game.mode() == CGame::MODE_YOU_WIN; ++i)
            rt.mainLoop();
        if (game.mode() != CGame::MODE_HISCORES)
            ok = fail("you win: Hall of Heroes not reached");
        else if (rt.scoreRank_() == TestRuntime::INVALID)
            ok = fail("you win: score did not qualify");
        else if (rt.scoreAt(rt.scoreRank_()).level != 3)
            ok = fail("you win: recorded level != final level played");
    }

    // leg 2: hi-scores disabled -> countdown expiry returns to the title
    game.setLevel(2);
    {
        TestRuntime rt;
        installFixture(rt);
        rt.nextLevel();
        if (game.mode() != CGame::MODE_YOU_WIN)
            ok = fail("you win (no hi-scores): banner mode not set");
        for (int i = 0; i < 200 && game.mode() != CGame::MODE_TITLE; ++i)
            rt.mainLoop();
        if (game.mode() != CGame::MODE_TITLE)
            ok = fail("you win (no hi-scores): no return to title");
    }

    // restore shared singleton state for later suites
    map.states().clear();
    game.stats().set(S_CHUTE, 0);
    game.setMapArch(nullptr);
    game.setLevel(levelBefore);
    game.setMode(modeBefore);
    return ok;
}

// --- ESC/START back-navigation (docs/plans/archive/esc-back-ui-plan.md §6) ------------
namespace
{
    // Seed a menu with `count` role-less items and park the cursor on `index`.
    // manageMenu() calls current() unconditionally -- an empty menu is UB, so
    // every driven menu must be seeded first.
    void seedMenu(CMenu &menu, int count, int index)
    {
        menu.clear();
        for (int i = 0; i < count; ++i)
            menu.addItem(CMenuItem("ITEM"));
        menu.setCurrent(index);
    }
}

bool test_gamemixin_esc_back()
{
    TestRuntime rt;
    CGame &game = *CGame::getGame();
    const auto modeBefore = game.mode();
    bool ok = true;

    // -- pin 1: USERSELECT -> TITLE via ESC -------------------------------------
    {
        // mirror the real flow: NEW GAME deactivated MAINMENU, but the
        // menu object (items + cursor) survived; cursor parked off zero
        // so a reset would be caught.
        rt.clearKeyStates();
        rt.menus_().setActive(MENUID_MAINMENU, false);
        seedMenu(*rt.menus_().get(MENUID_MAINMENU), 3, 1);
        seedMenu(*rt.menus_().get(MENUID_USERS), 4, 0);
        game.setMode(CGame::MODE_USERSELECT);
        rt.optionCooldown_() = 0;
        rt.keyState_(TestRuntime::Key_Escape) = 1;
        rt.mainLoop();
        if (game.mode() != CGame::MODE_TITLE)
            ok = fail("esc back: userselect did not reach title");
        else if (!rt.menus_().isMenuActive(MENUID_MAINMENU))
            ok = fail("esc back: mainmenu not reactivated");
        else if (rt.menus_().get(MENUID_MAINMENU)->index() != 1)
            ok = fail("esc back: mainmenu cursor not preserved");
        else if (rt.keyState_(TestRuntime::Key_Escape) != 0 ||
                 rt.keyRepeter_(TestRuntime::Key_Escape) != TestRuntime::KEY_NO_REPETE)
            ok = fail("esc back: esc not consumed");
        else if (rt.cooldown_() != TestRuntime::GAME_MENU_COOLDOWN)
            ok = fail("esc back: game menu cooldown not armed");
    }

    // -- pin 2: same transition via BUTTON_START (Q2) ---------------------------
    {
        rt.clearKeyStates();
        rt.menus_().setActive(MENUID_MAINMENU, false);
        seedMenu(*rt.menus_().get(MENUID_MAINMENU), 3, 1);
        seedMenu(*rt.menus_().get(MENUID_USERS), 4, 0);
        game.setMode(CGame::MODE_USERSELECT);
        rt.optionCooldown_() = 0;
        rt.buttonState_(TestRuntime::BUTTON_START) = 1;
        rt.mainLoop();
        if (game.mode() != CGame::MODE_TITLE)
            ok = fail("start back: userselect did not reach title");
        else if (rt.buttonState_(TestRuntime::BUTTON_START) != 0)
            ok = fail("start back: button not consumed");
        else if (!rt.menus_().isMenuActive(MENUID_MAINMENU))
            ok = fail("start back: mainmenu not reactivated");
    }

    // -- pin 3: SKLLSELECT -> USERSELECT saves the skill cursor (Q3) ------------
    {
        rt.clearKeyStates();
        seedMenu(*rt.menus_().get(MENUID_SKILLS), 3, 2);
        seedMenu(*rt.menus_().get(MENUID_USERS), 4, 0);
        game.setMode(CGame::MODE_SKLLSELECT);
        rt.optionCooldown_() = 0;
        rt.keyState_(TestRuntime::Key_Escape) = 1;
        rt.mainLoop();
        if (game.mode() != CGame::MODE_USERSELECT)
            ok = fail("esc back: skillselect did not reach userselect");
        else if (rt.optionCooldown_() != TestRuntime::MAX_OPTION_COOLDOWN)
            ok = fail("esc back: option cooldown not armed");
        else if (rt.skillCursorSaved_() != 2)
            ok = fail("esc back: skill cursor not saved");
    }

    // -- pin 4: Q3 round trip -- ESC back, confirm a user, highlight restored ---
    {
        // drain the entry cooldown with idle ticks (the gate itself is
        // pinned below); the user menu survives idle ticks untouched.
        for (int i = 0; i < TestRuntime::MAX_OPTION_COOLDOWN && rt.optionCooldown_() > 0; ++i)
            rt.mainLoop();
        CMenu &users = *rt.menus_().get(MENUID_USERS);
        users.clear();
        users.addItem(CMenuItem("HUNTER", TestRuntime::MENU_ITEM_SELECT_USER)).setUserData(0);
        users.setCurrent(0);
        rt.keyState_(TestRuntime::Key_Space) = 1;
        rt.mainLoop();
        // m_skill is 0 (fresh runtime): initSkillMenu() parks the cursor
        // there, so index 2 proves the saved-cursor restore ran.
        if (game.mode() != CGame::MODE_SKLLSELECT)
            ok = fail("q3 round trip: user confirm did not reach skillselect");
        else if (rt.menus_().get(MENUID_SKILLS)->index() != 2)
            ok = fail("q3 round trip: skill highlight not restored");
    }

    // -- pin 5: new-game entry clears the saved highlight -----------------------
    {
        rt.clearKeyStates();
        rt.skillCursorSaved_() = 3; // stale highlight from an earlier trip
        rt.menus_().setActive(MENUID_MAINMENU, true);
        rt.menus_().setActive(MENUID_GAMEMENU, false);
        CMenu &main = *rt.menus_().get(MENUID_MAINMENU);
        main.clear();
        main.addItem(CMenuItem("NEW GAME", TestRuntime::MENU_ITEM_NEW_GAME));
        main.setCurrent(0);
        game.setMode(CGame::MODE_TITLE);
        rt.cooldown_() = 0;
        rt.optionCooldown_() = 0;
        rt.keyState_(TestRuntime::Key_Space) = 1;
        rt.mainLoop();
        if (game.mode() != CGame::MODE_USERSELECT)
            ok = fail("new game: did not reach userselect");
        else if (rt.skillCursorSaved_() != -1)
            ok = fail("new game: saved highlight not cleared");
    }

    // -- pin 6: OPTIONS from the game menu returns to MODE_PLAY, menu open (Q1) --
    {
        rt.clearKeyStates();
        rt.menus_().setActive(MENUID_GAMEMENU, true);
        rt.menus_().setActive(MENUID_MAINMENU, false);
        seedMenu(*rt.menus_().get(MENUID_OPTIONMENU), 3, 0);
        game.setMode(CGame::MODE_OPTIONS);
        rt.optionCooldown_() = 0;
        rt.cooldown_() = 0;
        rt.keyState_(TestRuntime::Key_Escape) = 1;
        rt.mainLoop();
        // no further mainLoop(): MODE_PLAY would enter manageGamePlay()
        // without a map.
        if (game.mode() != CGame::MODE_PLAY)
            ok = fail("q1: options game origin did not reach play");
        else if (!rt.menus_().isMenuActive(MENUID_GAMEMENU))
            ok = fail("q1: game menu not left active");
        else if (rt.cooldown_() != TestRuntime::GAME_MENU_COOLDOWN)
            ok = fail("q1: game menu cooldown not armed");
        else if (rt.keyState_(TestRuntime::Key_Escape) != 0)
            ok = fail("q1: esc not consumed");
    }

    // -- pin 7: OPTIONS from the title returns to TITLE, main menu as it was ----
    {
        rt.clearKeyStates();
        // title origin: the OPTIONS handler never touched either menu's
        // active flag -- MAINMENU was still open when OPTIONS was clicked.
        rt.menus_().setActive(MENUID_GAMEMENU, false);
        rt.menus_().setActive(MENUID_MAINMENU, true);
        seedMenu(*rt.menus_().get(MENUID_MAINMENU), 3, 1);
        seedMenu(*rt.menus_().get(MENUID_OPTIONMENU), 3, 0);
        game.setMode(CGame::MODE_OPTIONS);
        rt.optionCooldown_() = 0;
        rt.keyState_(TestRuntime::Key_Escape) = 1;
        rt.mainLoop();
        if (game.mode() != CGame::MODE_TITLE)
            ok = fail("title origin: options did not reach title");
        else if (!rt.menus_().isMenuActive(MENUID_MAINMENU))
            ok = fail("title origin: mainmenu not active");
        else if (rt.menus_().get(MENUID_MAINMENU)->index() != 1)
            ok = fail("title origin: mainmenu cursor not preserved");
    }

    // -- pins 8/9: cooldown gate + idle fall-through on all three screens -------
    {
        struct ScreenCase
        {
            CGame::GameMode mode;
            MenuID menu;
        };
        const ScreenCase cases[] = {
            {CGame::MODE_USERSELECT, MENUID_USERS},
            {CGame::MODE_SKLLSELECT, MENUID_SKILLS},
            {CGame::MODE_OPTIONS, MENUID_OPTIONMENU},
        };
        for (const auto &c : cases)
        {
            // pin 8: cooldown armed + ESC latched -> gated, not consumed.
            rt.clearKeyStates();
            seedMenu(*rt.menus_().get(c.menu), 3, 0);
            game.setMode(c.mode);
            rt.optionCooldown_() = 2;
            rt.keyState_(TestRuntime::Key_Escape) = 1;
            rt.mainLoop();
            if (game.mode() != c.mode)
                ok = fail("cooldown gate: transitioned with cooldown armed");
            else if (rt.optionCooldown_() != 1)
                ok = fail("cooldown gate: manageMenu did not run");
            else if (rt.keyState_(TestRuntime::Key_Escape) != 1)
                ok = fail("cooldown gate: esc consumed while gated");
            // pin 9: no back input -> falls through to manageMenu, stays.
            rt.clearKeyStates();
            rt.optionCooldown_() = 0;
            rt.mainLoop();
            if (game.mode() != c.mode)
                ok = fail("idle: unexpected transition without back input");
        }
    }

    // -- pin 10: option values still mirror their members after a round trip ----
    {
        rt.clearKeyStates();
        // real entry: click OPTIONS on the open main menu -- the real
        // initOptionMenu() builds the items bound to the CRuntime members.
        rt.menus_().setActive(MENUID_MAINMENU, true);
        rt.menus_().setActive(MENUID_GAMEMENU, false);
        CMenu &main = *rt.menus_().get(MENUID_MAINMENU);
        main.clear();
        main.addItem(CMenuItem("OPTIONS", TestRuntime::MENU_ITEM_OPTIONS));
        main.setCurrent(0);
        game.setMode(CGame::MODE_TITLE);
        rt.cooldown_() = 0;
        rt.optionCooldown_() = 0;
        rt.keyState_(TestRuntime::Key_Space) = 1;
        rt.mainLoop();
        if (game.mode() != CGame::MODE_OPTIONS)
            ok = fail("options mirror: real entry did not reach options");
        // drain the entry cooldown with idle ticks; Space stays latched
        // (a real session's keyup would clear it) but the cooldown gates
        // the re-trigger.
        for (int i = 0; i < TestRuntime::DEFAULT_OPTION_COOLDOWN && rt.optionCooldown_() > 0; ++i)
            rt.mainLoop();
        rt.keyState_(TestRuntime::Key_Space) = 0;
        rt.keyState_(TestRuntime::Key_Escape) = 1;
        rt.mainLoop();
        if (game.mode() != CGame::MODE_TITLE)
            ok = fail("options mirror: esc back did not reach title");
        CMenuItem *mv = rt.menus_().get(MENUID_OPTIONMENU)->getItemByRole(TestRuntime::MENU_ITEM_MUSIC_VOLUME);
        // m_musicVolume defaults to 10, range 0..10: left() moves it to 9
        // through the bound member -- the binding survived the round trip.
        if (mv == nullptr)
            ok = fail("options mirror: item lost across the round trip");
        else if (!mv->left() || mv->value() != 9)
            ok = fail("options mirror: value/member binding broken");
    }

    game.setMode(modeBefore);
    return ok;
}

// --- particule fx SW oracle (particle-fx-plan.md §5) ------------------------
bool test_gamemixin_particulefx()
{
    TestRuntime rt;
    installFixture(rt);
    CGame &game = *CGame::getGame();
    CMap &map = game.getMap();
    rt.animator_()->reloadTileData();
    rt.setWidth(64);
    rt.setHeight(64); // 4x4 tiles
    map.clear();
    map.resize(10, 10, TILES_BLANK, true);
    game.getMonsters().clear();
    game.getFx().clear();
    game.getBosses().clear();
    // the player always draws at their position (P0): park them in a cell
    // outside the viewport this test renders
    game.player().setPos(Pos{0, 9});
    rt.camX() = 0;
    rt.camY() = 0;
    rt.ticks() = 100; // even: the bump-flash parity blink stays off

    const uint16_t fxBefore = map.statesConst().getU(PARTICLE_FX);

    // off (key absent -- setU(k, 0) erases): two draws at the same tick are
    // pixel-identical, the pass touches nothing
    CFrame bmpA(64, 64);
    CFrame bmpB(64, 64);
    map.states().setU(PARTICLE_FX, 0);
    rt.sw().drawViewPortDynamic(bmpA);
    rt.sw().drawViewPortDynamic(bmpB);
    for (int i = 0; i < 64 * 64; ++i)
        if (bmpA.getPixelsConst()[i] != bmpB.getPixelsConst()[i])
            return fail("particule fx off: pass is not inert");

    // snow on: only shade-variant white flakes appear -- an opaque gray ramp
    // v<<16|v<<8|v with v in [(r*(256-shadeJit))>>8, 255] -- bounded by
    // count * w * (h + hJit) (flake overlap and edge clipping only lower
    // the count). Derived from the descriptor, so retuning stays green.
    map.states().setU(PARTICLE_FX, ParticuleFx_Snow);
    CFrame bmpC(64, 64);
    rt.sw().drawViewPortDynamic(bmpC);
    const ParticuleFxDef *def = getParticuleFxDef(ParticuleFx_Snow);
    const uint32_t vMin = (def->r * (256 - def->shadeJit)) >> 8;
    int changed = 0;
    for (int i = 0; i < 64 * 64; ++i)
    {
        const uint32_t a = bmpA.getPixelsConst()[i];
        const uint32_t c = bmpC.getPixelsConst()[i];
        if (a == c)
            continue;
        const uint32_t v = c & 0xff;
        if ((c >> 24) != 0xff || (c & 0xffffff) != v * 0x00010101u || v < vMin)
            return fail("particule fx snow: non-flake pixel changed");
        ++changed;
    }
    if (changed == 0 ||
        changed > (int)def->count * def->w * (def->h + def->hJit))
        return fail("particule fx snow: changed-pixel count out of bounds");

    // blink mechanism pin: a zero-area rect (the firefly off-phase
    // degenerates h to 0) draws nothing -- the pass stays renderer-generic
    // on this
    CFrame bmpZ(16, 16);
    bmpZ.fill(BLACK);
    rt.sw().drawRect(bmpZ, rect_t{.x = 0, .y = 0, .width = 8, .height = 0}, WHITE, true);
    if (nonBlack(bmpZ, 0, 0, 16, 16) != 0)
        return fail("particule fx: zero-height rect drew pixels");

    // snow2 on: the mix -- changed pixels are opaque grays in either the
    // snow ramp (v >= (s2->r * (256 - s2->shadeJit)) >> 8) or the ash mix
    // ramp, bounded by the combined half-and-half areas
    map.states().setU(PARTICLE_FX, ParticuleFx_Snow2);
    CFrame bmpD(64, 64);
    rt.sw().drawViewPortDynamic(bmpD);
    const ParticuleFxDef *s2 = getParticuleFxDef(ParticuleFx_Snow2);
    const ParticuleFxDef *ash = getParticuleFxDef(ParticuleFx_Ash);
    const uint32_t vSnowMin = (s2->r * (256 - s2->shadeJit)) >> 8;
    const uint32_t vAshMin = (ash->r * (256 - ash->shadeJit)) >> 8;
    const uint32_t vAshMax = ash->r;
    int changed2 = 0;
    for (int i = 0; i < 64 * 64; ++i)
    {
        const uint32_t a = bmpA.getPixelsConst()[i];
        const uint32_t d = bmpD.getPixelsConst()[i];
        if (a == d)
            continue;
        const uint32_t v = d & 0xff;
        if ((d >> 24) != 0xff || (d & 0xffffff) != v * 0x00010101u ||
            !((v >= vSnowMin) || (v >= vAshMin && v <= vAshMax)))
            return fail("particule fx snow2: non-flake pixel changed");
        ++changed2;
    }
    if (changed2 == 0 ||
        changed2 > (int)(s2->count / 2) * s2->w * (s2->h + s2->hJit) +
                       (int)(s2->count / 2) * ash->w * (ash->h + ash->hJit))
        return fail("particule fx snow2: changed-pixel count out of bounds");

    map.states().setU(PARTICLE_FX, fxBefore);
    return true;
}
