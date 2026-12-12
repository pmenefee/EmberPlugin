# Ember Plugin — Architecture

A GDExtension in C++ that provides procedurally generated, streaming, voxel-based terrain to Godot 4.x projects. Terrain is generated via 3D Perlin noise, meshed via the Transvoxel algorithm, and optionally persisted to PostgreSQL.

See also: [Home](README.md) · [Terrain Generation](terrain-generation.md) · [LOD & Streaming](lod-and-streaming.md) · [Collision](collision.md) · [Persistence](persistence.md) · [API Reference](api-reference.md) · [Build & Tooling](build-and-tooling.md)

---

## High-Level Overview

```mermaid
graph TD
    subgraph GDScript
        MainGD[main.gd]
        PlayerGD[player.gd]
        DeformGD[terrain_deform_tool.gd]
    end

    subgraph GDExtension Nodes
        Terrain[Terrain : Node3D]
        Chunk[Chunk : Node3D]
        WMN[WorldMetadataNode : Node]
        WGN[WorldGeneratorNode : Node]
    end

    subgraph C++ Services
        WMS[WorldMetadataService]
        WGS[WorldGeneratorService]
        TV[Transvoxel]
        MR[MaterialRegistry]
    end

    subgraph External
        PG[(PostgreSQL)]
    end

    MainGD --> Terrain
    MainGD --> WMN
    PlayerGD --> Terrain
    DeformGD --> Terrain

    Terrain --> Chunk
    Terrain --> WMN

    WMN --> WMS
    WGN --> WGS
    WMS -->|optional| PG

    Chunk --> TV
    TV --> MR
```

---

## Class Responsibilities

### `Terrain` (Node3D) — [src/Terrain.hpp](../src/Terrain.hpp)

Top-level manager. Owns all chunks and orchestrates generation, streaming, and LOD.

- Stores chunks in an `unordered_map<uint64_t, Chunk*>` for O(1) lookup.
- Packs `(cx, cy, cz, lod)` into a 64-bit key: bits 0–15 = cx, 16–31 = cy, 32–47 = cz, 48+ = lod (cx/cy/cz signed 16-bit).
- Runs a producer-consumer thread pool for async noise computation.
- Main thread's `_process()` finalizes chunks and links neighbors.
- Optionally reads/writes chunk data through a `WorldMetadataNode` (PostgreSQL backend).

**Two generation modes:**

| Mode | Trigger | Behavior |
|---|---|---|
| Fixed-grid | `streaming_mode = false` | Generates `width × height × depth` chunks once at startup |
| Streaming | `streaming_mode = true` | Dynamically loads/unloads chunks around the player in CLIPBOX LOD rings |

Details: [Terrain Generation](terrain-generation.md), [LOD & Streaming](lod-and-streaming.md).

### `Chunk` (Node3D) — [src/Chunk.hpp](../src/Chunk.hpp)

One 16×16×16 (configurable) voxel cube. Owns its own mesh and collision.

- `density_data: PackedByteArray` — 0 = air, 255 = solid, flat-indexed `x + y*sx + z*sx*sy`.
- `material_data: PackedByteArray` — material ID per voxel, same indexing.
- Holds 6 neighbor pointers (`neighbors[±X, ±Y, ±Z]`) for seamless cross-chunk meshing.
- Procedural generation: 3D Perlin noise + fBm + radial island falloff.
- Calls `Transvoxel::extract_regular_cells()` with density/material callbacks.
- Maintains a `StaticBody3D → ConcavePolygonShape3D` collision hierarchy.
- Does **not** implement voxel editing itself beyond `set_density`/`set_material` — sphere deformation logic (radius, falloff, dirty tracking, cross-chunk rebuilds) lives in `Terrain::modify_sphere`.

### `Transvoxel` — [src/transvoxel/Transvoxel.hpp](../src/transvoxel/Transvoxel.hpp)

Stateless implementation of the Transvoxel algorithm, exposed as a single callback-based function: `extract_regular_cells(size_x, size_y, size_z, iso_value, density_fn, material_color_fn) -> TransvoxelMeshData`.

- Uses a 256-entry edge table and 256×16 triangle table.
- Produces flat-shaded, non-indexed triangle lists.
- Out-of-bounds queries: single-axis → delegate to neighbor chunk; multi-axis → clamp to interior (prevents phantom geometry at edges/corners).
- **Current limitation**: this is regular-cell (uniform-resolution) Marching Cubes only. True Transvoxel transition cells — the seam-stitching geometry needed when two adjacent chunks are at different LOD levels — are not yet implemented. Today, LOD seams are handled by cross-LOD density sampling (`Terrain::sample_density_world`) rather than transition meshes.

### `MaterialRegistry` — [src/world/resources/MaterialRegistry.hpp](../src/world/resources/MaterialRegistry.hpp)

Header-only. Maps 12 material IDs to RGB colors baked into mesh vertex colors.

| ID | Name |
|----|------|
| 0 | Air |
| 1 | Soil |
| 2 | Stone |
| 3 | DeepStone |
| 4 | Coal |
| 5 | Iron |
| 6 | Copper |
| 7 | Tin |
| 8 | Gold |
| 9 | Silver |
| 10 | Gemstone |
| 11 | Clay |

### `WorldGeneratorNode` / `WorldGeneratorService`

Phase 2 stub. Exposes `ping_generator()` and `generate_chunk_preview(world_id, cx, cy, cz, lod)` to GDScript using a deterministic hash-based algorithm. Intended to be replaced with full procedural logic without changing the GDScript API.

### `WorldMetadataNode` / `WorldMetadataService`

PostgreSQL-backed persistence layer with in-memory fallback. Exposes GDScript methods for player profiles, worlds, chunk save/load, and migration management. Details: [Persistence](persistence.md).

---

## Scene Tree Layout

```mermaid
graph TD
    Terrain[Terrain : Node3D]
    CC[ChunkContainer : Node3D]
    C0[Chunk_0_0_0_0 : Node3D]
    MI0[MeshInstance3D]
    CB0[StaticBody3D]
    CS0[CollisionShape3D]
    Cn[Chunk_N : Node3D ...]
    ML2[MergedLOD2 : MeshInstance3D]
    ML3[MergedLOD3 : MeshInstance3D]

    Terrain --> CC
    Terrain --> ML2
    Terrain --> ML3
    CC --> C0
    CC --> Cn
    C0 --> MI0
    C0 --> CB0
    CB0 --> CS0
```

LOD 0 and 1 chunks render their own mesh instances. LOD 2+ chunks are hidden individually; `MergedLODn` combines their geometry into a single draw call.

---

## Threading Model

```
Main thread:   push (cx, cy, cz, lod) → task_queue
Worker thread: pop task → compute_noise_data() → push → pending_results
Main thread (_process): pop pending_results → create Node → link_new_chunk()
```

- `Terrain` owns `worker_threads`, a `task_queue` guarded by `task_mutex`/`task_cv`, and a `pending_results` queue guarded by `results_mutex`.
- Worker threads run pure C++ (`compute_noise_data`) — no Godot API calls, since those are main-thread-only.
- `_process()` drains `pending_results` each frame and calls `finalize_chunk()`, which creates the `Chunk` node and calls `link_new_chunk()`.
- **Godot rule**: node creation and scene-tree linking must happen on the main thread.
- Thread-local Perlin permutation table — no mutex needed for noise generation; each worker reseeds only when `seed` changes.

---

## Architectural Decisions

**Neighbor pointer linking** — Each chunk holds 6 raw pointers to face-adjacent chunks. This avoids hash lookups during the inner loop of mesh generation. The invariant (all links are bidirectional) is maintained by `link_new_chunk()` and `unload_chunk_by_key()`.

**Edge-neighbor rebuild pass** — When a new chunk arrives, its 6 face neighbors are rebuilt directly, but gradient normals at chunk corners sample density through a *chain* of two face hops (e.g. chunk A's corner gradient reads through face-neighbor B into B's face-neighbor C). `link_new_chunk()` therefore also rebuilds the 12 edge-adjacent (2-hop diagonal) chunks so their gradients aren't left stale. See [Terrain Generation § Chunk Edge Fix](terrain-generation.md#chunk-edge-fix).

**Deformation rebuild scope** — `modify_sphere()` rebuilds only the modified chunks and their face-neighbors (whose boundary cells sample across the edit via `get_density_extended`), not the entire terrain. LOD 2+ merged meshes are marked dirty and rebuilt on next frame.

**Multi-axis clamp** — `get_density_extended()` delegates single-axis out-of-bounds to the neighboring chunk. Multi-axis out-of-bounds (edges/corners of a chunk) are clamped to the nearest interior voxel. Delegating multi-axis would still be out-of-bounds on the neighbor, producing phantom surfaces.

**WorldGeneratorService is a stub** — Phase 2 intent. The GDScript API is finalized; the implementation will grow without breaking callers.

**PostgreSQL is optional** — `WorldMetadataService` falls back to an in-memory store (`player_profiles`/`worlds`/`chunks` arrays) when compiled without libpq (`EMBER_HAS_LIBPQ`). The game runs fully offline; persistence is additive.
