import os
import subprocess
import sys


def resolve_godot_executable() -> str:
    env_value = os.environ.get("GODOT_BIN", "").strip()
    if env_value:
        return env_value

    if os.name == "nt":
        candidates = [
            r"C:\\Program Files\\Godot\\Godot_v4.4-stable_win64.exe",
            r"C:\\Program Files\\Godot\\Godot_v4.4.1-stable_win64.exe",
        ]
        for candidate in candidates:
            if os.path.exists(candidate):
                return candidate

    return "godot"


def main() -> int:
    repo_root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    project_path = os.path.join(repo_root, "test_project")
    script_path = "res://tests/test_world_generator_recursion.gd"

    godot_bin = resolve_godot_executable()

    command = [
        godot_bin,
        "--headless",
        "--path",
        project_path,
        "--script",
        script_path,
    ]

    print("Running:")
    print(" ".join(command))

    try:
        result = subprocess.run(command, timeout=20)
    except FileNotFoundError:
        print("ERROR: Godot executable not found.")
        print("Set GODOT_BIN to your Godot executable path.")
        return 2
    except subprocess.TimeoutExpired:
        print("ERROR: Test timed out (possible recursion hang).")
        return 1

    if result.returncode == 0:
        print("PASS: Recursion regression test completed successfully.")
        return 0

    print(f"FAIL: Recursion regression test failed with code {result.returncode}.")
    return result.returncode


if __name__ == "__main__":
    sys.exit(main())
