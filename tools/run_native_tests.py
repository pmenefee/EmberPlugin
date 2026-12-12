import argparse
import os
import subprocess
import sys
from typing import List


def repo_root() -> str:
    return os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def native_output_dir(root: str, configured_output: str) -> str:
    return os.path.join(root, configured_output)


def native_executable_path(output_dir: str) -> str:
    exe_name = "ember_native_tests.exe" if os.name == "nt" else "ember_native_tests"
    return os.path.join(output_dir, exe_name)


def run_build(root: str, output_dir: str) -> int:
    command = [
        sys.executable,
        "-m",
        "SCons",
        "-Q",
        "compiledb=yes",
        "-f",
        "tests/SConstruct",
        f"native_test_output_dir={output_dir.replace('\\', '/')}",
    ]

    print("Building native tests:")
    print(" ".join(command))

    result = subprocess.run(command, cwd=root)
    return result.returncode


def run_tests(executable: str, doctest_args: List[str]) -> int:
    command = [executable] + doctest_args

    print("\nRunning native tests:")
    print(" ".join(command))

    # The test binary is built with MSYS2 ucrt64 g++ (see tests/SConstruct).
    # Put that toolchain first on PATH so its runtime DLLs (libstdc++-6.dll)
    # win over older copies, e.g. Git's mingw64, which cause 0xC0000139.
    env = os.environ.copy()
    msys_bin_dir = r"C:\msys64\ucrt64\bin"
    if os.name == "nt" and os.path.isdir(msys_bin_dir):
        env["PATH"] = msys_bin_dir + os.pathsep + env.get("PATH", "")

    result = subprocess.run(command, env=env)
    return result.returncode


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Build and run EmberPlugin native doctest suite."
    )
    parser.add_argument(
        "--no-build",
        action="store_true",
        help="Skip SCons build and run existing test binary.",
    )
    parser.add_argument(
        "--output-dir",
        default="tests/bin",
        help="Native test output directory (relative to repo root).",
    )
    parser.add_argument(
        "doctest_args",
        nargs=argparse.REMAINDER,
        help="Arguments forwarded to doctest (prefix with --).",
    )
    return parser.parse_args()


def normalize_doctest_args(raw_args: List[str]) -> List[str]:
    if raw_args and raw_args[0] == "--":
        return raw_args[1:]
    return raw_args


def main() -> int:
    args = parse_args()
    root = repo_root()
    output_dir = native_output_dir(root, args.output_dir)
    executable = native_executable_path(output_dir)
    doctest_args = normalize_doctest_args(args.doctest_args)

    if not args.no_build:
        build_code = run_build(root, args.output_dir)
        if build_code != 0:
            print(f"\nFAIL: Native test build failed with code {build_code}.")
            return build_code

    if not os.path.exists(executable):
        print(f"\nFAIL: Test executable not found: {executable}")
        print("Run without --no-build to compile it first.")
        return 2

    test_code = run_tests(executable, doctest_args)
    if test_code == 0:
        print("\nPASS: Native tests completed successfully.")
    else:
        print(f"\nFAIL: Native tests failed with code {test_code}.")

    return test_code


if __name__ == "__main__":
    sys.exit(main())
