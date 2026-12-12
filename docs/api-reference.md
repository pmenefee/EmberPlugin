# GDScript API Reference

Quick reference for the GDScript-facing surface of each GDExtension class. This is a summary for orientation — the authoritative, always-in-sync source is what's actually bound in each class's `_bind_methods()`; when in doubt, grep the `.cpp` file. Godot's own editor docs are generated from [doc_classes/*.xml](../doc_classes/), regenerated via `setup.py` option 5 (see [Build & Tooling](build-and-tooling.md)).

## Terrain

```gdscript
# Properties — general
seed: int
chunk_size: int
width / height / depth: int          # fixed-grid mode only
island_radius: float
island_center_x / island_center_z: float
world_metadata_node_path: NodePath
world_id: String
debug_show_debug_tools: bool

# Properties — streaming
streaming_mode: bool
player_path: NodePath
stream_update_threshold: float
lod_0_radius / lod_1_radius / lod_2_radius / lod_3_radius: float
stream_height_chunks: int

# Methods
regenerate_terrain()
modify_sphere(world_pos: Vector3, radius: float, density: int, material: int)
```

See [Terrain Generation](terrain-generation.md) and [LOD & Streaming](lod-and-streaming.md).

## Chunk

```gdscript
render_material: StandardMaterial3D
chunk_size_x / chunk_size_y / chunk_size_z: int
chunk_pos_x / chunk_pos_y / chunk_pos_z: int
density_data: PackedByteArray
material_data: PackedByteArray
use_material_colors: bool
show_normals: bool

initialize_empty()
initialize_with_noise(seed: int)
rebuild_mesh()
```

Chunks are normally created and owned by `Terrain` — direct instantiation is mostly useful for isolated tests (see [test_project/](../test_project/)).

## WorldGeneratorNode

```gdscript
ping_generator() -> String
generate_chunk_preview(world_id: String, cx: int, cy: int, cz: int, lod: int) -> Dictionary
```

Phase 2 stub — see [Architecture § WorldGeneratorNode](architecture.md#worldgeneratornode--worldgeneratorservice).

## WorldMetadataNode

```gdscript
# Properties (Database group)
db_host / db_port / db_name / db_user / db_password / db_sslmode: String

# Connection / diagnostics
ping_metadata() -> String
is_postgres_runtime_enabled() -> bool
get_last_error() -> Dictionary

# Migrations
get_known_migrations() -> PackedStringArray
get_applied_migrations() -> PackedStringArray
get_pending_migrations(applied_migrations: PackedStringArray) -> PackedStringArray
apply_migrations() -> Dictionary
get_bootstrap_schema_sql() -> String
get_upsert_chunk_sql() -> String

# Data access
upsert_player_profile(player_name: String) -> Dictionary
create_world(seed: int, width_chunks: int, height_chunks: int, depth_chunks: int) -> Dictionary
get_world(world_id: String) -> Dictionary
list_world_ids() -> PackedStringArray
upsert_chunk(world_id: String, cx: int, cy: int, cz: int, lod: int, density_data: PackedByteArray, material_data: PackedByteArray) -> Dictionary
get_chunk(world_id: String, cx: int, cy: int, cz: int, lod: int) -> Dictionary
list_chunks_for_world(world_id: String) -> Array
```

See [Persistence](persistence.md) for the schema and fallback behavior behind these calls.
