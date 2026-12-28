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
#include <fstream>
#include <string>
#include "../../src/logger.h"
#include "../../src/assetman.h"
#include "../../src/bossdata.h"
#include "../../src/joyaim.h"
#include "../../src/sounds.h"
#include "../../src/tilesdata.h"
#include "../../src/gamesfx.h"
#include "../../src/sfx_private.h"
#include "t_bossdata.h"

// Production boss data lives in data/bosses (a symlink to the private
// asset repo), same paths as engine_hw.cpp. Skip when absent.
bool test_bossdata()
{
    constexpr const char *INI_DIR = "data/bosses";
    constexpr const char *HITBOX_DIR = "data/bosses/data";
    if (!std::filesystem::exists(std::string(INI_DIR) + "/bosses.ini"))
    {
        LOGI("bossdata: %s not present, skipping", INI_DIR);
        return true;
    }

    // a bad directory must fail without leaving stale state
    if (loadBossData("data/bosses-nonexistent", HITBOX_DIR) == 0)
    {
        LOGE("bossdata: load of nonexistent dir should fail");
        return false;
    }
    if (g_bossCount != 0)
    {
        LOGE("bossdata: failed load left g_bossCount=%d", g_bossCount);
        return false;
    }

    if (loadBossData(INI_DIR, HITBOX_DIR) != 0)
    {
        LOGE("bossdata: load of %s failed", INI_DIR);
        return false;
    }

    if (g_bossCount != BOSS_COUNT)
    {
        LOGE("bossdata: g_bossCount=%d; expecting %d", g_bossCount, BOSS_COUNT);
        return false;
    }

    const uint8_t types[] = {BOSS_MR_DEMON, BOSS_GHOST, BOSS_HARPY, BOSS_BEHOLDER,
                             BOSS_ARACHINE};
    for (const uint8_t type : types)
    {
        const bossData_t *boss = getBossData(type);
        if (!boss)
        {
            LOGE("bossdata: no entry for type 0x%.2x", type);
            return false;
        }
        if (!boss->name || boss->name[0] == '\0' || boss->hp <= 0)
        {
            LOGE("bossdata: boss 0x%.2x has no name/hp", type);
            return false;
        }
        if (boss->type != type)
        {
            LOGE("bossdata: boss 0x%.2x reports type 0x%.2x", type, boss->type);
            return false;
        }
        if (boss->path > BossData::ASTAR_SAFE)
        {
            LOGE("bossdata: boss 0x%.2x has invalid path algo %u", type, boss->path);
            return false;
        }
    }

    // unknown types must not resolve
    if (getBossData(0x01) != nullptr)
    {
        LOGE("bossdata: getBossData(0x01) should be null");
        return false;
    }

    // the shipped aims-3 boss: sheet 2, mirror left, and the block bases
    // pin the ini line order (walk, attack, death, damaged, idle) to the
    // obLT records of the sheet png: 5/5/5/4 frames * 3 aims; idle is its
    // own 1-frame record after hurt (ini updated after the aims-3 plan)
    const bossData_t *arachne = getBossData(BOSS_ARACHINE);
    if (!arachne || arachne->sheet != 2 || arachne->aims != 3 || arachne->mirror != AIM_LEFT)
    {
        LOGE("bossdata: arachine must load as sheet 2, aims 3, mirror left");
        return false;
    }
    if (arachne->moving.base != 0 || arachne->moving.lenght != 5 ||
        arachne->attack.base != 15 || arachne->death.base != 30 ||
        arachne->hurt.base != 45 ||
        arachne->idle.base != 57 || arachne->idle.lenght != 1)
    {
        LOGE("bossdata: arachine seq bases wrong: %d/%d/%d/%d/%d",
             arachne->moving.base, arachne->attack.base, arachne->death.base,
             arachne->hurt.base, arachne->idle.base);
        return false;
    }

    // sheet pin (bossdata.cpp.audit open item 3): a `>>>sheet N` line
    // between sections must NOT leak onto the previous boss -- Harpy is
    // flushed when `>>>sheet 1` + [Beholder] are seen, Beholder when
    // `>>>sheet 2` + [Arachine] are seen
    const bossData_t *harpy = getBossData(BOSS_HARPY);
    const bossData_t *beholder = getBossData(BOSS_BEHOLDER);
    if (!harpy || harpy->sheet != 0)
    {
        LOGE("bossdata: harpy must load on sheet 0, got %d", harpy ? harpy->sheet : -1);
        return false;
    }
    if (!beholder || beholder->sheet != 1)
    {
        LOGE("bossdata: beholder must load on sheet 1, got %d", beholder ? beholder->sheet : -1);
        return false;
    }

    // distance_marker (2026-12-16 scoping): Arachine opts into the
    // anchor package; the legacy bosses keep the corner default
    if (arachne->distanceMarker != BossData::DISTANCE_ANCHOR)
    {
        LOGE("bossdata: arachine must load distance_marker anchor");
        return false;
    }
    if (beholder->distanceMarker != BossData::DISTANCE_CORNER)
    {
        LOGE("bossdata: beholder must keep the corner default (absent key)");
        return false;
    }

    // hitbox accessor must find entries by (sheet, frame)
    if (g_hitboxCount <= 0)
    {
        LOGE("bossdata: no hitbox frames loaded");
        return false;
    }
    const sprite_hitbox_t &first = g_hitboxes[0];
    const int sheet = first.spriteID / BossData::SHEET_SPACER;
    const int frame = first.spriteID % BossData::SHEET_SPACER;
    const sprite_hitbox_t *probe = getHitboxes(sheet, frame);
    if (!probe || probe->spriteID != first.spriteID ||
        probe->count < 1 || probe->count > MAX_HITBOX_PER_FRAME)
    {
        LOGE("bossdata: getHitboxes(%d, %d) mismatch", sheet, frame);
        return false;
    }
    if (getHitboxes(sheet, -1) != nullptr)
    {
        LOGE("bossdata: bogus frame id matched a hitbox set");
        return false;
    }

    // freeBossData must reset the whole runtime state
    freeBossData();
    if (g_bossCount != 0 || g_hitboxCount != 0 || getBossData(BOSS_MR_DEMON) != nullptr)
    {
        LOGE("bossdata: freeBossData left stale state");
        return false;
    }

    return true;
}

/**
 * @brief BUG-C5: malformed hitbox JSON and bare INI keywords must be
 *        rejected with warnings, not null-deref / vector OOB; recorded
 *        hitbox counts must never exceed MAX_HITBOX_PER_FRAME.
 *
 * @return true
 * @return false
 */
bool test_bossdata_hostile()
{
    namespace fs = std::filesystem;
    const std::string dir = "tests/out/bd_hostile";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);

    auto write_file = [&dir](const char *name, const std::string &content)
    {
        std::ofstream out(dir + "/" + name);
        out << content;
    };

    // nine boxes in the same cell of one frame -> destination array holds 8
    // (cap raised 4 -> 8, maintainer ruling 2026-12-15, arachine plan D1)
    write_file("hb_nine.json",
               R"({"frame":{"width":24,"height":32,"cols":4},"hitboxes":[)"
               R"({"x":0,"y":0,"w":8,"h":8,"type":1},)"
               R"({"x":1,"y":1,"w":8,"h":8,"type":2},)"
               R"({"x":2,"y":2,"w":8,"h":8,"type":3},)"
               R"({"x":3,"y":3,"w":8,"h":8,"type":1},)"
               R"({"x":4,"y":4,"w":8,"h":8,"type":2},)"
               R"({"x":5,"y":5,"w":8,"h":8,"type":3},)"
               R"({"x":6,"y":6,"w":8,"h":8,"type":1},)"
               R"({"x":7,"y":7,"w":8,"h":8,"type":2},)"
               R"({"x":8,"y":8,"w":8,"h":8,"type":3}]})");
    // hitbox entry missing "x" (pre-fix: null deref)
    write_file("hb_missing.json",
               R"({"frame":{"width":24,"height":32,"cols":4},"hitboxes":[{"y":0,"w":8,"h":8,"type":1}]})");
    // non-object hitbox entries (pre-fix: null deref via hb.find on Number)
    write_file("hb_scalar.json",
               R"({"frame":{"width":24,"height":32,"cols":4},"hitboxes":[7]})");
    // 300-deep JSON array nesting: parser depth cap (64) must reject the
    // file, not overflow the recursive-descent stack
    write_file("hb_deep.json",
               R"({"frame":{"width":24,"height":32,"cols":4},"hitboxes":)"
               + std::string(300, '[') + std::string(300, ']') + "}");
    // aims-3 sequence 'moving 4' => block of 4*3=12 rawIds; a box in the
    // phantom 4th physical block (rawId 13 = row 3, col 1) must be dropped
    // (plan boss-aims3-mirror §8), the rawId 0 box must survive
    write_file("hb_mirror4.json",
               R"({"frame":{"width":24,"height":32,"cols":4},"hitboxes":[)"
               R"({"x":0,"y":0,"w":8,"h":8,"type":1},)"
               R"({"x":24,"y":96,"w":8,"h":8,"type":2}]})");
    write_file("bosses.ini",
               "[ClampTest]\ntype 3\nhp 5\nmoving 2 hb_nine.json\n"
               "[MissingKey]\ntype 4\nhp 5\nmoving 2 hb_missing.json\n"
               "[ScalarEntry]\ntype 5\nhp 5\nmoving 2 hb_scalar.json\n"
               "[BareWords]\nhp\ntype 6\nmoving # consumed by comment\n"
               "aims\n"
               "[DeepNest]\ntype 7\nhp fast\nmoving 2 hb_deep.json\n"
               "[RefTest]\ntype 8\nhp 5\nattack @nothere hb_nine.json\nmoving 2\n"
               "[MirrorOK]\ntype 9\nhp 5\naims 3\nmirror left\nmoving 4 hb_mirror4.json\n"
               "healthbar_offset 32, -8\n"
               "[MirrorMissing]\ntype 10\nhp 5\naims 3\nmoving 4\n"
               "[MirrorUnused]\ntype 11\nhp 5\naims 4\nmirror right\nmoving 1\n"
               "[MarkerBad]\ntype 12\nhp 5\ndistance_marker bogus\nmoving 1\n"
               "[StyleDefault]\ntype 13\nhp 5\nhp_bar_style default\nmoving 1\n"
               "[StyleStatic]\ntype 14\nhp 5\nhp_bar_style static\nmoving 1\n"
               "[StyleBad]\ntype 15\nhp 5\nhp_bar_style bogus\nmoving 1\n"
               "[StyleNoValue]\ntype 16\nhp 5\nhp_bar_style\nmoving 1\n");

    freeBossData();
    if (loadBossData(dir.c_str(), dir.c_str()) != 0)
    {
        LOGE("bossdata: hostile fixture load should survive with warnings");
        return false;
    }
    if (g_bossCount < 1)
    {
        LOGE("bossdata: hostile fixture produced no bosses");
        return false;
    }

    bool saw_clamped = false;
    for (int i = 0; i < g_hitboxCount; ++i)
    {
        if (g_hitboxes[i].count < 0 || g_hitboxes[i].count > MAX_HITBOX_PER_FRAME)
        {
            LOGE("bossdata: hitbox entry %d count %d exceeds cap", i, g_hitboxes[i].count);
            return false;
        }
        if (g_hitboxes[i].count == MAX_HITBOX_PER_FRAME)
            saw_clamped = true;
    }
    if (!saw_clamped)
    {
        LOGE("bossdata: 9-box frame did not clamp to %d", MAX_HITBOX_PER_FRAME);
        return false;
    }
    // malformed/deep-nested JSON files must have contributed nothing, and
    // the @ref line's hitbox file must be ignored (parse.py parity); the
    // MirrorOK file contributes its in-block frame only (§8 drops the rest)
    if (g_hitboxCount != 2)
    {
        LOGE("bossdata: expected 2 hitbox frames, got %d", g_hitboxCount);
        return false;
    }
    // garbage hp ("hp fast") must be flagged and normalized to 0 at load
    {
        bool found = false;
        for (int i = 0; i < g_bossCount; ++i)
        {
            if (std::string(g_bossData[i].name) == "DeepNest")
            {
                found = true;
                if (g_bossData[i].hp != 0)
                {
                    LOGE("bossdata: garbage hp survived as %d", g_bossData[i].hp);
                    return false;
                }
            }
        }
        if (!found)
        {
            LOGE("bossdata: DeepNest fixture boss missing after hostile load");
            return false;
        }
    }
    // garbage/missing aims (BareWords fixture) must be normalized to >= 1
    // at load so CBoss::currentFrame() can never divide by zero
    for (int i = 0; i < g_bossCount; ++i)
    {
        if (g_bossData[i].aims < 1)
        {
            LOGE("bossdata: boss '%s' aims %d not normalized at load",
                 g_bossData[i].name, g_bossData[i].aims);
            return false;
        }
    }
    // garbage distance_marker falls back to corner with a warning
    {
        bool found = false;
        for (int i = 0; i < g_bossCount; ++i)
        {
            if (std::string(g_bossData[i].name) == "MarkerBad")
            {
                found = true;
                if (g_bossData[i].distanceMarker != BossData::DISTANCE_CORNER)
                {
                    LOGE("bossdata: garbage distance_marker did not fall back to corner");
                    return false;
                }
            }
        }
        if (!found)
        {
            LOGE("bossdata: MarkerBad fixture boss missing after hostile load");
            return false;
        }
    }

    // hp_bar_style keyword validation (plan docs/plans/new_boss_hp_bar_style.md
    // §2): default|static land; absent, garbage and valueless all fall back
    // to DEFAULT (garbage/valueless warn at load, the load continues)
    {
        auto byName = [](const char *n) -> const bossData_t *
        {
            for (int i = 0; i < g_bossCount; ++i)
            {
                if (std::string(g_bossData[i].name) == n)
                    return &g_bossData[i];
            }
            return nullptr;
        };
        const bossData_t *st = byName("StyleStatic");
        const bossData_t *sd = byName("StyleDefault");
        const bossData_t *sb = byName("StyleBad");
        const bossData_t *snv = byName("StyleNoValue");
        const bossData_t *absent = byName("MarkerBad"); // no hp_bar_style line
        if (!st || !sd || !sb || !snv || !absent)
        {
            LOGE("bossdata: hp_bar_style fixture boss missing after hostile load");
            return false;
        }
        if (st->hp_bar_style != BossData::HP_BAR_STATIC)
        {
            LOGE("bossdata: StyleStatic did not load as HP_BAR_STATIC");
            return false;
        }
        if (sd->hp_bar_style != BossData::HP_BAR_DEFAULT ||
            sb->hp_bar_style != BossData::HP_BAR_DEFAULT ||
            snv->hp_bar_style != BossData::HP_BAR_DEFAULT ||
            absent->hp_bar_style != BossData::HP_BAR_DEFAULT)
        {
            LOGE("bossdata: hp_bar_style fallback did not land on HP_BAR_DEFAULT");
            return false;
        }
    }

    // aims 3 + mirror validation (plan docs/plans/boss-aims3-mirror-plan.md)
    {
        auto byName = [](const char *n) -> const bossData_t *
        {
            for (int i = 0; i < g_bossCount; ++i)
            {
                if (std::string(g_bossData[i].name) == n)
                    return &g_bossData[i];
            }
            return nullptr;
        };
        const bossData_t *ok = byName("MirrorOK");
        const bossData_t *missing = byName("MirrorMissing");
        const bossData_t *unused = byName("MirrorUnused");
        if (!ok || !missing || !unused)
        {
            LOGE("bossdata: mirror fixture boss missing after load");
            return false;
        }
        if (ok->aims != 3 || ok->mirror != AIM_LEFT)
        {
            LOGE("bossdata: MirrorOK aims=%d mirror=%d; expecting 3/AIM_LEFT",
                 ok->aims, ok->mirror);
            return false;
        }
        // healthbar_offset "32, -8": comma stays glued to token 1 through
        // tokenize(); negatives must survive (plan boss-healthbar-offset §4)
        if (ok->hpbar_off_x != 32 || ok->hpbar_off_y != -8)
        {
            LOGE("bossdata: MirrorOK healthbar_offset %d,%d; expecting 32,-8",
                 ok->hpbar_off_x, ok->hpbar_off_y);
            return false;
        }
        // absent key keeps the 0 defaults
        if (missing->hpbar_off_x != 0 || missing->hpbar_off_y != 0)
        {
            LOGE("bossdata: MirrorMissing healthbar_offset %d,%d; expecting 0,0",
                 missing->hpbar_off_x, missing->hpbar_off_y);
            return false;
        }
        // aims 3 without mirror: error at load, degraded to aims 1
        if (missing->aims != 1 || missing->mirror != -1)
        {
            LOGE("bossdata: MirrorMissing aims=%d mirror=%d; expecting 1/-1",
                 missing->aims, missing->mirror);
            return false;
        }
        // mirror declared with aims != 3: ignored
        if (unused->aims != 4 || unused->mirror != -1)
        {
            LOGE("bossdata: MirrorUnused aims=%d mirror=%d; expecting 4/-1",
                 unused->aims, unused->mirror);
            return false;
        }
        // sheet tally: MirrorOK block is 4*3=12 frames, MirrorMissing
        // (degraded) is 4*1=4; bases must reflect that exactly
        if (missing->moving.base - ok->moving.base != 12)
        {
            LOGE("bossdata: aims-3 block tallied %d frames; expecting 12",
                 missing->moving.base - ok->moving.base);
            return false;
        }
        if (unused->moving.base - missing->moving.base != 4)
        {
            LOGE("bossdata: degraded aims-3 block tallied %d frames; expecting 4",
                 unused->moving.base - missing->moving.base);
            return false;
        }
        // §8 out-of-block drop: MirrorOK's rawId 0 box survives in its own
        // block; its rawId 13 box (= missing->moving.base + 1) must NOT
        // have bled into MirrorMissing's frame ids
        if (getHitboxes(0, ok->moving.base) == nullptr)
        {
            LOGE("bossdata: MirrorOK in-block hitbox frame was dropped");
            return false;
        }
        if (getHitboxes(0, missing->moving.base + 1) != nullptr)
        {
            LOGE("bossdata: out-of-block hitbox bled into the next sequence");
            return false;
        }
    }

    freeBossData();
    return true;
}

// data/fx skill hitbox loader (plan fx-boss-skills §3): §0b derivation with
// center-anchor px conversion, sparse frame records, derived hit-window bounds.
bool test_bossdata_fxskills()
{
    namespace fs = std::filesystem;
    const std::string dir = "tests/out/fx_skills";
    fs::remove_all(dir);
    fs::create_directories(dir);
    {
        std::ofstream out(dir + "/TEST_SKILL.json");
        out << R"({"frame":{"width":24,"height":32,"cols":4},"hitboxes":[)"
            << R"({"x":0,"y":0,"w":8,"h":8,"type":0},)"   // MAIN is legal now (plan arachine §1)
            << R"({"x":48,"y":32,"w":16,"h":24,"type":2},)" // col2 row1 -> raw 6
            << R"({"x":60,"y":40,"w":8,"h":8,"type":2},)"   // same frame
            << R"({"x":72,"y":0,"w":4,"h":4,"type":1}]})";  // col3 row0 -> raw 3
    }

    const size_t saved = g_skillDefs.size();
    bossSkillDef_t row;
    row.name = "TEST_SKILL";
    row.kind = SKILL_FX;
    row.effectId = 4044;
    row.baseFrame = 10;
    row.hitboxFile = "TEST_SKILL.json";
    g_skillDefs.push_back(row);

    loadFxSkills("nonexistent/fx/dir"); // missing dir: warnings only
    if (!g_skillDefs.back().frames.empty())
    {
        LOGE("fxskills: missing dir filled %zu frames", g_skillDefs.back().frames.size());
        g_skillDefs.resize(saved);
        return false;
    }

    loadFxSkills(dir);
    const bossSkillDef_t &skill = g_skillDefs.back();
    bool ok = true;
    // sparse: only the frames with boxes get records, first-seen order;
    // the type-0 box is carried (MAIN legality, plan arachine §1 flip)
    if (skill.frames.size() != 3 || skill.frames[0].spriteID != 10 ||
        skill.frames[1].spriteID != 16 || skill.frames[2].spriteID != 13)
    {
        LOGE("fxskills: frame keying wrong (n=%zu)", skill.frames.size());
        ok = false;
    }
    else
    {
        const sprite_hitbox_t &f10 = skill.frames[0];
        if (f10.count != 1 || f10.hitboxes[0].x != -12 || f10.hitboxes[0].y != -16 ||
            f10.hitboxes[0].width != 8 || f10.hitboxes[0].height != 8 ||
            f10.hitboxes[0].type != 0)
        {
            LOGE("fxskills: frame 10 MAIN box wrong (n=%d at %d,%d %dx%d t%d)",
                 f10.count, f10.hitboxes[0].x, f10.hitboxes[0].y,
                 f10.hitboxes[0].width, f10.hitboxes[0].height, f10.hitboxes[0].type);
            ok = false;
        }
        const sprite_hitbox_t &f16 = skill.frames[1];
        if (f16.count != 2 || f16.hitboxes[0].x != -12 || f16.hitboxes[0].y != -16 ||
            f16.hitboxes[0].width != 16 || f16.hitboxes[0].height != 24 ||
            f16.hitboxes[0].type != 2 || f16.hitboxes[1].x != 0 || f16.hitboxes[1].y != -8)
        {
            LOGE("fxskills: frame 16 boxes wrong (n=%d b0=(%d,%d,%d,%d,%d))", f16.count,
                 f16.hitboxes[0].x, f16.hitboxes[0].y, f16.hitboxes[0].width,
                 f16.hitboxes[0].height, f16.hitboxes[0].type);
            ok = false;
        }
        const sprite_hitbox_t &f13 = skill.frames[2];
        if (f13.count != 1 || f13.hitboxes[0].x != -12 || f13.hitboxes[0].y != -16 ||
            f13.hitboxes[0].width != 4 || f13.hitboxes[0].type != 1)
        {
            LOGE("fxskills: frame 13 box wrong (n=%d)", f13.count);
            ok = false;
        }
    }
    if (skill.firstHitFrame != 10 || skill.lastHitFrame != 16)
    {
        LOGE("fxskills: window %d..%d want 10..16", skill.firstHitFrame, skill.lastHitFrame);
        ok = false;
    }
    // hand-authored rows with no JSON keep empty frames (never damage)
    if (skillForFx(FX_BLUE_LIGHTNING) && !skillForFx(FX_BLUE_LIGHTNING)->frames.empty())
    {
        LOGE("fxskills: LIGHTNING_STRIKE filled without a JSON");
        ok = false;
    }

    // default_box: no JSON, box synthesized on the fx's LAST frame: bottom
    // rect of the table extents (FX_BLUE_LIGHTNING: 32x48 -> -16,16,32x8)
    {
        bossSkillDef_t drow;
        drow.name = "DEFAULT_BOX_TEST";
        drow.kind = SKILL_FX;
        drow.effectId = FX_BLUE_LIGHTNING;
        drow.default_box = true;
        g_skillDefs.push_back(drow);
        loadFxSkills(dir); // dir contents irrelevant: no hitboxFile
        const bossSkillDef_t &d = g_skillDefs.back();
        const int lastFrame = FX_BLUE_LIGHTNING_BASEID + FX_BLUE_LIGHTNING_FRAMES - 1;
        if (d.frames.size() != 1 || d.frames[0].spriteID != lastFrame ||
            d.frames[0].count != 1)
        {
            LOGE("fxskills: default_box frames wrong (n=%zu)", d.frames.size());
            ok = false;
        }
        else
        {
            const hitbox_t &b = d.frames[0].hitboxes[0];
            if (b.x != -16 || b.y != 16 || b.width != 32 || b.height != 8)
            {
                LOGE("fxskills: default_box rect (%d,%d,%d,%d) want (-16,16,32,8)",
                     b.x, b.y, b.width, b.height);
                ok = false;
            }
        }
        if (d.firstHitFrame != lastFrame || d.lastHitFrame != lastFrame)
        {
            LOGE("fxskills: default_box window %d..%d want %d..%d",
                 d.firstHitFrame, d.lastHitFrame, lastFrame, lastFrame);
            ok = false;
        }
    }

    g_skillDefs.resize(saved);
    fs::remove_all(dir);
    return ok;
}

// ini `skill NAME rate=N [tile= algo= sound= ttl=]` lines (plan fx-boss-skills
// §2/§3 + skill-bullet-payload §2/§4): accumulation, 4-slot cap, unknown-token
// skip, per-slot bullet payloads, tile/rate/blank-tile validity rules.
bool test_bossdata_skill_ini()
{
    namespace fs = std::filesystem;
    const std::string dir = "tests/out/bd_skill_ini";
    fs::remove_all(dir);
    fs::create_directories(dir);
    {
        std::ofstream out(dir + "/bosses.ini");
        out << "[Multi]\ntype 1\nhp 5\nmoving 2\n"
            << "skill BULLET rate=10 tile=TILES_FIREBALL algo=Path::ASTAR sound=SOUND_SHOOT3 ttl=20\n"
            << "skill SPECIAL1 rate=30\n"
            << "skill LIGHTNING_STRIKE rate=30\n"
            << "skill METEOR rate=45\n"
            << "skill BULLET rate=99\n" // 5th line: cap, ignored
            << "[Bad]\ntype 2\nhp 5\nmoving 2\n"
            << "skill HOGBUF rate=7\n" // unknown: skipped
            << "skill METEOR rate=45\n"
            << "[None]\ntype 3\nhp 5\nmoving 2\n"
            << "bullet TILES_FIREBALL rate=15\n"
            << "[Two]\ntype 4\nhp 5\nmoving 2\n"
            << "skill BULLET rate=40 tile=TILES_BULLETY1 sound=SOUND_NONE ttl=NoTTL\n"
            << "skill BULLET rate=7 tile=TILES_FIREBALL algo=Path::LOS\n"
            << "[Inval]\ntype 5\nhp 5\nmoving 2\n"
            << "skill BULLET rate=12\n"                       // ruling: no tile=, skipped
            << "skill BULLET rate=5 tile=TILES_BLANK\n"       // ruling: blank tile, skipped
            << "skill BULLET rate=0 tile=TILES_FIREBALL\n"    // ruling: rate=0, skipped
            << "[Phase]\ntype 6\nhp 5\nmoving 2\n"
            << "phase switch at 50%, 25%\n"
            << "skill METEOR rate=9 phase=2,3\n"
            << "skill SPECIAL1 rate=5\n"                      // absent phase= = all
            << "skill LIGHTNING_STRIKE rate=4 phase=9\n"      // out of range: clamped to 3
            << "[PhaseCap]\ntype 7\nhp 5\nmoving 2\n"
            << "phase switch at 25%, 150%, 75%, 50%\n"      // 150 dropped, cap 3, sorted desc
            << "[Storm]\ntype 8\nhp 5\nmoving 2\n"
            << "phase switch at 50%\n"
            << "skill LIGHTNING_STORM rate=60 phase=2 count=10\n"
            << "skill METEOR rate=45 count=7\n"; // count on non-MULTI: warn+ignore
    }

    freeBossData();
    if (loadBossData(dir, dir) != 0)
    {
        LOGE("skill-ini: fixture load failed");
        return false;
    }

    auto idxOf = [](const char *name) -> int
    {
        for (size_t i = 0; i < g_skillDefs.size(); ++i)
            if (g_skillDefs[i].name && std::strcmp(g_skillDefs[i].name, name) == 0)
                return static_cast<int>(i);
        return -1;
    };

    bool ok = true;
    const bossData_t *m = getBossData(1);
    if (!m || m->skillCount != 4)
    {
        LOGE("skill-ini: [Multi] skillCount %d want 4", m ? m->skillCount : -1);
        ok = false;
    }
    else
    {
        const char *want[4] = {"BULLET", "SPECIAL1", "LIGHTNING_STRIKE", "METEOR"};
        const uint8_t rate[4] = {10, 30, 30, 45};
        for (int i = 0; i < 4; ++i)
        {
            if (m->skills[i].skill != idxOf(want[i]) || m->skills[i].rate != rate[i])
            {
                LOGE("skill-ini: [Multi] slot %d = (%d, %d) want (%d, %d)", i,
                     m->skills[i].skill, m->skills[i].rate, idxOf(want[i]), rate[i]);
                ok = false;
            }
        }
    }
    const bossData_t *b = getBossData(2);
    if (!b || b->skillCount != 1 || b->skills[0].skill != idxOf("METEOR"))
    {
        LOGE("skill-ini: [Bad] expected only METEOR slot, got count %d",
             b ? b->skillCount : -1);
        ok = false;
    }
    const bossData_t *n = getBossData(3);
    if (!n || n->skillCount != 0)
    {
        // retired `bullet` keyword: a legacy line must create no slots
        LOGE("skill-ini: retired bullet keyword applied (count %d)",
             n ? n->skillCount : -1);
        ok = false;
    }

    // plan skill-bullet-payload §4: merged keys round-trip into the slot
    if (m && m->skillCount == 4)
    {
        const bulletSpec_t &s = m->skills[0].bullet;
        if (s.tile != TILES_FIREBALL || s.algo != BossData::ASTAR ||
            s.sound != SOUND_SHOOT3 || s.ttl != 20)
        {
            LOGE("skill-ini: [Multi] slot0 payload (tile %d algo %d sound %d ttl %d) wrong",
                 s.tile, s.algo, s.sound, s.ttl);
            ok = false;
        }
    }

    // two BULLET slots carry independent payloads; legacy gate stays inert
    const bossData_t *t = getBossData(4);
    if (!t || t->skillCount != 2)
    {
        LOGE("skill-ini: [Two] skillCount %d want 2", t ? t->skillCount : -1);
        ok = false;
    }
    else
    {
        const bulletSpec_t &a = t->skills[0].bullet;
        const bulletSpec_t &b = t->skills[1].bullet;
        if (a.tile != TILES_BULLETY1 || a.ttl != BossData::NoTTL || a.algo != BossData::NONE ||
            b.tile != TILES_FIREBALL || b.algo != BossData::LOS || b.ttl != BossData::NoTTL)
        {
            LOGE("skill-ini: [Two] payloads not independent");
            ok = false;
        }
    }

    // ruling 2026-11-25: BULLET requires a non-blank tile= and rate>0;
    // invalid entries are skipped entirely
    const bossData_t *i = getBossData(5);
    if (!i || i->skillCount != 0)
    {
        LOGE("skill-ini: [Inval] expected invalid BULLET lines skipped, got count %d",
             i ? i->skillCount : -1);
        ok = false;
    }

    // boss-phases plan M1: `phase=` masks + `phase switch at` thresholds
    if (m && m->skillCount == 4 && m->skills[1].phaseMask != 0xFFFFFFFFu)
    {
        LOGE("skill-ini: [Multi] absent phase= mask 0x%x want all phases",
             m->skills[1].phaseMask);
        ok = false;
    }
    const bossData_t *p = getBossData(6);
    if (!p || p->phaseCount != 2 || p->phasePct[0] != 50 || p->phasePct[1] != 25 ||
        p->skillCount != 3)
    {
        LOGE("skill-ini: [Phase] phaseCount %d skillCount %d want 2/3",
             p ? p->phaseCount : -1, p ? p->skillCount : -1);
        ok = false;
    }
    else if (p->skills[0].phaseMask != 0x6u || p->skills[1].phaseMask != 0xFFFFFFFFu ||
             p->skills[2].phaseMask != 0x4u) // 2,3 / default / 9 clamped to 3
    {
        LOGE("skill-ini: [Phase] masks 0x%x 0x%x 0x%x want 0x6 0xFFFFFFFF 0x4",
             p->skills[0].phaseMask, p->skills[1].phaseMask, p->skills[2].phaseMask);
        ok = false;
    }
    const bossData_t *c = getBossData(7);
    if (!c || c->phaseCount != 3 || c->phasePct[0] != 75 || c->phasePct[1] != 50 ||
        c->phasePct[2] != 25) // 150% dropped, 4th capped, sorted descending
    {
        LOGE("skill-ini: [PhaseCap] thresholds %d/%d/%d want 75/50/25",
             c ? c->phasePct[0] : -1, c ? c->phasePct[1] : -1, c ? c->phasePct[2] : -1);
        ok = false;
    }

    // skill_lightning_storm: count= binds FX_MULTI slots only (warn+ignore
    // elsewhere); absent count = 0 = kind default at cast time
    const bossData_t *st = getBossData(8);
    if (!st || st->skillCount != 2 || st->skills[0].skill != idxOf("LIGHTNING_STORM") ||
        st->skills[0].rate != 60 || st->skills[0].phaseMask != 0x2u ||
        st->skills[0].count != 10)
    {
        LOGE("skill-ini: [Storm] slot0 wrong (count %d, mask 0x%x)",
             st ? st->skillCount : -1, st ? st->skills[0].phaseMask : 0u);
        ok = false;
    }
    else if (st->skills[1].count != 0)
    {
        LOGE("skill-ini: [Storm] count=%d applied to non-MULTI skill",
             st->skills[1].count);
        ok = false;
    }

    freeBossData();
    fs::remove_all(dir);
    return ok;
}

// boss_skill_beserk §2/§4 ini surface: the optional `run` sequence line
// (plain + @ref forms, absent -> zero length), the three charge payload
// keys on a `BERSERK` skill line (rate/speed/damage/cooldown/phase), their
// defaults when absent, the warn+ignore on non-CHARGE lines, and the
// case-sensitive token pin (ruling 2026-12-28: uppercase `BERSERK` only).
bool test_bossdata_charge_ini()
{
    namespace fs = std::filesystem;
    const std::string dir = "tests/out/bd_charge_ini";
    fs::remove_all(dir);
    fs::create_directories(dir);
    {
        std::ofstream out(dir + "/bosses.ini");
        out << "[Charge]\ntype 1\nhp 5\nmoving 2\nrun 4\n"
            << "phase switch at 75%, 50%\n" // 3 phases: phase=2,3 stays in range
            << "skill BERSERK rate=99 speed=2 damage=7 cooldown=333 phase=2,3\n"
            << "[Dflt]\ntype 2\nhp 5\nmoving 2\nrun @moving\n"
            << "skill BERSERK rate=5\n"
            << "[Other]\ntype 3\nhp 5\nmoving 2\n"
            << "skill BULLET rate=10 tile=TILES_FIREBALL speed=2 damage=3 cooldown=7\n"
            << "[Case]\ntype 4\nhp 5\nmoving 2\n"
            << "skill beserk rate=5\n"; // unknown token: skipped (case-sensitive)
    }

    freeBossData();
    if (loadBossData(dir, dir) != 0)
    {
        LOGE("charge-ini: fixture load failed");
        return false;
    }

    auto idxOf = [](const char *name) -> int {
        for (size_t i = 0; i < g_skillDefs.size(); ++i)
            if (g_skillDefs[i].name && std::strcmp(g_skillDefs[i].name, name) == 0)
                return static_cast<int>(i);
        return -1;
    };

    bool ok = true;
    // registry row: the charge is its own damage channel (direct addHealth),
    // so the row carries no fx payload (plan §1)
    const int idxCharge = idxOf("BERSERK");
    if (idxCharge < 0)
    {
        LOGE("charge-ini: registry row 'BERSERK' missing");
        ok = false;
    }
    else if (g_skillDefs[static_cast<size_t>(idxCharge)].kind != SKILL_CHARGE ||
             g_skillDefs[static_cast<size_t>(idxCharge)].damage != 10 ||
             g_skillDefs[static_cast<size_t>(idxCharge)].effectId != -1)
    {
        const bossSkillDef_t &row = g_skillDefs[static_cast<size_t>(idxCharge)];
        LOGE("charge-ini: row kind %d damage %d effectId %d; want CHARGE/10/-1",
             static_cast<int>(row.kind), row.damage, row.effectId);
        ok = false;
    }

    // [Charge]: `run 4` after `moving 2` lands base 2 / length 4; the
    // skill line's payload keys round-trip into the slot
    const bossData_t *c = getBossData(1);
    if (!c || c->run.base != 2 || c->run.lenght != 4)
    {
        LOGE("charge-ini: [Charge] run (%d,%d) want (2,4)", c ? c->run.base : -1,
             c ? c->run.lenght : -1);
        ok = false;
    }
    if (!c || c->skillCount != 1 || idxCharge < 0 ||
        c->skills[0].skill != static_cast<uint8_t>(idxCharge) ||
        c->skills[0].rate != 99 || c->skills[0].chargeSpeed != 2 ||
        c->skills[0].damageOvr != 7 || c->skills[0].cooldown != 333 ||
        c->skills[0].phaseMask != 0x6u)
    {
        LOGE("charge-ini: [Charge] slot payload wrong (count %d)", c ? c->skillCount : -1);
        ok = false;
    }

    // [Dflt]: `run @moving` mirrors the moving seq; absent keys keep the
    // slot defaults (speed 1 / damageOvr -1 = row sentinel / cooldown 0)
    const bossData_t *f = getBossData(2);
    if (!f || f->run.base != f->moving.base || f->run.lenght != f->moving.lenght ||
        f->moving.lenght != 2)
    {
        LOGE("charge-ini: [Dflt] run @moving did not mirror moving");
        ok = false;
    }
    if (!f || f->skillCount != 1 || f->skills[0].chargeSpeed != 1 ||
        f->skills[0].damageOvr != -1 || f->skills[0].cooldown != 0)
    {
        LOGE("charge-ini: [Dflt] charge key defaults wrong (speed %d ovr %d cd %d)",
             f ? f->skills[0].chargeSpeed : -1, f ? f->skills[0].damageOvr : -99,
             f ? f->skills[0].cooldown : 9999);
        ok = false;
    }

    // [Other]: charge keys on a BULLET line warn + are ignored (slot keeps
    // the defaults); no `run` line -> zero-length run
    const bossData_t *o = getBossData(3);
    if (!o || o->run.lenght != 0 || o->skillCount != 1 ||
        o->skills[0].chargeSpeed != 1 || o->skills[0].damageOvr != -1 ||
        o->skills[0].cooldown != 0)
    {
        LOGE("charge-ini: [Other] charge keys leaked into a BULLET slot");
        ok = false;
    }

    // [Case]: resolveSkill is case-sensitive -- lowercase `beserk` is an
    // unknown token (LOGE + skipped); only the uppercase 2026-12-28
    // ruling resolves
    const bossData_t *k = getBossData(4);
    if (!k || k->skillCount != 0)
    {
        LOGE("charge-ini: [Case] beserk must not resolve (count %d)",
             k ? k->skillCount : -1);
        ok = false;
    }

    freeBossData();
    fs::remove_all(dir);
    return ok;
}

// real data/fx authoring (plan fx-boss-skills §11 step 6): loader fills the
// two SKILL_FX registry rows with one tile-accurate box per hit frame.
// Skip-guarded: CI has no private data tree.
bool test_bossdata_fx_data()
{
    namespace fs = std::filesystem;
    const std::string fxDir = AssetMan::getPrefix() + "fx"; // configurable like startup
    if (!fs::exists(fxDir + "/LIGHTNING_STRIKE.json"))
    {
        LOGI("fx data: data/fx absent, skipping");
        return true;
    }
    // snapshot the rows the loader may touch; restore at exit
    std::vector<std::pair<size_t, bossSkillDef_t>> saved;
    for (size_t i = 0; i < g_skillDefs.size(); ++i)
    {
        if (g_skillDefs[i].kind == SKILL_FX)
            saved.emplace_back(i, g_skillDefs[i]);
    }
    loadFxSkills(fxDir);

    bool ok = true;
    struct Expect
    {
        const char *name;
        int firstCol;
        int frameCount;
    } wants[] = {
        {"LIGHTNING_STRIKE", 2, 3}, // frames 2..4 of the 6-frame pillar
        {"METEOR", 3, 3},           // impact frames 3..5 of the 8-frame column
    };
    for (const Expect &w : wants)
    {
        const bossSkillDef_t *skill = nullptr;
        for (const auto &s : g_skillDefs)
            if (s.kind == SKILL_FX && s.name && std::strcmp(s.name, w.name) == 0)
                skill = &s;
        if (!skill)
        {
            LOGE("fx data: row %s missing", w.name);
            ok = false;
            continue;
        }
        if (static_cast<int>(skill->frames.size()) != w.frameCount ||
            skill->firstHitFrame != skill->baseFrame + w.firstCol ||
            skill->lastHitFrame != skill->baseFrame + w.firstCol + w.frameCount - 1)
        {
            LOGE("fx data: %s window %d..%d over %zu frames, want %d..%d",
                 w.name, skill->firstHitFrame, skill->lastHitFrame, skill->frames.size(),
                 skill->baseFrame + w.firstCol, skill->baseFrame + w.firstCol + w.frameCount - 1);
            ok = false;
            continue;
        }
        for (const sprite_hitbox_t &f : skill->frames)
        {
            // one 32x48-frame-centered box covering exactly the target 16px tile
            if (f.count != 1 || f.hitboxes[0].x != -8 || f.hitboxes[0].y != 8 ||
                f.hitboxes[0].width != 16 || f.hitboxes[0].height != 16 ||
                f.hitboxes[0].type != BossData::SPECIAL1)
            {
                LOGE("fx data: %s frame %d bad box (n=%d at %d,%d %dx%d t%d)",
                     w.name, f.spriteID, f.count, f.hitboxes[0].x, f.hitboxes[0].y,
                     f.hitboxes[0].width, f.hitboxes[0].height, f.hitboxes[0].type);
                ok = false;
            }
        }
    }
    for (const auto &s : saved)
        g_skillDefs[s.first] = s.second;
    return ok;
}

// walkbox option (plan docs/plans/arachine-hurtbox-walkbox-plan.md §3/§4):
// ini mode keywords + static rect parsing, WALK-type box carry-through, and
// the load-time derivation of the per-frame/aggregate margin quads.
bool test_bossdata_walkbox()
{
    namespace fs = std::filesystem;
    const std::string dir = "tests/out/bd_walkbox";
    fs::remove_all(dir);
    fs::create_directories(dir);

    auto write_file = [&dir](const char *name, const std::string &content)
    {
        std::ofstream out(dir + "/" + name);
        out << content;
    };

    // grid 8px, frame 24x24 cols=1 -> rawId = row; anchor hitbox 6,4,6,8
    // (right edge 12, bottom edge 12 in half-tiles)
    write_file("wb_main.json",
               R"({"frame":{"width":24,"height":24,"cols":1},"hitboxes":[)"
               R"({"x":8,"y":16,"w":32,"h":32,"type":0},)"  // frame0: left 5, top 2
               R"({"x":16,"y":24,"w":40,"h":8,"type":0},)"  // frame1: left 4, top 4
               R"({"x":8,"y":48,"w":24,"h":8,"type":0}]})"); // frame2 (aim1): left 5, top 4
    write_file("wb_walk.json",
               R"({"frame":{"width":24,"height":24,"cols":1},"hitboxes":[)"
               R"({"x":8,"y":8,"w":16,"h":16,"type":4},)"   // frame6: left 5, top 3
               R"({"x":8,"y":24,"w":16,"h":16,"type":4}]})"); // frame7: left 5, top 4
    write_file("bosses.ini",
               "[WbCombined]\ntype 20\nhp 5\naims 3\nmirror left\n"
               "hitbox 6, 4, 6, 8\nwalkbox combined\nmoving 2 wb_main.json\n"
               "[WbCustom]\ntype 21\nhp 5\nhitbox 6, 4, 6, 8\nwalkbox custom\n"
               "moving 2 wb_walk.json\n"
               "[WbStatic]\ntype 22\nhp 5\nhitbox 6, 4, 6, 8\n"
               "walkbox 2, 2, 14, 10\ndraw_walkbox true\nmoving 2\n"
               "[WbBogus]\ntype 23\nhp 5\nhitbox 6, 4, 6, 8\nwalkbox banana\nmoving 2\n"
               "[WbDegenerate]\ntype 24\nhp 5\nhitbox 6, 4, 6, 8\n"
               "walkbox 0, 0, 0, 4\nmoving 2\n");

    freeBossData();
    if (loadBossData(dir, dir) != 0)
    {
        LOGE("walkbox: fixture load failed");
        return false;
    }

    bool ok = true;
    auto checkQuad = [&ok](const BossData::walkQuad_t &q, int key,
                           int left, int top, int right, int bottom, const char *what)
    {
        if (q.key != key || q.left != left || q.top != top ||
            q.right != right || q.bottom != bottom)
        {
            LOGE("walkbox: %s quad key %d (%d,%d,%d,%d) want %d (%d,%d,%d,%d)",
                 what, q.key, q.left, q.top, q.right, q.bottom,
                 key, left, top, right, bottom);
            ok = false;
        }
    };

    // combined: quads from per-frame MAIN boxes; order is per-aim frame
    // entries then that aim's aggregate; aim 2 (no boxes) contributes none
    const bossData_t *c = getBossData(20);
    if (!c || c->walkboxMode != BossData::WALKBOX_COMBINED || c->walkQuadCount != 5)
    {
        LOGE("walkbox: WbCombined mode %d quads %d want combined/5",
             c ? static_cast<int>(c->walkboxMode) : -1, c ? c->walkQuadCount : -1);
        ok = false;
    }
    else
    {
        checkQuad(c->walkQuads[0], 0, 5, 2, 0, 0, "combined frame0");
        checkQuad(c->walkQuads[1], 1, 4, 4, 0, 0, "combined frame1");
        checkQuad(c->walkQuads[2], -1, 5, 4, 0, 0, "combined aim0 agg");
        checkQuad(c->walkQuads[3], 2, 5, 4, 0, 0, "combined frame2");
        checkQuad(c->walkQuads[4], -2, 5, 4, 0, 0, "combined aim1 agg");
    }

    // custom: driven by WALK (type 4) boxes, which must also be carried
    // in the frame table untouched
    const bossData_t *u = getBossData(21);
    if (!u || u->walkboxMode != BossData::WALKBOX_CUSTOM || u->walkQuadCount != 3)
    {
        LOGE("walkbox: WbCustom mode %d quads %d want custom/3",
             u ? static_cast<int>(u->walkboxMode) : -1, u ? u->walkQuadCount : -1);
        ok = false;
    }
    else
    {
        checkQuad(u->walkQuads[0], 6, 5, 3, 0, 0, "custom frame6");
        checkQuad(u->walkQuads[1], 7, 5, 4, 0, 0, "custom frame7");
        checkQuad(u->walkQuads[2], -1, 5, 4, 0, 0, "custom aim0 agg");
    }
    const sprite_hitbox_t *f6 = getHitboxes(0, 6);
    if (!f6 || f6->count != 1 || f6->hitboxes[0].type != BossData::WALK)
    {
        LOGE("walkbox: WALK-type box not carried on frame 6");
        ok = false;
    }

    // static: same 8px grid (half-tile) units as the hitbox line,
    // cell-relative -> anchor-relative: x=2-6, y=2-4, w=14, h=10
    const bossData_t *s = getBossData(22);
    if (!s || s->walkboxMode != BossData::WALKBOX_STATIC ||
        s->walkbox.x != -4 || s->walkbox.y != -2 ||
        s->walkbox.width != 14 || s->walkbox.height != 10)
    {
        LOGE("walkbox: WbStatic rect (%d,%d,%d,%d) want (-4,-2,14,10)",
             s ? s->walkbox.x : 0, s ? s->walkbox.y : 0,
             s ? s->walkbox.width : 0, s ? s->walkbox.height : 0);
        ok = false;
    }
    // draw_walkbox debug flag: set on WbStatic, default-off elsewhere
    if (s && !s->showWalkbox)
    {
        LOGE("walkbox: WbStatic draw_walkbox true not loaded");
        ok = false;
    }

    // bogus token and degenerate w/h fall back to normal with no quads
    const bossData_t *b = getBossData(23);
    const bossData_t *g = getBossData(24);
    if (!b || b->walkboxMode != BossData::WALKBOX_NORMAL || b->walkQuads != nullptr ||
        b->showWalkbox)
    {
        LOGE("walkbox: WbBogus must degrade to normal");
        ok = false;
    }
    if (!g || g->walkboxMode != BossData::WALKBOX_NORMAL || g->walkQuads != nullptr)
    {
        LOGE("walkbox: WbDegenerate must degrade to normal");
        ok = false;
    }

    // anchorBox(): hitbox line wins; static walkbox takes over walkbox-only
    bossData_t a{};
    a.hitbox = hitbox_t{6, 4, 6, 8, 0};
    a.walkbox = hitbox_t{2, 2, 14, 10, static_cast<int>(BossData::HitBoxType::WALK)};
    if (&a.anchorBox() != &a.hitbox)
    {
        LOGE("walkbox: anchorBox must prefer the declared hitbox");
        ok = false;
    }
    a.hitbox = hitbox_t{0, 0, 0, 0, 0};
    if (&a.anchorBox() != &a.hitbox) // WALKBOX_NORMAL default: stays hitbox
    {
        LOGE("walkbox: anchorBox must stay hitbox outside static mode");
        ok = false;
    }
    a.walkboxMode = BossData::WALKBOX_STATIC;
    if (&a.anchorBox() != &a.walkbox)
    {
        LOGE("walkbox: anchorBox must fall back to the static rect");
        ok = false;
    }

    freeBossData();
    return ok;
}

// show_corps (bosses.ini): absent key keeps the legacy fade (false);
// "true"/"1" parks a corpse; explicit "false"/"0" stays hidden.
bool test_bossdata_show_corps()
{
    namespace fs = std::filesystem;
    const std::string dir = "tests/out/bd_corps";
    fs::remove_all(dir);
    fs::create_directories(dir);

    {
        std::ofstream out(dir + "/bosses.ini");
        out << "[ScDefault]\ntype 30\nhp 5\nhitbox 6, 4, 6, 8\n"
            << "[ScTrue]\ntype 31\nhp 5\nshow_corps true\nhitbox 6, 4, 6, 8\n"
            << "[ScOne]\ntype 32\nhp 5\nshow_corps 1\nhitbox 6, 4, 6, 8\n"
            << "[ScFalse]\ntype 33\nhp 5\nshow_corps false\nhitbox 6, 4, 6, 8\n"
            << "[ScZero]\ntype 34\nhp 5\nshow_corps 0\nhitbox 6, 4, 6, 8\n";
    }

    freeBossData();
    if (loadBossData(dir, dir) != 0)
    {
        LOGE("show_corps: fixture load failed");
        return false;
    }

    bool ok = true;
    auto check = [&ok](int type, bool want, const char *what)
    {
        const bossData_t *b = getBossData(type);
        if (!b || b->show_corps != want)
        {
            LOGE("show_corps: %s show_corps=%d want %d", what, b ? b->show_corps : -1,
                 want);
            ok = false;
        }
    };
    check(30, false, "absent key");
    check(31, true, "'true'");
    check(32, true, "'1'");
    check(33, false, "'false'");
    check(34, false, "'0'");

    freeBossData();
    return ok;
}
