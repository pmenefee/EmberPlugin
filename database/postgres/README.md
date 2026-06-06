# EmberPlugin Postgres Schema (Phase 2 + Phase 3 Start)

This folder stores Postgres migration SQL files for the world metadata and chunk workflows.

## Migration Order
1. `migrations/0001_initial_schema.sql`
2. `migrations/0002_chunks_modified_at_index.sql`

## Notes
- `schema_migrations` is created in migration `0001` and can be used by runtime migration logic.
- `uuid-ossp` is enabled by the initial migration for UUID generation.
- Phase 2 implementation exposes migration metadata, world/chunk persistence APIs, and bootstrap SQL through `WorldMetadataNode`.
- Phase 3 start adds an optional libpq-backed runtime path in C++ with migration methods on `WorldMetadataNode`.

## Phase 3 Runtime Toggle (Optional)
By default the extension builds without libpq and uses in-memory fallback behavior.

Enable libpq-backed runtime with SCons options:

```bash
scons platform=windows target=template_debug arch=x86_64 postgres_enabled=yes postgres_include_dirs="C:/Program Files/PostgreSQL/18/include" postgres_lib_dirs="C:/Program Files/PostgreSQL/18/lib" postgres_libs=libpq
```

When enabled, `WorldMetadataNode` can use:
- `is_postgres_runtime_enabled()`
- `get_applied_migrations()`
- `apply_migrations()`
- `get_last_error()`

## Apply Migrations To A Live Database
### Option A: Use setup.py menu (recommended)

Run:

```bash
python setup.py
```

Then use:
- `6. Configure Postgres Database Parameters`
- `7. Create Database If Missing`
- `8. Verify Postgres Python Driver`
- `9. Verify Database Connection`
- `10. Apply Postgres Migrations`

The setup tool stores DB parameters in `.ember_db_config.json` at repo root.

Recommended order is: configure -> create database -> verify driver -> verify DB -> apply migrations.

### Option B: Run migration tool directly
You can apply migrations directly with:

```bash
python tools/postgres_apply_migrations.py --connection "postgres://user:pass@host:5432/dbname"
```

Or via environment variable:

```bash
set EMBER_POSTGRES_URL=postgres://user:pass@host:5432/dbname
python tools/postgres_apply_migrations.py
```

The migration tool supports `psycopg` (v3) and `psycopg2`.
