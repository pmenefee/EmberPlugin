#pragma once

// MeshVoxeliser — turns an assembly of authored chunk meshes into a binary
// density grid for any chunk.  Pure C++ (no Godot types) so it can be unit-tested
// natively and run on worker threads.
//
// Inside/outside is decided by parity: from each lattice point a ray is cast in +Y
// and the triangle crossings above the point are counted; an odd count means
// inside.  This requires the *assembly* (the union of every chunk's mesh) to be
// watertight; no single chunk's mesh has to be.  Because rays are tested against
// the triangles of every chunk in the same XZ column, a cave can cross any number
// of chunk borders.  Space with no triangles is air.
//
// Lattice points are sampled at integer chunk-local positions (the same lattice
// Marching Cubes reads), nudged by a fixed sub-voxel offset so that geometry lying
// exactly on the lattice (flat floors, shared triangle edges) never produces a
// tie.  Consequence: a lattice point lying exactly on a surface plane counts as
// being on the +X/+Y/+Z side of it.

#include <cstdint>
#include <unordered_map>
#include <vector>

namespace ember::meshsource {

struct Vec3f {
	float x = 0, y = 0, z = 0;
};

struct Triangle {
	Vec3f a, b, c;
};

class TriangleAssembly {
public:
	explicit TriangleAssembly(int chunk_size);

	// Adds the triangles of the mesh authored for chunk (cx, cy, cz).  Triangles
	// are in chunk-local space (0..chunk_size) and may stray outside the chunk.
	void add_chunk(int cx, int cy, int cz, const std::vector<Triangle> &local_triangles);

	// Binary density (0 = air, 255 = solid) for the lattice of chunk (cx, cy, cz),
	// laid out like Chunk's density_data: index = x + y*sx + z*sx*sy.
	//
	// If depth_out is given it is filled (same layout) with, for each solid point,
	// the distance up to the surface that closes the solid it sits in (its depth
	// below the surface, in world units); air points get 0.
	std::vector<uint8_t> voxelize(int cx, int cy, int cz, int sx, int sy, int sz,
			std::vector<float> *depth_out = nullptr) const;

	int chunk_size() const { return chunk_size_; }
	size_t triangle_count() const { return triangles_.size(); }
	// Every triangle in the assembly, in world space.
	const std::vector<Triangle> &triangles() const { return triangles_; }

private:
	// Appends the y of every triangle crossing the vertical line at (px, pz).
	void collect_hits(double px, double pz, std::vector<double> &hits) const;
	static uint64_t column_key(int colx, int colz);

	int chunk_size_;
	std::vector<Triangle> triangles_; // world space
	// (column x, column z) -> indices of triangles whose XZ bounds overlap that column
	std::unordered_map<uint64_t, std::vector<uint32_t>> columns_;
};

} // namespace ember::meshsource
