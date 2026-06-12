# Plan: Scalable Terrain System (km²-scale with Runtime Deformation)

---

## Context

The current voxel terrain is a proof-of-concept — synchronous, static, no LOD, no streaming. Scaling to tens of square kilometers requires a full rearchitecture: async chunk streaming, multi-level LOD, runtime deformation, and a resource-node data model. This plan audits what exists, describes the target architecture, and defines implementation phases.

---

## Current-State Audit

| Dimension | Current | Target |
|-----------|---------|--------|
| Chunk size | 16³ voxels (fixed) | 32³ LOD-0 (configurable) |
| World size | max 100×100×16 chunks (1,600m²) | unlimited streaming chunks |
| LOD | none (all chunks same resolution) | 4 LOD levels (Transvoxel) |
| Streaming | none — all chunks loaded at startup | async CLIPBOX around player |
| Mesh extraction | Marching Cubes (no LOD seam handling) | Transvoxel (handles LOD seams) |
| Deformation | API exists (`set_density` + `rebuild_mesh`) but unused | Method B — volumetric voxel carve |
| Physics | 1 StaticBody3D per chunk | compound shape per chunk cluster |
| Resource nodes | material=4 noise-driven spray only | typed ResourceNode entities with own materials |
| Async | none (freezes main thread) | C++ thread pool for generation |
| DB | per-chunk upsert (synchronous) | async save queue; range-load query needed |

**Key existing strengths to keep:**
- `Chunk::set_density / set_material / rebuild_mesh` — deformation hooks ready (`src/Chunk.hpp:100-105`)
- Neighbor seamlessness via `get_density_extended()` (`src/Chunk.cpp:640-675`)
- Per-voxel material byte — material system already byte-keyed (extensible to 255 types)
- PostgreSQL schema has `lod` column already (`database/postgres/migrations/0001_initial_schema.sql`)
- `WorldMetadataNode` GDScript API for chunk I/O

---

## Architecture Overview

```
┌─────────────────────────────────────────┐
│               GDScript / Designer        │
│  TerrainManager node (streaming radius, │
│  LOD thresholds, resource density)      │
└──────────────┬──────────────────────────┘
               │ signals: chunk_loaded, chunk_unloaded
┌──────────────▼──────────────────────────┐
│    ChunkStreamingManager (C++)           │
│  - CLIPBOX around player position        │
│  - LOD assignment by distance            │
│  - Async thread pool (gen + load)        │
│  - Spatial hash: Vector3i → Chunk*       │
└──────────────┬──────────────────────────┘
               │
   ┌───────────┴───────────┐
   │                       │
┌──▼──────────┐   ┌────────▼───────┐
│  Chunk LOD0  │   │  Chunk LOD1-3  │
│  32³ voxels  │   │  downsampled   │
│  Transvoxel  │   │  Transvoxel    │
│  full phys.  │   │  box collider  │
└──────────────┘   └────────────────┘
```

---

## 1. LOD & Streaming System

### LOD Levels

| LOD | Voxel Size | Chunk Phys. Size | Load Radius | Max Chunks |
|-----|-----------|-----------------|-------------|------------|
| 0 | 1m | 32m | 0–64m | ~100 |
| 1 | 2m | 64m | 64–256m | ~400 |
| 2 | 4m | 128m | 256–512m | ~600 |
| 3 | 8m | 256m | 512–1,024m | ~800 |

Total active chunks at any moment: ~1,900 (manageable in RAM).

### CLIPBOX Streaming

Each frame, `ChunkStreamingManager` computes concentric shells around the player position:
1. Chunks entering LOD-0 radius → queue for full-res generation/load
2. Chunks transitioning LOD levels → queue for downsample rebuild
3. Chunks exiting max radius → serialize to DB (async), free node

### Transvoxel (replaces Marching Cubes)

Transvoxel is Marching Cubes + "transition cells" — special cell configs for LOD-boundary edges that eliminate cracks. Replace `Chunk::build_mesh_from_voxels()` with Transvoxel extractor. The existing lookup-table + interpolation structure stays; add 73 transition cell configs at LOD boundaries.

Reference implementation: Zylann's godot_voxel (`src/util/math/transvoxel.cpp`) — Apache licensed, directly portable to C++.

### Spatial Hash

Replace the current linear `get_chunk_at()` search (`src/Terrain.cpp:88-99`) with:
```cpp
std::unordered_map<Vector3i, Chunk*, Vector3iHash> chunk_map;
```
Chunk lookup becomes O(1). Link neighbors via direct hash lookup.

---

## 2. Single Mesh Strategy

"Single mesh" means minimizing draw calls, not literally one mesh. Approach:

- **LOD 2 & 3 (distant)**: merge all chunks at that LOD into a single `ArrayMesh` per LOD band using `SurfaceTool::append_from()`. Rebuild only when a chunk transitions in/out.
- **LOD 0 & 1 (near player)**: keep per-chunk meshes for targeted deformation rebuilds.
- **Material surfaces**: one `Surface` per material type per chunk (supports multiple materials without duplicate mesh).

Result: ~4–6 draw calls for all distant terrain; per-chunk calls only in the ~100 nearby LOD-0 chunks.

---

## 3. Near-Player High-Detail Zone (NOT CSG)

> **Important finding:** Godot 4's CSG system performs boolean operations on the CPU and is documented as an editor-only prototyping tool — unsuitable for runtime terrain deformation. Attempting it will cause severe frame drops.

**Alternative** (achieves the same goal):
- The LOD-0 ring (0–64m from player) uses 32³ voxel chunks at full 1m resolution.
- Deformation operates directly on the voxel density array via Method B below.
- Only the affected chunk(s) rebuild their Transvoxel mesh — typically <5ms for a 32³ chunk.
- Physics collision is updated per-chunk after rebuild (ConcavePolygonShape3D already in place).

This gives arbitrary shape removal/addition with no CSG overhead.

---

## 4. Terrain Deformation

### Method B — Volumetric Removal / Addition

Applies to: **underground digging, cave carving, any 3D deformation**. Operates directly on voxel density.

**Dig:**
```gdscript
# GDScript (designer can call this from any node)
chunk.set_density(local_x, local_y, local_z, 0)   # set to air
chunk.rebuild_mesh()
```

**Apply soil:**
```gdscript
chunk.set_density(local_x, local_y, local_z, 255)  # set to solid
chunk.set_material(local_x, local_y, local_z, 1)   # surface material
chunk.rebuild_mesh()
```

**Batch deformation** (for sphere dig, e.g. radius 2):
1. Identify all voxels within sphere.
2. Batch `set_density` calls (no per-voxel rebuild).
3. Collect set of unique affected chunks.
4. Call `rebuild_mesh()` once per chunk.

**C++ helper to expose to GDScript:**
```cpp
// New method on Terrain node
void Terrain::modify_sphere(Vector3 world_pos, float radius, uint8_t density, uint8_t material);
```

### Player determines where to dig/apply soil

**Detection:**
1. Player casts a `PhysicsRayQueryParameters3D` from camera forward (max 3–5m).
2. Hit point → world position → convert to `(chunk_x, chunk_z, local_x, local_y, local_z)` via:
   ```
   cx = floor(hit.x / chunk_size), local_x = hit.x % chunk_size
   ```
3. Query `chunk->is_solid(local_x, local_y, local_z)` to confirm target is valid.

**UI affordance:**
- Draw a `MeshInstance3D` wireframe cube at the targeted voxel (1m cube overlay).
- Only allow digging if target voxel is solid; only allow soil-add if target is air and adjacent to solid.

**Exposed GDScript method (new):**
```gdscript
# Returns Dictionary: { "chunk": Chunk, "local_pos": Vector3i, "world_pos": Vector3 }
TerrainManager.raycast_voxel(from: Vector3, dir: Vector3, max_dist: float) -> Dictionary
```

---

## 5. Resource Nodes & Veins

### Data Model

A `ResourceNode` is a distinct entity (not just a material value) stored separately from voxel data.

**New DB migration (`0002_resource_nodes.sql`):**
```sql
CREATE TABLE resource_nodes (
    id UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    world_id UUID REFERENCES worlds(id),
    node_type TEXT NOT NULL,          -- "iron", "coal", "gold", etc.
    cx INT, cy INT, cz INT,            -- chunk it belongs to
    local_x INT, local_y INT, local_z INT,  -- voxel origin within chunk
    size_units INT NOT NULL,           -- 1–10 voxels radius
    shape TEXT NOT NULL,               -- "sphere", "vein", "blob"
    amount_remaining FLOAT NOT NULL,   -- harvestable quantity
    created_at TIMESTAMPTZ DEFAULT now()
);
```

### Generation Algorithm

During `Terrain::create_chunk()`, after density/material assignment:

1. **Guarantee at least 1 node per chunk** — pick a random underground position.
2. **Additional nodes** — noise-driven: `ore_cluster_noise(cx, cz, seed) > 0.4` → 2–4 nodes; else → 1.
3. **Type selection** — depth-based probability table:
   - Y > 40: iron, copper, clay
   - Y 20–40: coal, tin
   - Y < 20: gold, silver, gemstone
4. **Size** — `1 + floor(hash(node_id) % 10)` → 1–10 voxel radius.
5. **Shape** — sphere (small), elongated ellipsoid (vein), blob (fbm-perturbed sphere).
6. **Paint voxels** — for each voxel within node shape AND density > 127: set `material = resource_type_id`. Keep density unchanged.
7. **Surface extension** — if node origin + size > terrain_height: continue painting upward into air voxels, set density=255 AND material=resource_type_id (ore juts out of ground).
8. **Save node record** to DB via new `upsert_resource_node()` call.

### Material IDs

Extend the current 5 material slots:

| ID | Name | Color |
|----|------|-------|
| 0 | air | — |
| 1 | surface / soil | (0.6, 0.4, 0.2) |
| 2 | stone | (0.5, 0.5, 0.5) |
| 3 | deep stone | (0.3, 0.3, 0.4) |
| 4 | coal | (0.1, 0.1, 0.1) |
| 5 | iron | (0.6, 0.5, 0.4) |
| 6 | copper | (0.8, 0.4, 0.2) |
| 7 | tin | (0.7, 0.7, 0.8) |
| 8 | gold | (1.0, 0.85, 0.0) |
| 9 | silver | (0.9, 0.9, 0.95) |
| 10 | gemstone | (0.2, 0.8, 0.4) |
| 11 | clay | (0.8, 0.6, 0.5) |

Each material ID maps to a `StandardMaterial3D` registered in a `MaterialRegistry` singleton (C++ array, indexed by ID). Vertex color per voxel already works — just extend the color table.

### Node Mesh (surface-protruding ore)

When a resource node breaks the surface:
- The chunk mesh already includes those voxels (density=255 → marching cubes renders them).
- No separate mesh needed — the material color distinguishes them visually.
- Optionally: emit a `MeshInstance3D` beacon (small glowing particle) above protruding nodes for discoverability — a GDScript-side effect, not C++.

---

## 6. Designer Workflow (Godot Editor)

### Scene Setup (minimal)

```
World (Node3D)
└── TerrainManager (C++ Node)      ← new top-level node
    ├── stream_radius = 512        ← inspector property
    ├── lod_distances = [64, 256, 512, 1024]
    ├── chunk_size = 32
    ├── seed = 1234
    ├── island_radius = 5000       ← for 10 km island
    ├── world_id = "uuid-..."
    └── WorldMetadataNode          ← existing, unchanged
```

The designer sets `stream_radius`, `lod_distances`, and terrain shape properties in the Inspector. No manual chunk creation needed.

### Resource Density Tuning (Inspector)

`TerrainManager` exposes a `ResourceConfig` resource (exported):
```gdscript
@export var resource_config: ResourceConfig
# ResourceConfig fields:
#   min_nodes_per_chunk: int = 1
#   max_nodes_per_chunk: int = 4
#   cluster_noise_threshold: float = 0.4
#   depth_type_table: Dictionary   # depth_range → [type_ids]
```

Designer edits this Resource in the Inspector to tune ore density and distribution without touching code.

### Runtime Deformation Tool

A `TerrainDeformTool.gd` (GDScript, attached to the player or a tool node):
- Calls `TerrainManager.raycast_voxel(...)` on input
- Shows 1m wireframe cube overlay at target voxel
- On "dig" input: calls `TerrainManager.modify_sphere(world_pos, radius, 0, 0)` — sets voxels to air
- On "soil" input: calls `TerrainManager.modify_sphere(world_pos, radius, 255, 1)` — adds solid soil

---

## 7. Files to Create / Modify

### New C++ files

| File | Purpose |
|------|---------|
| `src/ChunkStreamingManager.hpp/.cpp` | CLIPBOX streaming, LOD assignment, spatial hash, thread pool |
| `src/transvoxel/Transvoxel.hpp/.cpp` | Transvoxel mesh extractor (replaces Marching Cubes in Chunk.cpp) |
| `src/world/resources/ResourceNodeService.hpp/.cpp` | Resource node generation, DB I/O |
| `src/world/resources/MaterialRegistry.hpp` | Material ID → color/material lookup |

### Modified C++ files

| File | Change |
|------|--------|
| `src/Terrain.hpp/.cpp` | Replace with `TerrainManager` (streaming entry point); remove static chunk grid |
| `src/Chunk.hpp/.cpp` | Add `modify_sphere()`, switch mesh gen to Transvoxel |
| `src/world/meta/WorldMetadataService.hpp` | Add `get_chunks_in_range(cx_min, cx_max, ...)` batch load; add resource node CRUD |
| `src/register_types.cpp` | Register `TerrainManager`, `ResourceNodeService` |

### New DB migration

| File | Purpose |
|------|---------|
| `database/postgres/migrations/0002_resource_nodes.sql` | `resource_nodes` table + index on (world_id, cx, cy, cz) |

### New GDScript files

| File | Purpose |
|------|---------|
| `test_project/terrain_deform_tool.gd` | Player-facing dig/soil tool with raycast + overlay |
| `test_project/resource_config.gd` | `ResourceConfig` resource class |

---

## 8. Implementation Phases

### Phase 1 — Spatial Hash + Async Foundation (prerequisite)
- Replace `get_chunk_at()` with `std::unordered_map<Vector3i, Chunk*>`
- Add C++ thread pool (`std::thread` × CPU-count) for chunk generation
- Make `generate_chunks()` async; add `chunk_ready` signal

### Phase 2 — Transvoxel Mesh Extraction
- Port Transvoxel extractor; replace `build_mesh_from_voxels()` in Chunk.cpp
- Validate seamless boundaries at LOD transitions

### Phase 3 — CLIPBOX Streaming
- Implement `ChunkStreamingManager` with 4 LOD shells
- Load/unload chunks as player moves; DB save on unload

### Phase 4 — Method B Deformation (voxel carve)
- Expose `modify_sphere()` on `TerrainManager`
- Implement `terrain_deform_tool.gd` with raycast + dig/soil

### Phase 5 — Resource Nodes
- Add `MaterialRegistry`, extend material color table
- Implement `ResourceNodeService` generation algorithm
- Add DB migration `0002_resource_nodes.sql`
- Surface-protrusion logic in chunk generation

### Phase 6 — Mesh Merging (single mesh optimization)
- Merge LOD 2+3 chunks into single `ArrayMesh` per band
- Benchmark draw call reduction

---

## Verification

1. **Scale test**: Set `island_radius=5000`, `stream_radius=512`, fly player across map — confirm chunks load/unload without frame drops.
2. **LOD seams**: Move between LOD zones — confirm no visible cracks in mesh.
3. **Deformation**: Dig a sphere; confirm chunk rebuilds, mesh updates, physics correct. Add soil; confirm voxels appear and player can stand on them.
4. **Resource nodes**: Generate world; confirm each chunk has ≥1 node; confirm ore materials visible; confirm surface-protrusion works at high-Y nodes.
5. **DB persistence**: Move away from a dug chunk (unload), move back (reload) — confirm deformation persists.
