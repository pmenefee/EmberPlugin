#include "doctest.h"

#include "meshsource/MeshValidator.hpp"

#include <vector>

using namespace ember::meshsource;

namespace {

// Box faces as quads {a,b,c,d}; omit_face_x_* drops the -x / +x face so two halves
// can meet at a chunk border without a wall between them.
void add_box(std::vector<Triangle> &out, Vec3f lo, Vec3f hi, bool with_neg_x = true, bool with_pos_x = true) {
	const Vec3f c[8] = {
		{ lo.x, lo.y, lo.z }, { hi.x, lo.y, lo.z }, { hi.x, lo.y, hi.z }, { lo.x, lo.y, hi.z },
		{ lo.x, hi.y, lo.z }, { hi.x, hi.y, lo.z }, { hi.x, hi.y, hi.z }, { lo.x, hi.y, hi.z },
	};
	struct Quad { int i[4]; bool on; };
	const Quad quads[6] = {
		{ { 0, 1, 2, 3 }, true },
		{ { 4, 5, 6, 7 }, true },
		{ { 0, 1, 5, 4 }, true },
		{ { 3, 2, 6, 7 }, true },
		{ { 0, 3, 7, 4 }, with_neg_x },
		{ { 1, 2, 6, 5 }, with_pos_x },
	};
	for (const Quad &q : quads) {
		if (!q.on) continue;
		out.push_back({ c[q.i[0]], c[q.i[1]], c[q.i[2]] });
		out.push_back({ c[q.i[0]], c[q.i[2]], c[q.i[3]] });
	}
}

// Loads world-space triangles into an assembly as chunk (0,0,0)'s mesh; chunk
// membership does not matter for validation, only the union does.
TriangleAssembly assembly_of(const std::vector<Triangle> &tris, int chunk_size) {
	TriangleAssembly a(chunk_size);
	a.add_chunk(0, 0, 0, tris);
	return a;
}

} // namespace

TEST_CASE("Validator: a closed box is watertight") {
	std::vector<Triangle> tris;
	add_box(tris, { 2, 2, 2 }, { 6, 6, 6 });
	ValidationReport r = validate_assembly(assembly_of(tris, 8));
	CHECK(r.watertight());
	CHECK(r.open_edges == 0);
	CHECK(r.border_open_edges == 0);
	CHECK(r.samples.empty());
}

TEST_CASE("Validator: a missing triangle leaves open edges inside the chunk") {
	std::vector<Triangle> tris;
	add_box(tris, { 2, 2, 2 }, { 6, 6, 6 });
	tris.pop_back(); // drop one triangle of the +x face
	ValidationReport r = validate_assembly(assembly_of(tris, 8));
	CHECK_FALSE(r.watertight());
	CHECK(r.open_edges == 3);
	CHECK(r.border_open_edges == 0);
	CHECK(r.samples.size() == 3);
}

TEST_CASE("Validator: halves that meet at a chunk border with coincident vertices are watertight") {
	std::vector<Triangle> tris;
	add_box(tris, { 0, 0, 0 }, { 8, 8, 8 }, true, false);   // no +x face
	add_box(tris, { 8, 0, 0 }, { 16, 8, 8 }, false, true);  // no -x face
	ValidationReport r = validate_assembly(assembly_of(tris, 8));
	CHECK(r.watertight());
	CHECK(r.border_open_edges == 0);
}

TEST_CASE("Validator: halves whose border vertices do not coincide are reported as border mismatches") {
	std::vector<Triangle> tris;
	add_box(tris, { 0, 0, 0 }, { 8, 8, 8 }, true, false);
	add_box(tris, { 8, 0.05f, 0 }, { 16, 8.05f, 8 }, false, true); // shifted 0.05 on y
	ValidationReport r = validate_assembly(assembly_of(tris, 8));
	CHECK_FALSE(r.watertight());
	CHECK(r.open_edges > 0);
	CHECK(r.border_open_edges == r.open_edges);  // every open edge is on the x=8 border plane
	REQUIRE_FALSE(r.samples.empty());
	CHECK(r.samples[0].x == doctest::Approx(8.0f).epsilon(0.001));
}

TEST_CASE("Validator: a mismatch smaller than the tolerance is accepted") {
	std::vector<Triangle> tris;
	add_box(tris, { 0, 0, 0 }, { 8, 8, 8 }, true, false);
	add_box(tris, { 8, 0.0002f, 0 }, { 16, 8.0002f, 8 }, false, true);
	ValidationReport r = validate_assembly(assembly_of(tris, 8), 0.001f);
	CHECK(r.watertight());
}

TEST_CASE("Validator: an empty assembly is trivially watertight") {
	TriangleAssembly empty(8);
	CHECK(validate_assembly(empty).watertight());
}
