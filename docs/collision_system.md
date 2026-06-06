# Terrain Collision System

## Overview

Each Chunk now has full physics collision that matches its visual mesh exactly. This enables:
- Player movement on terrain
- Object physics (balls rolling, boxes stacking)
- Raycasting for line-of-sight, shooting, etc.
- Vehicle/character controllers

## Implementation

### Node Hierarchy (per Chunk)

```
Chunk (Node3D)
├── MeshInstance3D (visual mesh)
├── CollisionBody (StaticBody3D)
	└── CollisionShape (CollisionShape3D)
		└── ConcavePolygonShape3D (collision data)
```

### Key Components

**StaticBody3D**
- Used for non-moving terrain
- One per chunk
- Inherits chunk's world position

**CollisionShape3D**
- Holds the collision shape
- Child of StaticBody3D

**ConcavePolygonShape3D**
- Triangle mesh collision
- Matches visual geometry exactly
- Generated from vertex/index data

## How It Works

### Generation Flow

1. `Chunk::_ready()` creates collision nodes
2. `initialize_with_noise()` generates voxel data
3. `rebuild_mesh()` → `generate_chunk_mesh()`
4. Visual mesh built from voxels
5. Collision shape created from mesh data
6. Both assigned to respective nodes

### Collision Shape Creation

```cpp
// Extract vertex/index arrays from mesh
Array surface_arrays = mesh->surface_get_arrays(0);
PackedVector3Array vertices = surface_arrays[Mesh::ARRAY_VERTEX];
PackedInt32Array indices = surface_arrays[Mesh::ARRAY_INDEX];

// Convert indexed mesh to face array [v1, v2, v3, v1, v2, v3, ...]
PackedVector3Array faces;
for (int i = 0; i < indices.size(); ++i) {
	faces[i] = vertices[indices[i]];
}

// Create collision shape
Ref<ConcavePolygonShape3D> shape;
shape.instantiate();
shape->set_faces(faces);
collision_shape->set_shape(shape);
```

## Performance Characteristics

### Memory

- **Visual Mesh**: Vertices, normals, colors, indices
- **Collision Shape**: Triangle faces (duplicate vertex data)
- **Total**: ~2x mesh data per chunk

For 16×16×16 chunk with ~30% solid voxels:
- Visual: ~5-10 KB
- Collision: ~5-10 KB
- **Total: ~10-20 KB per chunk**

### CPU Cost

- Generation: ~1-2ms per chunk (depends on voxel density)
- Updates: Same cost when regenerating
- Runtime: Zero overhead (handled by physics engine)

### Optimization Potential

Future improvements:
- [ ] Simplified collision (fewer triangles than visual)
- [ ] Share collision data between similar chunks
- [ ] Optional collision disable for underground chunks
- [ ] Convex decomposition for better physics performance

## Testing

### Test Scripts

1. **test_simple_collision.gd**
   - Single sphere falling on terrain
   - Basic collision verification

2. **test_collision.gd**
   - 5 spheres falling at different positions
   - Multi-object collision test

3. **test_collision_update.gd**
   - Regenerates terrain with new seed
   - Verifies collision updates with mesh

### Running Tests

In Godot:
1. Create new scene with Node3D root
2. Attach test script to root node
3. Run scene (F6)
4. Watch spheres fall and collide

## Integration with Other Systems

### Inter-Chunk Culling

✓ **Compatible**
- Collision generated from culled mesh
- Only visible faces have collision
- No collision for internal chunk boundaries
- Seamless collision across chunk edges

### Database Persistence

✓ **Automatic**
- Chunks loaded from DB rebuild collision
- `load_chunk_from_db()` → `rebuild_mesh()` → collision created
- No special handling needed

### LOD System (Future)

⚠ **Consideration Needed**
- Lower LOD = fewer triangles = simpler collision
- May need separate collision LOD levels
- Or keep high-detail collision with low-detail visual

## Known Limitations

1. **ConcavePolygonShape3D Performance**
   - Complex shapes can be slow in physics engine
   - Consider simplification for very dense meshes

2. **No Dynamic Terrain Modification**
   - Collision updates on full chunk regenerate only
   - Voxel-level edits require calling `rebuild_mesh()`

3. **Static Only**
   - Uses StaticBody3D (non-moving)
   - Moving terrain would require different approach

## Usage Examples

### Basic Terrain with Collision

```gdscript
var terrain = Terrain.new()
terrain.width = 4
terrain.height = 4
terrain.island_radius = 256.0
add_child(terrain)
# Collision automatically included!
```

### Player Character Setup

```gdscript
var player = CharacterBody3D.new()
# ... add mesh, collision shape ...
player.position = Vector3(32, 50, 32) # Above terrain
add_child(player)
# Player will collide with terrain
```

### Raycasting

```gdscript
var space_state = get_world_3d().direct_space_state
var query = PhysicsRayQueryParameters3D.create(from, to)
var result = space_state.intersect_ray(query)
if result:
	print("Hit terrain at: ", result.position)
```

## Future Enhancements

Priority improvements:

1. **Collision Layers**
   - Separate terrain layer
   - Allow filtering in physics queries

2. **Simplified Collision**
   - Option for lower-poly collision shapes
   - Balance accuracy vs performance

3. **Collision Materials**
   - Different friction for different terrain types
   - Bounce, slide, stick properties

4. **Dynamic Updates**
   - Efficient single-voxel modification
   - Partial collision shape updates
