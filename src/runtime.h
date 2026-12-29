#pragma once
/*
    cs3-runtime-sdl
    Copyright (C) 2024  Francois Blanchette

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
#include <cstddef>
#include "gamemixin.h"
#ifndef SDL_MAIN_HANDLED
#define SDL_MAIN_HANDLED
#endif
#include <SDL3/SDL.h>
#include "SDL3/SDL_gamepad.h"
#include <vector>
#include <unordered_map>
#include <memory>
#include "shared/interfaces/ISound.h"
#include "tileset_tex.h"
#include "summary.h"

class ISound;
class CFrameSet;
class CMenu;
class CGameUI;
class EngineHW;
class EngineSW;
class MenuManager;
typedef std::vector<std::string> StringVector;

struct Rez
{
    int w;
    int h;
};

class CRuntime : public CGameMixin
{
public:
    CRuntime();
    ~CRuntime() override;

    void paint();
    void run();
    bool initSDL();
    void doInput();
    void preRun();
    void enableMusic(bool state);
    void stopMusic() override;
    void startMusic() override;
    void save() override;
    void load() override;
    bool parseConfig(uint8_t *buf);
    void setConfig(const char *key, const char *val);
    void setWorkspace(const char *workspace);
    void initOptions();
    void setStartLevel(int level);
    bool isRunning() const;
    // m_app is private: one-line observability for the fullscreen smoke path
    bool isFullscreen() const { return m_app.isFullscreen; }
    void init(CMapArch *maparch, int index) override;
    void setVerbose(bool enable);
    void notifyExitFullScreen();
    bool checkMusicFiles();
    void loadColorMaps(const int userID);
    bool createSDLWindow();
    void initEngine();
    Rez getScreenSize();
    Rez getWindowSize();
    rect_t getSafeAreaWindow();
    rect_t windowRect2textureRect(const rect_t &wRect);
    void debugSDL();
    bool saveToFile(const std::string filepath, const std::string name);
    bool loadFromFile(const std::string filepath, std::string &name);
    bool isValidSavegame(const std::string &filepath);
    void handleWindowResize();
    SDL_RendererLogicalPresentation getLogicalPresentationMode(const int logicalW, const int logicalH);

private:
    typedef struct
    {
        SDL_Renderer *renderer;
        SDL_Window *window;
        SDL_Texture *texture;
        bool isFullscreen;
        int windowedX;
        int windowedY;
        int windowedWidth;
        int windowedHeigth;
    } App;

    struct posF_t
    {
        float x;
        float y;
    };

    struct pos_t
    {
        int x;
        int y;
    };

    static void cleanup();
    void preloadAssets() override;
    // retry GetRenderOutputSize and set the render viewport to it; false =
    // size never became valid, viewport kept (BUG-H21 semantics)
    bool refreshOutputViewport();
    // set logical presentation from the currently selected resolution
    void applyRezPresentation();
    // pick the fullscreen videomode per the valstore operator before every
    // SDL_SetWindowFullscreen(..., true): hardware = closest mode to the
    // selected SCREEN resolution; soft (or any failure) = borderless NULL
    void applyFullscreenVideomode();
    bool initControllers();
    void initMusic();
    void initSounds();
    void keyReflector(SDL_Keycode key, uint8_t keyState);
    bool loadScores() override;
    bool saveScores() override;
    void openMusicForLevel(int i) override;
    void setupTitleScreen() override;
    void takeScreenshot() override;
    void sanityTest() override {};
    void toggleFullscreen() override;
    void manageTitleScreen() override;
    void toggleGameMenu() override;
    bool manageGameMenu() override;
    void manageUserMenu() override;
    void manageSkillMenu() override;
    void manageLevelSummary() override;
    void initLevelSummary() override;
    void changeMoodMusic(CGame::GameMode mode) override;
    void manageSplash() override;

    std::unique_ptr<IMusic> m_music;
    std::shared_ptr<ISound> m_sound;

    std::unique_ptr<CFrameSet> m_titlePix;
    bool m_musicEnabled = false;
    App m_app;
    // last logical presentation size applied by handleWindowResize
    // (dynamic viewport plan Step 4: replaces function-local statics)
    int m_lastLogicalW = 0;
    int m_lastLogicalH = 0;
    std::unordered_map<std::string, std::string> m_config;
    std::vector<std::string> m_musicFiles;
    std::vector<std::string> m_soundFiles;
    std::vector<std::vector<std::string>> m_assetFiles;
    std::vector<std::string> m_userNames;
    std::vector<std::string> m_layers;
    std::string m_workspace = "";
    std::string m_credits;
    char *m_scroll = nullptr;
    uint32_t m_scrollPtr = 0;
    int m_startLevel;
    int m_skill;
    int m_resolution = 0;
    int m_fullscreen = 0;
    int m_musicVolume = 10;
    int m_sndVolume = 10;
    int m_xAxisSensitivity = 10;
    int m_yAxisSensitivity = 10;
    float m_stickX = 0.0f;
    float m_stickY = 0.0f;
    enum AnalogDir
    {
        ANA_NONE,
        ANA_UP,
        ANA_DOWN,
        ANA_LEFT,
        ANA_RIGHT
    };
    AnalogDir m_lastAnalogDir = ANA_NONE;

    bool m_verbose = false;
    bool m_trace = false;
    bool m_isRunning = true;
    CFrame *m_bitmap = nullptr;
    // Indexed directly by SDL button ids (SDL_BUTTON_LEFT=1 .. SDL_BUTTON_X2=5),
    // so the array must cover SDL_BUTTON_X2; other ids are rejected at the write.
    uint8_t m_mouseButtons[SDL_BUTTON_X2 + 1] = {};
    std::string m_input;
    bool m_hasFocus;

protected:
    // Test-visible surface (esc-back-ui plan §3.3/§6): the unit-test
    // subclass seeds and inspects menus and reads the skill cursor saved
    // by ESC-back. UI/session state only -- never serialized, so no
    // ENGINE_VERSION bump.
    std::unique_ptr<MenuManager> m_menus;
    int m_skillCursorSaved = -1;
    // Music regression (2026-12-28): the headless test injects a fake
    // IMusic and flips the enable flag to observe openMusicForLevel().
    std::unique_ptr<IMusic> &musicSlot() { return m_music; }
    bool &musicEnabledFlag() { return m_musicEnabled; }

private:
    // Vector to hold pointers to opened game controllers
    std::vector<SDL_Gamepad *> m_gameControllers;

    std::vector<Rez> m_resolutions = {
        {640, 480},
        {800, 600},
        {1024, 768},
        {1280, 720}};

protected:
    // Menu-item roles and cooldown caps (esc-back-ui plan §6): the
    // unit-test subclass seeds menu items with these roles and pins the
    // cooldown values. Constants only -- no state.
    enum
    {
        FONT_SIZE = 8,
        MENU_ITEM_NEW_GAME = 0x100,
        MENU_ITEM_LOAD_GAME,
        MENU_ITEM_SAVE_GAME,
        MENU_ITEM_SKILL,
        MENU_ITEM_LEVEL,
        MENU_ITEM_HISCORES,
        MENU_ITEM_MUSIC,
        MENU_ITEM_MUSIC_VOLUME,
        MENU_ITEM_SND_VOLUME,
        MENU_ITEM_OPTIONS,
        MENU_ITEM_X_AXIS_SENTIVITY,
        MENU_ITEM_Y_AXIS_SENTIVITY,
        MENU_ITEM_RESOLUTION,
        MENU_ITEM_FULLSCREEN,
        MENU_ITEM_RETURN_MAIN,
        MENU_ITEM_RETURN_TO_GAME,
        MENU_ITEM_SELECT_USER,
        MENU_ITEM_MAINMENU_BAR,
        MENU_ITEM_SKILLGROUP,
        MENU_ITEM_QUIT,
        MENU_ITEM_RESET_MAP,
        MENUBAR_OPTIONS = 0,
        MENUBAR_CREDITS,
        MENUBAR_HISCORES,
        DEFAULT_OPTION_COOLDOWN = 3,
        MAX_OPTION_COOLDOWN = 5,
        MUSIC_VOLUME_STEPS = 1 + (ISound::MAX_VOLUME / 10),
        MUSIC_VOLUME_MAX = ISound::MAX_VOLUME,
        SCALE2X = 2,
        PIXEL_SCALE = 2,
#ifndef VK_SPACE
        VK_SPACE = ' ',
#endif
        VK_ENTER = '\n',
        VK_BACKSPACE = 8,
    };

private:
    bool isTrue(const std::string &value) const;
    void resizeScroller();
    size_t scrollerBufSize();
    bool fileExists(const std::string &filename) const;
    const std::string getSavePath() const;
    bool manageMenu(CMenu &menu);
    // ESC/START "back" gate for the user/skill/options screens
    // (docs/plans/archive/esc-back-ui-plan.md §3.1)
    bool escBack();
    bool fetchFile(const std::string &path, char **dest, const bool terminator);
    void parseHelp(char *text);
    void manageOptionScreen() override;
    CMenu &initOptionMenu();
    CMenu &initUserMenu();
    int findResolutionIndex();
    void resize(int w, int h);
    void listResolutions(int displayIndex = 0);
    void createResolutionList();
    void resizeGameMenu();
    void openMusic(const std::string &filename);
    std::string getMusicPath(const std::string &filename);
    void enterGame();
    void enterSplash();
    void initSkillMenu();
    void clearVJoyStates();
    void clearMouseButtons();
    void handleMouse(int x, int y);
    void handleFingerDown(float x, float y);
    void onOrientationChange();
    pos_t windowPos2texturePos(posF_t sf);
    void onGamePadEvent(const SDL_Event &event);
    void onMouseEvent(const SDL_Event &event);
    void onSDLQuit();
    void handleVKEY(int x, int y);
    bool loadAppIcon();
    void addGamePadOptions(CMenu &menu);
    void updateScroller();
    std::unique_ptr<EngineHW> m_engineHW; // hardware backend (owns renderer-bound textures)
    std::unique_ptr<EngineSW> m_engineSW; // software backend ([config] renderer=software only)
    Engine *m_engine = nullptr;           // non-owning view: active backend (also injected into the mixin)
    void inputArbitration(int mode);

#ifdef __EMSCRIPTEN__
    void mountFS();
    void readGamePadJs();
#endif
};