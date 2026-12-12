# Ember Plugin Documentation

Ember Plugin is a C++ GDExtension for Godot 4 that generates and streams voxel-based terrain. Voxel data is generated with 3D Perlin noise, meshed via the Transvoxel algorithm, supports runtime deformation (digging/building), and can optionally persist worlds/chunks to PostgreSQL.

This is developer documentation for the plugin itself. For C++ conventions used in this codebase (how to add a new bound method, etc.), see the [root README](../README.md).

- **[Architecture](architecture.md)** — high-level overview, class responsibilities, scene tree layout, threading model, key design decisions
- **[Terrain Generation](terrain-generation.md)** — noise/material generation, Transvoxel meshing, chunk-edge seam fix, deformation (`modify_sphere`)
- **[LOD & Streaming](lod-and-streaming.md)** — CLIPBOX streaming, LOD radii, merged distant-LOD meshes
- **[Collision](collision.md)** — per-chunk physics collision, how it's generated and kept in sync with the visual mesh
- **[Mesh Source](mesh-source.md)** — authored mesh per chunk instead of procedural voxels: `TerrainMeshSet`, conversion on deformation, seams, validation
- **[Persistence](persistence.md)** — PostgreSQL-backed world/chunk/player storage, migrations, in-memory fallback
- **[API Reference](api-reference.md)** — GDScript-facing properties/methods for `Terrain`, `Chunk`, `WorldGeneratorNode`, `WorldMetadataNode`
- **[Build & Tooling](build-and-tooling.md)** — `setup.py` menu, SCons build, Docker/Postgres dev environment

## Project Status

- Terrain generation, LOD streaming, collision, and deformation (`modify_sphere`) are implemented and working.
- `WorldGeneratorService` is an intentional Phase 2 stub — its GDScript API (`generate_chunk_preview`) is finalized, but the generation algorithm is a placeholder.
- Transvoxel transition cells (LOD-boundary seam stitching) are not yet implemented — only regular-cell (Marching-Cubes-topology) extraction is in place; see [Terrain Generation § Transvoxel Meshing](terrain-generation.md#transvoxel-meshing).
- PostgreSQL persistence is optional — the extension can be built and run entirely offline with an in-memory fallback.

These docs describe the code as it stands in the working tree; when they and the source disagree, trust the source and update the doc.
