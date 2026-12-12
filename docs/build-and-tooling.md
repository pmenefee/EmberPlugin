# Build & Tooling

## `setup.py` — Interactive Build Menu

`setup.py` (repo root) is an interactive, ANSI-colored menu — not a one-shot CLI. Run it with:

```
python setup.py
```

It reads/writes three JSON config files in the repo root (`script_dir`-relative) so choices persist between runs:

| File | Holds |
|---|---|
| `.ember_build_config.json` | `postgres_enabled`, libpq include/lib dirs, libpq lib name |
| `.ember_db_config.json` | Postgres connection params (host/port/db/user/password/sslmode) |
| `.ember_deploy_config.json` | Destination path for `deploy_extension()` |

Menu sections:

**Core Setup**
1. Change Godot Target Version
2. Change Build Profile
3. Rename Plugin
4. Compile Plugin Debug Build — invokes SCons
5. Generate Missing XML Documentation Files — regenerates `doc_classes/*.xml` from the compiled extension's exposed classes/methods

**Database**
6. Configure Postgres Database Parameters
7. Create Database If Missing
8. Verify Postgres Python Driver
9. Verify Database Connection
10. Apply Postgres Migrations — runs pending files from `database/postgres/migrations/`
11. Configure Postgres Build Flags — sets `.ember_build_config.json`, consumed by `SConstruct` to decide whether to link `libpq`

**Docker**
12. Generate `docker-compose.yml` (from `.ember_db_config.json`)
13–18. Start / Stop / Restart / Status & Health Check / View Logs / Destroy & Recreate the Postgres container

**Deployment**
19. Set Destination — where `deploy_extension()` copies the built extension
20. Deploy Extension

> **Note (item 5):** if you add or change a bound method/property in C++, re-run option 5 after compiling to keep `doc_classes/*.xml` in sync — these are what Godot's editor shows in the built-in docs/autocomplete.

## `SConstruct`

Builds the GDExtension shared library per-platform (Windows/Linux/macOS, debug/release) via SCons + `godot-cpp`. When `.ember_build_config.json` has `postgres_enabled: "yes"`, it adds the configured include/lib dirs and links `libpq`, defining `EMBER_HAS_LIBPQ` so `WorldMetadataService` compiles in real Postgres support instead of falling back to the in-memory store (see [Persistence](persistence.md)). It also bundles `doc_classes/*.xml` into the editor/template_debug build's doc data.

## Docker / PostgreSQL

`docker-compose.yml` runs a single `postgres:17` container (`ember_postgres`), seeded on first boot from [prompts/docker/init.sql](../prompts/docker/init.sql) via the standard `docker-entrypoint-initdb.d` mechanism. Credentials in `docker-compose.yml` and `.ember_db_config.json` must match — `setup.py` option 12 generates the compose file directly from the db config so they stay in sync; if you hand-edit either, update the other.

```
docker compose up -d      # or setup.py option 13
```

**These two files currently contain a real database password in plaintext and are tracked in git** (`.ember_db_config.json`, `docker-compose.yml`). Fine for a local dev Postgres instance; treat as a reminder not to reuse that password anywhere real, and consider `.gitignore`-ing `.ember_db_config.json` if the repo is ever made public.

## Compiling During Development

```
python setup.py     # option 4: Compile Plugin Debug Build
```

equivalent to running SCons directly (see `.clangd` / `compile_commands.json` for the exact invocation your IDE uses for indexing). After adding a new bound method, see the [C++ workflow rules in the root README](../README.md) for the header → bind_methods → register_types.cpp → recompile sequence.
