# Per-function gcov coverage (the gen_coverage JSON pattern)

How to get per-function line coverage out of gcc 16's gcov for
`docs/compliance/src-coverage.md`. Reference implementation:
`itools/gen_coverage.py` (Phase G of `docs/plans/archive/coverage-round2-test-plan.md`,
2026-12-15).

Traps hit while building it:

- **`gcov -f` text output is unusable for per-file reports.** On gcc 16 it
  prints every `Function '…'` summary *before* all `File '…'` sections, with
  no attribution — 792 function blocks for one TU, zero file linkage.
- **Use `gcov -j` (`--json-format`) instead.** It writes
  `<stem>.gcov.json.gz` into the cwd (not stdout, not `.json`). Each file
  entry carries `functions` (with ready-made `demangled_name`,
  `start_line`/`end_line`) and `lines`; **every executable line carries its
  `function_name`**, so per-function coverage is a group-by — no line-range
  math, no overlap bugs.
- **The JSON denominator matches gcov's text summary exactly** (verified:
  `src/runtime.cpp` → 29.00% of 1624 both ways), so file-level text parsing
  and function-level JSON parsing stay consistent in one report.
- **Filter noise by name *prefix*, not substring.** Demangled signatures
  legitimately contain `std::` (`CRuntime::fetchFile(std::__cxx11::…`,
  `CMap::readCommon<…lambda…>(std::function<…>)`) and those are real test
  targets; only names *starting* with `std::`/`__gnu_cxx`/`operator new…`
  (mangled: `_ZSt…`, `_ZNSt…`, `_ZN9__gnu_cxx…`, `_Znwm…`,
  `_GLOBAL__sub_I…`) are noise.
- **Vendored trees pollute path matching.** SDL3, zlib and SDL3_mixer all
  contain `/src/` path components — keep repo files with
  `Path(f).is_relative_to(ROOT / "src")`, never a `"/src/" in path` split.
- **Aggregate duplicates with the max-pct convention** (same function can
  appear via several TUs when it lives in a header): a function that is
  worst even at its best-covered occurrence is genuinely dead — that is the
  point of the report.
