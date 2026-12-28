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

#include <algorithm>
#include <utility>
#include "../../src/game.h"
#include "../../src/logger.h"
#include "../../src/statedata.h"
#include "t_particulefx.h"

bool test_particulefx_defs()
{
    if (getParticuleFxDef(ParticuleFx_None) != nullptr)
    {
        LOGE("particule fx: None must not have a descriptor");
        return false;
    }
    for (const ParticuleFx fx : {ParticuleFx_Snow, ParticuleFx_Rain})
    {
        const ParticuleFxDef *def = getParticuleFxDef(fx);
        if (def == nullptr || def->count == 0 || def->w == 0 || def->h == 0)
        {
            LOGE("particule fx: bad descriptor for fx %d", (int)fx);
            return false;
        }
    }
    // editor visibility: the state key must be surfaced in the key options
    bool found = false;
    for (const KeyOption &o : getKeyOptions())
        found = found || o.value == PARTICLE_FX;
    if (!found)
    {
        LOGE("particule fx: PARTICLE_FX missing from getKeyOptions()");
        return false;
    }
    return true;
}

bool test_particulefx_math()
{
    const ParticuleFxDef *snow = getParticuleFxDef(ParticuleFx_Snow);

    // wrap: every particle stays inside the viewport across many ticks and
    // odd view sizes (1x1 exercises the degenerate modulo)
    const std::pair<int, int> views[] = {{64, 64}, {63, 47}, {1, 1}, {320, 200}};
    for (const auto &view : views)
    {
        for (uint64_t t = 0; t < 600; ++t)
        {
            for (uint16_t i = 0; i < snow->count; ++i)
            {
                int x, y;
                particuleFxPos(*snow, i, t, view.first, view.second, x, y);
                if (x < 0 || x >= view.first || y < 0 || y >= view.second)
                {
                    LOGE("particule fx: pos (%d,%d) outside %dx%d at tick %llu",
                         x, y, view.first, view.second, (unsigned long long)t);
                    return false;
                }
            }
        }
    }

    // determinism: same inputs -> same outputs (replay stability)
    int x1, y1, x2, y2;
    particuleFxPos(*snow, 7, 12345, 320, 200, x1, y1);
    particuleFxPos(*snow, 7, 12345, 320, 200, x2, y2);
    if (x1 != x2 || y1 != y2)
    {
        LOGE("particule fx: position not deterministic");
        return false;
    }

    // exact fall drift on a synthetic descriptor: no sway, unit velocity
    const ParticuleFxDef fall = {1, 0, 1, 1, 1, 0, 0, 0, 0, 0};
    int fx0, fy0, fx1, fy1;
    particuleFxPos(fall, 0, 0, 97, 97, fx0, fy0);
    particuleFxPos(fall, 0, 10, 97, 97, fx1, fy1);
    if (fx0 != fx1 || fy1 != (fy0 + 10) % 97)
    {
        LOGE("particule fx: fall drift wrong (%d,%d) -> (%d,%d)", fx0, fy0, fx1, fy1);
        return false;
    }

    // rising (negative vy): wraps upward (embers/bubbles case)
    const ParticuleFxDef rise = {1, 0, -2, 1, 1, 0, 0, 0, 0, 0};
    int rx0, ry0, rx1, ry1;
    particuleFxPos(rise, 0, 0, 97, 97, rx0, ry0);
    particuleFxPos(rise, 0, 50, 97, 97, rx1, ry1);
    if (rx0 != rx1 || ry1 != (((ry0 - 100) % 97) + 97) % 97)
    {
        LOGE("particule fx: rise drift wrong (%d,%d) -> (%d,%d)", rx0, ry0, rx1, ry1);
        return false;
    }

    // sway: bounded by +/-swayAmp and actually moves; y stays put (vy = 0)
    const ParticuleFxDef sway = {1, 0, 0, 1, 1, 5, 10, 0, 0, 0};
    int sy0 = -1, minx = 1000000, maxx = -1000000;
    for (uint64_t t = 0; t < 200; ++t)
    {
        int sx, sy;
        particuleFxPos(sway, 0, t, 1000, 1000, sx, sy);
        if (t == 0)
            sy0 = sy;
        else if (sy != sy0)
        {
            LOGE("particule fx: sway moved y (%d -> %d)", sy0, sy);
            return false;
        }
        minx = std::min(minx, sx);
        maxx = std::max(maxx, sx);
    }
    if (maxx - minx <= 0 || maxx - minx > 2 * sway.swayAmp)
    {
        LOGE("particule fx: sway spread %d outside (0, %d]", maxx - minx, 2 * sway.swayAmp);
        return false;
    }

    // zero sway amplitude: x stays constant even with a period set
    const ParticuleFxDef nosway = {1, 0, 0, 1, 1, 0, 10, 0, 0, 0};
    int nx0, ny0, nx1, ny1;
    particuleFxPos(nosway, 0, 0, 1000, 1000, nx0, ny0);
    particuleFxPos(nosway, 0, 77, 1000, 1000, nx1, ny1);
    if (nx0 != nx1 || ny0 != ny1)
    {
        LOGE("particule fx: zero-velocity def drifted");
        return false;
    }
    return true;
}

bool test_particulefx_gate()
{
    CGame *game = CGame::getGame();
    CMap &map = game->getMap();
    const uint16_t before = map.statesConst().getU(PARTICLE_FX);

    // absent key (setU(k, 0) erases): None is the default
    map.states().setU(PARTICLE_FX, 0);
    if (game->particuleFx() != ParticuleFx_None)
    {
        LOGE("particule fx: absent state did not default to None");
        return false;
    }
    map.states().setU(PARTICLE_FX, ParticuleFx_Snow);
    if (game->particuleFx() != ParticuleFx_Snow)
    {
        LOGE("particule fx: state 1 did not select Snow");
        return false;
    }
    map.states().setU(PARTICLE_FX, ParticuleFx_Rain);
    if (game->particuleFx() != ParticuleFx_Rain)
    {
        LOGE("particule fx: state 2 did not select Rain");
        return false;
    }
    // out-of-range clamps to None (authoring typo degrades gracefully)
    map.states().setU(PARTICLE_FX, 99);
    if (game->particuleFx() != ParticuleFx_None)
    {
        LOGE("particule fx: out-of-range state did not clamp to None");
        return false;
    }
    map.states().setU(PARTICLE_FX, before);
    return true;
}