#!/usr/bin/env python3
"""Generate docs/compliance/src-coverage.md: gcov line coverage per src/*.cpp.

Runs the full pipeline:
  1. configure an instrumented out-of-source build (build-cov/, disposable)
  2. build it and run ctest (aborts on failure: never record a red run)
  3. gcov every .gcda: text summaries feed the per-file table; a second
     `gcov -j` pass reads the JSON intermediates (every executable line
     carries its function_name) for a "worst uncovered functions" section
     (std/runtime noise filtered, names demangled)
Files not linked into a test binary are listed as "not linked". Line counts
are gcov executable lines, not physical lines; branch coverage is not measured.
"""
import gzip
import json
import re
import shutil
import subprocess
import sys
from datetime import date
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
COV = ROOT / "build-cov"
OUT = ROOT / "docs" / "compliance" / "src-coverage.md"


def run(cmd, **kw):
    return subprocess.run(cmd, **kw).returncode


def main():
    if not (COV / "CMakeCache.txt").exists():
        rc = run(["cmake", "-B", "build-cov", "-DCMAKE_BUILD_TYPE=Debug",
                  "-DCMAKE_CXX_FLAGS=--coverage -O0",
                  "-DCMAKE_EXE_LINKER_FLAGS=--coverage"], cwd=ROOT)
        if rc:
            print("ERROR: coverage configure failed", file=sys.stderr)
            return 1
    if run(["cmake", "--build", "build-cov", "-j8"], cwd=ROOT):
        print("ERROR: coverage build failed", file=sys.stderr)
        return 1
    for gcda in COV.rglob("*.gcda"):
        gcda.unlink()
    if run(["ctest", "--test-dir", "build-cov"], cwd=ROOT):
        print("ERROR: tests failed; not recording coverage", file=sys.stderr)
        return 1

    # C++ runtime/std noise: never a test target (plan Phase G wording:
    # "_ZSt/std::/operator new noise"). Match on name PREFIXES, not
    # substrings: "CRuntime::loadMap(std::string const&)" legitimately
    # contains "std::" in its demangled signature.
    noise_raw = ("_ZSt", "_ZNSt", "_ZNKSt", "_ZN9__gnu_cxx", "_GLOBAL__sub_I",
                 "_Znwm", "_Znam", "_ZdlPv", "_ZdaPv")
    noise_dem = ("std::", "__gnu_cxx", "__gnu_debug", "operator new",
                 "operator delete")

    cov = {}  # src-relative path -> (pct, executable lines)
    for gcda in COV.rglob("*.gcda"):
        out = subprocess.run(["gcov", "-n", gcda.name.replace(".gcda", ".gcno")],
                             cwd=gcda.parent, capture_output=True, text=True).stdout
        cur = None
        for line in out.splitlines():
            m = re.match(r"File '(.+)'", line.strip())
            if m:
                cur = m.group(1)
                continue
            m = re.match(r"Lines executed:([0-9.]+)% of (\d+)", line.strip())
            if m and cur and cur.endswith(".cpp"):
                p = cur.split("/src/")[-1] if "/src/" in cur else None
                if p:
                    key = "src/" + p
                    pct, n = float(m.group(1)), int(m.group(2))
                    if key not in cov or pct > cov[key][0]:
                        cov[key] = (pct, n)

    # Per-function line coverage from the gcov JSON intermediates. gcc 16's
    # `gcov -f` text output lists all function summaries without file
    # attribution, so use `gcov -j` (.gcov.json.gz): every executable line
    # carries its function_name and file entries carry demangled names.
    # Verified: the JSON line denominator matches gcov's own "Lines
    # executed ... of N" per file exactly.
    srcroot = ROOT / "src"
    funcs = {}  # (src-relative path, mangled name) -> (exec, covered, demangled)
    for gcda in COV.rglob("*.gcda"):
        stem = gcda.name[:-len(".gcda")]
        subprocess.run(["gcov", "-j", stem + ".gcno"], cwd=gcda.parent,
                       capture_output=True)
        jf = gcda.parent / (stem + ".gcov.json.gz")
        if not jf.exists():
            continue
        with gzip.open(jf) as fh:
            data = json.load(fh)
        for fe in data.get("files", []):
            path = Path(fe.get("file", ""))
            if not path.is_relative_to(srcroot):
                continue  # also drops vendored SDL3/zlib/mixer "/src/" trees
            rel = str(path.relative_to(ROOT))
            dem = {f["name"]: f.get("demangled_name", f["name"])
                   for f in fe.get("functions", [])}
            per = {}  # mangled name -> [exec, covered]
            for line in fe.get("lines", []):
                fn = line.get("function_name")
                if not fn:
                    continue
                e = per.setdefault(fn, [0, 0])
                e[0] += 1
                if line.get("count", 0) > 0:
                    e[1] += 1
            for fn, (n, c) in per.items():
                if n <= 0:
                    continue
                key = (rel, fn)
                old = funcs.get(key)
                if old is None or c / n > old[1] / old[0]:
                    funcs[key] = (n, c, dem.get(fn, fn))

    allcpp = sorted(str(p.relative_to(ROOT)) for p in ROOT.glob("src/**/*.cpp"))
    rows = [(f, *cov.get(f, (None, 0))) for f in allcpp]
    hit = sum(p / 100 * n for _, p, n in rows if p is not None)
    lines = sum(n for _, _, n in rows)
    total = 100 * hit / lines if lines else 0

    text = [
        "# Source line coverage (gcov)",
        "",
        f"Generated by `itools/gen_coverage.py` on {date.today().isoformat()}. "
        "Do not edit by hand. Instrumented build in `build-cov/` (disposable, "
        "never committed).",
        "",
        f"**Total: {total:.1f}% of {lines} executable lines** "
        "(files linked into a test binary only).",
        "",
        "| File | Executable lines | Line coverage |",
        "|---|---|---|",
    ]
    for f, pct, n in sorted(rows, key=lambda r: -1 if r[1] is None else -r[1]):
        cov_cell = f"{pct:.1f}%" if pct is not None else "not linked"
        lines_cell = n if pct is not None else ""
        text.append(f"| `{f}` | {lines_cell} | {cov_cell} |")
    text.append("")

    # Worst uncovered functions: the per-file percentages alone are how the
    # "UI is SDL-bound" mislabelling survived a whole round (plan Phase G).
    rows_f = []
    for (f, raw), (n, c, dem) in funcs.items():
        if raw.startswith(noise_raw) or dem.startswith(noise_dem):
            continue
        rows_f.append((f, dem, n, 100.0 * c / n, n - c))
    rows_f.sort(key=lambda r: (-r[4], r[0], r[1]))
    top = rows_f[:40]
    if top:
        text.append("## Worst uncovered functions (noise filtered)")
        text.append("")
        text.append(f"Top {len(top)} by uncovered executable lines "
                    "(gcov JSON per-function lines, demangled; std/runtime "
                    "noise filtered). Next-round target list.")
        text.append("")
        text.append("| File | Function | Executable lines | Line coverage | Uncovered |")
        text.append("|---|---|---|---|---|")
        for f, dem, n, pct, unc in top:
            text.append(f"| `{f}` | `{dem}` | {n} | {pct:.1f}% | {unc} |")
        text.append("")
    OUT.write_text("\n".join(text))
    print(f"wrote {OUT.relative_to(ROOT)}: {total:.1f}% of {lines} lines "
          f"({len(allcpp)} cpp files)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
