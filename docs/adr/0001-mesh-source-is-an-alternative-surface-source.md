# Mesh Source is an alternative surface source, not a voxel seed

A Terrain can use a Mesh Source, where each Chunk's surface is an authored mesh used as-is, instead of the Voxel Source (Marching Cubes). We chose this over voxelising authored meshes and re-meshing them, because voxelising would discard the mesh's exact vertices, normals, UVs and materials, which is the reason for importing it.

Authored meshes carry no density grid, so a Mesh Chunk is static. The first deformation converts it one-way into a Voxel Chunk: the mesh is voxelised (parity ray casts through the Terrain Mesh Set, so caves can cross chunk boundaries), materials are assigned by depth, and Marching Cubes takes over. The authored look of that chunk is lost permanently.

## Consequences

- Closure is required of the union of all meshes in the Terrain Mesh Set, not of each chunk. Chunk meshes stay open at shared faces.
- Unassigned chunks are air, so the assembled terrain must enclose its own solid volume.
- Mesh Chunks next to a converted chunk get a lazily computed, cached, read-only density grid so Marching Cubes seams stay continuous. A small step between voxelised and authored surfaces remains.
- Converted chunks persist as normal Voxel Chunks and take priority over the set's mesh on load.
- No per-mesh LOD in the first version; the Terrain Mesh Set may gain optional LOD meshes later.
