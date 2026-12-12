# LOD & Streaming

## Two Generation Modes

| Mode | Property | Behavior |
|---|---|---|
| Fixed-grid | `streaming_mode = false` | `width × height × depth` chunks generated once at `_ready()`, all at LOD 0 |
| Streaming | `streaming_mode = true` | Chunks stream in/out around `player_path` in concentric LOD rings (CLIPBOX) |

## CLIPBOX Streaming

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

- `update_streaming()` runs when the player has moved more than `stream_update_threshold` (default 8m) since the last update — avoids recomputing every frame.
- `stream_height_chunks` bounds how many chunks tall the streamed column is (vertical extent doesn't need the same radius as the horizontal LOD rings).
- Default radii (`lod_radii[4]`): LOD 0 = 0–64m, LOD 1 = 64–256m, LOD 2 = 256–512m, LOD 3 = 512–1024m. Each is an independently editable Godot property (`lod_0_radius` … `lod_3_radius`).
- Chunks that scroll out of range are unloaded via `unload_chunk_by_key()`, which also severs neighbor links and saves the chunk to the DB first if it was marked dirty by `modify_sphere()`.

## Voxel Scale per LOD

Each LOD level doubles the voxel size (`voxel_scale = 2^lod`), so a chunk at LOD 1 covers 2× the world-space extent of a LOD 0 chunk while still storing `chunk_size` voxels along each axis — i.e. coarser resolution over a larger area, not a bigger chunk. Density sampling across LOD boundaries goes through `Terrain::sample_density_world()`, which finds the finest available LOD chunk covering a given world position rather than clamping at the boundary.

## Merged LOD Meshes

LOD 0 and 1 chunks each keep their own `MeshInstance3D` (fine enough that per-chunk draw calls are affordable near the player). LOD 2 and 3 chunks are hidden individually and instead folded into a single `MergedLODn` mesh per level (`MERGE_LOD_MIN = 2`):

- `merged_dirty[lod]` is set whenever a chunk at that LOD is created, edited, or unloaded.
- `rebuild_merged_mesh(lod)` runs once per frame (if dirty) and concatenates the geometry of every live chunk at that LOD into one `ArrayMesh`, reducing draw calls from O(chunks) to O(1) per distant LOD band.

## Known Limitation

The mesher (`Transvoxel::extract_regular_cells`) produces uniform-resolution, Marching-Cubes-topology geometry per chunk — it does not yet emit the Transvoxel transition cells needed to stitch a seam between two chunks at *different* LOD levels sitting side by side. See [Terrain Generation § Transvoxel Meshing](terrain-generation.md#transvoxel-meshing).
