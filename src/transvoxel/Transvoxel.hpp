#pragma once

#include <godot_cpp/variant/packed_vector3_array.hpp>
#include <godot_cpp/variant/packed_color_array.hpp>
#include <godot_cpp/variant/color.hpp>
#include <functional>

using namespace godot;

// Flat (non-indexed) triangle list with per-face normals and per-vertex colours.
// Passed back to the caller so they can assemble an ArrayMesh.
struct TransvoxelMeshData {
	PackedVector3Array vertices;
	PackedVector3Array normals;
	PackedColorArray   colors;
};

// extract_regular_cells
//
// Runs Transvoxel regular-cell (Marching Cubes topology) extraction over the
// voxel grid [0, size_x) × [0, size_y) × [0, size_z).  Produces a flat,
// non-indexed triangle list suitable for ConcavePolygonShape3D collision and
// flat-shaded rendering.
//
//   density_fn(x, y, z)        — scalar field value; callers may delegate
//                                 out-of-bounds coords to neighbouring chunks.
//   material_color_fn(x, y, z) — face colour for the cell rooted at (x, y, z).
//
// Phase 3 will add extract_transition_cells() to stitch LOD-boundary seams.
TransvoxelMeshData extract_regular_cells(
	int size_x, int size_y, int size_z,
	float iso_value,
	const std::function<float(int, int, int)>& density_fn,
	const std::function<Color(int, int, int)>&  material_color_fn
);
