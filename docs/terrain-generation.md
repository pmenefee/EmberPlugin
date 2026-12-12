# Terrain Generation

How voxel data is generated, meshed, and kept seamless across chunk boundaries.

---

## Procedural Terrain Generation

```
for each voxel (x, y, z):
    h = fBm(x, z, seed, octaves=4, persistence=0.5)   # 2D height from Perlin
    h *= island_falloff(x, z)                          # radial smoothstep mask
    if y < h:
        density = 255  (solid)
        material = depth_based_material(y, h-y, ore_noise)
    else:
        density = 0    (air)
```

- Noise is 3D Perlin + fractional Brownian motion (4 octaves, 0.5 persistence) for the 2D height field.
- `island_radius` / `island_center_x` / `island_center_z` control a radial smoothstep falloff so terrain tapers to ocean/void at the edges instead of tiling infinitely.
- Material assignment is depth-below-surface: shallow layers get Soil, deeper ones Stone/DeepStone, with ore veins (Coal/Iron/Copper/Tin/Gold/Silver/Gemstone) placed via independent noise seeds per depth tier. See [MaterialRegistry](architecture.md#materialregistry--srcworldresourcesmaterialregistryhpp) for the full ID table.
- Noise state is `thread_local`, so worker threads generate chunks without locking — see [Architecture § Threading Model](architecture.md#threading-model).

## Transvoxel Meshing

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

`Chunk::generate_chunk_mesh()` calls `Transvoxel::extract_regular_cells()`, passing two callbacks:

- `density_fn(x, y, z) -> float` — usually `get_density_extended()`, see below.
- `material_color_fn(x, y, z) -> Color` — looks up `MaterialRegistry::material_color()`.

Out-of-bounds sampling at chunk edges:

- **Single-axis OOB** (e.g. `x == -1`, `y`/`z` in range) → delegates to the appropriate face neighbor's density data.
- **Multi-axis OOB** (a true edge/corner of the chunk, e.g. `x == -1 && y == chunk_size`) → clamps to the nearest interior voxel instead of delegating. A neighbor lookup here would itself be out-of-bounds on *that* chunk, which previously produced phantom surface geometry.

## Inter-Chunk Face/Seam Culling

Each `Chunk` stores 6 neighbor pointers (`neighbors[±X, ±Y, ±Z]`), set by `Terrain::link_chunk_neighbors()` / `link_new_chunk()`. `is_neighbor_solid()` translates a boundary voxel coordinate into the neighbor's local space so density queries are seamless across the chunk boundary — this is what `get_density_extended()` uses for the single-axis delegation case above. A chunk with no neighbor on a given side treats that side as air, so terrain edges still render correctly.

## Chunk Edge Fix

`Terrain::link_new_chunk()` ([src/Terrain.cpp](../src/Terrain.cpp)) links and rebuilds a new chunk's 6 face neighbors directly. That alone isn't enough: gradient normals at a chunk's *corner* are computed from density samples that chain through **two** face hops. For example, chunk `(6,1,3)`'s gradient at its −X/+Y corner calls `density_fn(-1, 16, z)`, which internally chains `(6,1,3) → (5,1,3) → (5,2,3)`. When chunk `(5,2,3)` is the one that just arrived, only `(5,1,3)` is its direct face neighbor and gets rebuilt — `(6,1,3)` is a 2-hop *edge* neighbor and would otherwise keep using a stale gradient computed before `(5,2,3)` existed, producing a visible crack/lighting seam at the edge.

The fix: after linking and rebuilding the 6 face neighbors, `link_new_chunk()` also rebuilds the 12 edge-adjacent (2-hop diagonal) chunks around the new chunk, so any gradient chain that passes through a newly-set neighbor link gets recomputed.

## Deformation (`Terrain::modify_sphere`)

```gdscript
terrain.modify_sphere(world_pos, radius, density_val, material_val)
# density_val: 0 = air (dig), 255 = fully solid (build)
# material_val: see MaterialRegistry table — ignored when density_val == 0
```

Algorithm:

1. Broad-phase: skip any chunk whose world-space AABB doesn't overlap the sphere's AABB.
2. For surviving chunks, test every voxel center against the sphere (squared-distance check) and write `density`/`material` for voxels inside it.
3. Any modified chunk is marked dirty (for DB save-on-unload) and queued for mesh rebuild.
4. Because a chunk's boundary cells are sampled by its face neighbors via `get_density_extended`, those face neighbors are queued for rebuild too — otherwise the edit would show a seam against unmodified neighboring chunks.
5. LOD 2+ merged meshes covering any rebuilt chunk are marked dirty and regenerated once, after all chunk rebuilds complete.

This is the "terrain deformation size" half of the fix that also produced the [chunk edge fix](#chunk-edge-fix) above — both address seams left behind when only directly-adjacent geometry was refreshed.
