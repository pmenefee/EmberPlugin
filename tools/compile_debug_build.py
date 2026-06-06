import subprocess
import sys
import os
import json
import shutil

# Paths
SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
PARENT_DIR = os.path.dirname(SCRIPT_DIR)
BUILD_CONFIG_PATH = os.path.join(PARENT_DIR, ".ember_build_config.json")

def clear_screen():
    os.system('cls' if os.name == 'nt' else 'clear')


def load_build_config():
    """Load optional build configuration from project root."""
    if not os.path.exists(BUILD_CONFIG_PATH):
        return {}

    try:
        with open(BUILD_CONFIG_PATH, "r", encoding="utf-8") as file:
            data = json.load(file)
            return data if isinstance(data, dict) else {}
    except (IOError, json.JSONDecodeError):
        return {}


def build_scons_command():
    """Build SCons command with optional postgres flags from build config."""
    build_config = load_build_config()
    command = [sys.executable, "-m", "SCons", "compiledb=yes"]

    postgres_enabled = str(build_config.get("postgres_enabled", "no")).strip().lower() in {
        "yes",
        "true",
        "1",
    }
    if not postgres_enabled:
        return command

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

    return command


def copy_postgres_runtime_dlls_if_enabled():
    """Copy PostgreSQL runtime DLLs next to plugin binaries for Godot editor loading."""
    build_config = load_build_config()
    postgres_enabled = str(build_config.get("postgres_enabled", "no")).strip().lower() in {
        "yes",
        "true",
        "1",
    }

    if not postgres_enabled or os.name != "nt":
        return

    lib_dirs = str(build_config.get("postgres_lib_dirs", "")).strip()
    if not lib_dirs:
        return

    first_lib_dir = lib_dirs.split(";")[0].strip().strip('"')
    if not first_lib_dir:
        return

    pg_root = os.path.dirname(first_lib_dir)
    pg_bin_dir = os.path.join(pg_root, "bin")
    if not os.path.isdir(pg_bin_dir):
        return

    destination_dirs = [
        os.path.join(PARENT_DIR, "bin", "windows"),
        os.path.join(PARENT_DIR, "test_project", "ember_plugin", "bin", "windows"),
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


def run_scons_build():
    """Run 'scons compiledb=yes' from the project root and show output in real-time."""
    try:
        command = build_scons_command()
        print("Running:")
        print(" ".join(command))
        print("")

        process = subprocess.Popen(
            command,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            universal_newlines=True,
            cwd=PARENT_DIR  # Run from root directory where SConstruct is
        )

        stdout_lines = []
        stderr_lines = []

        while True:
            output = process.stdout.readline()
            if output:
                print(output, end="")
                stdout_lines.append(output)
            elif process.poll() is not None:
                break

        remaining_out, remaining_err = process.communicate()
        if remaining_out:
            print(remaining_out, end="")
            stdout_lines.append(remaining_out)
        if remaining_err:
            stderr_lines.append(remaining_err)

        if process.returncode == 0:
            copy_postgres_runtime_dlls_if_enabled()
            print("\nCompilation finished successfully.")
            print("A debug build for your current OS and architecture was added to the bin folder.")
            print("The compile_commands.json file was also updated to improve IntelliSense support.")
        else:
            print("\nCompilation FAILED:")
            print(''.join(stderr_lines).strip() or "Unknown error occurred.")

    except FileNotFoundError:
        print("Error: Could not run SCons via Python. Verify Python and SCons installation.")
    except Exception as e:
        print(f"An unexpected error occurred: {e}")

    input("\nPress any key to continue...")


if __name__ == "__main__":
    clear_screen()
    run_scons_build()
