---
name: EmberPlugin Full Implementation Prompt
description: Multi-phase implementation prompt for EmberPlugin covering the skeleton foundation and the workflow behavior for metadata persistence and world generation.
---

# EmberPlugin Full Implementation Prompt

Implement Phase 1 and Phase 2 for EmberPlugin.

## Goal
Build the two-workflow foundation for EmberPlugin:
- World metadata persistence workflow
- Procedural world generation workflow

Keep the code beginner-safe, compile-safe, and easy to extend.

## Shared Constraints
- Keep existing `Terrain` and `Test` behavior unchanged unless a phase explicitly requires a change.
- Preserve the current namespaces:
  - `ember::world::meta`
  - `ember::world::gen`
  - `ember::bridge::nodes`
- Avoid `ember::godot::...` namespaces around GDCLASS types.
- Register new Godot-exposed classes in `src/register_types.cpp`.
- Keep wrappers thin and service logic isolated.

## Phase 1: Foundation
Create the namespace and folder skeleton, plus the minimal bridge/service classes.

### In Scope
- `src/world/meta`
- `src/world/gen`
- `src/godot/nodes`
- Minimal service classes with one `describe()` method each
- Minimal node wrappers with `GDCLASS`
- Godot method binding and class registration plumbing
- No-op or smoke-test methods for editor/runtime verification

### Required Files
- `src/world/meta/WorldMetadataService.hpp`
- `src/world/meta/WorldMetadataService.cpp`
- `src/world/gen/WorldGeneratorService.hpp`
- `src/world/gen/WorldGeneratorService.cpp`
- `src/godot/nodes/WorldMetadataNode.hpp`
- `src/godot/nodes/WorldMetadataNode.cpp`
- `src/godot/nodes/WorldGeneratorNode.hpp`
- `src/godot/nodes/WorldGeneratorNode.cpp`

### Phase 1 Requirements
1. Keep existing `Terrain` and `Test` behavior unchanged.
2. Service classes should expose a minimal `describe() -> godot::String` method.
3. Wrapper nodes should derive from `godot::Node`, use `GDCLASS`, and bind one smoke method each:
   - `ping_metadata()`
   - `ping_generator()`
4. The wrapper methods should return strings from their corresponding service `describe()` methods.
5. Register the new node classes in `src/register_types.cpp` without removing existing registrations.
6. Keep the implementation straightforward for a beginner.

## Phase 2: Workflow Behavior
Replace the placeholder logic with real workflow behavior while keeping the bridge classes thin.

### World Metadata Persistence
- Add the actual persistence path for world metadata.
- Introduce a storage-backed service layer, starting with Postgres-oriented data access.
- Add schema creation and migration handling in a safe, minimal form.
- Expose simple save/load operations through `WorldMetadataService`.
- Keep the Godot wrapper node focused on calling the service, not owning storage logic.

### Procedural World Generation
- Add real generation behavior to the world generation workflow.
- Keep the generation service independent from Godot node concerns.
- Expose the minimum methods needed to trigger or inspect generation from the wrapper node.
- Leave room for chunk generation or richer terrain generation later.

### Phase 2 Requirements
1. Preserve the phase 1 namespace and folder structure.
2. Expand the service classes with real behavior rather than moving logic into the node wrappers.
3. Keep the bridge nodes as thin editor/runtime entry points.
4. Update or extend documentation for any new public methods or properties.
5. Add or update smoke tests and validation steps to exercise the new behavior.

## Validation Checklist
1. The extension builds cleanly.
2. Godot loads the plugin and registers the classes.
3. The smoke methods still work after phase 1.
4. Phase 2 persistence and generation behavior are reachable from the wrapper nodes.
5. Existing scene and editor behavior remain stable.

## Notes
- If a phase needs to be split further, keep the phase boundaries explicit in this file so future work stays organized.
- Prefer small, explicit method bodies and minimal cross-layer coupling.
