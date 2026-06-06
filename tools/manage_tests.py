import os
import subprocess
import sys
from typing import List, Optional


SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
REPO_ROOT = os.path.dirname(SCRIPT_DIR)


def clear_screen() -> None:
    os.system("cls" if os.name == "nt" else "clear")


def pause() -> None:
    input("\nPress Enter to continue...")


def run_command(command: List[str], description: str) -> int:
    print(f"\n{description}")
    print("Running:")
    print(" ".join(command))
    print("")

    result = subprocess.run(command, cwd=REPO_ROOT)
    if result.returncode == 0:
        print("\nPASS")
    else:
        print(f"\nFAIL (exit code: {result.returncode})")
    return result.returncode


def run_native_tests(doctest_args: Optional[List[str]] = None, no_build: bool = False) -> int:
    command = [sys.executable, os.path.join("tools", "run_native_tests.py")]
    if no_build:
        command.append("--no-build")
    if doctest_args:
        command.append("--")
        command.extend(doctest_args)

    return run_command(command, "Native doctest run")


def run_recursion_test() -> int:
    command = [sys.executable, os.path.join("tools", "run_recursion_test.py")]
    return run_command(command, "Godot recursion regression test")


def run_all_tests() -> int:
    print("\nRunning full test workflow...\n")
    first = run_native_tests()
    second = run_recursion_test()

    if first == 0 and second == 0:
        print("\nOVERALL PASS")
        return 0

    print("\nOVERALL FAIL")
    return 1


def show_env_hint() -> None:
    print("\nEnvironment hints:")
    print("- Set GODOT_BIN to your Godot executable for recursion tests.")
    if os.name == "nt":
        print("  Example (PowerShell):")
        print('  $env:GODOT_BIN = "C:\\Path\\To\\Godot_v4.4-stable_win64.exe"')


def prompt_test_case_filter() -> List[str]:
    pattern = input("Enter doctest --test-case pattern (example: *non-recursive*): ").strip()
    if not pattern:
        return []
    return [f"--test-case={pattern}"]


def print_menu() -> None:
    print("=== EmberPlugin Test Manager ===")
    print("1) Native tests (build + run)")
    print("2) Native tests (run only, no build)")
    print("3) Native tests (list test cases)")
    print("4) Native tests (filtered by --test-case)")
    print("5) Godot recursion regression test")
    print("6) Run all tests (native + recursion)")
    print("7) Show environment hints")
    print("0) Exit")


def main() -> int:
    while True:
        clear_screen()
        print_menu()
        choice = input("\nChoose an option: ").strip()

        if choice == "1":
            run_native_tests()
            pause()
        elif choice == "2":
            run_native_tests(no_build=True)
            pause()
        elif choice == "3":
            run_native_tests(doctest_args=["--list-test-cases"], no_build=True)
            pause()
        elif choice == "4":
            args = prompt_test_case_filter()
            if not args:
                print("\nNo filter provided.")
            else:
                run_native_tests(doctest_args=args)
            pause()
        elif choice == "5":
            run_recursion_test()
            pause()
        elif choice == "6":
            run_all_tests()
            pause()
        elif choice == "7":
            show_env_hint()
            pause()
        elif choice == "0":
            print("Goodbye.")
            return 0
        else:
            print("\nInvalid selection.")
            pause()


if __name__ == "__main__":
    sys.exit(main())
