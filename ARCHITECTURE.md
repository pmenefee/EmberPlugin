# Ember Plugin — Architecture

A GDExtension in C++ that provides procedurally generated, streaming, voxel-based terrain to Godot 4.x projects. Terrain is generated via 3D Perlin noise, meshed with Marching Cubes (Transvoxel variant), and optionally persisted to PostgreSQL.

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

### `Terrain` (Node3D)

Top-level manager. Owns all chunks and orchestrates generation, streaming, and LOD.

- Stores chunks in an `unordered_map<uint64_t, Chunk*>` for O(1) lookup.
- Packs `(cx, cy, cz, lod)` into a 64-bit key (16 bits per axis, 8 bits for lod).
- Runs a producer-consumer thread pool (capped at 8 workers) for async noise computation.
- Main thread's `_process()` finalizes chunks and links neighbors.
- Optionally reads/writes chunk data from `WorldMetadataNode` (PostgreSQL backend).

**Two generation modes:**

| Mode | Trigger | Behavior |
|---|---|---|
| Fixed-grid | `streaming_mode = false` | Generates `width × height × depth` chunks once at startup |
| Streaming | `streaming_mode = true` | Dynamically loads/unloads chunks around the player in CLIPBOX LOD rings |

### `Chunk` (Node3D)

One 16×16×16 (configurable) voxel cube. Owns its own mesh and collision.

- `density_data: PackedByteArray` — 0 = air, 255 = solid.
- `material_data: PackedByteArray` — material ID per voxel.
- Holds 6 neighbor pointers (`neighbors[±X, ±Y, ±Z]`) for seamless cross-chunk meshing.
- Procedural generation: 3D Perlin noise + fBm + radial island falloff.
- Calls `Transvoxel::extract_regular_cells()` with density/material callbacks.
- Maintains a `StaticBody3D → ConcavePolygonShape3D` collision hierarchy.

### `Transvoxel`

Stateless Marching Cubes implementation.

- Takes two callbacks: `density_fn(x,y,z) → float` and `material_color_fn(x,y,z) → Color`.
- Uses 256-entry edge table and 256×16 triangle table.
- Produces flat-shaded, non-indexed triangle lists.
- Out-of-bounds queries: single-axis → delegate to neighbor chunk; multi-axis → clamp to interior (prevents phantom geometry at edges/corners).

### `MaterialRegistry`

Header-only. Maps 12 material IDs to RGB colors baked into mesh vertex colors.

| ID | Name | Depth Rule |
|---|---|---|
| 0 | Air | — |
| 1 | Soil | surface layer |
| 2 | Stone | depth > 1.5 |
| 3 | DeepStone | y < 8 |
| 4–11 | Ores | noise-based veins at depth tiers |

### `WorldGeneratorNode` / `WorldGeneratorService`

Phase 2 stub. Exposes `generate_chunk_preview()` to GDScript using a deterministic hash-based algorithm. Intended to be replaced with full procedural logic without changing the GDScript API.

### `WorldMetadataNode` / `WorldMetadataService`

PostgreSQL-backed persistence layer with in-memory fallback (`ArrayStore`). Exposes ~20 GDScript methods for player profiles, worlds, and chunk save/load. Handles DB migration tracking.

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

## Key Algorithms

### Procedural Terrain Generation

```
for each voxel (x, y, z):
    h = fBm(x, z, seed, octaves=4, persistence=0.5)   # 2D height from Perlin
    h *= island_falloff(x, z)                           # radial smoothstep mask
    if y < h:
        density = 255  (solid)
        material = depth_based_material(y, h-y, ore_noise)
    else:
        density = 0    (air)
```

### Marching Cubes (Transvoxel)

```
for each cell (i, j, k) in chunk:
    sample 8 corner densities via density_fn callback
    config = 8-bit corner bitmask (1 = solid)
    edges = edge_table[config]          # which of 12 edges are crossed
    triangles = tri_table[config]       # up to 5 triangles
    for each edge crossed:
        interpolate vertex at isosurface crossing (density == 128 threshold)
    emit triangle with flat normal + material color
```

### LOD Streaming (CLIPBOX)

```
for each LOD level L in [0..3]:
    voxel_scale = 2^L
    inner_radius = lod_L_radius
    outer_radius = lod_{L+1}_radius  (or infinity for L=3)

    for each chunk position in box around player:
        if dist(chunk_center, player) in [inner, outer]:
            ensure chunk exists at LOD L
        else:
            unload if present
```

### Thread Pool

```
Main thread:  push (cx, cy, cz, lod) → task_queue
Worker thread: pop task → compute_noise_data() → push → pending_results
Main thread (_process): pop pending_results → create Node → link_new_chunk()
```

Node creation and neighbor linking must happen on the main thread (Godot requirement).

---

## Public GDScript API

### Terrain

```gdscript
# Properties
seed: int
chunk_size: int
width / height / depth: int       # fixed-grid mode
island_radius: float
streaming_mode: bool
player_path: NodePath
lod_0_radius / lod_1_radius / lod_2_radius / lod_3_radius: float
stream_height_chunks: int
world_metadata_node_path: NodePath
world_id: String
debug_show_debug_tools: bool

# Methods
regenerate_terrain()
modify_sphere(world_pos: Vector3, radius: float, density: int, material: int)

# Signals
chunk_ready(cx, cy, cz)
terrain_ready()
```

### Chunk

```gdscript
chunk_pos_x / y / z: int
chunk_size_x / y / z: int
density_data: PackedByteArray
material_data: PackedByteArray
render_material: StandardMaterial3D
use_material_colors: bool
show_normals: bool

initialize_empty()
initialize_with_noise(seed: int)
rebuild_mesh()
get_density(x, y, z) → int
set_density(x, y, z, value: int)
get_material(x, y, z) → int
set_material(x, y, z, value: int)
is_solid(x, y, z) → bool
```

### WorldMetadataNode

```gdscript
set_postgres_connection_string(conn_str: String)
is_postgres_runtime_enabled() → bool
apply_migrations() → Dictionary
upsert_player_profile(name: String) → Dictionary
create_world(seed, width, height, depth) → Dictionary
get_world(world_id: String) → Dictionary
list_world_ids() → PackedStringArray
upsert_chunk(world_id, cx, cy, cz, lod, density, material) → Dictionary
get_chunk(world_id, cx, cy, cz, lod) → Dictionary
list_chunks_for_world(world_id: String) → Array
```

### WorldGeneratorNode

```gdscript
ping_generator() → String
generate_chunk_preview(world_id, cx, cy, cz, lod) → Dictionary
```

---

## Architectural Decisions

**Neighbor pointer linking** — Each chunk holds 6 raw pointers to face-adjacent chunks. This avoids hash lookups during the inner loop of mesh generation. The invariant (all links are bidirectional) is maintained by `link_new_chunk()` and `unload_chunk_by_key()`.

**Thread-local Perlin state** — Permutation table is `thread_local static`. No mutex needed for noise; each worker thread reseeds only when `seed` changes.

**Deformation rebuild scope** — `modify_sphere()` rebuilds only the modified chunks and their face-neighbors, not the entire terrain. LOD 2+ merged meshes are marked dirty and rebuilt on next frame.

**Multi-axis clamp** — `get_density_extended()` delegates single-axis out-of-bounds to the neighboring chunk. Multi-axis out-of-bounds (edges/corners of a chunk) are clamped to the nearest interior voxel. Delegating multi-axis would still be out-of-bounds on the neighbor, producing phantom surfaces.

**WorldGeneratorService is a stub** — Phase 2 intent. The GDScript API is finalized; the implementation will grow without breaking callers.

**PostgreSQL is optional** — `WorldMetadataService` falls back to an in-memory `ArrayStore`. The game runs fully offline; persistence is additive.
