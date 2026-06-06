import os
import sys
import subprocess
import json
import getpass
import shutil
from urllib.parse import quote

script_dir = os.path.dirname(os.path.abspath(__file__))
db_config_path = os.path.join(script_dir, ".ember_db_config.json")
build_config_path = os.path.join(script_dir, ".ember_build_config.json")


def load_db_config():
    """Load persisted DB config from disk."""
    if not os.path.exists(db_config_path):
        return {}

    try:
        with open(db_config_path, "r", encoding="utf-8") as file:
            data = json.load(file)
            return data if isinstance(data, dict) else {}
    except (IOError, json.JSONDecodeError):
        return {}


def save_db_config(config):
    """Persist DB config to disk."""
    with open(db_config_path, "w", encoding="utf-8") as file:
        json.dump(config, file, indent=2)


def load_build_config():
    """Load persisted build config from disk."""
    if not os.path.exists(build_config_path):
        return {}

    try:
        with open(build_config_path, "r", encoding="utf-8") as file:
            data = json.load(file)
            return data if isinstance(data, dict) else {}
    except (IOError, json.JSONDecodeError):
        return {}


def save_build_config(config):
    """Persist build config to disk."""
    with open(build_config_path, "w", encoding="utf-8") as file:
        json.dump(config, file, indent=2)


def prompt_with_default(label, current_value):
    """Prompt for a value while showing the current default."""
    suffix = f" [{current_value}]" if current_value else ""
    entered = input(f"{label}{suffix}: ").strip()
    return entered if entered else current_value


def configure_database_parameters():
    """Interactive DB settings configuration."""
    config = load_db_config()

    print("Configure Postgres database parameters (leave blank to keep current value).\n")
    config["host"] = prompt_with_default("Host", config.get("host", "localhost"))
    config["port"] = prompt_with_default("Port", str(config.get("port", "5432")))
    config["database"] = prompt_with_default("Database", config.get("database", "postgres"))
    config["maintenance_database"] = prompt_with_default(
        "Maintenance Database", config.get("maintenance_database", "postgres")
    )
    config["user"] = prompt_with_default("User", config.get("user", "postgres"))

    current_password_set = bool(config.get("password"))
    password_prompt = "Password [stored]" if current_password_set else "Password"
    password_value = getpass.getpass(f"{password_prompt}: ").strip()
    if password_value:
        config["password"] = password_value

    config["sslmode"] = prompt_with_default("SSL Mode", config.get("sslmode", "disable"))

    save_db_config(config)
    print("\nDatabase configuration saved to .ember_db_config.json")
    input("Press Enter to continue...")


def detect_default_postgres_paths():
    """Best-effort default include/lib directories for local PostgreSQL installs."""
    include_default = ""
    lib_default = ""

    if os.name == "nt":
        possible_versions = ["18", "17", "16", "15", "14", "13", "12"]
        for version in possible_versions:
            base = os.path.join("C:\\", "Program Files", "PostgreSQL", version)
            include_dir = os.path.join(base, "include")
            lib_dir = os.path.join(base, "lib")
            header_path = os.path.join(include_dir, "libpq-fe.h")
            import_lib_path = os.path.join(lib_dir, "libpq.lib")
            if os.path.exists(header_path) and os.path.exists(import_lib_path):
                include_default = include_dir.replace("\\", "/")
                lib_default = lib_dir.replace("\\", "/")
                break

    return include_default, lib_default


def configure_postgres_build_parameters():
    """Configure optional libpq build flags used by setup option 4."""
    config = load_build_config()
    default_include, default_lib = detect_default_postgres_paths()

    current_enabled = str(config.get("postgres_enabled", "no")).strip().lower()
    enabled_prompt_default = "yes" if current_enabled in {"yes", "true", "1"} else "no"

    print("Configure Postgres/libpq build parameters (used by option 4).\n")
    enabled_value = prompt_with_default("Enable libpq build flags (yes/no)", enabled_prompt_default)
    enabled_value = str(enabled_value).strip().lower()
    config["postgres_enabled"] = "yes" if enabled_value in {"yes", "true", "1", "y"} else "no"

    include_current = config.get("postgres_include_dirs", default_include)
    lib_current = config.get("postgres_lib_dirs", default_lib)
    libs_current = config.get("postgres_libs", "libpq" if os.name == "nt" else "pq")

    config["postgres_include_dirs"] = prompt_with_default("Postgres include dirs", include_current)
    config["postgres_lib_dirs"] = prompt_with_default("Postgres library dirs", lib_current)
    config["postgres_libs"] = prompt_with_default("Postgres library names", libs_current)

    save_build_config(config)
    print("\nBuild configuration saved to .ember_build_config.json")
    input("Press Enter to continue...")


def compile_plugin_debug_build():
    """Compile plugin debug build using SCons, with optional postgres flags."""
    print("Compiling plugin debug build...\n")

    build_config = load_build_config()
    command = [sys.executable, "-m", "SCons", "compiledb=yes"]

    postgres_enabled = str(build_config.get("postgres_enabled", "no")).strip().lower() in {
        "yes",
        "true",
        "1",
    }
    if postgres_enabled:
        command.append("postgres_enabled=yes")

        include_dirs = str(build_config.get("postgres_include_dirs", "")).strip()
        lib_dirs = str(build_config.get("postgres_lib_dirs", "")).strip()
        libs = str(build_config.get("postgres_libs", "")).strip()

        if include_dirs:
            command.append(f"postgres_include_dirs={include_dirs}")
        if lib_dirs:
            command.append(f"postgres_lib_dirs={lib_dirs}")
        if libs:
            command.append(f"postgres_libs={libs}")

    print("Running:")
    print(" ".join(command))
    print("")

    result = subprocess.run(command, cwd=script_dir)
    if result.returncode == 0:
        if postgres_enabled and os.name == "nt":
            lib_dirs_value = str(build_config.get("postgres_lib_dirs", "")).strip()
            first_lib_dir = lib_dirs_value.split(";")[0].strip().strip('"') if lib_dirs_value else ""
            pg_bin_dir = os.path.join(os.path.dirname(first_lib_dir), "bin") if first_lib_dir else ""

            if pg_bin_dir and os.path.isdir(pg_bin_dir):
                destination_dirs = [
                    os.path.join(script_dir, "bin", "windows"),
                    os.path.join(script_dir, "test_project", "ember_plugin", "bin", "windows"),
                ]

                for destination in destination_dirs:
                    os.makedirs(destination, exist_ok=True)

                copied = 0
                for filename in os.listdir(pg_bin_dir):
                    if not filename.lower().endswith(".dll"):
                        continue

                    source_path = os.path.join(pg_bin_dir, filename)
                    for destination in destination_dirs:
                        shutil.copy2(source_path, os.path.join(destination, filename))
                    copied += 1

                if copied:
                    print(f"Copied {copied} PostgreSQL runtime DLL(s) into plugin bin folders.")

        print("Compilation finished successfully.")
        print("A debug build for your current OS and architecture was added to the bin folder.")
        print("The compile_commands.json file was also updated to improve IntelliSense support.")
    else:
        print("Compilation failed. See output above for details.")

    input("\nPress Enter to continue...")


def build_connection_string_from_config(config):
    """Build a Postgres connection string from config values."""
    required = ["host", "port", "database", "user", "password"]
    missing = [key for key in required if not config.get(key)]
    if missing:
        return None

    user = quote(str(config["user"]), safe="")
    password = quote(str(config["password"]), safe="")
    host = config["host"]
    port = config["port"]
    database = config["database"]
    sslmode = config.get("sslmode", "disable")

    return f"postgresql://{user}:{password}@{host}:{port}/{database}?sslmode={sslmode}"


def resolve_connection_string():
    """Resolve connection string from env var first, then local config."""
    env_connection = os.environ.get("EMBER_POSTGRES_URL", "").strip()
    if env_connection:
        return env_connection

    config = load_db_config()
    return build_connection_string_from_config(config)


def get_postgres_driver():
    """Return supported Postgres driver module if installed."""
    try:
        import psycopg  # type: ignore

        return "psycopg", psycopg
    except Exception:
        try:
            import psycopg2  # type: ignore

            return "psycopg2", psycopg2
        except Exception:
            return None, None


def quote_identifier(name):
    """Quote SQL identifier safely for CREATE DATABASE."""
    return '"' + str(name).replace('"', '""') + '"'


def create_database_if_missing():
    """Create configured target database if it does not already exist."""
    print("Creating configured database (if missing)...\n")

    config = load_db_config()
    required = ["host", "port", "database", "user", "password"]
    missing = [key for key in required if not config.get(key)]
    if missing:
        print("Missing DB connection settings in .ember_db_config.json")
        print("Configure DB parameters first (option 6).")
        input("\nPress Enter to continue...")
        return

    maintenance_db = config.get("maintenance_database", "postgres")
    admin_cfg = dict(config)
    admin_cfg["database"] = maintenance_db
    admin_connection = build_connection_string_from_config(admin_cfg)

    driver_name, driver = get_postgres_driver()
    if driver is None:
        print("ERROR: No supported Postgres driver found.")
        print("Use option 8 first, or install a driver manually.")
        input("\nPress Enter to continue...")
        return

    try:
        conn = driver.connect(admin_connection)
    except Exception as exc:
        print("ERROR: Could not connect to maintenance database.")
        print(f"Driver: {driver_name}")
        print(f"Database: {maintenance_db}")
        print(f"Reason: {exc}")
        input("\nPress Enter to continue...")
        return

    target_db = str(config["database"])
    try:
        conn.autocommit = True
        cur = conn.cursor()
        cur.execute("SELECT 1 FROM pg_database WHERE datname = %s", (target_db,))
        exists = cur.fetchone() is not None

        if exists:
            print(f"OK: Database '{target_db}' already exists.")
        else:
            cur.execute(f"CREATE DATABASE {quote_identifier(target_db)}")
            print(f"OK: Database '{target_db}' created successfully.")

        cur.close()
    except Exception as exc:
        print("ERROR: Failed to create database.")
        print(f"Reason: {exc}")
        print("Hint: The configured user likely needs CREATEDB privilege.")
    finally:
        conn.close()

    input("\nPress Enter to continue...")


def verify_postgres_driver():
    """Verify at least one supported Postgres Python driver is installed."""
    print("Verifying Postgres Python driver...\n")

    driver_name, driver = get_postgres_driver()
    driver_version = getattr(driver, "__version__", "unknown") if driver else "unknown"

    if driver_name:
        print(f"OK: Found driver '{driver_name}' (version: {driver_version}).")
    else:
        print("ERROR: No supported Postgres driver found.")
        print("Install one of:")
        print("  python -m pip install \"psycopg[binary]\"")
        print("  python -m pip install psycopg2-binary")

    input("\nPress Enter to continue...")


def verify_database_connection():
    """Verify DB connectivity using current env/config connection string."""
    print("Verifying database connection...\n")

    connection_string = resolve_connection_string()
    if not connection_string:
        print("Missing DB connection settings.")
        print("Set EMBER_POSTGRES_URL or configure DB parameters in option 6.")
        input("\nPress Enter to continue...")
        return

    driver_name, driver = get_postgres_driver()

    if driver is None:
        print("ERROR: No supported Postgres driver found.")
        print("Use option 8 first, or install a driver manually.")
        input("\nPress Enter to continue...")
        return

    try:
        conn = driver.connect(connection_string)
    except Exception as exc:
        print("ERROR: Database connection failed.")
        print(f"Driver: {driver_name}")
        print(f"Reason: {exc}")
        print("Hint: Verify host, port, database, user, password, and auth rules.")
        input("\nPress Enter to continue...")
        return

    try:
        conn.autocommit = True
        cur = conn.cursor()
        cur.execute("SELECT current_database(), current_user, version()")
        row = cur.fetchone()
        print("OK: Database connection successful.")
        if row:
            print(f"Database: {row[0]}")
            print(f"User: {row[1]}")
            print(f"Server: {str(row[2]).splitlines()[0]}")
        cur.close()
    except Exception as exc:
        print("ERROR: Connection opened but validation query failed.")
        print(f"Reason: {exc}")
    finally:
        conn.close()

    input("\nPress Enter to continue...")


def apply_postgres_migrations():
    """Run migration script with configured or env-provided DB connection."""
    connection_string = resolve_connection_string()

    if not connection_string:
        print("Missing DB connection settings.")
        print("Set EMBER_POSTGRES_URL or use menu option to configure DB parameters.")
        input("Press Enter to continue...")
        return

    run_tool_script("postgres_apply_migrations.py", ["--connection", connection_string])


def clear_screen():
    """Clear the terminal screen cross-platform."""
    os.system("cls" if os.name == "nt" else "clear")


def read_dont_touch():
    """Read the first and second lines from dont_touch.txt."""
    try:
        with open(os.path.join(script_dir, "dont_touch.txt"), "r") as file:
            lines = file.readlines()
            if len(lines) < 2:
                raise ValueError("dont_touch.txt does not have at least two lines")
            return lines[0].strip(), lines[1].strip()
    except (FileNotFoundError, IOError, ValueError):
        print(
            "Someone deleted or modified the dont_touch.txt file used for storing important data."
        )
        print(
            "You can't use the functionality anymore. You'll have to edit the appropriate files manually."
        )
        print("Check the scripts inside the tools folder for guidance.")
        sys.exit(1)


def display_start_screen():
    print("\n=== Godot C++ GDExtension Setup Tool By @realNikich ===\n")
    print(
        "Official GitHub Repository: https://github.com/nikoladevelops/godot-plus-plus"
    )
    print("Find Godot GDExtension Tutorials Here: https://youtube.com/@realNikich\n")
    input("Press any key to continue...")
    clear_screen()


def display_menu():
    """Display the main menu options."""
    clear_screen()

    first_line, second_line = read_dont_touch()

    print(f"Current Plugin Name: {first_line}")
    print(f"Current Targeted Godot Version: {second_line}\n")

    print("Core Setup Tools:")
    print("1. Change Godot Target Version")
    print("2. Change Build Profile")
    print("3. Rename Plugin")
    print("4. Compile Plugin Debug Build")
    print("5. Generate Missing XML Documentation Files")
    print("\nDatabase Maintenance:")
    print("6. Configure Postgres Database Parameters")
    print("7. Create Database If Missing")
    print("8. Verify Postgres Python Driver")
    print("9. Verify Database Connection")
    print("10. Apply Postgres Migrations")
    print("11. Configure Postgres Build Flags")
    print("Enter your choice (1-11), or 'q' to quit: ")


def run_tool_script(script_filename, args=None):
    """Run a script from the tools folder and handle errors/output."""
    script_path = os.path.join(script_dir, "tools", script_filename)
    command = [sys.executable, script_path]
    if args:
        command.extend(args)

    result = subprocess.run(command)

    if result.returncode != 0:
        print(result.stderr or "An error occurred.")
        input("Press Enter to continue...")


def handle_option(choice):
    """Handle the selected menu option."""
    clear_screen()
    script_map = {
        "1": "change_version.py",
        "2": "change_build_profile.py",
        "3": "renaming.py",
        "5": "generate_xml_docs.py",
    }

    if choice == "4":
        compile_plugin_debug_build()
        return

    if choice == "6":
        configure_database_parameters()
        return

    if choice == "7":
        create_database_if_missing()
        return

    if choice == "8":
        verify_postgres_driver()
        return

    if choice == "9":
        verify_database_connection()
        return

    if choice == "10":
        apply_postgres_migrations()
        return

    if choice == "11":
        configure_postgres_build_parameters()
        return

    script_name = script_map.get(choice)
    if script_name:
        run_tool_script(script_name)
    else:
        print("Invalid option.")
        input("Press Enter to continue...")


def main():
    """Main loop to display menu and handle user input."""
    display_start_screen()
    valid_choices = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11"}

    while True:
        display_menu()
        user_input = input().strip().lower()

        if user_input == "q":
            print("Quitting...")
            sys.exit(0)

        if user_input not in valid_choices:
            print("Invalid choice. Please enter a valid option or 'q' to quit.")
            input("Press Enter to continue...")
            continue

        handle_option(user_input)


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        print("\nQuitting...")
        sys.exit(0)
