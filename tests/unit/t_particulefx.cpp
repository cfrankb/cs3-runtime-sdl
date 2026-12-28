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
    for (const ParticuleFx fx : {ParticuleFx_Snow, ParticuleFx_Rain,
                                 ParticuleFx_Leaves, ParticuleFx_Ash,
                                 ParticuleFx_Embers, ParticuleFx_Bubbles,
                                 ParticuleFx_Dust, ParticuleFx_Fireflies,
                                 ParticuleFx_Snow2, ParticuleFx_Rain2})
    {
        const ParticuleFxDef *def = getParticuleFxDef(fx);
        if (def == nullptr || def->count == 0 || def->w == 0 || def->h == 0)
        {
            LOGE("particule fx: bad descriptor for fx %d", (int)fx);
            return false;
        }
    }
    // blink is the firefly's trade: only that row carries blinkPeriod
    for (const ParticuleFx fx : {ParticuleFx_Snow, ParticuleFx_Rain,
                                 ParticuleFx_Leaves, ParticuleFx_Ash,
                                 ParticuleFx_Embers, ParticuleFx_Bubbles,
                                 ParticuleFx_Dust})
    {
        if (getParticuleFxDef(fx)->blinkPeriod != 0)
        {
            LOGE("particule fx: fx %d blinks without being fireflies", (int)fx);
            return false;
        }
    }
    if (getParticuleFxDef(ParticuleFx_Fireflies)->blinkPeriod == 0)
    {
        LOGE("particule fx: fireflies row lost its blinkPeriod");
        return false;
    }
    // mix rows: Snow2 is the only mix -- even indices draw its own (snow)
    // params, odd indices ash's; even count => exact 50/50
    const ParticuleFxDef *s2 = getParticuleFxDef(ParticuleFx_Snow2);
    const ParticuleFxDef *ash = getParticuleFxDef(ParticuleFx_Ash);
    if (s2->mix != ash || s2->count % 2 != 0)
    {
        LOGE("particule fx: snow2 must mix ash at an even count");
        return false;
    }
    int own = 0, mixed = 0;
    for (uint16_t i = 0; i < s2->count; ++i)
    {
        if (&particuleFxRow(*s2, i) == ash)
            ++mixed;
        else
            ++own;
    }
    if (own != s2->count / 2 || mixed != s2->count / 2)
    {
        LOGE("particule fx: snow2 mix is not 50/50 (%d own / %d mixed)", own,
             mixed);
        return false;
    }
    for (const ParticuleFx fx : {ParticuleFx_Snow, ParticuleFx_Rain,
                                 ParticuleFx_Leaves, ParticuleFx_Ash,
                                 ParticuleFx_Embers, ParticuleFx_Bubbles,
                                 ParticuleFx_Dust, ParticuleFx_Fireflies,
                                 ParticuleFx_Rain2})
    {
        if (getParticuleFxDef(fx)->mix != nullptr)
        {
            LOGE("particule fx: fx %d mixes without being snow2", (int)fx);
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
                uint8_t ph, dim;
                particuleFxPos(*snow, i, t, view.first, view.second, x, y, ph, dim);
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
    uint8_t h1, d1, h2, d2;
    particuleFxPos(*snow, 7, 12345, 320, 200, x1, y1, h1, d1);
    particuleFxPos(*snow, 7, 12345, 320, 200, x2, y2, h2, d2);
    if (x1 != x2 || y1 != y2 || h1 != h2 || d1 != d2)
    {
        LOGE("particule fx: position not deterministic");
        return false;
    }

    // exact fall drift on a synthetic descriptor: no sway, unit velocity;
    // zero jitter fields must reproduce the uniform look exactly
    const ParticuleFxDef fall = {1, 0, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0};
    int fx0, fy0, fx1, fy1;
    uint8_t fh0, fd0, fh1, fd1;
    particuleFxPos(fall, 0, 0, 97, 97, fx0, fy0, fh0, fd0);
    particuleFxPos(fall, 0, 10, 97, 97, fx1, fy1, fh1, fd1);
    if (fx0 != fx1 || fy1 != (fy0 + 10) % 97 || fh0 != fh1 || fh0 != fall.h ||
        fd0 != 0 || fd1 != 0)
    {
        LOGE("particule fx: fall drift wrong (%d,%d) -> (%d,%d)", fx0, fy0, fx1, fy1);
        return false;
    }

    // rising (negative vy): wraps upward (embers/bubbles case)
    const ParticuleFxDef rise = {1, 0, -2, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0};
    int rx0, ry0, rx1, ry1;
    uint8_t rh0, rd0, rh1, rd1;
    particuleFxPos(rise, 0, 0, 97, 97, rx0, ry0, rh0, rd0);
    particuleFxPos(rise, 0, 50, 97, 97, rx1, ry1, rh1, rd1);
    if (rx0 != rx1 || ry1 != (((ry0 - 100) % 97) + 97) % 97)
    {
        LOGE("particule fx: rise drift wrong (%d,%d) -> (%d,%d)", rx0, ry0, rx1, ry1);
        return false;
    }

    // sway: bounded by +/-swayAmp and actually moves; y stays put (vy = 0)
    const ParticuleFxDef sway = {1, 0, 0, 1, 1, 5, 10, 0, 0, 0, 0, 0, 0};
    int sy0 = -1, minx = 1000000, maxx = -1000000;
    for (uint64_t t = 0; t < 200; ++t)
    {
        int sx, sy;
        uint8_t sph, sd;
        particuleFxPos(sway, 0, t, 1000, 1000, sx, sy, sph, sd);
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
    const ParticuleFxDef nosway = {1, 0, 0, 1, 1, 0, 10, 0, 0, 0, 0, 0, 0};
    int nx0, ny0, nx1, ny1;
    uint8_t nh0, nd0, nh1, nd1;
    particuleFxPos(nosway, 0, 0, 1000, 1000, nx0, ny0, nh0, nd0);
    particuleFxPos(nosway, 0, 77, 1000, 1000, nx1, ny1, nh1, nd1);
    if (nx0 != nx1 || ny0 != ny1)
    {
        LOGE("particule fx: zero-velocity def drifted");
        return false;
    }
    return true;
}

bool test_particulefx_jitter()
{
    // per-particle fall-speed jitter: effective speed stays within
    // [vy - vyJit, vy + vyJit] and actually varies across particles (the
    // rigid-sheet fix). View 1000 >> jitter range, so a one-tick delta
    // disambiguates the wrap by sign.
    const ParticuleFxDef vyjit = {64, 0, 5, 1, 3, 0, 0, 0, 0, 0, 2, 0, 0};
    int speeds[64];
    for (uint16_t i = 0; i < vyjit.count; ++i)
    {
        int x0, y0, x1, y1;
        uint8_t ph, dim;
        particuleFxPos(vyjit, i, 0, 1000, 1000, x0, y0, ph, dim);
        particuleFxPos(vyjit, i, 1, 1000, 1000, x1, y1, ph, dim);
        int dy = y1 - y0;
        if (dy < 0)
            dy += 1000;
        if (dy < vyjit.vy - vyjit.vyJit || dy > vyjit.vy + vyjit.vyJit)
        {
            LOGE("particule fx: jittered speed %d outside [%d, %d]", dy,
                 (int)vyjit.vy - (int)vyjit.vyJit, (int)vyjit.vy + (int)vyjit.vyJit);
            return false;
        }
        speeds[i] = dy;
    }
    bool varied = false;
    for (uint16_t i = 1; i < vyjit.count; ++i)
        varied = varied || speeds[i] != speeds[0];
    if (!varied)
    {
        LOGE("particule fx: vyJit produced uniform speeds");
        return false;
    }

    // streak-length jitter: h stays within [h - hJit, h + hJit] and varies
    const ParticuleFxDef hjit = {64, 0, 0, 1, 3, 0, 0, 0, 0, 0, 0, 1, 0};
    int minH = 255, maxH = 0;
    for (uint16_t i = 0; i < hjit.count; ++i)
    {
        int x, y;
        uint8_t ph, dim;
        particuleFxPos(hjit, i, 0, 1000, 1000, x, y, ph, dim);
        if (ph < hjit.h - hjit.hJit || ph > hjit.h + hjit.hJit)
        {
            LOGE("particule fx: jittered h %d outside [%d, %d]", (int)ph,
                 (int)hjit.h - (int)hjit.hJit, (int)hjit.h + (int)hjit.hJit);
            return false;
        }
        minH = std::min(minH, (int)ph);
        maxH = std::max(maxH, (int)ph);
    }
    if (maxH == minH)
    {
        LOGE("particule fx: hJit produced uniform streak lengths");
        return false;
    }

    // low clamp: h = 1 with hJit = 2 must not underflow
    const ParticuleFxDef hclamp = {16, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 2, 0};
    for (uint16_t i = 0; i < hclamp.count; ++i)
    {
        int x, y;
        uint8_t ph, dim;
        particuleFxPos(hclamp, i, 0, 1000, 1000, x, y, ph, dim);
        if (ph < 1)
        {
            LOGE("particule fx: jittered h underflowed to %d", (int)ph);
            return false;
        }
    }

    // shade jitter: dim stays within [0, shadeJit] and varies
    const ParticuleFxDef shjit = {64, 0, 0, 1, 1, 0, 0, 0xff, 0xff, 0xff, 0, 0, 64};
    int minD = 255, maxD = 0;
    for (uint16_t i = 0; i < shjit.count; ++i)
    {
        int x, y;
        uint8_t ph, dim;
        particuleFxPos(shjit, i, 0, 1000, 1000, x, y, ph, dim);
        if (dim > shjit.shadeJit)
        {
            LOGE("particule fx: dim %d above shadeJit %d", (int)dim,
                 (int)shjit.shadeJit);
            return false;
        }
        minD = std::min(minD, (int)dim);
        maxD = std::max(maxD, (int)dim);
    }
    if (maxD == minD)
    {
        LOGE("particule fx: shadeJit produced uniform shades");
        return false;
    }

    // shade helper: dim = 0 exact, dim = 255 black, mid dim strictly darker
    const ParticuleFxDef white = {1, 0, 0, 1, 1, 0, 0, 0xff, 0xff, 0xff, 0, 0, 0};
    if (particuleFxShade(white, 0) != RGB(0xff, 0xff, 0xff) ||
        particuleFxShade(white, 255) != RGB(0, 0, 0) ||
        particuleFxShade(white, 64) >= RGB(0xff, 0xff, 0xff))
    {
        LOGE("particule fx: shade scaling wrong");
        return false;
    }

    // the shipped rain and snow rows keep their jitter (uniform-sheet /
    // rigid-drift regression pins) and jittered speeds still wrap inside
    // the view
    const ParticuleFxDef *rain = getParticuleFxDef(ParticuleFx_Rain);
    if (rain->vyJit == 0 || rain->hJit == 0 || rain->shadeJit == 0)
    {
        LOGE("particule fx: rain row lost its jitter tuning");
        return false;
    }
    const ParticuleFxDef *snow = getParticuleFxDef(ParticuleFx_Snow);
    if (snow->vyJit == 0 || snow->hJit == 0 || snow->shadeJit == 0)
    {
        LOGE("particule fx: snow row lost its jitter tuning");
        return false;
    }

    // blink: every particle toggles within one period, and h is only ever
    // 0 (off half) or the def height
    const ParticuleFxDef blink = {8, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 8};
    for (uint16_t i = 0; i < blink.count; ++i)
    {
        bool sawOn = false, sawOff = false;
        for (uint64_t t = 0; t < blink.blinkPeriod; ++t)
        {
            int x, y;
            uint8_t ph, dim;
            particuleFxPos(blink, i, t, 1000, 1000, x, y, ph, dim);
            if (ph != 0 && ph != blink.h)
            {
                LOGE("particule fx: blink h %d outside {0, %d}", (int)ph,
                     (int)blink.h);
                return false;
            }
            sawOn = sawOn || ph != 0;
            sawOff = sawOff || ph == 0;
        }
        if (!sawOn || !sawOff)
        {
            LOGE("particule fx: blink never toggled for particle %d", (int)i);
            return false;
        }
    }

    // every shipped row: positions wrap inside the view and the
    // per-particle outputs stay in range (blink rows may output h == 0)
    const ParticuleFx all[] = {ParticuleFx_Snow, ParticuleFx_Rain,
                               ParticuleFx_Leaves, ParticuleFx_Ash,
                               ParticuleFx_Embers, ParticuleFx_Bubbles,
                               ParticuleFx_Dust, ParticuleFx_Fireflies,
                               ParticuleFx_Snow2, ParticuleFx_Rain2};
    for (const ParticuleFx fx : all)
    {
        const ParticuleFxDef *def = getParticuleFxDef(fx);
        for (uint64_t t = 0; t < 300; ++t)
        {
            for (uint16_t i = 0; i < def->count; ++i)
            {
                int x, y;
                uint8_t ph, dim;
                const ParticuleFxDef &row = particuleFxRow(*def, i);
                particuleFxPos(row, i, t, 63, 47, x, y, ph, dim);
                if (x < 0 || x >= 63 || y < 0 || y >= 47 ||
                    dim > row.shadeJit || (ph == 0 && row.blinkPeriod == 0))
                {
                    LOGE("particule fx: fx %d out of bounds at tick %llu",
                         (int)fx, (unsigned long long)t);
                    return false;
                }
            }
        }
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
    // every appended value selects its effect; the first unshipped value
    // clamps to None (authoring typo degrades gracefully)
    for (uint16_t v = ParticuleFx_Leaves; v <= ParticuleFx_Rain2; ++v)
    {
        map.states().setU(PARTICLE_FX, v);
        if (game->particuleFx() != static_cast<ParticuleFx>(v))
        {
            LOGE("particule fx: state %d did not select its effect", v);
            return false;
        }
    }
    map.states().setU(PARTICLE_FX, ParticuleFx_Rain2 + 1);
    if (game->particuleFx() != ParticuleFx_None)
    {
        LOGE("particule fx: first unshipped state did not clamp to None");
        return false;
    }
    map.states().setU(PARTICLE_FX, before);
    return true;
}