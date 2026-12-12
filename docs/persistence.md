# Persistence

Optional PostgreSQL-backed storage for player profiles, worlds, and chunk data, with an in-memory fallback so the game runs fully offline.

## Layers

```
GDScript ──▶ WorldMetadataNode (Node)   src/godot/nodes/WorldMetadataNode.hpp
                 │
                 ▼
         WorldMetadataService          src/world/meta/WorldMetadataService.hpp
                 │
        ┌────────┴────────┐
        ▼                 ▼
     libpq            in-memory Arrays
   (PostgreSQL)     (player_profiles / worlds / chunks)
```

`WorldMetadataNode` is a thin GDScript-facing wrapper that forwards every call to a `WorldMetadataService` instance it owns. All connection/query logic lives in the service, guarded by `#ifdef EMBER_HAS_LIBPQ` — when the extension is built without `libpq` linked (see [Build & Tooling](build-and-tooling.md)), the service transparently falls back to the in-memory `Array` members instead of touching a database.

## Connecting

Connection parameters are set individually rather than as a single URL, so they map cleanly onto Godot Inspector properties:

```gdscript
world_meta.db_host = "localhost"
world_meta.db_port = "5432"
world_meta.db_name = "ember_db"
world_meta.db_user = "ember_app"
world_meta.db_password = "..."
world_meta.db_sslmode = "disable"   # or "require" / "verify-full"
```

`is_postgres_runtime_enabled()` reports whether the extension was compiled with libpq **and** enough connection params are set to attempt a connection. `get_last_error()` returns a `Dictionary` with the last operation's error code/message/detail (or an empty dict if the last call succeeded) — check this after any call that might hit the database.

## Migrations

Schema is versioned as plain `.sql` files under [database/postgres/migrations/](../database/postgres/migrations/), tracked in a `schema_migrations` table (one row per applied filename):

| File | Adds |
|---|---|
| `0001_initial_schema.sql` | `player_profile`, `schema_migrations`, `worlds`, `chunks` |
| `0002_chunks_modified_at_index.sql` | index on `chunks.modified_at` (change tracking / sync) |
| `0003_resource_nodes.sql` | `resource_nodes` — typed ore/mineral deposits per chunk |

`prompts/docker/init.sql` is a standalone bootstrap script (used by `docker-compose.yml` as `docker-entrypoint-initdb.d`) that creates the same schema directly for a fresh container, rather than replaying the migration files one at a time.

- `get_known_migrations()` — every migration filename found on disk.
- `get_applied_migrations()` — migrations recorded in `schema_migrations` (empty in in-memory mode).
- `get_pending_migrations(applied)` — set difference of the two, given a caller-supplied "already applied" list.
- `apply_migrations()` — runs pending migrations in filename order and records them.
- `get_bootstrap_schema_sql()` / `get_upsert_chunk_sql()` — expose the raw SQL Ember uses internally, mainly useful for debugging or manual `psql` sessions.

## Data Model

**`worlds`** — `id (uuid)`, `seed`, `width_chunks`, `height_chunks`, `depth_chunks`, `created_at`.

**`chunks`** — primary key `(world_id, cx, cy, cz, lod)`, plus `density_data`/`material_data` as `bytea` (the same `PackedByteArray` bytes used at runtime) and `modified_at`. `ON DELETE CASCADE` from `worlds`.

**`player_profile`** — `player_id (uuid)`, unique `player_name`, timestamps.

**`resource_nodes`** — typed ore/mineral deposits (`node_type`, chunk + local voxel coordinates, `shape` ∈ {sphere, vein, blob}, `size_units`, `amount_remaining` for harvesting).

## GDScript API (WorldMetadataNode)

```gdscript
upsert_player_profile(name: String) -> Dictionary
create_world(seed, width_chunks, height_chunks, depth_chunks) -> Dictionary
get_world(world_id: String) -> Dictionary
list_world_ids() -> PackedStringArray
upsert_chunk(world_id, cx, cy, cz, lod, density_data: PackedByteArray, material_data: PackedByteArray) -> Dictionary
get_chunk(world_id, cx, cy, cz, lod) -> Dictionary
list_chunks_for_world(world_id: String) -> Array
```

`Terrain` calls `upsert_chunk`/`get_chunk` itself when `world_metadata_node_path` is set: streamed-in chunks are loaded from the DB if present (`load_chunk_from_db`), and chunks marked dirty by `modify_sphere()` are saved on unload (`save_chunk_to_db`).

## Upgrading an existing database

Chunks written before commit `15abb01` were stored double-encoded (each `density_data`/`material_data` value was the 8194-byte text `\x<hex>` instead of the 4096 raw bytes), so they reload with the wrong size and contents. Check with `select octet_length(density_data), count(*) from chunks group by 1;` — if you see 8194 rather than 4096, wipe the volume (`docker compose down -v`, then `docker compose up -d`) or convert the rows. `test_project/tests/test_persistence_postgres.gd` covers this round trip against a live database.
