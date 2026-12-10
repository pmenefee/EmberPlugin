#include "doctest.h"

#include "meshsource/MeshVoxeliser.hpp"

#include <cstdint>
#include <cmath>
#include <vector>

using namespace ember::meshsource;

namespace {

// Appends the 12 triangles of an axis-aligned box (world space).
void add_box(std::vector<Triangle> &out, Vec3f lo, Vec3f hi) {
	const Vec3f c[8] = {
		{ lo.x, lo.y, lo.z }, { hi.x, lo.y, lo.z }, { hi.x, lo.y, hi.z }, { lo.x, lo.y, hi.z },
		{ lo.x, hi.y, lo.z }, { hi.x, hi.y, lo.z }, { hi.x, hi.y, hi.z }, { lo.x, hi.y, hi.z },
	};
	const int quads[6][4] = {
		{ 0, 1, 2, 3 }, // bottom
		{ 4, 5, 6, 7 }, // top
		{ 0, 1, 5, 4 }, // -z
		{ 3, 2, 6, 7 }, // +z
		{ 0, 3, 7, 4 }, // -x
		{ 1, 2, 6, 5 }, // +x
	};
	for (const auto &q : quads) {
		out.push_back({ c[q[0]], c[q[1]], c[q[2]] });
		out.push_back({ c[q[0]], c[q[2]], c[q[3]] });
	}
}

// Splits world-space triangles into per-chunk, chunk-local meshes (by centroid)
// and loads them into an assembly, the way a Terrain Mesh Set would.
TriangleAssembly assemble(const std::vector<Triangle> &world, int chunk_size) {
	struct Key { int x, y, z; };
	std::vector<std::pair<Key, std::vector<Triangle>>> bins;
	for (const Triangle &t : world) {
		float cx = (t.a.x + t.b.x + t.c.x) / 3.0f;
		float cy = (t.a.y + t.b.y + t.c.y) / 3.0f;
		float cz = (t.a.z + t.b.z + t.c.z) / 3.0f;
		Key k = { (int)std::floor(cx / chunk_size), (int)std::floor(cy / chunk_size), (int)std::floor(cz / chunk_size) };
		std::vector<Triangle> *bin = nullptr;
		for (auto &b : bins) {
			if (b.first.x == k.x && b.first.y == k.y && b.first.z == k.z) { bin = &b.second; break; }
		}
		if (!bin) {
			bins.push_back({ k, {} });
			bin = &bins.back().second;
		}
		auto local = [&](Vec3f v) {
			return Vec3f{ v.x - k.x * chunk_size, v.y - k.y * chunk_size, v.z - k.z * chunk_size };
		};
		bin->push_back({ local(t.a), local(t.b), local(t.c) });
	}
	TriangleAssembly assembly(chunk_size);
	for (auto &b : bins) {
		assembly.add_chunk(b.first.x, b.first.y, b.first.z, b.second);
	}
	return assembly;
}

int count_solid(const std::vector<uint8_t> &d) {
	int n = 0;
	for (uint8_t v : d) {
		if (v == 255) ++n;
	}
	return n;
}

uint8_t at(const std::vector<uint8_t> &d, int size, int x, int y, int z) {
	return d[x + y * size + z * size * size];
}

} // namespace

TEST_CASE("Voxeliser: a closed box inside one chunk fills exactly its volume") {
	const int S = 16;
	std::vector<Triangle> tris;
	add_box(tris, { 4, 4, 4 }, { 12, 12, 12 });
	TriangleAssembly assembly = assemble(tris, S);

	std::vector<uint8_t> d = assembly.voxelize(0, 0, 0, S, S, S);
	REQUIRE(d.size() == (size_t)S * S * S);

	// Lattice points 4..11 are inside [4,12) on each axis -> 8^3 solid.
	CHECK(count_solid(d) == 8 * 8 * 8);
	CHECK(at(d, S, 8, 8, 8) == 255);
	CHECK(at(d, S, 4, 4, 4) == 255);
	CHECK(at(d, S, 11, 11, 11) == 255);
	CHECK(at(d, S, 12, 8, 8) == 0);  // on the +x face plane: outside
	CHECK(at(d, S, 8, 12, 8) == 0);  // top face plane (coplanar with lattice): outside
	CHECK(at(d, S, 3, 8, 8) == 0);
	CHECK(at(d, S, 0, 0, 0) == 0);
}

TEST_CASE("Voxeliser: points on a shared triangle edge are not double counted") {
	// The box's top and bottom quads are split along the x == z diagonal; lattice
	// points with x == z sit exactly on that shared edge in projection.
	const int S = 16;
	std::vector<Triangle> tris;
	add_box(tris, { 2, 2, 2 }, { 14, 14, 14 });
	TriangleAssembly assembly = assemble(tris, S);

	std::vector<uint8_t> d = assembly.voxelize(0, 0, 0, S, S, S);
	for (int i = 2; i < 14; ++i) {
		CHECK(at(d, S, i, 8, i) == 255);
	}
	CHECK(count_solid(d) == 12 * 12 * 12);
}

TEST_CASE("Voxeliser: a chunk with no triangles anywhere nearby is all air") {
	const int S = 8;
	std::vector<Triangle> tris;
	add_box(tris, { 1, 1, 1 }, { 7, 7, 7 });
	TriangleAssembly assembly = assemble(tris, S);

	std::vector<uint8_t> d = assembly.voxelize(5, 0, 5, S, S, S);
	CHECK(count_solid(d) == 0);

	TriangleAssembly empty(S);
	CHECK(count_solid(empty.voxelize(0, 0, 0, S, S, S)) == 0);
}

TEST_CASE("Voxeliser: a void crossing chunk borders is air, the rock around it is solid") {
	// 24^3 solid block built from 3x3x3 chunks of size 8, with an enclosed void
	// [4,20] x [4,20] x [4,20] that spans every chunk border on every axis.
	// The block's surface and the void's surface are two closed shells (the
	// assembly is watertight; no single chunk's mesh is).
	const int S = 8;
	std::vector<Triangle> tris;
	add_box(tris, { 0, 0, 0 }, { 24, 24, 24 });
	add_box(tris, { 4, 4, 4 }, { 20, 20, 20 });
	TriangleAssembly assembly = assemble(tris, S);

	// Middle chunk (1,1,1) is entirely inside the void: its own mesh holds no
	// triangles at all, so only neighbouring chunks' meshes can classify it.
	std::vector<uint8_t> mid = assembly.voxelize(1, 1, 1, S, S, S);
	CHECK(count_solid(mid) == 0);

	// Bottom-middle chunk (1,0,1): floor of the void at y=4 -> y 0..3 solid, 4..7 air.
	std::vector<uint8_t> low = assembly.voxelize(1, 0, 1, S, S, S);
	CHECK(at(low, S, 4, 1, 4) == 255);
	CHECK(at(low, S, 4, 3, 4) == 255);
	CHECK(at(low, S, 4, 4, 4) == 0);
	CHECK(at(low, S, 4, 7, 4) == 0);

	// Corner chunk (0,0,0): solid except the void's corner [4,8)^3.
	std::vector<uint8_t> corner = assembly.voxelize(0, 0, 0, S, S, S);
	CHECK(count_solid(corner) == S * S * S - 4 * 4 * 4);
	CHECK(at(corner, S, 5, 5, 5) == 0);
	CHECK(at(corner, S, 3, 5, 5) == 255);

	// Side chunk (0,1,1): wall of rock x 0..3, void x 4..7.
	std::vector<uint8_t> side = assembly.voxelize(0, 1, 1, S, S, S);
	CHECK(at(side, S, 2, 4, 4) == 255);
	CHECK(at(side, S, 5, 4, 4) == 0);
}

TEST_CASE("Voxeliser: a mesh that strays outside its chunk still affects the neighbouring column") {
	// One chunk (0,0,0) owns a box that extends into x in [4,12) although the
	// chunk is only 8 wide; the neighbouring column (1,0,0) must see it.
	const int S = 8;
	TriangleAssembly assembly(S);
	std::vector<Triangle> tris;
	add_box(tris, { 4, 2, 2 }, { 12, 6, 6 });
	assembly.add_chunk(0, 0, 0, tris);

	std::vector<uint8_t> right = assembly.voxelize(1, 0, 0, S, S, S);
	// World x 8..11 -> local x 0..3 inside the box for y,z in 2..5.
	CHECK(at(right, S, 1, 3, 3) == 255);
	CHECK(at(right, S, 5, 3, 3) == 0);
	CHECK(at(right, S, 1, 7, 3) == 0);
}

TEST_CASE("Voxeliser: depth is the distance up to the surface that closes the solid") {
	const int S = 16;
	std::vector<Triangle> tris;
	add_box(tris, { 4, 4, 4 }, { 12, 12, 12 });
	TriangleAssembly assembly = assemble(tris, S);

	std::vector<float> depth;
	std::vector<uint8_t> d = assembly.voxelize(0, 0, 0, S, S, S, &depth);
	REQUIRE(depth.size() == d.size());

	auto depth_at = [&](int x, int y, int z) { return depth[x + y * S + z * S * S]; };
	// Top voxel layer (y=11): the top face is ~1 unit above the sample point.
	CHECK(depth_at(8, 11, 8) == doctest::Approx(1.0f).epsilon(0.01));
	// Bottom voxel layer (y=4): ~8 units below the top face.
	CHECK(depth_at(8, 4, 8) == doctest::Approx(8.0f).epsilon(0.01));
	// Air has no depth.
	CHECK(depth_at(8, 12, 8) == 0.0f);
	CHECK(depth_at(0, 0, 0) == 0.0f);
}

TEST_CASE("Voxeliser: depth below a void's floor measures to the floor, across chunks") {
	const int S = 8;
	std::vector<Triangle> tris;
	add_box(tris, { 0, 0, 0 }, { 24, 24, 24 });
	add_box(tris, { 4, 4, 4 }, { 20, 20, 20 });
	TriangleAssembly assembly = assemble(tris, S);

	std::vector<float> depth;
	assembly.voxelize(1, 0, 1, S, S, S, &depth);
	// Rock at world y=3 sits ~1 below the void floor at y=4; at y=0 it is ~4 below.
	CHECK(depth[4 + 3 * S + 4 * S * S] == doctest::Approx(1.0f).epsilon(0.01));
	CHECK(depth[4 + 0 * S + 4 * S * S] == doctest::Approx(4.0f).epsilon(0.01));
}
