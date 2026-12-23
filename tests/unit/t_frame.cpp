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
#include <cstring>
#include <memory>
#include <string>
#include <vector>
#include <zlib.h>
#include "../../src/logger.h"
#include "../../src/shared/dot.h"
#include "../../src/shared/FileWrap.h"
#include "../../src/shared/Frame.h"
#include "../../src/shared/FrameSet.h"
#include "t_frame.h"

namespace
{
// unique non-zero opaque value per pixel
void seedUnique(CFrame &f)
{
    for (int y = 0; y < f.height(); ++y)
    {
        for (int x = 0; x < f.width(); ++x)
        {
            f.at(x, y) = 0xff000000 | (uint32_t)(1 + x + y * f.width());
        }
    }
}

bool checkDims(const CFrame &f, int w, int h, const char *what)
{
    if (f.width() != w || f.height() != h)
    {
        LOGE("%s: dims %dx%d; expecting %dx%d", what, f.width(), f.height(), w, h);
        return false;
    }
    return true;
}
} // namespace

bool test_frame_transforms()
{
    CFrame f(4, 3);
    seedUnique(f);
    const uint32_t v[4][3] = {
        {f.at(0, 0), f.at(0, 1), f.at(0, 2)},
        {f.at(1, 0), f.at(1, 1), f.at(1, 2)},
        {f.at(2, 0), f.at(2, 1), f.at(2, 2)},
        {f.at(3, 0), f.at(3, 1), f.at(3, 2)},
    };

    {
        CFrame t(f);
        t.flipH();
        if (t.at(0, 1) != v[3][1] || t.at(3, 2) != v[0][2])
        {
            LOGE("flipH mapping wrong");
            return false;
        }
    }

    {
        CFrame t(f);
        t.flipV();
        if (t.at(2, 0) != v[2][2] || t.at(2, 2) != v[2][0])
        {
            LOGE("flipV mapping wrong");
            return false;
        }
    }

    {
        CFrame t(f);
        t.rotate();
        if (!checkDims(t, 3, 4, "rotate"))
        {
            return false;
        }
        for (int y = 0; y < 3; ++y)
        {
            for (int x = 0; x < 4; ++x)
            {
                if (t.at(3 - y - 1, x) != f.at(x, y))
                {
                    LOGE("rotate mapping wrong at (%d,%d)", x, y);
                    return false;
                }
            }
        }
    }

    {
        CFrame t(f);
        t.enlarge();
        if (!checkDims(t, 8, 6, "enlarge"))
        {
            return false;
        }
        if (t.at(4, 2) != v[2][1] || t.at(5, 3) != v[2][1])
        {
            LOGE("enlarge 2x2 block not replicated");
            return false;
        }
        t.shrink();
        if (!checkDims(t, 4, 3, "shrink after enlarge"))
        {
            return false;
        }
        for (int y = 0; y < 3; ++y)
        {
            for (int x = 0; x < 4; ++x)
            {
                if (t.at(x, y) != v[x][y])
                {
                    LOGE("shrink(enlarge(f)) differs at (%d,%d)", x, y);
                    return false;
                }
            }
        }
    }

    // shift UP/DOWN over 3 rows labelled 1, 2, 3 (plain values, alpha unused)
    auto labelledRows = [](int n)
    {
        CFrame g(4, 3);
        for (int y = 0; y < 3; ++y)
        {
            for (int x = 0; x < 4; ++x)
            {
                g.at(x, y) = static_cast<uint32_t>(y + 1);
            }
        }
        (void)n;
        return g;
    };

    {
        CFrame s = labelledRows(0);
        s.shiftUP(true);
        if (s.at(0, 0) != 2 || s.at(0, 2) != 1)
        {
            LOGE("shiftUP wrap wrong (top did not reappear at bottom)");
            return false;
        }
    }
    {
        CFrame s = labelledRows(0);
        s.shiftUP(false);
        if (s.at(0, 0) != 2 || s.at(0, 2) != 0)
        {
            LOGE("shiftUP clip wrong (bottom not cleared)");
            return false;
        }
    }

    {
        CFrame s = labelledRows(0);
        s.shiftDOWN(true);
        if (s.at(0, 0) != 3 || s.at(0, 1) != 1)
        {
            LOGE("shiftDOWN wrap wrong");
            return false;
        }
    }
    {
        CFrame s = labelledRows(0);
        s.shiftDOWN(false);
        if (s.at(0, 0) != 0 || s.at(0, 2) != 2)
        {
            LOGE("shiftDOWN clip wrong");
            return false;
        }
    }

    CFrame w(4, 3);
    for (int y = 0; y < 3; ++y)
    {
        for (int x = 0; x < 4; ++x)
        {
            w.at(x, y) = static_cast<uint32_t>(x + 1);
        }
    }
    {
        CFrame s(w);
        s.shiftLEFT(true);
        if (s.at(0, 1) != 2 || s.at(3, 1) != 1)
        {
            LOGE("shiftLEFT wrap column mapping wrong");
            return false;
        }
    }
    {
        CFrame s(w);
        s.shiftLEFT(false);
        if (s.at(3, 1) != 0)
        {
            LOGE("shiftLEFT clip did not clear last column");
            return false;
        }
    }
    {
        CFrame s(w);
        s.shiftRIGHT(true);
        if (s.at(0, 1) != 4 || s.at(3, 1) != 3)
        {
            LOGE("shiftRIGHT wrap column mapping wrong");
            return false;
        }
    }
    {
        CFrame s(w);
        s.shiftRIGHT(false);
        if (s.at(0, 1) != 0 || s.at(1, 1) != 1)
        {
            LOGE("shiftRIGHT clip wrong");
            return false;
        }
    }
    // 1-row x N frame must shift (guard previously tested m_height, refusing it)
    {
        CFrame r(4, 1);
        for (int x = 0; x < 4; ++x)
        {
            r.at(x, 0) = static_cast<uint32_t>(x + 1);
        }
        r.shiftLEFT(false);
        if (r.at(0, 0) != 2 || r.at(3, 0) != 0)
        {
            LOGE("shiftLEFT refused a valid 1-row frame");
            return false;
        }
        r.shiftRIGHT(true);
        if (r.at(0, 0) != 0 || r.at(1, 0) != 2)
        {
            LOGE("shiftRIGHT wrong on 1-row frame");
            return false;
        }
    }
    // shadow(0) must be refused, not divide-by-zero, and leave pixels alone
    {
        CFrame z(2, 1);
        z.at(0, 0) = 0x40112233;
        z.at(1, 0) = 0x40112233;
        z.shadow(0);
        if (z.at(0, 0) != 0x40112233)
        {
            LOGE("shadow(0) mutated the frame");
            return false;
        }
    }
    return true;
}

bool test_frame_fills()
{
    CFrame f(4, 2);
    if (!f.isEmpty())
    {
        LOGE("fresh frame not empty");
        return false;
    }
    f.fill(0x00112233);
    if (!f.isEmpty())
    {
        LOGE("fill with alpha 0 is not empty");
        return false;
    }
    f.fill(0xff112233);
    if (f.isEmpty() || f.at(3, 1) != 0xff112233)
    {
        LOGE("fill(0xff112233) mismatch");
        return false;
    }

    CFrame g = f;
    g.clear();
    if (g.width() != 0 || g.height() != 0 || !g.isEmpty())
    {
        LOGE("clear() left dimensions");
        return false;
    }
    g.copy(&f);
    if (g.width() != 4 || g.at(0, 0) != 0xff112233)
    {
        LOGE("copy() mismatch");
        return false;
    }
    g.copy(nullptr);
    if (g.width() != 0)
    {
        LOGE("copy(nullptr) did not clear");
        return false;
    }

    // copy-and-swap assignment: usable from const lvalues, source stays intact
    g = f;
    const CFrame &cf = f;
    CFrame fromConst;
    fromConst = cf;
    if (g.width() != 4 || g.at(3, 1) != 0xff112233 || fromConst.at(0, 0) != 0xff112233 ||
        f.width() != 4 || f.at(0, 0) != 0xff112233)
    {
        LOGE("copy-assignment mismatch");
        return false;
    }

    CFrame h(1, 1);
    h.fill(0xff123456);
    h.inverse();
    if (h.at(0, 0) != 0xffedcba9)
    {
        LOGE("inverse gave %08x; expecting ffeedcba9", h.at(0, 0));
        return false;
    }
    h.fill(0x80112233);
    h.shadow(2);
    if (h.at(0, 0) != 0x40112233)
    {
        LOGE("shadow(2) gave %08x; expecting 40112233", h.at(0, 0));
        return false;
    }
    h.fill(0xff112233);
    h.fade(128);
    if (h.at(0, 0) != 0x80112233)
    {
        LOGE("fade(128) gave %08x; expecting 80112233", h.at(0, 0));
        return false;
    }

    h.fill(0xff112233);
    h.abgr2argb();
    if (h.at(0, 0) != 0xff332211)
    {
        LOGE("abgr2argb gave %08x; expecting ff332211", h.at(0, 0));
        return false;
    }
    h.fill(0x00112233); // no alpha: red/blue bytes are dropped, not swapped
    h.abgr2argb();
    if (h.at(0, 0) != 0x00002200)
    {
        LOGE("abgr2argb(alpha=0) gave %08x; expecting 00002200", h.at(0, 0));
        return false;
    }
    h.fill(0xff112233);
    h.argb2arbg();
    if (h.at(0, 0) != 0xff221133)
    {
        LOGE("argb2arbg gave %08x; expecting ff221133", h.at(0, 0));
        return false;
    }
    return true;
}

bool test_frame_geometry()
{
    // resize keeps the overlap, zeroes the new area
    CFrame f(4, 4);
    f.fill(0xff123456);
    f.resize(6, 2);
    if (!checkDims(f, 6, 2, "resize"))
    {
        return false;
    }
    if (f.at(0, 0) != 0xff123456 || f.at(5, 1) != 0)
    {
        LOGE("resize did not zero the new area");
        return false;
    }

    // clip subgrid
    CFrame s(4, 4);
    seedUnique(s);
    CFrame *sub = s.clip(1, 1, 2, 2);
    if (!sub || sub->at(1, 1) != s.at(2, 2) || sub->at(0, 0) != s.at(1, 1))
    {
        LOGE("clip(1,1,2,2) subgrid wrong");
        delete sub;
        return false;
    }
    delete sub;
    sub = s.clip(2, 2, -1, -1);
    if (!checkDims(*sub, 2, 2, "clip(-1,-1)"))
    {
        delete sub;
        return false;
    }
    delete sub;
    sub = s.clip(0, 0, 0, 3); // cx < 1 forces a 0x0 frame
    if (!checkDims(*sub, 0, 0, "clip(0-width)"))
    {
        delete sub;
        return false;
    }
    delete sub;
    bool threw = false;
    try
    {
        sub = s.clip(1, 1, 10, 2); // unclamped extent: throws (finding)
        delete sub;
    }
    catch (const std::out_of_range &)
    {
        threw = true;
    }
    if (!threw)
    {
        LOGE("out-of-bounds clip did not throw");
        return false;
    }

    // drawAt with and without transparency
    CFrame base(4, 4);
    base.fill(0x01);
    CFrame ov(2, 2);
    ov.at(0, 0) = 0; // transparent
    ov.at(1, 0) = 0xff000001;
    ov.at(0, 1) = 0xff000002;
    ov.at(1, 1) = 0xff000003;
    base.drawAt(ov, 1, 1, true);
    if (base.at(1, 1) != 0x01 || base.at(2, 1) != 0xff000001 ||
        base.at(1, 2) != 0xff000002)
    {
        LOGE("drawAt transparency mode wrong");
        return false;
    }
    base.drawAt(ov, 1, 1, false);
    if (base.at(1, 1) != 0)
    {
        LOGE("drawAt opaque mode skipped the zero pixel");
        return false;
    }

    // save + draw (the paint-path pair), pen size 2
    CFrame p(4, 4);
    p.fill(0x01);
    const std::vector<Dot> dots = {
        Dot{2, 2, 0xff112233},
        Dot{9, 9, 0xff445566}, // fully out of bounds: ignored
    };
    std::vector<Dot> saved;
    p.save(dots, saved, 2);
    if (saved.size() != 4 || saved[0].x != 2 || saved[0].y != 2 ||
        saved[0].color != 0x01)
    {
        LOGE("save() captured %zu dots", saved.size());
        return false;
    }
    if (!p.draw(dots, 2))
    {
        LOGE("draw() reported no change");
        return false;
    }
    if (p.at(2, 2) != 0xff112233 || p.at(3, 3) != 0xff112233 || p.at(0, 0) != 0x01)
    {
        LOGE("draw() pen block wrong");
        return false;
    }
    if (p.draw(dots, 2))
    {
        LOGE("redraw reported a change");
        return false;
    }

    // paint modes: COLOR_ONLY (1) keeps alpha, ALPHA_ONLY (2) keeps colour;
    // the MODE_* enum is private, the values are the wire contract
    CFrame m(2, 2);
    m.fill(0x40000000);
    const std::vector<Dot> one = {Dot(0, 0, 0xff112233)};
    if (!m.draw(one, 1, 1) || m.at(0, 0) != 0x40112233)
    {
        LOGE("MODE_COLOR_ONLY gave %08x; expecting 40112233", m.at(0, 0));
        return false;
    }
    m.fill(0x01020304);
    const std::vector<Dot> alphaDot = {Dot(0, 0, 0x90112233)};
    if (!m.draw(alphaDot, 1, 2) || m.at(0, 0) != 0x90020304)
    {
        LOGE("MODE_ALPHA_ONLY gave %08x; expecting 90020304", m.at(0, 0));
        return false;
    }
    return true;
}

bool test_frame_pixels()
{
    CFrame f(4, 4);
    if (!f.isValid(0, 0) || !f.isValid(3, 3) || f.isValid(4, 0) || f.isValid(0, 4) ||
        f.isValid(-1, 0))
    {
        LOGE("isValid bounds wrong");
        return false;
    }
    if (CFrame::toNet(0x11223344u) != 0x44332211u)
    {
        LOGE("toNet did not reverse bytes");
        return false;
    }
    if (std::string(CFrame::getChunkType()) != "obLT")
    {
        LOGE("getChunkType mismatch");
        return false;
    }

    // transparency: matched colour goes fully transparent, others untouched
    f.fill(0xff112233);
    f.at(0, 0) = 0xff998877;
    if (f.hasTransparency())
    {
        LOGE("opaque frame reports transparency");
        return false;
    }
    f.setTransparency(0x112233);
    if (!f.hasTransparency() || f.at(0, 0) != 0xff998877 || f.at(3, 3) != 0)
    {
        LOGE("setTransparency mismatch");
        return false;
    }
    f.fill(0xff112233);
    f.setTopPixelAsTranparency();
    if (f.at(0, 0) != 0 || f.at(3, 3) != 0)
    {
        LOGE("setTopPixelAsTranparency did not clear matches");
        return false;
    }

    // bounded flood fill: region fills, border and beyond stay put
    f.fill(2);
    f.at(0, 0) = 1;
    f.at(1, 0) = 1;
    f.at(0, 1) = 1;
    f.at(1, 1) = 1;
    f.floodFill(0, 0, 1, 3);
    if (f.at(0, 0) != 3 || f.at(1, 1) != 3 || f.at(2, 0) != 2 || f.at(0, 2) != 2)
    {
        LOGE("floodFill leaked or under-filled");
        return false;
    }
    // diagonal-only neighbour is not filled (scanline algorithm property)
    CFrame d(3, 3);
    d.fill(0);
    d.at(0, 0) = 1;
    d.at(1, 1) = 1;
    d.at(2, 2) = 1;
    d.floodFill(0, 0, 1, 5);
    if (d.at(0, 0) != 5 || d.at(1, 1) != 1 || d.at(2, 2) != 1)
    {
        LOGE("floodFill crossed a diagonal");
        return false;
    }

    // floodFillAlpha keys on alpha only, colours preserved
    CFrame a(4, 4);
    a.fill(0xff112233);
    a.at(0, 0) = 0x50112233;
    a.at(1, 0) = 0x50112233;
    a.at(0, 1) = 0x50112233;
    a.floodFillAlpha(0, 0, 0x50, 0x90);
    if (a.at(1, 1) != 0xff112233 || (a.at(0, 0) & 0xff000000) != 0x90000000 ||
        (a.at(0, 1) & 0x00ffffff) != 0x00112233)
    {
        LOGE("floodFillAlpha mismatch");
        return false;
    }

    // split: 8x8 into 4 tiles; py=0 means full height
    CFrame big(8, 8);
    seedUnique(big);
    std::unique_ptr<CFrameSet> tiles(big.split(4, 4));
    if (!tiles || tiles->size() != 4)
    {
        LOGE("split(4,4) produced %zu tiles", tiles ? tiles->size() : 0);
        return false;
    }
    if (!checkDims(*(*tiles)[3], 4, 4, "split tile"))
    {
        return false;
    }
    tiles.reset(big.split(4, 0));
    if (!tiles || tiles->size() != 2 || (*tiles)[0]->height() != 8)
    {
        LOGE("split(4,0) mismatch");
        return false;
    }
    tiles.reset(big.split(0, 4));
    if (tiles)
    {
        LOGE("split(0,4) should fail");
        return false;
    }

    // explode by column widths
    uint16_t sx[2] = {4, 4};
    uint16_t sy[2] = {8, 8};
    std::unique_ptr<CFrameSet> cols(big.explode(2, sx, sy));
    if (!cols || cols->size() != 2 || (*cols)[1]->width() != 4 ||
        (*cols)[1]->at(0, 0) != big.at(4, 0))
    {
        LOGE("explode(sx,sy) mismatch");
        return false;
    }

    // explode by oblv2 metadata: INVALID position yields a blank frame
    std::vector<CFrame::oblv2DataUnit_t> meta = {
        {0, 0, 4, 4},
        {0xffff, 0xffff, 2, 2},
    };
    std::unique_ptr<CFrameSet> units(big.explode(meta));
    if (!units || units->size() != 2 || (*units)[0]->at(0, 0) != big.at(0, 0) ||
        !(*units)[1]->isEmpty())
    {
        LOGE("explode(metadata) mismatch");
        return false;
    }
    return true;
}

bool test_frame_io()
{
    CFrame f(4, 4);
    seedUnique(f);

    constexpr const char *PATH = "tests/out/frame_io.bin";
    {
        CFileWrap fw;
        if (!fw.open(PATH, "wb"))
        {
            LOGE("frame io: cannot create %s", PATH);
            return false;
        }
        if (!f.write(fw))
        {
            LOGE("frame io: write failed [%s]", f.getLastError());
            return false;
        }
        fw.close();
    }
    {
        CFileWrap fw;
        if (!fw.open(PATH, "rb"))
        {
            LOGE("frame io: cannot reopen %s", PATH);
            return false;
        }
        CFrame back;
        if (!back.read(fw))
        {
            LOGE("frame io: read failed [%s]", back.getLastError());
            return false;
        }
        if (!checkDims(back, 4, 4, "frame round-trip"))
        {
            return false;
        }
        for (int y = 0; y < 4; ++y)
        {
            for (int x = 0; x < 4; ++x)
            {
                if (back.at(x, y) != f.at(x, y))
                {
                    LOGE("frame round-trip pixel (%d,%d) differs", x, y);
                    return false;
                }
            }
        }
        fw.close();
    }


    // toPng: signature, IHDR dimensions, IEND terminator
    std::vector<uint8_t> png;
    if (!f.toPng(png) || png.size() < 30)
    {
        LOGE("toPng produced %zu bytes", png.size());
        return false;
    }
    const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (memcmp(png.data(), sig, 8) != 0)
    {
        LOGE("toPng: bad signature");
        return false;
    }
    if (png[12] != 'I' || png[13] != 'H' || png[14] != 'D' || png[15] != 'R' ||
        png[16] != 0 || png[17] != 0 || png[18] != 0 || png[19] != 4 ||
        png[20] != 0 || png[21] != 0 || png[22] != 0 || png[23] != 4)
    {
        LOGE("toPng: bad IHDR");
        return false;
    }
    if (png[png.size() - 8] != 'I' || png[png.size() - 7] != 'E' ||
        png[png.size() - 6] != 'N' || png[png.size() - 5] != 'D')
    {
        LOGE("toPng: missing IEND");
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// Audit Frame L35-L40 (2026-12-23): stringent byte-level regression pins for
// toPng chunk framing and the alpha-gated color transforms. The walker checks
// every chunk's Length/Type/Data/CRC the way a PNG decoder reads them, so any
// drift in offsets, field widths or mask semantics fails here.
// ---------------------------------------------------------------------------

static uint32_t pngBe32(const uint8_t *p)
{
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}

// Validates one chunk at offset o: Length, Type and the CRC over Type+Data.
// On success *nextO is set past the chunk.
static bool pngChunkOk(const std::vector<uint8_t> &png, size_t o, const char *type, uint32_t &len, size_t &nextO)
{
    if (o + 8 > png.size())
        return false;
    len = pngBe32(png.data() + o);
    if (len > png.size() || o + 12 > png.size() - len)
        return false;
    if (memcmp(png.data() + o + 4, type, 4) != 0)
        return false;
    if (crc32(0, png.data() + o + 4, len + 4) != pngBe32(png.data() + o + 8 + len))
        return false;
    nextO = o + 12 + len;
    return true;
}

// Mirrors the obLT blob layout CFrameSet::toPng builds: fixed header +
// sx unit list + sy unit list + trailing CRC slot.
static std::vector<uint8_t> makeObltBlob(const std::vector<uint16_t> &sx, const std::vector<uint16_t> &sy)
{
    const size_t count = sx.size();
    std::vector<uint8_t> blob(sizeof(CFrame::png_OBL5) + count * 4 + 4, 0);
    CFrame::png_OBL5 *h = (CFrame::png_OBL5 *)blob.data();
    h->Length = 0; // placeholder: toPng rewrites it
    memcpy(h->ChunkType, CFrame::getChunkType(), 4);
    h->Reserved = 0;
    h->Version = 0;
    h->Count = (uint32_t)count;
    memcpy(blob.data() + sizeof(CFrame::png_OBL5), sx.data(), count * sizeof(uint16_t));
    memcpy(blob.data() + sizeof(CFrame::png_OBL5) + count * sizeof(uint16_t), sy.data(), count * sizeof(uint16_t));
    return blob;
}

// Full decoder-style walk of toPng output: signature, IHDR (dimensions and
// format fields), IDAT run, optional obLT (Length/preservation pins), then
// IEND — whose CRC is cross-checked against the hardcoded PNG constant, so
// the check does not lean on the zlib linked into the test.
static bool pngWalkOk(const std::vector<uint8_t> &png, const std::vector<uint8_t> *blob, uint32_t w, uint32_t h)
{
    static const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (png.size() < 8 + 25 + 12 + 12)
        return false;
    if (memcmp(png.data(), sig, 8) != 0)
        return false;
    uint32_t len;
    size_t nextO;
    size_t o = 8;
    if (!pngChunkOk(png, o, "IHDR", len, nextO) || len != 13)
        return false;
    if (pngBe32(png.data() + o + 8) != w || pngBe32(png.data() + o + 12) != h ||
        png[o + 16] != 8 || png[o + 17] != 6 || png[o + 18] != 0 || png[o + 19] != 0 || png[o + 20] != 0)
        return false;
    o = nextO;
    bool sawOblt = false;
    for (;;)
    {
        if (o + 8 > png.size())
            return false;
        const uint8_t *type = png.data() + o + 4;
        if (memcmp(type, "IDAT", 4) == 0)
        {
            if (!pngChunkOk(png, o, "IDAT", len, nextO))
                return false;
            o = nextO;
            continue;
        }
        if (blob && memcmp(type, "obLT", 4) == 0)
        {
            if (sawOblt || !pngChunkOk(png, o, "obLT", len, nextO))
                return false;
            sawOblt = true;
            // L35 pins: Length field = blob size - 12, and the payload
            // bytes blob[8 .. blobSize-4) survive verbatim — only the
            // leading Length and the trailing CRC slot are rewritten
            if (len != (uint32_t)(blob->size() - 12))
                return false;
            if (memcmp(png.data() + o + 8, blob->data() + 8, blob->size() - 12) != 0)
                return false;
            o = nextO;
            continue;
        }
        if (!pngChunkOk(png, o, "IEND", len, nextO))
            return false;
        if (len != 0 || nextO != png.size() || sawOblt != (blob != nullptr))
            return false;
        if (pngBe32(png.data() + o + 8) != 0xae426082u)
            return false;
        return true;
    }
}

bool test_frame_png_hardening()
{
    // L36: zero-dimension frames are refused — no invalid IHDR(0) output,
    // no stale bytes left behind, lastError set
    {
        CFrame z; // default 0x0
        std::vector<uint8_t> png(64, 0xaa);
        if (z.toPng(png))
        {
            LOGE("L36: toPng accepted a 0x0 frame");
            return false;
        }
        if (!png.empty())
        {
            LOGE("L36: toPng left %zu bytes behind on a refused 0x0 frame", png.size());
            return false;
        }
        if (z.getLastError()[0] == '\0')
        {
            LOGE("L36: toPng(0x0) set no lastError");
            return false;
        }
        CFrame wide(8, 0);
        CFrame tall(0, 8);
        if (wide.toPng(png) || tall.toPng(png))
        {
            LOGE("L36: toPng accepted a degenerate 8x0 / 0x8 frame");
            return false;
        }
    }

    // L37: a non-empty obLT blob below the fixed header size is refused
    // (the Length/CRC math underflows under it); exactly-header-sized and
    // empty blobs must still pass
    {
        CFrame f(8, 8);
        f.fill(0xff112233);
        std::vector<uint8_t> png;
        for (size_t n = 1; n < sizeof(CFrame::png_OBL5); ++n)
        {
            std::vector<uint8_t> blob(n, 0);
            if (f.toPng(png, blob))
            {
                LOGE("L37: toPng accepted a %zu-byte obLT blob", n);
                return false;
            }
        }
        std::vector<uint8_t> hdr(sizeof(CFrame::png_OBL5), 0);
        if (!f.toPng(png, hdr))
        {
            LOGE("L37: toPng refused a full-header obLT blob: %s", f.getLastError());
            return false;
        }
        if (!f.toPng(png))
        {
            LOGE("L37: toPng refused an empty obLT blob");
            return false;
        }
    }

    // L35: byte-exact framing at variable offsets — several shapes so the
    // obLT offset (and its alignment) shifts with the compressed size
    {
        const struct
        {
            int w, h;
        } shapes[] = {{8, 8}, {16, 8}, {24, 16}, {32, 8}};
        for (const auto &s : shapes)
        {
            CFrame f(s.w, s.h);
            for (int y = 0; y < s.h; ++y)
            {
                for (int x = 0; x < s.w; ++x)
                {
                    f.at(x, y) = 0xff000000u |
                                 (uint32_t(((x * 7 + y * 13) & 0xff)) << 16) |
                                 (uint32_t(((x * 3 + y * 5) & 0xff)) << 8) |
                                 uint32_t((x + y) & 0xff);
                }
            }
            const std::vector<uint16_t> sx(3, uint16_t(s.w));
            const std::vector<uint16_t> sy(3, uint16_t(s.h));
            const std::vector<uint8_t> blob = makeObltBlob(sx, sy);
            std::vector<uint8_t> png;
            if (!f.toPng(png, blob))
            {
                LOGE("L35: toPng(%dx%d + obLT) failed: %s", s.w, s.h, f.getLastError());
                return false;
            }
            if (!pngWalkOk(png, &blob, uint32_t(s.w), uint32_t(s.h)))
            {
                LOGE("L35: toPng(%dx%d + obLT) framing/CRC/preservation check failed", s.w, s.h);
                return false;
            }
            // same shape without obLT: the walker must see no obLT chunk
            // and IEND directly after the IDAT run
            png.clear();
            if (!f.toPng(png) || !pngWalkOk(png, nullptr, uint32_t(s.w), uint32_t(s.h)))
            {
                LOGE("L35: toPng(%dx%d, no obLT) framing check failed", s.w, s.h);
                return false;
            }
        }
    }

    // L40: alpha-gate matrix completed after the 0xff000000 -> ALPHA_MASK
    // substitutions (the abgr2argb alpha=0 case is pinned in
    // test_frame_pixels above)
    {
        CFrame h(1, 1);
        h.fill(0x00112233);
        h.argb2arbg();
        if (h.at(0, 0) != 0x00000033)
        {
            LOGE("argb2arbg(alpha=0) gave %08x; expecting 00000033", h.at(0, 0));
            return false;
        }
        h.fill(0x00112233);
        h.fade(128);
        if (h.at(0, 0) != 0x00112233)
        {
            LOGE("fade(128) at alpha=0 gave %08x; expecting 00112233", h.at(0, 0));
            return false;
        }
        h.fill(0x00112233);
        h.shadow(2);
        if (h.at(0, 0) != 0x00112233)
        {
            LOGE("shadow(2) at alpha=0 gave %08x; expecting 00112233", h.at(0, 0));
            return false;
        }
        h.fill(0x00112233);
        h.inverse();
        if (h.at(0, 0) != 0x00eeddcc)
        {
            LOGE("inverse at alpha=0 gave %08x; expecting 00eeddcc", h.at(0, 0));
            return false;
        }
        CFrame e(4, 4);
        e.fill(0x00aabbcc);
        if (!e.isEmpty())
        {
            LOGE("isEmpty ignored alpha=0 pixels");
            return false;
        }
        e.fill(0x01aabbcc);
        if (e.isEmpty())
        {
            LOGE("isEmpty missed alpha=0x01 pixels");
            return false;
        }
    }
    return true;
}
