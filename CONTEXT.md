# Ember Plugin

Voxel/mesh terrain for Godot 4.

## Language

**Chunk**:
A fixed-size cube of terrain at integer grid coordinates (cx, cy, cz) that renders as one surface.

**Chunk Source**:
The way a Terrain obtains the surface of its Chunks. Exactly one per Terrain: either **Voxel** or **Mesh**.

**Voxel Source**:
Chunk Source where the surface is derived from a density/material grid by Marching Cubes (Transvoxel). Terrain is procedurally generated and unbounded.

**Mesh Source**:
Chunk Source where each Chunk's surface is an authored mesh used as-is. Terrain is bounded by the set of assigned Chunks.

**Mesh Chunk**:
A Chunk under a Mesh Source. Its mesh is final and static until it is converted to a Voxel Chunk.

**Voxel Chunk**:
A Chunk with a density/material grid, whatever its Chunk Source.

**Terrain Mesh Set**:
A saveable resource mapping chunk coordinates to authored meshes; the input of a Mesh Source.

**Watertight assembly**:
The union of all meshes in a Terrain Mesh Set, which must enclose its solid volume. Individual Chunk meshes are open at shared faces.

**Outside**:
Any chunk coordinate with no assigned mesh. It is air.

**Conversion**:
Replacing a Mesh Chunk's authored mesh with a Voxel Chunk, triggered by its first deformation.

## Flagged ambiguities

- "Terrain" means the Godot node that owns all Chunks, not the surface of one Chunk.
