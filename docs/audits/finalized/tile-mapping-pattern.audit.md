# Audit: tile mapping pattern vs other 2D games

Date: 2026-12-12. Analysis only — no code changed. Subject: the engine-level
map model — `CMap` (sparse `attrMap_t`, ordered `CLayer` stack), `CLayer`
(flat `vector<uint16_t>` global tile ids), `g_layerdata[3×256]` tile-def
table — compared with how other 2D games map tiles, semantics and state.
(For the JSON *file* schema see `tile-data-json.audit.md`; that was not this
question.)

## 1. The pattern here (faithful CS3-era plane-map design)

- **Plane stack, few and fixed.** Layer 0 is the authoritative "main" layer
  (wall/thing semantics); decor layers stack above. Each cell is one
  `uint16_t` tile id.
- **Global id = graphics page + semantics key.** `baseID = layer * 256`; the
  same index keys the tile-sheet cell AND the `g_layerdata` record
  (type/weight/granular/flags/`next`/`back`). One number means picture,
  behavior and chain edge simultaneously.
- **Sparse attr channel.** One map-wide `unordered_map<Pos, uint8_t>` holds
  attr bytes on a minority of cells (ATTR band 0xa0–0xa7 automator slots,
  monster/crusher stamps). Attrs are *consumed at boot* — stamps are
  promoted to actors/automators and the identity detaches from the tile.
- **Mutable map as game state.** Automators rewrite layer cells in place via
  `next`/`back` chains; the mutated map rides the savegame
  (`MapVersion`/`ENGINE_VERSION` ritual).
- **Interaction wiring lives on cells** (attr byte = link key), not on the
  tile def and not on separate trigger objects.

## 2. Other designs

| game / engine | mapping pattern | vs here |
|---|---|---|
| **original CS3 (.obl/.dat)** | 4 tile planes + attr per level, binary | This repo *is* this design; `MapVersion` and OBL readers are the compat story. Not "vs" — lineage |
| **NES Zelda 1/2** | nametable + 2-bit attribute table per 2×2 block; collision bits packed in per-metatile def table; doors/warps/NPCs come from room **script tables**, not cells | Same tile-def-carries-collision idea; but interaction is code-per-room, not a data attr brush. Ours data-drives what Zelda hardcodes |
| **SMB (NES)** | chunked column maps; collision flag byte per tile id in ROM table; special tiles (warps, item boxes) by hardcoded id switch | Same "id carries semantics" economy; special-tile behavior is an id switch — the ancestor of our flag bits, minus the table |
| **GBA Pokémon / FF-Tactics** | 2–4 BG layers + per-tile header flag bits (collision etc.); warps/signs/triggers in a per-map **event record array** with x,y | Event records are the same *shape* as our `attrMap_t` (sparse keyed cells) but full typed records; ours is one byte per cell with a band vocabulary. Ours is denser, theirs more self-describing |
| **roguelikes (Brogue, DC, Caves of Qud)** | single grid; every cell carries flag bits + feature + object list inline; no separate attr plane; state rewrites cells | They inline what we split across tile def + attr byte. Both rewrite the grid at runtime; only we version the mutated grid into a savegame |
| **Unity Tilemap / Godot TileMapLayer / GameMaker** | dynamic named layers; tile *types* carry "custom data" columns; collision/triggers as separate **entities or components** over a static map | The big industry move: semantics left the tile id. Layers are open-ended and rendering-only. We keep 1990s unity of id=semantics; cheaper at runtime, harder to extend per-instance |
| **Terraria-style** | multi-component cells (wall/tile/background) + autotiling from neighbors; behavior from type tables + rules | Behavior is computed from neighborhoods; our granular bitmask is the hand-authored point version of that |
| **Tiled (editor model)** | tile layer + object layer split; per-instance properties | We rejected per-instance props at tile level and put them in the attr byte instead (see JSON audit §2) |

## 3. What the pattern buys, what it costs

**Buys**
- One uint16 per cell per plane, one byte per interesting cell — the whole
  128×128×4 level fits in tens of KB; trivially serializable, which is why
  the savegame/OBL compat story works at all.
- Tile id unity means the editor paints *behavior* with the same brush as
  art; attr = a second brush. Automator/pad/flip-flop features needed zero
  new map structures.
- Mutating cells directly makes state visible in traces and diffs
  (tile-trace goldens).

**Costs**
- 8 automator slots/level: the attr byte's high band is a scarce vocabulary
  (documented ceiling).
- Attrs are one-shot at boot — no "step on it twice" cell semantics without
  promoting to an automator first (what the pad work did).
- Semantics are welded to the 3×256 id page; a 4th layer or shared tileset
  across layers would break `baseIdx` arithmetic, and `next`/`back` cannot
  cross layers.
- No per-instance tile properties beyond the attr byte (one byte is the
  whole instance channel).

## 4. Verdict

The design is a deliberate preservation of the Origin/CS3 plane-map
generation — id = graphics + semantics + chain edges, sparse attr stamps,
mutated grid as saved state. It is older than the entity/component mapping
that modern engines converged on, and strictly inferior as a *general*
2D framework — but as a runtime for *this* content it is the minimal
faithful model: anything the original data can express, it expresses in
~3 bytes/cell, and every feature so far (reverse automators, pads,
flip-flops) landed without touching the map data structure at all.
Keep; only the ATTR_AUTO slot ceiling (8/level) is worth watching if
content demands more simultaneous machines.

Status (closed 2026-12-23): verdict final — "Keep" (finalization approved
by the maintainer 2026-12-23). The ATTR_AUTO slot ceiling (8/level) stays
a standing watch item, not an open finding. Analysis-only doc, no code
changed. Moved to `finalized/`.
