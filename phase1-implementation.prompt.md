# EmberPlugin Phase 1 Implementation Prompt

Implement only Phase 1 (namespace and folder skeleton) for EmberPlugin.

## Goal
Create a beginner-safe architecture foundation for two workflows:
- World metadata persistence workflow (future SQLite)
- Procedural world generation workflow

Do not implement workflow behavior yet.

## Scope
- In scope:
  - Namespace and folder skeleton
  - Minimal class skeletons (header/source)
  - Godot method binding and class registration plumbing
  - Build-safe, no-op methods for smoke testing
- Out of scope:
  - SQLite integration
  - schema/migrations
  - chunk generation logic
  - orchestration between workflows

## Namespace Structure
Use these namespaces:
- `ember::world::meta`
- `ember::world::gen`
- `ember::bridge::nodes`

Note: avoid `ember::godot::...` because it can collide with Godot C++ macro symbol resolution.

## Folder Structure
Create/maintain:
- `src/world/meta`
- `src/world/gen`
- `src/godot/nodes`

## Required Files
- `src/world/meta/WorldMetadataService.hpp`
- `src/world/meta/WorldMetadataService.cpp`
- `src/world/gen/WorldGeneratorService.hpp`
- `src/world/gen/WorldGeneratorService.cpp`
- `src/godot/nodes/WorldMetadataNode.hpp`
- `src/godot/nodes/WorldMetadataNode.cpp`
- `src/godot/nodes/WorldGeneratorNode.hpp`
- `src/godot/nodes/WorldGeneratorNode.cpp`

## Implementation Requirements
1. Keep existing `Terrain` and `Test` behavior unchanged.
2. Service classes should have one minimal method:
   - `describe() -> godot::String`
3. Wrapper node classes should:
   - derive from `godot::Node`
   - use `GDCLASS`
   - bind exactly one no-op/smoke method each:
     - `ping_metadata()`
     - `ping_generator()`
   - return strings from corresponding service `describe()` methods.
4. Register new node classes in `src/register_types.cpp` while preserving existing registrations.
5. Keep code simple and compile-safe for a C++ beginner.

## Validation Checklist
1. Project compiles with no new errors.
2. Plugin loads in Godot.
3. Existing Terrain behavior still works.
4. New classes are registered and instantiable.
5. Smoke methods return expected strings.

## Optional GDScript Smoke Test Pattern
Use runtime-safe instantiation:
- `ClassDB.instantiate("WorldMetadataNode")`
- `ClassDB.instantiate("WorldGeneratorNode")`

Call methods with `call("ping_metadata")` and `call("ping_generator")`.

## Coding Style Notes
- Follow existing repo style.
- Keep headers with `#pragma once`.
- Keep comments minimal and purposeful.
- Prefer tiny, explicit method bodies in this phase.

## See Also
For the combined phase 1 and phase 2 prompt, see [.github/prompts/emberplugin-full-implementation.prompt.md](.github/prompts/emberplugin-full-implementation.prompt.md).
