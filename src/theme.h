#pragma once

#include "color.h"

#define MAIN_MENU_COLOR_ITEM GREEN
#define MENU_COLOR_ITEM DEEPSKYBLUE        // GREEN
#define OPTION_MENU_COLOR_ITEM DEEPSKYBLUE // S=V=100% like the title green #0bff00; purer blues read too dark on black
#define MENU_COLOR_ITEM_SELECTED YELLOW
#define MENU_COLOR_CURSOR RED
#define MENU_COLOR_BORDER DARKRED
#define PANEL_COLOR_FILL DARKSLATEGREY // dark fill behind prompt/select text (plan F8)

// HUD stat-family tokens (docs/plans/professional-ui-ux-plan.md F12):
// single source of truth for the status row + bomb meter, mirrored by
// EngineHW and EngineSW (Color values; HW converts via SColor::toSColor).
#define HUD_COLOR_SCORE WHITE
#define HUD_COLOR_DIAMONDS YELLOW
#define HUD_COLOR_DIAMONDS_GAIN DEEPSKYBLUE
#define HUD_COLOR_LIVES PURPLE
#define HUD_COLOR_LIVES_GAIN GREEN
#define HUD_COLOR_BOMB WHITE
#define HUD_COLOR_BOMB_GAIN YELLOW
#define HUD_COLOR_BOMB_EMPTY DARKGRAY
