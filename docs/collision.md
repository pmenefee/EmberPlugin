# Terrain Collision

Each `Chunk` carries physics collision that matches its visual mesh exactly, enabling player movement, object physics, and raycasting against the terrain.

## Node Hierarchy (per Chunk)

```
Chunk (Node3D)
├── MeshInstance3D        (visual mesh)
└── CollisionBody (StaticBody3D)
    └── CollisionShape (CollisionShape3D)
        └── ConcavePolygonShape3D  (collision data)
```

- **StaticBody3D** — one per chunk, non-moving, inherits the chunk's world position.
- **CollisionShape3D** — child of the StaticBody3D, holds the shape resource.
- **ConcavePolygonShape3D** — exact triangle-mesh collision, generated from the same vertex/index data as the visual mesh.

## Generation Flow

1. `Chunk::_ready()` creates the `StaticBody3D` / `CollisionShape3D` nodes.
2. `initialize_with_noise()` (or `initialize_empty()` + `set_density`/`set_material`) populates voxel data.
3. `rebuild_mesh()` → `generate_chunk_mesh()` builds the visual mesh via Transvoxel.
4. The same triangle data is converted from indexed (`vertices` + `indices`) to a flat face array (`[v1,v2,v3, v1,v2,v3, ...]`) and assigned to a `ConcavePolygonShape3D`.

Collision is rebuilt every time the mesh is rebuilt — including after `Terrain::modify_sphere()` edits and after loading a chunk from the database — so it never drifts out of sync with the visible surface. There is no separate "collision LOD"; distant chunks (LOD 2/3) are folded into merged render meshes for draw-call reduction (see [LOD & Streaming](lod-and-streaming.md)) but retain their own per-chunk collision body.

## Performance Characteristics

- **Memory**: collision data roughly doubles the per-chunk footprint (visual mesh + a duplicate triangle set for collision). For a 16×16×16 chunk at ~30% solid voxels, expect on the order of 10–20 KB total.
- **CPU**: shape (re)generation costs roughly the same as mesh generation (a few ms per chunk); runtime collision queries are handled by the physics engine with no extra overhead from this system.
- **`ConcavePolygonShape3D` caveat**: triangle-mesh (concave) shapes are more expensive for the physics engine than convex primitives — fine for static terrain, but a candidate for simplification if dense physics interactions (many dynamic bodies) become a bottleneck.

## Interaction with Other Systems

- **Inter-chunk face culling** — collision is generated from the already-culled mesh, so interior/hidden faces never get collision geometry either.
- **Persistence** — chunks loaded from PostgreSQL rebuild their mesh (and therefore collision) via the normal `rebuild_mesh()` path; no special-casing needed.
- **Deformation** — `modify_sphere()` triggers `rebuild_mesh()` on every affected chunk, which regenerates collision along with the visual surface.

## Manual Testing

The following scripts under [test_project/](../test_project/) exercise collision directly in the editor (attach to a `Node3D` root, run with F6):

| Script | Purpose |
|---|---|
| `test_simple_collision.gd` | Single sphere falling on terrain — basic verification |
| `test_collision.gd` | Multiple spheres falling at different positions |
| `test_collision_update.gd` | Regenerates terrain with a new seed, verifies collision updates with the mesh |
| `test_edge_chunks.gd` | Exercises the chunk-edge/seam fix described in [Terrain Generation](terrain-generation.md#chunk-edge-fix) |

## Future Enhancements

- Collision layers to separate terrain from other physics categories for query filtering.
- Simplified/lower-poly collision as an option for very dense meshes.
- Per-material physics properties (friction, bounce).
