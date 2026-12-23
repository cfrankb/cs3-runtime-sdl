# Audit: src/shared/ss_limits.h
Date: 2026-11-17

## Summary
The header is a 4-macro cap registry (L20–L23) and is itself clean: every macro is a plain positive integer literal with zero references to parameters, so there is no parenthesization, double-evaluation, or overflow hazard, and no macro duplicates a standard-library limit. Every symbol is live. The one substantive issue is what the header does *not* contain: a second, competing dimension cap (4096) exists as an undocumented magic number in callers, contradicting MAX_IMAGE_SIZE=512 and causing the round-trip loss already reported in docs/audits/FrameSet.cpp.audit.md. Counts: 0 Critical, 0 High, 1 Medium, 1 Low.

Status (closed 2026-12-23): zero open findings — the Medium was stamped
2026-11-19 (4096 ctor cap named `CFrame::MAX_FRAME_DIM`, `5ca9422`); the Low
stale `// 256` comment was verified against git history and deleted the same
day (build + ctest 151/151 green; the compliance line flipped to verified and
re-hashed). Moved to `finalized/` per triage §7 step 7.

## Findings

### Medium
- L21: [shrink] **STAMPED FIXED 2026-11-19 (verified: no 4096 dimension literal remains in `src/`; `git log -S MAX_FRAME_DIM` → BUG-H5 commit `5ca9422`).** The ctor cap is now the named `CFrame::MAX_FRAME_DIM` (Frame.h:41) referenced by Frame.cpp:41/:915 and PngMagic.cpp:378, with the Frame.h:39-40 comment stating its relation to `MAX_IMAGE_SIZE`; the former FrameSet.cpp:128 literal now gates on `MAX_IMAGE_SIZE` itself (BUG-H5 writer-cap fix, closing the L128-vs-L326 round-trip bug). Deliberate deviation from the suggested fix: the constant lives in `CFrame` (its consumers are the class's own ctor/PNG gates, and `t_pngmagic` references it as `CFrame::MAX_FRAME_DIM`) instead of being moved into this FROZEN-adjacent registry — moving a public `CFrame` member needs the external-consumer check first. Original finding: the header is the repo's cap registry for image data yet only defines the read-side cap (512); the write/ctor-side cap 4096 lived as duplicated magic numbers at Frame.cpp:43 and FrameSet.cpp:128, and the two disagree — that mismatch is the root of the writeSolid-accepts-4096/readSolid-rejects->512 round-trip bug (already filed in docs/audits/FrameSet.cpp.audit.md, L128-vs-L326, not duplicated here). Fix: define both caps in ss_limits.h (e.g. keep MAX_IMAGE_SIZE as the file-format cap, add a named ctor/write cap) and make Frame.cpp:43 and FrameSet.cpp:128 reference the macro instead of the literal 4096.

### Low
- L21: [stale] **CLOSED 2026-12-23 — deleted.** Meaning verified from history:
  `4f8a76a` ("added experiental SpriteSheet code") raised `MAX_IMAGE_SIZE`
  from 256 to 512 and left the old value as the trailing comment — it is a
  historical value, not a suggested tighter cap. Re-verified at close: no
  src/, tests/, or tools/sheet reference treats 256 as an image cap (the only
  256s left are `animator.h MAX_TILES` and `layer.h MAX_SIZE`, unrelated
  domains). Comment deleted; build + `ctest` 151/151 green;
  `docs/compliance/src-checklist.md` line flipped to verified and re-hashed
  (`003e636bb933f61f`, superseding the e62b7991… note below).

## Notes
- Per-symbol reference counts (whole-repo grep of src/, tests/, examples/; definitions excluded):
  - MAX_IMAGES (L20): 6 refs, all FrameSet.cpp (L111, 287, 454, 919, 1017, 1191). Consistent everywhere; L919 also gates the MCX header count against the same cap.
  - MAX_IMAGE_SIZE (L21): 5 refs — Frame.cpp L94 (write), L156 (read); FrameSet.cpp L326 (readSolid), L1037, L1199. Read/write pairs that use it are symmetric at 512.
  - TAG_KEY_MAX (L22): 5 refs — FrameSet.cpp L203, 214, 219, 222 (write), L402 (read). Write filter and read validation are symmetric.
  - TAG_VAL_MAX (L23): 5 refs — same sites as TAG_KEY_MAX. Tags are std::string (no fixed buffers allocated against these caps); cross-file fact: TAG_VAL_MAX=1024 < 65535 is what keeps FrameSet tags below the 16-bit escape branch in CFileWrap's disk string reader (docs/audits/finalized/FileWrap.cpp.audit.md; the branch was dead when filed, fixed 2026-11-17 by BUG-C10).
- Zero refs in tests/ and examples/; the caps are exercised only via Frame/FrameSet behavior, not named directly by any test.
- No duplicate definitions: MAX_IMAGES/MAX_IMAGE_SIZE/TAG_KEY_MAX/TAG_VAL_MAX are defined only here (the sole other MAX_IMAGES hit is SDL3's unrelated `AMEDIA_IMGREADER_MAX_IMAGES_ACQUIRED` enum in external/, not a collision). No macro collides with system headers or std::numeric_limits equivalents; nothing here re-implements a stdlib limit.
- Macro hygiene: no function-like macros, so the parenthesization/double-evaluation audit dimensions are vacuously clean. All values fit comfortably in `int`; comparisons against `size_t` at FrameSet.cpp L203/214/219/402 convert the positive int to `size_t` — no sign-compare hazard.
- Header reachability: included by Frame.cpp:35 and FrameSet.h:27 (the only two consumers); bin/utils/sync.sh:56 copies it verbatim to the editor project, so any cap change must be synced there.
- docs/compliance/src-checklist.md:134 tracks this file under hash e62b799121380518 — per AGENTS.md, do not bump the hash without rebuild + retest.
