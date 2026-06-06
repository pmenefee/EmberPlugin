import argparse
import os
import sys
from pathlib import Path


def _load_driver():
    try:
        import psycopg  # type: ignore

        return "psycopg", psycopg
    except Exception:
        pass

    try:
        import psycopg2  # type: ignore

        return "psycopg2", psycopg2
    except Exception:
        pass

    return None, None


def _list_migration_files(migration_dir: Path):
    files = [p for p in migration_dir.glob("*.sql") if p.is_file()]
    files.sort(key=lambda p: p.name)
    return files


def _ensure_table(cur):
    cur.execute(
        """
        CREATE TABLE IF NOT EXISTS public.schema_migrations (
            filename text PRIMARY KEY,
            applied_at timestamptz NOT NULL DEFAULT now()
        );
        """
    )


def _load_applied(cur):
    cur.execute("SELECT filename FROM public.schema_migrations ORDER BY filename")
    return {row[0] for row in cur.fetchall()}


def _apply_file(cur, file_path: Path):
    sql = file_path.read_text(encoding="utf-8")
    cur.execute(sql)
    cur.execute(
        "INSERT INTO public.schema_migrations (filename) VALUES (%s) ON CONFLICT (filename) DO NOTHING",
        (file_path.name,),
    )


def run(connection_string: str, migration_dir: Path):
    driver_name, driver = _load_driver()
    if driver is None:
        print("ERROR: Neither psycopg (v3) nor psycopg2 is installed.")
        print("Install one of them, for example: pip install psycopg[binary]")
        return 1

    if not migration_dir.is_dir():
        print(f"ERROR: Migration directory does not exist: {migration_dir}")
        return 1

    migration_files = _list_migration_files(migration_dir)
    if not migration_files:
        print(f"No migration files found in: {migration_dir}")
        return 0

    print(f"Using driver: {driver_name}")
    print(f"Migration directory: {migration_dir}")
    print(f"Found {len(migration_files)} migration file(s).")

    try:
        conn = driver.connect(connection_string)
    except Exception as exc:
        print("ERROR: Could not connect to Postgres.")
        print(f"Driver: {driver_name}")
        print(f"Reason: {exc}")
        print("Hint: Verify host, port, database, user, password, and pg_hba.conf auth rules.")
        return 1

    try:
        conn.autocommit = False
        cur = conn.cursor()
        try:
            _ensure_table(cur)
            applied = _load_applied(cur)

            pending = [m for m in migration_files if m.name not in applied]
            if not pending:
                print("All migrations already applied.")
                conn.commit()
                return 0

            print(f"Applying {len(pending)} pending migration(s)...")
            for m in pending:
                print(f" - {m.name}")
                _apply_file(cur, m)

            conn.commit()
            print("Migration apply complete.")
            return 0
        except Exception as exc:
            conn.rollback()
            print("Migration failed. Transaction rolled back.")
            print(f"Error: {exc}")
            return 1
        finally:
            cur.close()
    finally:
        conn.close()


def main():
    repo_root = Path(__file__).resolve().parents[1]
    default_migration_dir = repo_root / "database" / "postgres" / "migrations"

    parser = argparse.ArgumentParser(description="Apply EmberPlugin Postgres migrations.")
    parser.add_argument(
        "--connection",
        default=os.environ.get("EMBER_POSTGRES_URL", ""),
        help="Postgres connection string. If omitted, uses EMBER_POSTGRES_URL.",
    )
    parser.add_argument(
        "--migration-dir",
        default=str(default_migration_dir),
        help="Directory containing SQL migration files.",
    )

    args = parser.parse_args()

    if not args.connection:
        print("ERROR: Missing connection string.")
        print("Provide --connection or set EMBER_POSTGRES_URL.")
        return 1

    migration_dir = Path(args.migration_dir).resolve()
    return run(args.connection, migration_dir)


if __name__ == "__main__":
    sys.exit(main())
