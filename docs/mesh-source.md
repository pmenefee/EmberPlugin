# Mesh Source

A `Terrain` gets the surface of its chunks from exactly one **Chunk Source**:

- **Voxel** (default): a density/material grid meshed with Marching Cubes. Procedural and unbounded. See [Terrain Generation](terrain-generation.md).
- **Mesh**: an authored mesh per chunk, used as-is. Bounded by the set of assigned chunks.

Terms are defined in [CONTEXT.md](../CONTEXT.md); the rationale is in [ADR 0001](adr/0001-mesh-source-is-an-alternative-surface-source.md).

## Using it

```gdscript
var set := TerrainMeshSet.new()
set.set_chunk_mesh(Vector3i(0, 0, 0), preload("res://terrain/chunk_0_0_0.res"))
set.set_chunk_mesh(Vector3i(1, 0, 0), preload("res://terrain/chunk_1_0_0.res"))

terrain.chunk_source = 1            # Mesh
terrain.terrain_mesh_set = set
```

- Meshes are in **chunk-local space** (`0..chunk_size` per axis); the chunk node positions them.
- Normals, vertex colours, UVs and surface materials render exactly as authored. Collision is a trimesh built from the mesh's triangles (indexed meshes are fine).
- `width`/`height`/`depth`, the island settings and `stream_height_chunks` are ignored: the set defines which chunks exist, and an unassigned coordinate is air.
- A mesh whose bounds leave its chunk logs a warning but is used as authored.

## Streaming

`fixed` mode creates every assigned chunk at startup. With `streaming_mode` on, only assigned chunks whose centre is within `lod_0_radius` of the player on X and Z exist (height is ignored); they load and unload as the player moves. There are no LODs for the Mesh Source.

## Deformation (Conversion)

`modify_sphere` converts a Mesh Chunk into a Voxel Chunk the first time the sphere reaches one of its voxel centres. Conversion is **one-way** and loses that chunk's authored look:

1. The chunk is voxelised against the **whole** set (`src/meshsource/MeshVoxeliser`): from each lattice point a ray is cast along +Y and triangle crossings are counted; odd means solid. Because rays see every chunk's triangles, a cave can cross chunk borders.
2. Materials come from the same depth-below-surface rule as procedural terrain (`Chunk::material_for_depth`).
3. Marching Cubes takes over for that chunk.

Authored neighbours of a converted chunk get a lazily computed, cached, read-only **sampling grid** so the Marching Cubes seam is continuous (a small step between the voxelised and authored surfaces remains). The grid is never rendered, edited or saved.

Voxelisation samples integer chunk-local lattice points with a fixed sub-voxel offset, so a point exactly on a surface plane counts as being on the +X/+Y/+Z side of it. Binary density only (0/255); there are no overhang limits, but the assembly must be watertight.

## Requirements and validation

The **union** of all meshes must be watertight (every edge shared by two triangles); individual chunk meshes stay open where they meet a neighbour, and unassigned space is air, so the assembly must enclose its own solid volume. `Terrain.validate_mesh_set()` reports open edges (and the subset on chunk borders, i.e. neighbouring meshes whose boundary vertices do not coincide) and a warning is logged at load. Validation never blocks loading.

## Persistence

Mesh Chunks are never saved; the set is the source of truth. A converted chunk saves as an ordinary Voxel Chunk when it unloads or the Terrain leaves the tree, and on load a saved copy wins over the set's mesh (a saved chunk whose size no longer matches `chunk_size` is ignored with a warning). See [Persistence](persistence.md).

## Tests

- Native (`python tools/run_native_tests.py`): `mesh_voxeliser_test.cpp`, `mesh_validator_test.cpp`.
- Godot (headless, `godot --headless --path test_project --script res://tests/<name>.gd`): `test_voxel_source_snapshot` (Voxel output unchanged; `EMBER_UPDATE_GOLDEN=1` rewrites the golden file), `test_mesh_source_fixed`, `test_mesh_source_conversion`, `test_mesh_source_seams`, `test_mesh_source_persistence`, `test_mesh_source_streaming`, `test_mesh_source_validation`.
