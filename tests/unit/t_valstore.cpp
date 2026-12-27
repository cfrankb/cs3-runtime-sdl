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

#include <cstdint>
#include <string>
#include "../../src/logger.h"
#include "../../src/valstore.h"
#include "t_valstore.h"

namespace
{
bool check(const char *what, long got, long want)
{
    if (got != want)
    {
        LOGE("%s: got %ld; expecting %ld", what, got, want);
        return false;
    }
    return true;
}
} // namespace

bool test_valstore_defaults()
{
    bool ok = true;
    ok = check("ID_FREEZE_TIMER", getValStore(ID_FREEZE_TIMER), 80) && ok;
    ok = check("ID_GOD_MODE_TIMER", getValStore(ID_GOD_MODE_TIMER), 100) && ok;
    ok = check("ID_SUGAR_RUSH_BASE_DELAY", getValStore(ID_SUGAR_RUSH_BASE_DELAY), 200) && ok;
    ok = check("ID_TRAP_DAMAGE (int16)",
               static_cast<int16_t>(getValStore(ID_TRAP_DAMAGE)), -16) && ok;
    ok = check("ID_BOMB_CAP", getValStore(ID_BOMB_CAP), 9) && ok;
    ok = check("ID_BOMB_FUSE_TICKS", getValStore(ID_BOMB_FUSE_TICKS), 66) && ok;
    ok = check("ID_BOMB_DAMAGE (int16)", static_cast<int16_t>(getValStore(ID_BOMB_DAMAGE)), -20) && ok;
    ok = check("ID_BOMB_THROW_RANGE", getValStore(ID_BOMB_THROW_RANGE), 4) && ok;
    ok = check("ID_ANNOUNCE_COUNTDOWN_DELAY", getValStore(ID_ANNOUNCE_COUNTDOWN_DELAY), 96) && ok;
    ok = check("ID_POWERUP_COUNTDOWN_DELAY", getValStore(ID_POWERUP_COUNTDOWN_DELAY), 24) && ok;
    ok = check("ID_SCROLL_TEXT_ITALIC", getValStore(ID_SCROLL_TEXT_ITALIC), 0) && ok;
    ok = check("ID_TITLE_FONT_DUALCOLOR", getValStore(ID_TITLE_FONT_DUALCOLOR), 0) && ok;
    ok = check("ID_ALL_FONT_DUALCOLOR", getValStore(ID_ALL_FONT_DUALCOLOR), 0) && ok;
    ok = check("ID_TITLE_SCROLL_DUALCOLOR", getValStore(ID_TITLE_SCROLL_DUALCOLOR), 0) && ok;
    ok = check("ID_EVENT_TEXT_DUALCOLOR", getValStore(ID_EVENT_TEXT_DUALCOLOR), 0) && ok;
    ok = check("ID_FULLSCREEN_OPERATOR", getValStore(ID_FULLSCREEN_OPERATOR), 0) && ok;
    ok = check("unknown id", getValStore(ID_VALSTORE_COUNT), 0) && ok;
    return ok;
}

bool test_valstore_load_json()
{
    bool ok = true;
    const char *json = R"({
        "ID_FREEZE_TIMER": {"value": 42},
        "ID_TRAP_DAMAGE": {"value": -32},
        "ID_SCROLL_TEXT_ITALIC": {"value": 1},
        "ID_TITLE_FONT_DUALCOLOR": {"value": 1},
        "ID_ALL_FONT_DUALCOLOR": {"value": 1},
        "ID_TITLE_SCROLL_DUALCOLOR": {"value": 1},
        "ID_EVENT_TEXT_DUALCOLOR": {"value": 1},
        "ID_FULLSCREEN_OPERATOR": {"value": 1},
        "ID_NOT_A_SETTING": {"value": 1},
        "ID_RAGE_TIMER": {"note": "no value field"}
    })";
    if (!loadValStore(json))
    {
        LOGE("loadValStore rejected valid json");
        return false;
    }
    ok = check("overridden ID_FREEZE_TIMER", getValStore(ID_FREEZE_TIMER), 42) && ok;
    ok = check("overridden ID_TRAP_DAMAGE",
               static_cast<int16_t>(getValStore(ID_TRAP_DAMAGE)), -32) && ok;
    ok = check("overridden ID_SCROLL_TEXT_ITALIC", getValStore(ID_SCROLL_TEXT_ITALIC), 1) && ok;
    ok = check("overridden ID_TITLE_FONT_DUALCOLOR", getValStore(ID_TITLE_FONT_DUALCOLOR), 1) && ok;
    ok = check("overridden ID_ALL_FONT_DUALCOLOR", getValStore(ID_ALL_FONT_DUALCOLOR), 1) && ok;
    ok = check("overridden ID_TITLE_SCROLL_DUALCOLOR", getValStore(ID_TITLE_SCROLL_DUALCOLOR), 1) && ok;
    ok = check("overridden ID_EVENT_TEXT_DUALCOLOR", getValStore(ID_EVENT_TEXT_DUALCOLOR), 1) && ok;
    ok = check("overridden ID_FULLSCREEN_OPERATOR", getValStore(ID_FULLSCREEN_OPERATOR), 1) && ok;
    // skipped entries keep their defaults
    ok = check("skipped ID_RAGE_TIMER", getValStore(ID_RAGE_TIMER), 150) && ok;
    if (loadValStore("{not json"))
    {
        LOGE("loadValStore accepted malformed json");
        ok = false;
    }
    return ok;
}

bool test_valstore_file()
{
    if (!loadValStoreFromFile("data/valstore.json"))
    {
        LOGE("cannot load data/valstore.json (run from the repo root)");
        return false;
    }
    bool ok = true;
    ok = check("file ID_FREEZE_TIMER", getValStore(ID_FREEZE_TIMER), 80) && ok;
    ok = check("file ID_MSG_COUNTDOWN_DELAY", getValStore(ID_MSG_COUNTDOWN_DELAY), 144) && ok;
    ok = check("file ID_ANNOUNCE_COUNTDOWN_DELAY", getValStore(ID_ANNOUNCE_COUNTDOWN_DELAY), 96) && ok;
    ok = check("file ID_POWERUP_COUNTDOWN_DELAY", getValStore(ID_POWERUP_COUNTDOWN_DELAY), 24) && ok;
    ok = check("file ID_MONSTER_TELL_LEAD", getValStore(ID_MONSTER_TELL_LEAD), 8) && ok;
    ok = check("file ID_TELEGRAPH_TTL", getValStore(ID_TELEGRAPH_TTL), 18) && ok;
    ok = check("file ID_BOMB_CAP", getValStore(ID_BOMB_CAP), 9) && ok;
    ok = check("file ID_BOMB_FUSE_TICKS", getValStore(ID_BOMB_FUSE_TICKS), 66) && ok;
    ok = check("file ID_BOMB_DAMAGE (int16)", static_cast<int16_t>(getValStore(ID_BOMB_DAMAGE)), -20) && ok;
    ok = check("file ID_BOMB_THROW_RANGE", getValStore(ID_BOMB_THROW_RANGE), 4) && ok;
    // italic is a user toggle in the private data repo: pin the domain, not the value
    const long italic = getValStore(ID_SCROLL_TEXT_ITALIC);
    if (italic != 0 && italic != 1)
    {
        LOGE("file ID_SCROLL_TEXT_ITALIC: got %ld; expecting 0 or 1", italic);
        ok = false;
    }
    // same domain rule for the dual-color title font toggle
    const long dual = getValStore(ID_TITLE_FONT_DUALCOLOR);
    if (dual != 0 && dual != 1)
    {
        LOGE("file ID_TITLE_FONT_DUALCOLOR: got %ld; expecting 0 or 1", dual);
        ok = false;
    }
    // same domain rule for the all-fonts dual-color toggle
    const long dualAll = getValStore(ID_ALL_FONT_DUALCOLOR);
    if (dualAll != 0 && dualAll != 1)
    {
        LOGE("file ID_ALL_FONT_DUALCOLOR: got %ld; expecting 0 or 1", dualAll);
        ok = false;
    }
    // ... and for the two independent dual-color surface toggles
    const long dualScroll = getValStore(ID_TITLE_SCROLL_DUALCOLOR);
    if (dualScroll != 0 && dualScroll != 1)
    {
        LOGE("file ID_TITLE_SCROLL_DUALCOLOR: got %ld; expecting 0 or 1", dualScroll);
        ok = false;
    }
    const long dualEvent = getValStore(ID_EVENT_TEXT_DUALCOLOR);
    if (dualEvent != 0 && dualEvent != 1)
    {
        LOGE("file ID_EVENT_TEXT_DUALCOLOR: got %ld; expecting 0 or 1", dualEvent);
        ok = false;
    }
    // ... and for the fullscreen operator toggle (0 = soft, 1 = hardware)
    const long fullscreenOp = getValStore(ID_FULLSCREEN_OPERATOR);
    if (fullscreenOp != 0 && fullscreenOp != 1)
    {
        LOGE("file ID_FULLSCREEN_OPERATOR: got %ld; expecting 0 or 1", fullscreenOp);
        ok = false;
    }
    return ok;
}
