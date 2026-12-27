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
#include <filesystem>
#include <vector>
#include "../../src/shared/FileMem.h"
#include "../../src/logger.h"
#include "../../src/actor.h"
#include "../../src/boss.h"
#include "../../src/bossdata.h"
#include "../../src/map.h"
#include "t_boss.h"

bool test_boss()
{
    constexpr const char *INI_DIR = "data/bosses";
    if (!std::filesystem::exists(std::string(INI_DIR) + "/bosses.ini"))
    {
        LOGI("boss: %s not present, skipping", INI_DIR);
        return true;
    }
    if (g_bossCount == 0 && loadBossData(INI_DIR, "data/bosses/data") != 0)
    {
        LOGE("boss: loadBossData failed");
        return false;
    }
    const bossData_t *data = getBossData(BOSS_HARPY);
    if (!data)
    {
        LOGE("boss: no harpy data");
        return false;
    }

    CBoss boss(300, 200, data);
    boss.setHP(1234);
    boss.setSpeed(3);
    boss.setState(CBoss::Attack);
    boss.setAim(AIM_RIGHT);

    CFileMem mem;
    if (!mem.open("tests/out/boss.dat", "rw+"))
    {
        LOGE("boss: can't open boss.dat");
        return false;
    }
    if (!boss.write(mem) || !mem.seek(0))
    {
        LOGE("boss: write failed");
        mem.close();
        return false;
    }

    // constructed with the WRONG boss; read() must adopt the type from the stream
    CBoss clone(0, 0, getBossData(BOSS_MR_DEMON));
    if (!clone.read(mem))
    {
        LOGE("boss: read failed");
        mem.close();
        return false;
    }
    mem.close();

    struct Check
    {
        const char *what;
        long got;
        long want;
    };
    const Check checks[] = {
        {"x", clone.x(), boss.x()},
        {"y", clone.y(), boss.y()},
        {"type", clone.type(), boss.type()},
        {"hp", clone.hp(), boss.hp()},
        {"speed", clone.speed(), boss.speed()},
        {"state", clone.state(), boss.state()},
        {"aim", clone.getAim(), boss.getAim()},
        // plan M2 (0x02010009): spawn hp rides the wire; setHP(1234) above
        // must not have touched it
        {"initialHp", clone.initialHp(), boss.initialHp()},
    };
    for (const auto &c : checks)
    {
        if (c.got != c.want)
        {
            LOGE("CBoss.%s got %ld; expecting %ld", c.what, c.got, c.want);
            return false;
        }
    }

    // a stream with an unknown boss type must be rejected
    CFileMem bad;
    if (!bad.open("tests/out/boss_bad.dat", "rw+"))
    {
        LOGE("boss: can't open boss_bad.dat");
        return false;
    }
    const uint8_t bogus_type = 0x01;
    const bool rejected = [&]
    {
        if (bad.write(&bogus_type, sizeof(bogus_type)) != IFILE_OK || !bad.seek(0))
            return false;
        CBoss junk(0, 0, getBossData(BOSS_HARPY));
        return !junk.read(bad);
    }();
    bad.close();
    if (!rejected)
    {
        LOGE("boss: unknown boss type 0x01 was accepted");
        return false;
    }

    // save-field bounds are enforced now; an out-of-range byte must fail the load
    auto readRecord = [&](const uint8_t *rec, size_t len, const char *what)
    {
        CFileMem f;
        if (!f.open("tests/out/boss_field.dat", "rw+"))
        {
            LOGE("boss: can't open boss_field.dat");
            return false;
        }
        const bool ok = f.write(rec, len) == IFILE_OK && f.seek(0);
        CBoss junk(0, 0, getBossData(BOSS_HARPY));
        const bool accepted = ok && junk.read(f);
        f.close();
        if (accepted)
            LOGE("boss: %s was accepted", what);
        return !accepted;
    };
    uint8_t rec[] = {
        data->type, // 0:  boss type
        0, 0,       // 1:  framePtr
        10, 0,      // 3:  x
        20, 0,      // 5:  y
        100, 0,     // 7:  hp
        0x7f,       // 9:  state (>= MAX_STATES)
        1, 0,       // 10: speed
        0,          // 12: aim
        0, 0,       // 13: path size
        0, 0,       // 15: path index
        0, 0        // 17: path timeout
    };
    if (!readRecord(rec, sizeof(rec), "state 0x7f"))
        return false;
    rec[9] = CBoss::Hidden;
    rec[12] = AIM_NONE; // never-moved boss: legal, must still load
    {
        CFileMem f;
        if (!f.open("tests/out/boss_field.dat", "rw+"))
        {
            LOGE("boss: can't open boss_field.dat");
            return false;
        }
        const bool ok = f.write(rec, sizeof(rec)) == IFILE_OK && f.seek(0);
        CBoss good(0, 0, getBossData(BOSS_HARPY));
        const bool accepted = ok && good.read(f);
        f.close();
        if (!accepted)
        {
            LOGE("boss: AIM_NONE record was rejected");
            return false;
        }
    }

    std::filesystem::remove("tests/out/boss.dat");
    std::filesystem::remove("tests/out/boss_bad.dat");
    std::filesystem::remove("tests/out/boss_field.dat");
    return true;
}

/**
 * @brief aims-3 layouts (plan docs/plans/boss-aims3-mirror-plan.md M2):
 *        currentFrame() slot mapping, isMirrored(), legacy aims pinned,
 *        and per-frame hitbox reflection in boss space.
 */
bool test_boss_aims3()
{
    bossData_t d{};
    d.name = "aims3";
    d.type = 0;
    d.hp = 2;
    d.speed = 1;
    d.aims = 3;
    d.mirror = AIM_LEFT;
    d.moving.base = 100;
    d.moving.lenght = 4;

    CBoss boss(12, 12, &d);
    boss.setState(CBoss::Chase); // moving seq, framePtr reset to 0

    struct AimCase
    {
        JoyAim aim;
        int frame;
        bool mirrored;
    };
    const AimCase cases[] = {
        {AIM_UP, 100, false},
        {AIM_DOWN, 104, false},
        {AIM_LEFT, 108, true},  // derived from the shared horizontal block
        {AIM_RIGHT, 108, false}, // provided art
        {AIM_NONE, 100, false}, // never-moved boss normalises to UP
    };
    for (const AimCase &c : cases)
    {
        boss.setAim(c.aim);
        if (boss.currentFrame() != c.frame || boss.isMirrored() != c.mirrored)
        {
            LOGE("boss aims3: aim %.2x -> frame %d mirrored %d; expecting %d/%d",
                 c.aim, boss.currentFrame(), boss.isMirrored(), c.frame, c.mirrored);
            return false;
        }
    }

    // legacy layouts pinned (modulo path): no aim is ever mirrored
    const int legacyAims[] = {1, 2, 4};
    const int legacyWant[3][4] = {
        {100, 100, 100, 100}, // aims 1
        {100, 104, 100, 104}, // aims 2: LEFT->slot0, RIGHT->slot1
        {100, 104, 108, 112}, // aims 4: enum order
    };
    for (int a = 0; a < 3; ++a)
    {
        d.aims = legacyAims[a];
        d.mirror = -1;
        for (int aim = AIM_UP; aim <= AIM_RIGHT; ++aim)
        {
            boss.setAim(static_cast<JoyAim>(aim));
            const int want = legacyWant[a][aim];
            if (boss.currentFrame() != want || boss.isMirrored())
            {
                LOGE("boss legacy aims %d: aim %d -> frame %d mirrored %d; expecting %d/0",
                     d.aims, aim, boss.currentFrame(), boss.isMirrored(), want);
                return false;
            }
        }
    }
    d.aims = 3;

    // mirror right: LEFT is the physical art, RIGHT the flipped copy
    d.mirror = AIM_RIGHT;
    boss.setAim(AIM_RIGHT);
    if (!boss.isMirrored())
    {
        LOGE("boss aims3 mirror right: AIM_RIGHT must be mirrored");
        return false;
    }
    boss.setAim(AIM_LEFT);
    if (boss.isMirrored() || boss.currentFrame() != 108)
    {
        LOGE("boss aims3 mirror right: AIM_LEFT must be the physical block");
        return false;
    }
    d.mirror = AIM_LEFT;

    // --- mirrored per-frame hitbox (testHitbox1) ---
    // boss at half-tile (12,12); main hitbox 2x2 spans half-tiles
    // [12,14), centre 13. authored box: x=6 w=2 -> centre 19 on RIGHT
    // (world tile 9), reflected about 13 -> [6,8) world tile 3 on LEFT
    d.hitbox = hitbox_t{0, 0, 2, 2, 0};
    CMap map;
    if (!map.resize(16, 16, 0, true))
    {
        LOGE("boss aims3: map resize failed");
        return false;
    }

    static sprite_hitbox_t hbStub;
    const sprite_hitbox_t *savedHb = g_hitboxes;
    const int savedCount = g_hitboxCount;
    boss.setAim(AIM_RIGHT); // LEFT and RIGHT share the physical frame here
    hbStub.spriteID = d.sheet * BossData::SHEET_SPACER + boss.currentFrame();
    hbStub.count = 1;
    hbStub.hitboxes[0] = hitbox_t{6, 0, 2, 2, static_cast<int>(BossData::HitBoxType::SPECIAL1)};
    g_hitboxes = &hbStub;
    g_hitboxCount = 1;

    auto specialCols = [&](JoyAim aim)
    {
        boss.setAim(aim);
        std::vector<int> cols;
        const auto hits = boss.testHitbox1(
            map,
            [](const Pos &, BossData::HitBoxType type)
            { return type == BossData::HitBoxType::SPECIAL1; },
            nullptr);
        for (const HitResult &h : hits)
            cols.push_back(h.pos.x);
        return cols;
    };

    bool ok = true;
    const std::vector<int> right = specialCols(AIM_RIGHT);
    const std::vector<int> left = specialCols(AIM_LEFT);
    if (right != std::vector<int>{9})
    {
        LOGE("boss aims3: RIGHT special box at tile %d; expecting 9",
             right.empty() ? -1 : right[0]);
        ok = false;
    }
    if (left != std::vector<int>{3})
    {
        LOGE("boss aims3: mirrored LEFT special box at tile %d; expecting 3",
             left.empty() ? -1 : left[0]);
        ok = false;
    }

    g_hitboxes = savedHb;
    g_hitboxCount = savedCount;
    return ok;
}

/**
 * @brief box-type routing in testHitbox1 (plan
 *        docs/plans/arachine-hurtbox-walkbox-plan.md §3/§4): authored MAIN
 *        boxes co-exist additively with the injected anchor box and mirror
 *        with the cell geometry; WALK/ANCHOR boxes never produce hits.
 */
bool test_boss_hitbox_types()
{
    bossData_t d{};
    d.name = "types";
    d.type = 0;
    d.hp = 2;
    d.speed = 1;
    d.aims = 3;
    d.mirror = AIM_LEFT;
    d.moving.base = 100;
    d.moving.lenght = 4;
    d.hitbox = hitbox_t{0, 0, 2, 2, 0};

    CBoss boss(12, 12, &d);
    boss.setState(CBoss::Chase);
    boss.setAim(AIM_RIGHT);

    CMap map;
    if (!map.resize(16, 16, 0, true))
    {
        LOGE("boss types: map resize failed");
        return false;
    }

    static sprite_hitbox_t hbStub;
    const sprite_hitbox_t *savedHb = g_hitboxes;
    const int savedCount = g_hitboxCount;
    hbStub.spriteID = d.sheet * BossData::SHEET_SPACER + boss.currentFrame();
    hbStub.count = 4;
    hbStub.hitboxes[0] = hitbox_t{6, 0, 2, 2, static_cast<int>(BossData::HitBoxType::SPECIAL1)};
    hbStub.hitboxes[1] = hitbox_t{4, 2, 2, 2, static_cast<int>(BossData::HitBoxType::MAIN)};
    hbStub.hitboxes[2] = hitbox_t{8, 0, 2, 2, static_cast<int>(BossData::HitBoxType::WALK)};
    hbStub.hitboxes[3] = hitbox_t{2, 0, 2, 2, static_cast<int>(BossData::HitBoxType::ANCHOR)};
    g_hitboxes = &hbStub;
    g_hitboxCount = 1;

    // collect every hit as type*100000 + tileX*100 + tileY, sorted
    auto hitsFor = [&](JoyAim aim)
    {
        boss.setAim(aim);
        std::vector<int> keys;
        const auto hits = boss.testHitbox1(
            map,
            [](const Pos &, BossData::HitBoxType)
            { return true; },
            nullptr);
        for (const HitResult &h : hits)
            keys.push_back(static_cast<int>(h.type) * 100000 + h.pos.x * 100 + h.pos.y);
        std::sort(keys.begin(), keys.end());
        return keys;
    };

    bool ok = true;
    const int mainT = static_cast<int>(BossData::HitBoxType::MAIN);
    const int sp1T = static_cast<int>(BossData::HitBoxType::SPECIAL1);
    // injected anchor MAIN always covers tile (6,6); authored MAIN {4,2,2,2}
    // lands on (8,7) RIGHT, mirrored about the anchor centre 13 to (4,7)
    // LEFT; SPECIAL1 on (9,6)/(3,6); the WALK and ANCHOR boxes (which would
    // land on (7,6)/(9,6) RIGHT) must never appear
    const std::vector<int> wantRight = {
        mainT * 100000 + 6 * 100 + 6, // injected MAIN
        mainT * 100000 + 8 * 100 + 7, // authored MAIN
        sp1T * 100000 + 9 * 100 + 6};
    const std::vector<int> wantLeft = {
        mainT * 100000 + 4 * 100 + 7, // authored MAIN mirrored
        mainT * 100000 + 6 * 100 + 6, // injected MAIN
        sp1T * 100000 + 3 * 100 + 6};
    const std::vector<int> right = hitsFor(AIM_RIGHT);
    const std::vector<int> left = hitsFor(AIM_LEFT);
    if (right != wantRight)
    {
        LOGE("boss types: RIGHT hits %zu entries; expecting injected+authored MAIN and SPECIAL1",
             right.size());
        for (int k : right)
            LOGE("  got t%d @ (%d,%d)", k / 100000, k / 100 % 1000, k % 100);
        ok = false;
    }
    if (left != wantLeft)
    {
        LOGE("boss types: LEFT hits %zu entries; expecting mirrored set", left.size());
        for (int k : left)
            LOGE("  got t%d @ (%d,%d)", k / 100000, k / 100 % 1000, k % 100);
        ok = false;
    }
    for (int k : right)
    {
        if (k / 100000 == static_cast<int>(BossData::HitBoxType::WALK))
        {
            LOGE("boss types: WALK box produced a hit");
            ok = false;
        }
    }

    g_hitboxes = savedHb;
    g_hitboxCount = savedCount;
    return ok;
}

/*
 * CBoss::facingTo: the lunge quadrant test runs from the anchor-box
 * CENTRE. With the walkbox-only anchor at the rect's corner, the old
 * corner worldPos made a player beside the drawn sprite's left edge read
 * as below-right and Arachine lunged DOWN past them (report 2026-12-11).
 */
bool test_boss_facing()
{
    bossData_t d{};
    d.name = "facing";
    d.type = 0;
    d.hp = 2;
    d.speed = 1;
    d.aims = 3;
    d.mirror = AIM_LEFT;
    d.distanceMarker = BossData::DISTANCE_ANCHOR; // drift pins read the floored body
    d.hitbox = hitbox_t{0, 0, 0, 0, 0};
    d.walkboxMode = BossData::WALKBOX_STATIC;
    d.walkbox = hitbox_t{2, 2, 14, 10, static_cast<int>(BossData::HitBoxType::WALK)};

    CBoss boss(20, 20, &d); // anchor-box centre ((20+7)/2, (20+5)/2) = (13, 12)
    struct Face
    {
        Pos target;
        JoyAim want;
    };
    const Face cases[] = {
        // the regression: beside the sprite's left edge; the corner
        // worldPos (10, 10) reads this as DOWN
        {{9, 12}, AIM_LEFT},
        {{9, 10}, AIM_LEFT},
        {{17, 12}, AIM_RIGHT},
        {{13, 16}, AIM_DOWN},
        {{13, 8}, AIM_UP},
    };
    for (const Face &c : cases)
    {
        const JoyAim got = boss.facingTo(c.target);
        if (got != c.want)
        {
            LOGE("boss facing: target (%d,%d) gave aim %d, want %d",
                 c.target.x, c.target.y, static_cast<int>(got), static_cast<int>(c.want));
            return false;
        }
    }

    // drift-invariant aim (Arachine report 2026-12-16 phase 2): the odd
    // half-tile phase is movement drift; the read floors to the tile-snapped
    // body. Raw odd-x centre shifted one tile right and flipped a player
    // directly above the corner from UP to LEFT -- every lunge whiffed.
    CBoss driftX(21, 20, &d); // body (20,20) -> centre (13,12)
    CBoss driftY(20, 21, &d); // body (20,20) -> centre (13,12); raw y centre is 13
    if (driftX.facingTo(Pos{10, 9}) != AIM_UP || driftY.facingTo(Pos{13, 13}) != AIM_DOWN)
    {
        LOGE("boss facing: drift-invariant aim wrong (x %d, y %d)",
             static_cast<int>(driftX.facingTo(Pos{10, 9})),
             static_cast<int>(driftY.facingTo(Pos{13, 13})));
        return false;
    }

    // corner marker (the legacy default): facing keeps the raw drifted
    // centre -- the odd-x phase shifts it a whole tile and flips the aim
    // (dcd4b5f behaviour; the other bosses' data is tuned against it)
    bossData_t dc = d;
    dc.distanceMarker = BossData::DISTANCE_CORNER;
    CBoss cornerX(21, 20, &dc); // raw centre (14,12)
    CBoss cornerY(20, 21, &dc); // raw centre (13,13)
    if (cornerX.facingTo(Pos{10, 9}) != AIM_LEFT || cornerY.facingTo(Pos{13, 13}) != AIM_UP)
    {
        LOGE("boss facing: corner-marker raw aim wrong (x %d, y %d)",
             static_cast<int>(cornerX.facingTo(Pos{10, 9})),
             static_cast<int>(cornerY.facingTo(Pos{13, 13})));
        return false;
    }

    // legacy centred hitbox anchor keeps the same centre semantics
    bossData_t e{};
    e.name = "facing2";
    e.type = 0;
    e.hp = 2;
    e.speed = 1;
    e.aims = 1;
    e.hitbox = hitbox_t{6, 4, 6, 8, 0};
    CBoss legacy(12, 12, &e); // centre ((12+3)/2, (12+4)/2) = (7, 8)
    if (legacy.facingTo(Pos{7, 3}) != AIM_UP || legacy.facingTo(Pos{2, 8}) != AIM_LEFT)
    {
        LOGE("boss facing: legacy anchor quadrant wrong");
        return false;
    }
    return true;
}

/*
 * CBoss::distance: range runs from the anchor-box CENTRE, the same origin
 * facingTo() aims from. A corner origin admitted dead diagonal tiles into
 * the lunge radius of multi-tile bosses whose attack boxes never covered
 * them (Arachine 100% whiff, report 2026-12-16).
 */
bool test_boss_distance()
{
    bossData_t d{};
    d.name = "dist";
    d.type = 0;
    d.hp = 2;
    d.speed = 1;
    d.aims = 3;
    d.mirror = AIM_LEFT;
    d.distanceMarker = BossData::DISTANCE_ANCHOR; // drift pins read the floored body
    d.hitbox = hitbox_t{0, 0, 0, 0, 0};
    d.walkboxMode = BossData::WALKBOX_STATIC;
    d.walkbox = hitbox_t{2, 2, 14, 10, static_cast<int>(BossData::HitBoxType::WALK)};

    CBoss boss(20, 20, &d); // centre (13,12); corner worldPos (10,10)
    struct Case
    {
        Pos target;
        int want;
    };
    const Case cases[] = {
        // on the centre: 0 (the corner origin read this as 3)
        {Pos{13, 12}, 0},
        // two tiles above the centre: in reach (the corner read 3)
        {Pos{13, 10}, 2},
        // the corner tile itself: 3 out from the centre (corner read 0)
        {Pos{10, 10}, 3},
        // beside the sprite's left edge on the centre row: 4 out
        // (the corner read 1 — dead-tile admission, the whiff geometry)
        {Pos{9, 12}, 4},
    };
    for (const Case &c : cases)
    {
        const CActor target(c.target);
        const int got = boss.distance(target);
        if (got != c.want)
        {
            LOGE("boss distance: target (%d,%d) gave %d, want %d",
                 c.target.x, c.target.y, got, c.want);
            return false;
        }
    }

    // drift-invariant centre (Arachine report 2026-12-16 phase 2): the odd
    // half-tile phase is movement drift; the read floors to the tile-snapped
    // body. The raw odd-x centre shifted a whole tile, pushing the
    // guard-adjacent d from 4 to 5 and out of the lunge radius.
    CBoss drift(21, 21, &d); // body (20,20): centre (13,12) as the even boss
    const CActor onDriftCentre(Pos{13, 12});
    const CActor oneLeft(Pos{12, 12});
    if (drift.distance(onDriftCentre) != 0 || drift.distance(oneLeft) != 1)
    {
        LOGE("boss distance: drift-invariant centre wrong (%d, %d)",
             drift.distance(onDriftCentre), drift.distance(oneLeft));
        return false;
    }

    // corner marker (the legacy default): the raw corner origin -- the
    // pre-marker formula the other bosses' data is tuned against
    bossData_t dc = d;
    dc.distanceMarker = BossData::DISTANCE_CORNER;
    CBoss corner(20, 20, &dc); // corner worldPos (10,10)
    const CActor onCorner(Pos{10, 10});
    const CActor centreTile(Pos{13, 12});
    if (corner.distance(onCorner) != 0 || corner.distance(centreTile) != 3)
    {
        LOGE("boss distance: corner-marker read wrong (%d, %d)",
             corner.distance(onCorner), corner.distance(centreTile));
        return false;
    }

    // legacy centred hitbox anchor keeps the same centre semantics
    bossData_t e{};
    e.name = "dist2";
    e.type = 0;
    e.hp = 2;
    e.speed = 1;
    e.aims = 1;
    e.distanceMarker = BossData::DISTANCE_ANCHOR;
    e.hitbox = hitbox_t{6, 4, 6, 8, 0};
    CBoss legacy(12, 12, &e); // centre ((12+3)/2, (12+4)/2) = (7, 8)
    const CActor onCentre(Pos{7, 8});
    const CActor above(Pos{7, 4});
    if (legacy.distance(onCentre) != 0 || legacy.distance(above) != 4)
    {
        LOGE("boss distance: legacy anchor centre wrong (%d, %d)",
             legacy.distance(onCentre), legacy.distance(above));
        return false;
    }
    return true;
}

/*
 * CBoss player-tile guard (Arachine report 2026-12-16 phase 2):
 * wouldEnterPlayerTile mirrors the CActor isPlayerThere ruling
 * (2026-12-05) for the boss branch of followPath/greedy -- a corner
 * parked on the player's tile freezes the chase into a statue (the
 * standing-on-goal ruling 2026-11-18 returns NoValidPath every tick and
 * greedy finds zero directions). The drift-invariant read that makes the
 * stopped stance safe (tileAlignedPos) is pinned in test_boss_distance /
 * test_boss_facing. The guard rides the marker mode (ini distance_marker
 * anchor): corner-marker bosses keep the legacy park-on-player movement.
 */
bool test_boss_park_guard()
{
    bossData_t d{};
    d.name = "park";
    d.type = 0;
    d.hp = 2;
    d.speed = 1;
    d.aims = 3;
    d.mirror = AIM_LEFT;
    d.distanceMarker = BossData::DISTANCE_ANCHOR;
    d.hitbox = hitbox_t{0, 0, 0, 0, 0};
    d.walkboxMode = BossData::WALKBOX_STATIC;
    d.walkbox = hitbox_t{2, 2, 14, 8, static_cast<int>(BossData::HitBoxType::WALK)};

    CBoss boss(20, 20, &d); // corner worldPos (10,10)
    // one tile above the corner: only UP would step onto the player tile
    const Pos above{10, 9};
    if (!boss.wouldEnterPlayerTile(AIM_UP, above) ||
        boss.wouldEnterPlayerTile(AIM_DOWN, above) ||
        boss.wouldEnterPlayerTile(AIM_LEFT, above) ||
        boss.wouldEnterPlayerTile(AIM_RIGHT, above))
    {
        LOGE("park guard: UP/DOWN/LEFT/RIGHT vs tile (10,9) wrong");
        return false;
    }
    // one tile left of the corner: only LEFT steps onto it
    const Pos left{9, 10};
    if (!boss.wouldEnterPlayerTile(AIM_LEFT, left) ||
        boss.wouldEnterPlayerTile(AIM_RIGHT, left) ||
        boss.wouldEnterPlayerTile(AIM_UP, left) ||
        boss.wouldEnterPlayerTile(AIM_DOWN, left))
    {
        LOGE("park guard: LEFT/RIGHT/UP/DOWN vs tile (9,10) wrong");
        return false;
    }
    // distant tiles: no aim claims them
    if (boss.wouldEnterPlayerTile(AIM_UP, Pos{10, 4}) ||
        boss.wouldEnterPlayerTile(AIM_RIGHT, Pos{30, 10}))
    {
        LOGE("park guard: distant tile reported as enterable");
        return false;
    }

    // corner marker (the legacy default): the guard is off -- the very
    // geometry that blocks a tile-aligned boss must not block this one
    bossData_t dc = d;
    dc.distanceMarker = BossData::DISTANCE_CORNER;
    CBoss cornerBoss(20, 20, &dc);
    if (cornerBoss.wouldEnterPlayerTile(AIM_UP, above) ||
        cornerBoss.wouldEnterPlayerTile(AIM_LEFT, left))
    {
        LOGE("park guard: corner marker must not guard");
        return false;
    }

    return true;
}

/*
 * CBoss::frameWalkBox: a per-frame WALK-type box becomes the primary
 * walkbox. Pins the anchor-relative placement (mirrored aim reflected
 * about the anchor centre x, the testHitbox1 formula), first-WALK-wins
 * selection, and the false fallbacks (no WALK box, no frame data, no
 * current seq) that leave the caller on the walkbox-mode switch.
 */
bool test_boss_frame_walkbox()
{
    bossData_t d{};
    d.name = "fwb";
    d.type = 0;
    d.hp = 2;
    d.speed = 1;
    d.aims = 3;
    d.mirror = AIM_LEFT;
    d.moving.base = 100;
    d.moving.lenght = 2;
    d.hitbox = hitbox_t{1, 2, 4, 4, 0}; // anchor box

    CBoss boss(12, 12, &d);
    boss.setState(CBoss::Chase);

    static sprite_hitbox_t hbStub;
    const sprite_hitbox_t *savedHb = g_hitboxes;
    const int savedCount = g_hitboxCount;
    hbStub.count = 1;
    g_hitboxes = &hbStub;
    g_hitboxCount = 1;

    bool ok = true;
    hitbox_t out{};
    const int walkT = static_cast<int>(BossData::HitBoxType::WALK);

    // UP = slot 0 -> frame 100; unmirrored: offset = c.xy - anchor.xy
    hbStub.spriteID = d.sheet * BossData::SHEET_SPACER + 100;
    hbStub.hitboxes[0] = hitbox_t{3, 2, 4, 2, walkT};
    boss.setAim(AIM_UP);
    if (!boss.frameWalkBox(AIM_UP, out) || out.x != 2 || out.y != 0 ||
        out.width != 4 || out.height != 2 || out.type != walkT)
    {
        LOGE("boss frame walkbox: UP placement (%d,%d) %dx%d; expecting (2,0) 4x2",
             out.x, out.y, out.width, out.height);
        ok = false;
    }

    // LEFT = slot 2 -> frame 104, mirrored aim: reflect about the anchor
    // centre x: anchor.x + anchor.width - c.x - c.width = 1 + 4 - 3 - 4 = -2
    hbStub.spriteID = d.sheet * BossData::SHEET_SPACER + 104;
    boss.setAim(AIM_LEFT);
    if (!boss.frameWalkBox(AIM_LEFT, out) || out.x != -2 || out.y != 0 ||
        out.width != 4 || out.height != 2)
    {
        LOGE("boss frame walkbox: LEFT mirrored placement (%d,%d) %dx%d; expecting (-2,0) 4x2",
             out.x, out.y, out.width, out.height);
        ok = false;
    }

    // RIGHT shares the LEFT block (slot 2) but is not the mirrored aim
    boss.setAim(AIM_RIGHT);
    if (!boss.frameWalkBox(AIM_RIGHT, out) || out.x != 2 || out.y != 0)
    {
        LOGE("boss frame walkbox: RIGHT reflected on the shared block");
        ok = false;
    }

    // first WALK box in the frame wins; non-WALK entries are skipped
    hbStub.spriteID = d.sheet * BossData::SHEET_SPACER + 100; // back to UP's frame
    hbStub.count = 3;
    hbStub.hitboxes[0] = hitbox_t{0, 0, 1, 1, static_cast<int>(BossData::HitBoxType::MAIN)};
    hbStub.hitboxes[1] = hitbox_t{3, 2, 4, 2, walkT};
    hbStub.hitboxes[2] = hitbox_t{9, 9, 2, 2, walkT};
    boss.setAim(AIM_UP);
    if (!boss.frameWalkBox(AIM_UP, out) || out.x != 2 || out.y != 0 ||
        out.width != 4 || out.height != 2)
    {
        LOGE("boss frame walkbox: first WALK box must win");
        ok = false;
    }

    // frame without a WALK box -> false (caller falls back to the mode switch)
    hbStub.count = 1;
    hbStub.hitboxes[0] = hitbox_t{3, 2, 4, 2, static_cast<int>(BossData::HitBoxType::MAIN)};
    if (boss.frameWalkBox(AIM_UP, out))
    {
        LOGE("boss frame walkbox: MAIN-only frame reported a walkbox");
        ok = false;
    }

    // frame with no hitbox data at all -> false
    hbStub.spriteID = -1; // no frame matches
    if (boss.frameWalkBox(AIM_UP, out))
    {
        LOGE("boss frame walkbox: missing frame data reported a walkbox");
        ok = false;
    }

    // state without a sequence -> false
    boss.setState(CBoss::Hidden);
    hbStub.spriteID = d.sheet * BossData::SHEET_SPACER + 100;
    if (boss.frameWalkBox(AIM_UP, out))
    {
        LOGE("boss frame walkbox: seq-less state reported a walkbox");
        ok = false;
    }

    g_hitboxes = savedHb;
    g_hitboxCount = savedCount;
    return ok;
}

/*
 * CBoss::frameAnchorBox: the per-frame ANCHOR-type box (HitBoxType::ANCHOR)
 * is a placement marker -- its centre is the body pivot for the per-aim
 * anchor strategy (plan docs/plans/arachine-pivot-anchor-plan.md). Pins
 * anchor-relative placement, mirrored-aim reflection, first-ANCHOR-wins,
 * type separation from frameWalkBox, and the false fallbacks.
 */
bool test_boss_frame_anchor()
{
    bossData_t d{};
    d.name = "fab";
    d.type = 0;
    d.hp = 2;
    d.speed = 1;
    d.aims = 3;
    d.mirror = AIM_LEFT;
    d.moving.base = 100;
    d.moving.lenght = 2;
    d.hitbox = hitbox_t{1, 2, 4, 4, 0}; // anchor box

    CBoss boss(12, 12, &d);
    boss.setState(CBoss::Chase);

    static sprite_hitbox_t hbStub;
    const sprite_hitbox_t *savedHb = g_hitboxes;
    const int savedCount = g_hitboxCount;
    hbStub.count = 1;
    g_hitboxes = &hbStub;
    g_hitboxCount = 1;

    bool ok = true;
    hitbox_t out{};
    const int anchorT = static_cast<int>(BossData::HitBoxType::ANCHOR);
    const int walkT = static_cast<int>(BossData::HitBoxType::WALK);

    // UP = slot 0 -> frame 100; unmirrored: offset = c.xy - anchor.xy
    hbStub.spriteID = d.sheet * BossData::SHEET_SPACER + 100;
    hbStub.hitboxes[0] = hitbox_t{3, 2, 2, 2, anchorT};
    boss.setAim(AIM_UP);
    if (!boss.frameAnchorBox(AIM_UP, out) || out.x != 2 || out.y != 0 ||
        out.width != 2 || out.height != 2 || out.type != anchorT)
    {
        LOGE("boss frame anchor: UP placement (%d,%d) %dx%d; expecting (2,0) 2x2",
             out.x, out.y, out.width, out.height);
        ok = false;
    }

    // LEFT = slot 2 -> frame 104, mirrored aim: reflect about the anchor
    // centre x: anchor.x + anchor.width - c.x - c.width = 1 + 4 - 3 - 2 = 0
    hbStub.spriteID = d.sheet * BossData::SHEET_SPACER + 104;
    boss.setAim(AIM_LEFT);
    if (!boss.frameAnchorBox(AIM_LEFT, out) || out.x != 0 || out.y != 0 ||
        out.width != 2 || out.height != 2)
    {
        LOGE("boss frame anchor: LEFT mirrored placement (%d,%d) %dx%d; expecting (0,0) 2x2",
             out.x, out.y, out.width, out.height);
        ok = false;
    }

    // first ANCHOR box in the frame wins; other types are skipped -- and
    // frameWalkBox must NOT pick up ANCHOR entries (type separation)
    hbStub.spriteID = d.sheet * BossData::SHEET_SPACER + 100; // back to UP's frame
    hbStub.count = 3;
    hbStub.hitboxes[0] = hitbox_t{9, 9, 2, 2, anchorT};
    hbStub.hitboxes[1] = hitbox_t{3, 2, 2, 2, anchorT};
    hbStub.hitboxes[2] = hitbox_t{5, 1, 4, 2, walkT};
    boss.setAim(AIM_UP);
    // boxes[0] {9,9} wins -> (9-1, 9-2) = (8,7); the second ANCHOR {3,2}
    // would have given (2,0)
    if (!boss.frameAnchorBox(AIM_UP, out) || out.x != 8 || out.y != 7)
    {
        LOGE("boss frame anchor: first ANCHOR box must win");
        ok = false;
    }
    if (!boss.frameWalkBox(AIM_UP, out) || out.x != 4 || out.y != -1 ||
        out.type != walkT)
    {
        LOGE("boss frame anchor: frameWalkBox picked up a non-WALK entry");
        ok = false;
    }

    // frame without an ANCHOR box -> false
    hbStub.count = 1;
    hbStub.hitboxes[0] = hitbox_t{3, 2, 2, 2, walkT};
    if (boss.frameAnchorBox(AIM_UP, out))
    {
        LOGE("boss frame anchor: WALK-only frame reported an anchor");
        ok = false;
    }

    // frame with no hitbox data at all -> false
    hbStub.spriteID = -1; // no frame matches
    if (boss.frameAnchorBox(AIM_UP, out))
    {
        LOGE("boss frame anchor: missing frame data reported an anchor");
        ok = false;
    }

    g_hitboxes = savedHb;
    g_hitboxCount = savedCount;
    return ok;
}

/*
 * CBoss::aimAnchorShift + placement shift (plan
 * docs/plans/arachine-pivot-anchor-plan.md §3): the per-aim ANCHOR-box
 * delta keeps the body pivot at one world point across aims; placement
 * sites add it to the anchor formula. Pins the per-aim delta (incl. the
 * mirrored LEFT), accessor purity (the delta feeds off the pure
 * frameAnchorBox outputs), the zero fallback without ANCHOR data, and
 * testHitbox1 authored boxes riding the shift.
 */
bool test_boss_anchor_shift()
{
    bossData_t d{};
    d.name = "ashift";
    d.type = 0;
    d.hp = 2;
    d.speed = 1;
    d.aims = 3;
    d.mirror = AIM_LEFT;
    d.moving.base = 100;
    d.moving.lenght = 2;
    d.hitbox = hitbox_t{1, 2, 4, 4, 0}; // anchor box

    CBoss boss(12, 12, &d);
    boss.setState(CBoss::Chase);

    static sprite_hitbox_t hbStub[2];
    const sprite_hitbox_t *savedHb = g_hitboxes;
    const int savedCount = g_hitboxCount;
    const int anchorT = static_cast<int>(BossData::HitBoxType::ANCHOR);
    const int walkT = static_cast<int>(BossData::HitBoxType::WALK);
    const int mainT = static_cast<int>(BossData::HitBoxType::MAIN);
    // UP frame 100: ANCHOR {4,3} -> anchor-relative out (3,1)
    hbStub[0].spriteID = d.sheet * BossData::SHEET_SPACER + 100;
    hbStub[0].count = 2;
    hbStub[0].hitboxes[0] = hitbox_t{2, 2, 4, 2, walkT};
    hbStub[0].hitboxes[1] = hitbox_t{4, 3, 2, 2, anchorT};
    // LR frame 104: ANCHOR {6,5} -> out RIGHT (5,3), mirrored LEFT (-3,3)
    hbStub[1].spriteID = d.sheet * BossData::SHEET_SPACER + 104;
    hbStub[1].count = 3;
    hbStub[1].hitboxes[0] = hitbox_t{4, 4, 6, 2, walkT};
    hbStub[1].hitboxes[1] = hitbox_t{8, 6, 2, 2, mainT};
    hbStub[1].hitboxes[2] = hitbox_t{6, 5, 2, 2, anchorT};
    g_hitboxes = hbStub;
    g_hitboxCount = 2;

    bool ok = true;
    // frameAnchorBox stays pure -- the delta computation feeds off its raw
    // anchor-relative outputs
    hitbox_t out{};
    boss.setAim(AIM_RIGHT);
    if (!boss.frameAnchorBox(AIM_RIGHT, out) || out.x != 5 || out.y != 3)
    {
        LOGE("boss anchor shift: frameAnchorBox impure (%d,%d); expecting (5,3)", out.x,
             out.y);
        ok = false;
    }
    // deltas = out_UP - out_aim (the anchor cancels): UP (0,0), RIGHT
    // (3-5, 1-3) = (-2,-2), LEFT mirrored (3-(-3), 1-3) = (6,-2)
    hitbox_t s = boss.aimAnchorShift(AIM_UP);
    if (s.x != 0 || s.y != 0)
    {
        LOGE("boss anchor shift: UP delta (%d,%d); expecting (0,0)", s.x, s.y);
        ok = false;
    }
    s = boss.aimAnchorShift(AIM_RIGHT);
    if (s.x != -2 || s.y != -2)
    {
        LOGE("boss anchor shift: RIGHT delta (%d,%d); expecting (-2,-2)", s.x, s.y);
        ok = false;
    }
    s = boss.aimAnchorShift(AIM_LEFT);
    if (s.x != 6 || s.y != -2)
    {
        LOGE("boss anchor shift: LEFT delta (%d,%d); expecting (6,-2)", s.x, s.y);
        ok = false;
    }

    // testHitbox1: the authored MAIN box rides the shift. RIGHT world =
    // m + (c - anchor) + d = (12+8-1-2, 12+6-2-2) = (17,14) ht -> tiles
    // (8,7),(9,7); the injected primary {12,12,4,4} covers (6..7, 6..7)
    CMap map;
    if (!map.resize(16, 16, 0, true))
    {
        LOGE("boss anchor shift: map resize failed");
        return false;
    }
    std::vector<int> keys;
    const auto hits = boss.testHitbox1(
        map,
        [](const Pos &, BossData::HitBoxType) { return true; },
        nullptr);
    for (const HitResult &h : hits)
        keys.push_back(static_cast<int>(h.type) * 100000 + h.pos.x * 100 + h.pos.y);
    std::sort(keys.begin(), keys.end());
    const std::vector<int> want = {
        mainT * 100000 + 6 * 100 + 6, mainT * 100000 + 6 * 100 + 7,
        mainT * 100000 + 7 * 100 + 6, mainT * 100000 + 7 * 100 + 7,
        mainT * 100000 + 8 * 100 + 7, mainT * 100000 + 9 * 100 + 7};
    if (keys != want)
    {
        LOGE("boss anchor shift: %zu hits; expecting injected primary + shifted MAIN",
             keys.size());
        for (int k : keys)
            LOGE("  got t%d @ (%d,%d)", k / 100000, k / 100 % 1000, k % 100);
        ok = false;
    }

    // no ANCHOR data anywhere -> zero delta (anchor-less bosses are a
    // bit-identical no-op)
    g_hitboxCount = 0;
    s = boss.aimAnchorShift(AIM_RIGHT);
    if (s.x != 0 || s.y != 0)
    {
        LOGE("boss anchor shift: delta (%d,%d) without ANCHOR data; expecting (0,0)", s.x,
             s.y);
        ok = false;
    }

    g_hitboxes = savedHb;
    g_hitboxCount = savedCount;
    return ok;
}

/*
 * show_corps: true parks a Corpse on the last death frame (still drawn,
 * done for level completion); the default false fades to Hidden as before;
 * a zero-length death seq always fades (no frame to park on). Also pins
 * the idle frame-loop wrap the Death-branch refactor touched.
 */
bool test_boss_corps()
{
    bossData_t d{};
    d.name = "corps";
    d.type = 0;
    d.hp = 2;
    d.speed = 1;
    d.aims = 1;
    d.idle.lenght = 2;
    d.death.base = 8;
    d.death.lenght = 3;
    d.show_corps = true;

    CBoss boss(20, 20, &d);
    if (!boss.sustainDamage(boss.hp()))
    {
        LOGE("corps: lethal hit did not report justDied");
        return false;
    }
    if (boss.state() != CBoss::BossState::Death || boss.currentFrame() != d.death.base)
    {
        LOGE("corps: expected Death on frame %d; got state %d frame %d", d.death.base,
             static_cast<int>(boss.state()), boss.currentFrame());
        return false;
    }

    // 3-frame death seq: two ticks advance, the third parks on the last
    // frame as a Corpse
    boss.animate();
    boss.animate();
    if (boss.state() != CBoss::BossState::Death)
    {
        LOGE("corps: death animation ended too early");
        return false;
    }
    const int parked = d.death.base + d.death.lenght - 1;
    boss.animate();
    if (boss.state() != CBoss::BossState::Corpse || boss.currentFrame() != parked)
    {
        LOGE("corps: expected Corpse on frame %d; got state %d frame %d", parked,
             static_cast<int>(boss.state()), boss.currentFrame());
        return false;
    }

    // the corpse holds: further animate ticks and damage are no-ops
    boss.animate();
    boss.animate();
    if (boss.state() != CBoss::BossState::Corpse || boss.currentFrame() != parked)
    {
        LOGE("corps: corpse moved after parking");
        return false;
    }
    if (boss.sustainDamage(1) || boss.hp() != 0)
    {
        LOGE("corps: corpse took damage");
        return false;
    }
    // done for level completion, but still drawn
    if (!boss.isDone() || boss.isHidden())
    {
        LOGE("corps: corpse must be isDone() and not isHidden()");
        return false;
    }

    // show_corps absent (default): the legacy fade
    bossData_t dt = d;
    dt.show_corps = false;
    CBoss fade(20, 20, &dt);
    fade.sustainDamage(fade.hp());
    fade.animate();
    fade.animate();
    fade.animate();
    if (fade.state() != CBoss::BossState::Hidden || !fade.isDone() || !fade.isHidden())
    {
        LOGE("corps: default must fade to Hidden");
        return false;
    }

    // zero-length death seq: no frame to park on, always fades
    bossData_t dz = d;
    dz.death.lenght = 0;
    CBoss silent(20, 20, &dz);
    silent.sustainDamage(silent.hp());
    if (silent.state() != CBoss::BossState::Hidden)
    {
        LOGE("corps: zero-length death seq must fade to Hidden");
        return false;
    }

    // regression pin: non-death loops still wrap (idle 2 frames, Patrol)
    CBoss pacer(20, 20, &d);
    pacer.animate(); // frame 1
    pacer.animate(); // frame 2 -> wraps to 0
    if (pacer.state() != CBoss::BossState::Patrol || pacer.currentFrame() != d.idle.base)
    {
        LOGE("corps: patrol loop did not wrap");
        return false;
    }

    // Beholder shape (real bosses.ini 0xb3): aims 4, 5-frame death seq —
    // the parked frame must stay inside the aim's own death block
    bossData_t db{};
    db.name = "beh";
    db.type = 0;
    db.hp = 2;
    db.speed = 1;
    db.aims = 4;
    db.death.base = 10;
    db.death.lenght = 5;
    db.show_corps = true;
    CBoss beh(20, 20, &db);
    beh.setAim(AIM_LEFT); // aimSlot: AIM_LEFT % 4
    beh.sustainDamage(beh.hp());
    for (int i = 0; i < db.death.lenght; ++i)
        beh.animate();
    const int want = db.death.base + db.death.lenght * (static_cast<int>(AIM_LEFT) % 4) +
                     db.death.lenght - 1;
    if (beh.state() != CBoss::BossState::Corpse || beh.currentFrame() != want)
    {
        LOGE("corps: Beholder shape expected Corpse on frame %d; got state %d frame %d",
             want, static_cast<int>(beh.state()), beh.currentFrame());
        return false;
    }

    return true;
}

/**
 * @brief boss_skill_beserk §2/§5: the Charge state machine — run-seq frames,
 *        moving fallback when `run` is zero-length, the documented
 *        zero-length setState trap, the loop without auto-transition, and
 *        save round-trip admission (checkBound m_state <= MAX_STATES).
 */
bool test_boss_charge()
{
    // --- state machine on manual data (no asset repo needed) ---
    bossData_t d{};
    d.name = "charge";
    d.type = 0;
    d.hp = 2;
    d.speed = 1;
    d.aims = 1;
    d.moving.base = 10;
    d.moving.lenght = 2;
    d.run.base = 20;
    d.run.lenght = 3;

    CBoss boss(20, 20, &d);
    boss.setState(CBoss::BossState::Charge);
    if (boss.state() != CBoss::BossState::Charge || boss.currentFrame() != d.run.base)
    {
        LOGE("charge: expected Charge on run frame %d; got state %d frame %d",
             d.run.base, static_cast<int>(boss.state()), boss.currentFrame());
        return false;
    }

    // animate() loops the run seq: no auto-transition out of Charge
    boss.animate();
    boss.animate();
    if (boss.state() != CBoss::BossState::Charge ||
        boss.currentFrame() != d.run.base + d.run.lenght - 1)
    {
        LOGE("charge: run seq did not advance to its last frame (state %d frame %d)",
             static_cast<int>(boss.state()), boss.currentFrame());
        return false;
    }
    boss.animate(); // wrap
    if (boss.state() != CBoss::BossState::Charge || boss.currentFrame() != d.run.base)
    {
        LOGE("charge: Charge must loop like any other live state (frame %d)",
             boss.currentFrame());
        return false;
    }

    // zero-length run: moving fallback (never Hidden while moving lives)
    bossData_t d2 = d;
    d2.run.lenght = 0;
    CBoss fallback(20, 20, &d2);
    fallback.setState(CBoss::BossState::Charge);
    if (fallback.state() != CBoss::BossState::Charge ||
        fallback.currentFrame() != d2.moving.base)
    {
        LOGE("charge: zero-length run must fall back to moving; got state %d frame %d",
             static_cast<int>(fallback.state()), fallback.currentFrame());
        return false;
    }
    fallback.animate();
    if (fallback.state() != CBoss::BossState::Charge ||
        fallback.currentFrame() != d2.moving.base + 1)
    {
        LOGE("charge: moving fallback did not animate (frame %d)", fallback.currentFrame());
        return false;
    }

    // both zero-length: the documented setState trap (Hidden)
    bossData_t d3 = d;
    d3.moving.lenght = 0;
    d3.run.lenght = 0;
    CBoss trapped(20, 20, &d3);
    trapped.setState(CBoss::BossState::Charge);
    if (trapped.state() != CBoss::BossState::Hidden)
    {
        LOGE("charge: zero-length seqs must demote to Hidden (documented trap); got %d",
             static_cast<int>(trapped.state()));
        return false;
    }

    // --- save round-trip admits Charge (skip-guarded: read() adopts the
    // type from the stream, so it needs the real registry) ---
    constexpr const char *INI_DIR = "data/bosses";
    if (!std::filesystem::exists(std::string(INI_DIR) + "/bosses.ini"))
    {
        LOGI("charge: %s not present, skipping round-trip", INI_DIR);
        return true;
    }
    if (g_bossCount == 0 && loadBossData(INI_DIR, "data/bosses/data") != 0)
    {
        LOGE("charge: loadBossData failed");
        return false;
    }
    const bossData_t *data = getBossData(BOSS_HARPY);
    if (!data)
    {
        LOGE("charge: no harpy data");
        return false;
    }
    CBoss boss2(300, 200, data);
    // shipped bosses carry no `run` line: the moving fallback keeps Charge
    boss2.setState(CBoss::BossState::Charge);
    if (boss2.state() != CBoss::BossState::Charge)
    {
        LOGE("charge: real-data setState(Charge) demoted (state %d)",
             static_cast<int>(boss2.state()));
        return false;
    }
    std::filesystem::create_directories("tests/out");
    CFileMem mem;
    if (!mem.open("tests/out/boss_charge.dat", "rw+"))
    {
        LOGE("charge: can't open boss_charge.dat");
        return false;
    }
    const bool wrote = boss2.write(mem) && mem.seek(0);
    CBoss clone(0, 0, getBossData(BOSS_MR_DEMON));
    const bool loaded = wrote && clone.read(mem);
    mem.close();
    std::filesystem::remove("tests/out/boss_charge.dat");
    if (!loaded || clone.state() != CBoss::BossState::Charge ||
        clone.x() != boss2.x() || clone.y() != boss2.y())
    {
        LOGE("charge: Charge state did not round-trip (loaded %d state %d)", loaded,
             static_cast<int>(clone.state()));
        return false;
    }
    return true;
}
