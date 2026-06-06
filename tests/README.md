# Native Tests

This folder contains doctest-based native unit tests for the EmberPlugin C++ layer.

## Workflow

Use this loop when adding/changing unit tests:

1. Add or update tests in `tests/native/*_test.cpp`.
2. Run the suite locally.
3. If needed, run a focused test case while iterating.
4. Run full suite again before commit.

## Add New Tests

1. Create a new file in `tests/native/` using the pattern `*_test.cpp`.
2. Include doctest and the code under test.
3. Add one or more `TEST_CASE` blocks.
4. Register the new file in `tests/SConstruct` under `native_test_sources`.
5. Run `python tools/run_native_tests.py` and confirm it passes.

Minimal example:

```cpp
#include "doctest.h"

#include "world/gen/WorldGeneratorAlgorithms.hpp"

TEST_CASE("Example: density payload has fixed size") {
	const auto payload = ember::world::gen::detail::build_density_payload_bytes(123, 0, 0, 0, 0);
	CHECK(payload.size() == ember::world::gen::detail::kChunkPreviewPayloadSize);
}
```

Notes:

- Keep `tests/native/doctest_main.cpp` as the only file that defines doctest main.
- Do not add `DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN` to new test files.
- Prefer pure helper/service logic in native tests. Use `test_project/tests/` for Godot runtime integration checks.

## Build + Run (recommended)
Run from the repository root:

```bash
python tools/run_native_tests.py
```

This command compiles `tests/SConstruct` and then runs the doctest executable.

## Focused run (fast iteration)

```bash
python tools/run_native_tests.py -- --test-case="*non-recursive*"
```

Other useful doctest args:

```bash
python tools/run_native_tests.py -- --list-test-cases
python tools/run_native_tests.py -- --success
```

## Build only (manual)

```bash
scons -Q -f tests/SConstruct
```

## Run only (manual)

Windows:

```bash
tests\\bin\\ember_native_tests.exe
```

Linux/macOS:

```bash
./tests/bin/ember_native_tests
```

## CI command

```bash
python tools/run_native_tests.py
```

## Output
The native test executable is written under `tests/bin/`.

## Scope
- Pure C++ helper logic
- Recursion-sensitive generator behavior
- Fast regression checks that do not require Godot editor startup
