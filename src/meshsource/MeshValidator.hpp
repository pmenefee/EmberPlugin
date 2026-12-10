#pragma once

// MeshValidator — advisory checks on a Terrain Mesh Set's triangle assembly.
// Pure C++ (no Godot types).  Nothing here rejects a set: the voxeliser relies on
// the assembly being watertight, so these checks exist to tell the author why
// Conversion (deformation) may classify solid and air incorrectly.

#include "MeshVoxeliser.hpp"

#include <cstddef>
#include <vector>

namespace ember::meshsource {

struct ValidationReport {
	// Edges used by an odd number of triangles: a closed surface has none.
	size_t open_edges = 0;
	// The subset of open_edges lying entirely in a chunk-border plane; these are
	// what adjacent chunk meshes produce when their boundary vertices do not
	// coincide (within the tolerance).
	size_t border_open_edges = 0;
	// Midpoints of up to max_samples open edges (sorted, so reports are stable).
	std::vector<Vec3f> samples;

	bool watertight() const { return open_edges == 0; }
};

// Welds vertices closer than `tolerance` (world units), then reports every edge
// that does not close up.
ValidationReport validate_assembly(const TriangleAssembly &assembly,
		float tolerance = 1e-3f, size_t max_samples = 8);

} // namespace ember::meshsource
