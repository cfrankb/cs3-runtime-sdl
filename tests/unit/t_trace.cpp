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

// Determinism trace harness (docs/plans/determinism_harness.md H1).
// Loads the real level-import funnel (CMapArch -> loadLevel -> spawnMonsters
// -> player setup), drives the authoritative gameplay tick sequence
// (CGameMixin::stepGamePlay) with scripted zero-authority input, and pins
// per-tick behavior as a chained FNV-1a hash over the existing savegame
// serialization (CGame::write). Golden:
// tests/in/refs/trace_levels1_L<idx>_tickhash.txt, one hex line per tick;
// first divergent tick is named on mismatch.
// Env knobs:
//   TRACE_REGEN=1  rewrite the golden plus a human-readable tile trace
//                  under tests/out/ (for the H2 cross-revision audit).
//   TRACE_SCAN=1   run every level in the archive and report an activity
//                  score (distinct actor tiles, hp changes, fx entries) --
//                  triage for picking which level earns a golden.
//   TRACE_LEVEL=n  select the level index (default below).
//
// Determinism contract (plan §2): no rand()/time() in gameplay; all
// randomness is the fixed-seed, tick-keyed g_randomz; this suite owns its
// process so the global RNG state starts from its compile-time seed.

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <set>
#include <sstream>
#include <vector>

#include "t_trace.h"
#include "../../src/runtime.h"
#include "../../src/game.h"
#include "../../src/maparch.h"
#include "../../src/actor.h"
#include "../../src/logger.h"
#include "../../src/shared/FileMem.h"

namespace
{
constexpr const char *LEVEL_FILE = "tests/in/levels1.mapz";
constexpr const char *GOLDEN_DIR = "tests/in/refs";
constexpr const char *TILES_DIR = "tests/out";
constexpr int MAX_TICKS = 840;
// L12 chosen by TRACE_SCAN: 33 actors, 992 distinct actor states in 840
// ticks, survives the full window (L0 is a boxed-in near-static pocket).
constexpr int DEFAULT_LEVEL_INDEX = 12;

int envInt(const char *name, int fallback)
{
    const char *v = std::getenv(name);
    return v != nullptr ? std::atoi(v) : fallback;
}

std::string goldenPath(int level)
{
    std::ostringstream os;
    os << GOLDEN_DIR << "/trace_levels1_L" << level << "_tickhash.txt";
    return os.str();
}

std::string tilesPath(int level)
{
    std::ostringstream os;
    os << TILES_DIR << "/trace_levels1_L" << level << "_tiles.txt";
    return os.str();
}

// CRuntime is default-constructible headless (see t_runtime); the mixin
// step and its tick clock are protected, so expose them (TestRuntime
// pattern from t_gamemixin.cpp). No scene backend: this harness steps,
// it never draws.
class TraceRuntime : public CRuntime
{
public:
    using CRuntime::stepGamePlay;
    using CRuntime::m_ticks;
    using CRuntime::JOY_AIMS;
};

// FNV-1a 64, chained across ticks: one running accumulator, snapshot per
// tick. Any serialized-state delta at tick T flips every hash from T on.
uint64_t fnv1a(uint64_t h, const uint8_t *p, size_t n)
{
    for (size_t i = 0; i < n; ++i)
    {
        h ^= p[i];
        h *= 0x100000001b3ULL;
    }
    return h;
}

std::string toHex(uint64_t h)
{
    std::ostringstream os;
    os << std::hex << std::setw(16) << std::setfill('0') << h;
    return os.str();
}

// CActor coordinates are already tiles (uint8_t m_x/m_y store tile units).
std::string actorRow(const char *tag, const CActor &a)
{
    std::ostringstream os;
    os << tag << ' ' << a.x() << ',' << a.y() << ' '
       << static_cast<int>(a.getAim());
    return os.str();
}

struct RunResult
{
    std::vector<uint64_t> hashes;
    std::ostringstream tiles;
    int ticksRun = 0;
    int activity = 0; // distinct actor rows across the run
};

// One scripted run of the currently loaded level. Deterministic
// pseudo-random walk (hash of tick): level-0 monsters sit in ATTR_IDLE
// cells and only wake when the player closes in, so a pure zero-input
// world is static and pins almost nothing; the masher explores corridors.
RunResult runWorld(CGame &game, TraceRuntime &rt)
{
    RunResult r;
    uint64_t h = 0xcbf29ce484222325ULL;
    std::set<std::string> distinct;

    for (int tick = 1; tick <= MAX_TICKS; ++tick)
    {
        uint8_t joy[TraceRuntime::JOY_AIMS] = {0, 0, 0, 0};
        const uint32_t seed = static_cast<uint32_t>(tick) * 2654435761u;
        const int hold = 8 + static_cast<int>(seed % 24);
        const bool press = (tick / hold) % 5 != 4; // ~80% uptime
        if (press)
            joy[(seed >> 8) % TraceRuntime::JOY_AIMS] = 1;

        ++rt.m_ticks; // mainLoop() owns the clock increment
        rt.stepGamePlay(joy);

        CFileMem blob;
        if (!blob.open("trace-blob", "rw+"))
        {
            LOGE("trace: memory file open failed at tick %d", tick);
            r.hashes.clear();
            return r;
        }
        if (!game.write(blob))
        {
            LOGE("trace: state serialization failed at tick %d", tick);
            r.hashes.clear();
            return r;
        }
        const std::vector<uint8_t> &buf = blob.buffer();
        h = fnv1a(h, buf.data(), buf.size());
        r.hashes.push_back(h);

        r.tiles << "T " << tick << " P " << actorRow("P", game.playerConst())
                << " hp " << game.health() << "\n";
        distinct.insert(actorRow("P", game.playerConst()));
        auto &monsters = game.getMonsters();
        for (size_t i = 0; i < monsters.size(); ++i)
        {
            const CActor &m = monsters[i];
            r.tiles << "T " << tick << " M " << i << ' ' << actorRow("M", m)
                    << " ttl " << m.getTTL() << "\n";
            distinct.insert(actorRow("M", m));
        }
        r.activity = static_cast<int>(distinct.size());
        r.ticksRun = tick;

        // A scripted run ends when the engine leaves MODE_PLAY (death,
        // closure, chute): the golden pins the exit tick too.
        if (game.mode() != CGame::MODE_PLAY)
        {
            break;
        }
    }
    return r;
}

bool loadForTrace(CGame &game, CMapArch &arch, int level)
{
    game.setMapArch(&arch);
    game.setLevel(level);
    return game.loadLevel(CGame::MODE_PLAY);
}
} // namespace

bool test_trace_levels1()
{
    const bool regen = std::getenv("TRACE_REGEN") != nullptr;
    const bool scan = std::getenv("TRACE_SCAN") != nullptr;
    const int level = envInt("TRACE_LEVEL", DEFAULT_LEVEL_INDEX);

    TraceRuntime rt;
    CGame *game = CGame::getGame();

    CMapArch arch;
    if (!arch.read(LEVEL_FILE))
    {
        LOGE("trace: cannot open %s", LEVEL_FILE);
        return false;
    }

    if (scan)
    {
        // triage only: never writes a golden
        const size_t n = arch.size();
        for (size_t i = 0; i < n; ++i)
        {
            game->setMapArch(&arch);
            game->setLevel(static_cast<int>(i));
            if (!game->loadLevel(CGame::MODE_PLAY))
            {
                LOGI("trace scan L%zu: loadLevel failed", i);
                continue;
            }
            rt.m_ticks = 0;
            const RunResult r = runWorld(*game, rt);
            LOGI("trace scan L%zu: ticks=%zu actors=%zu distinct=%d "
                 "final=%s",
                 i, r.hashes.size(), game->getMonsters().size(), r.activity,
                 r.hashes.empty() ? "-" : toHex(r.hashes.back()).c_str());
        }
        game->setMapArch(nullptr);
        return true;
    }

    if (!loadForTrace(*game, arch, level))
    {
        LOGE("trace: loadLevel(%d) failed", level);
        return false;
    }
    const RunResult r = runWorld(*game, rt);
    game->setMapArch(nullptr);
    if (r.hashes.empty())
        return false; // reason already logged

    if (regen)
    {
        std::ofstream g(goldenPath(level));
        for (const uint64_t hv : r.hashes)
            g << toHex(hv) << "\n";
        std::filesystem::create_directories(TILES_DIR);
        std::ofstream t(tilesPath(level));
        t << r.tiles.str();
        LOGI("trace L%d: golden rewritten, %zu ticks (final %s)",
             level, r.hashes.size(), toHex(r.hashes.back()).c_str());
        return g.good() && t.good();
    }

    std::ifstream g(goldenPath(level));
    if (!g)
    {
        LOGE("trace: golden %s missing -- run once with TRACE_REGEN=1 and "
             "review before committing",
             goldenPath(level).c_str());
        return false;
    }

    bool ok = true;
    size_t tick = 0;
    std::string line;
    while (std::getline(g, line))
    {
        ++tick;
        if (tick > r.hashes.size())
        {
            LOGE("trace: golden has a tick %zu line but the run ended at %zu",
                 tick, r.hashes.size());
            ok = false;
            break;
        }
        if (line != toHex(r.hashes[tick - 1]))
        {
            LOGE("trace: BEHAVIOR DIVERGENCE at tick %zu: golden %s != %s",
                 tick, line.c_str(), toHex(r.hashes[tick - 1]).c_str());
            ok = false;
            break;
        }
    }
    if (ok && tick != r.hashes.size())
    {
        LOGE("trace: run lasted %zu ticks, golden lasted %zu",
             r.hashes.size(), tick);
        ok = false;
    }
    if (!ok)
    {
        // make the divergent run inspectable for triage
        std::filesystem::create_directories(TILES_DIR);
        std::ofstream t(tilesPath(level) + ".actual");
        t << r.tiles.str();
        LOGE("trace: run tile-trace written to %s.actual", tilesPath(level).c_str());
    }
    return ok;
}
