// Chunk.cpp
// Implements a single terrain chunk: voxel storage, Perlin-noise generation,
// Marching Cubes mesh extraction, collision shape construction, and debug
// normal visualisation.  A chunk is a Node3D that owns:
//   - density_data  : PackedByteArray  (0 = air, 255 = solid; isosurface at 127)
//   - material_data : PackedByteArray  (material enum per voxel → vertex colour)
//   - chunk_mesh    : MeshInstance3D   (visual geometry built by Marching Cubes)
//   - collision_body / collision_shape : physics representation matching the mesh
//   - debug_mesh    : MeshInstance3D   (optional per-triangle normal arrows)

#include "Chunk.hpp"
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/print_string.hpp>
#include <godot_cpp/classes/mesh.hpp>
#include <cmath>

using namespace godot;

// ---------------------------------------------------------------------------
// Lifecycle
// ---------------------------------------------------------------------------

void Chunk::_ready() {
	print_line("Chunk initialized at position (", chunk_pos_x, ", ", chunk_pos_y, ", ", chunk_pos_z, ")");

	// Build the StaticBody3D → CollisionShape3D hierarchy that physics needs.
	// These nodes must exist before generate_chunk_mesh() is called.
	collision_body = memnew(StaticBody3D);
	collision_body->set_name("CollisionBody");
	add_child(collision_body);

	collision_shape = memnew(CollisionShape3D);
	collision_shape->set_name("CollisionShape");
	collision_body->add_child(collision_shape);

	// Default standalone initialisation (used when a Chunk is placed directly
	// in a scene without going through the Terrain node).
	initialize_with_noise(12345);
	rebuild_mesh();

	print_line("Chunk mesh and collision generated with ", density_data.size(), " voxels");
}

// ---------------------------------------------------------------------------
// GDScript / editor bindings
// ---------------------------------------------------------------------------

void Chunk::_bind_methods() {
	// ---- Core methods ----
	ClassDB::bind_method(D_METHOD("generate_chunk_mesh"), &Chunk::generate_chunk_mesh);
	ClassDB::bind_method(D_METHOD("initialize_empty"),    &Chunk::initialize_empty);
	ClassDB::bind_method(D_METHOD("initialize_with_noise", "seed"), &Chunk::initialize_with_noise);
	ClassDB::bind_method(D_METHOD("rebuild_mesh"),        &Chunk::rebuild_mesh);

	// ---- Render material ----
	// Explicit cast needed for const getter returning a Ref<>.
	ClassDB::bind_method(D_METHOD("get_render_material"), (Ref<StandardMaterial3D>(Chunk::*)()const)&Chunk::get_render_material);
	ClassDB::bind_method(D_METHOD("set_render_material", "material"), &Chunk::set_render_material);
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "render_material", PROPERTY_HINT_RESOURCE_TYPE, "StandardMaterial3D"),
	             "set_render_material", "get_render_material");

	// ---- Chunk dimensions (voxels per axis) ----
	ClassDB::bind_method(D_METHOD("get_chunk_size_x"), &Chunk::get_chunk_size_x);
	ClassDB::bind_method(D_METHOD("set_chunk_size_x", "size"), &Chunk::set_chunk_size_x);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "chunk_size_x", PROPERTY_HINT_RANGE, "1,64,1"), "set_chunk_size_x", "get_chunk_size_x");

	ClassDB::bind_method(D_METHOD("get_chunk_size_y"), &Chunk::get_chunk_size_y);
	ClassDB::bind_method(D_METHOD("set_chunk_size_y", "size"), &Chunk::set_chunk_size_y);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "chunk_size_y", PROPERTY_HINT_RANGE, "1,64,1"), "set_chunk_size_y", "get_chunk_size_y");

	ClassDB::bind_method(D_METHOD("get_chunk_size_z"), &Chunk::get_chunk_size_z);
	ClassDB::bind_method(D_METHOD("set_chunk_size_z", "size"), &Chunk::set_chunk_size_z);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "chunk_size_z", PROPERTY_HINT_RANGE, "1,64,1"), "set_chunk_size_z", "get_chunk_size_z");

	// ---- Chunk position in chunk-grid coordinates (not world units) ----
	ClassDB::bind_method(D_METHOD("get_chunk_pos_x"), &Chunk::get_chunk_pos_x);
	ClassDB::bind_method(D_METHOD("set_chunk_pos_x", "pos"), &Chunk::set_chunk_pos_x);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "chunk_pos_x"), "set_chunk_pos_x", "get_chunk_pos_x");

	ClassDB::bind_method(D_METHOD("get_chunk_pos_y"), &Chunk::get_chunk_pos_y);
	ClassDB::bind_method(D_METHOD("set_chunk_pos_y", "pos"), &Chunk::set_chunk_pos_y);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "chunk_pos_y"), "set_chunk_pos_y", "get_chunk_pos_y");

	ClassDB::bind_method(D_METHOD("get_chunk_pos_z"), &Chunk::get_chunk_pos_z);
	ClassDB::bind_method(D_METHOD("set_chunk_pos_z", "pos"), &Chunk::set_chunk_pos_z);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "chunk_pos_z"), "set_chunk_pos_z", "get_chunk_pos_z");

	// ---- Raw voxel data ----
	ClassDB::bind_method(D_METHOD("get_density_data"), (PackedByteArray(Chunk::*)()const)&Chunk::get_density_data);
	ClassDB::bind_method(D_METHOD("set_density_data", "data"), &Chunk::set_density_data);
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_BYTE_ARRAY, "density_data"), "set_density_data", "get_density_data");

	ClassDB::bind_method(D_METHOD("get_material_data"), (PackedByteArray(Chunk::*)()const)&Chunk::get_material_data);
	ClassDB::bind_method(D_METHOD("set_material_data", "data"), &Chunk::set_material_data);
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_BYTE_ARRAY, "material_data"), "set_material_data", "get_material_data");

	// ---- Visualisation flags ----
	ClassDB::bind_method(D_METHOD("get_use_material_colors"), &Chunk::get_use_material_colors);
	ClassDB::bind_method(D_METHOD("set_use_material_colors", "use"), &Chunk::set_use_material_colors);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_material_colors"), "set_use_material_colors", "get_use_material_colors");

	// show_normals: when true, draws a coloured line per triangle showing its
	// stored normal (green = outward/correct, red = inward/wrong).
	ClassDB::bind_method(D_METHOD("get_show_normals"), &Chunk::get_show_normals);
	ClassDB::bind_method(D_METHOD("set_show_normals", "show"), &Chunk::set_show_normals);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "show_normals"), "set_show_normals", "get_show_normals");
}

// ---------------------------------------------------------------------------
// Voxel data access
// ---------------------------------------------------------------------------

// Flat 1-D index into density_data / material_data.
// Layout: x varies fastest, then y, then z.
int Chunk::get_voxel_index(int x, int y, int z) const {
	return x + y * chunk_size_x + z * chunk_size_x * chunk_size_y;
}

// Returns the raw density byte at (x,y,z).  Out-of-bounds returns 0 (air).
uint8_t Chunk::get_density(int x, int y, int z) const {
	if (x < 0 || x >= chunk_size_x || y < 0 || y >= chunk_size_y || z < 0 || z >= chunk_size_z) {
		return 0;
	}
	int idx = get_voxel_index(x, y, z);
	if (idx >= 0 && idx < density_data.size()) {
		return density_data[idx];
	}
	return 0;
}

// Returns the raw material byte at (x,y,z).  Out-of-bounds returns 0.
uint8_t Chunk::get_material(int x, int y, int z) const {
	if (x < 0 || x >= chunk_size_x || y < 0 || y >= chunk_size_y || z < 0 || z >= chunk_size_z) {
		return 0;
	}
	int idx = get_voxel_index(x, y, z);
	if (idx >= 0 && idx < material_data.size()) {
		return material_data[idx];
	}
	return 0;
}

void Chunk::set_density(int x, int y, int z, uint8_t value) {
	if (x < 0 || x >= chunk_size_x || y < 0 || y >= chunk_size_y || z < 0 || z >= chunk_size_z) {
		return;
	}
	int idx = get_voxel_index(x, y, z);
	if (idx >= 0 && idx < density_data.size()) {
		density_data[idx] = value;
	}
}

void Chunk::set_material(int x, int y, int z, uint8_t value) {
	if (x < 0 || x >= chunk_size_x || y < 0 || y >= chunk_size_y || z < 0 || z >= chunk_size_z) {
		return;
	}
	int idx = get_voxel_index(x, y, z);
	if (idx >= 0 && idx < material_data.size()) {
		material_data[idx] = value;
	}
}

// A voxel is "solid" when its density exceeds the isosurface threshold.
bool Chunk::is_solid(int x, int y, int z) const {
	return get_density(x, y, z) > 127;
}

// ---------------------------------------------------------------------------
// Neighbour management (used for inter-chunk face culling)
// ---------------------------------------------------------------------------

void Chunk::set_neighbor(NeighborDirection direction, Chunk *neighbor) {
	if (direction >= 0 && direction < 6) {
		neighbors[direction] = neighbor;
	}
}

// Returns true if the voxel at (nx, ny, nz) — which may lie in an adjacent
// chunk — is solid.  Used by the old face-builder; kept for compatibility.
bool Chunk::is_neighbor_solid(int nx, int ny, int nz) const {
	// Fast path: coordinates are within this chunk.
	if (nx >= 0 && nx < chunk_size_x &&
	    ny >= 0 && ny < chunk_size_y &&
	    nz >= 0 && nz < chunk_size_z) {
		return is_solid(nx, ny, nz);
	}

	// Map out-of-bounds coordinates to the appropriate neighbour chunk.
	Chunk *neighbor = nullptr;
	int local_x = nx, local_y = ny, local_z = nz;

	if (nx < 0) {
		neighbor = neighbors[NEIGHBOR_NEG_X];
		local_x  = chunk_size_x - 1;
	} else if (nx >= chunk_size_x) {
		neighbor = neighbors[NEIGHBOR_POS_X];
		local_x  = 0;
	} else if (ny < 0) {
		neighbor = neighbors[NEIGHBOR_NEG_Y];
		local_y  = chunk_size_y - 1;
	} else if (ny >= chunk_size_y) {
		neighbor = neighbors[NEIGHBOR_POS_Y];
		local_y  = 0;
	} else if (nz < 0) {
		neighbor = neighbors[NEIGHBOR_NEG_Z];
		local_z  = chunk_size_z - 1;
	} else if (nz >= chunk_size_z) {
		neighbor = neighbors[NEIGHBOR_POS_Z];
		local_z  = 0;
	}

	if (neighbor != nullptr) {
		return neighbor->is_solid(local_x, local_y, local_z);
	}

	// No neighbour means we are at the world boundary — treat as air so the
	// outermost chunk face is always rendered.
	return false;
}

// ---------------------------------------------------------------------------
// Mesh & collision generation
// ---------------------------------------------------------------------------

// Top-level entry point: (re)builds the visual mesh and collision shape.
void Chunk::generate_chunk_mesh() {
	// Create the MeshInstance3D on first call.
	if (chunk_mesh == nullptr) {
		chunk_mesh = memnew(MeshInstance3D);
		add_child(chunk_mesh);
	}

	Ref<ArrayMesh> mesh = build_mesh_from_voxels();
	chunk_mesh->set_mesh(mesh);

	// Rebuild the physics collision shape to match the new mesh.
	// The Marching Cubes mesh is non-indexed (every 3 consecutive vertices form
	// one triangle), so the vertex array can be passed directly as the face list
	// for ConcavePolygonShape3D.
	if (collision_shape != nullptr && mesh.is_valid() && mesh->get_surface_count() > 0) {
		Array surface_arrays = mesh->surface_get_arrays(0);
		PackedVector3Array vertices = surface_arrays[Mesh::ARRAY_VERTEX];
		if (vertices.size() > 0) {
			Ref<ConcavePolygonShape3D> shape;
			shape.instantiate();
			shape->set_faces(vertices);
			collision_shape->set_shape(shape);
		}
	}

	// Create and cache the vertex-colour material (white albedo so vertex colours
	// are displayed as-is).
	if (material.is_null()) {
		material.instantiate();
		material->set_albedo(Color(1.0f, 1.0f, 1.0f, 1.0f));
		material->set_shading_mode(BaseMaterial3D::SHADING_MODE_PER_PIXEL);
		material->set_cull_mode(BaseMaterial3D::CULL_BACK);
		material->set_flag(BaseMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR, true);
	}
	chunk_mesh->set_material_override(material);

	// ---- Debug normal visualisation ----
	// Create the debug MeshInstance3D once; afterwards just swap its mesh.
	if (debug_mesh == nullptr) {
		debug_mesh = memnew(MeshInstance3D);
		debug_mesh->set_name("DebugNormals");
		add_child(debug_mesh);

		// Unshaded, vertex-coloured material so arrow colours are always vivid.
		Ref<StandardMaterial3D> dbg_mat;
		dbg_mat.instantiate();
		dbg_mat->set_shading_mode(BaseMaterial3D::SHADING_MODE_UNSHADED);
		dbg_mat->set_flag(BaseMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR, true);
		debug_mesh->set_material_override(dbg_mat);
	}

	if (show_normals && mesh.is_valid() && mesh->get_surface_count() > 0) {
		Array surface_arrays = mesh->surface_get_arrays(0);
		PackedVector3Array verts = surface_arrays[Mesh::ARRAY_VERTEX];
		PackedVector3Array norms = surface_arrays[Mesh::ARRAY_NORMAL];
		if (verts.size() > 0 && norms.size() > 0) {
			debug_mesh->set_mesh(build_debug_normals_mesh(verts, norms));
		} else {
			debug_mesh->set_mesh(Ref<ArrayMesh>());
		}
	} else {
		// show_normals is off — clear the debug mesh without destroying the node.
		debug_mesh->set_mesh(Ref<ArrayMesh>());
	}
}

// ---------------------------------------------------------------------------
// Marching Cubes lookup tables  (Lorensen & Cline, 1987)
//
// Corner layout for a unit cell at grid position (x, y, z):
//
//     7 -------- 6
//    /|          /|     y
//   / |         / |     |
//  4 -------- 5   |     +-- x
//  |   3 ----|-- 2      /
//  |  /      |  /      z
//  | /       | /
//  0 -------- 1
//
//  Corner offsets  (cx, cy, cz):
//    0=(0,0,0)  1=(1,0,0)  2=(1,0,1)  3=(0,0,1)
//    4=(0,1,0)  5=(1,1,0)  6=(1,1,1)  7=(0,1,1)
//
//  Edges connect adjacent corners:
//    0: 0-1   1: 1-2   2: 2-3   3: 3-0   (bottom ring)
//    4: 4-5   5: 5-6   6: 6-7   7: 7-4   (top ring)
//    8: 0-4   9: 1-5  10: 2-6  11: 3-7   (vertical pillars)
//
//  Convention: a cube-index bit is SET when that corner's density > iso
//  (i.e., that corner is SOLID).  This is the complement of the original
//  Lorensen & Cline paper, which marks corners below the isovalue.
//
// ---------------------------------------------------------------------------

// mc_edge_table[cube_idx]: 12-bit mask — bit e is set when edge e is crossed
// by the isosurface for this corner configuration.
static const int mc_edge_table[256] = {
	0x000,0x109,0x203,0x30a,0x406,0x50f,0x605,0x70c,
	0x80c,0x905,0xa0f,0xb06,0xc0a,0xd03,0xe09,0xf00,
	0x190,0x099,0x393,0x29a,0x596,0x49f,0x795,0x69c,
	0x99c,0x895,0xb9f,0xa96,0xd9a,0xc93,0xf99,0xe90,
	0x230,0x339,0x033,0x13a,0x636,0x73f,0x435,0x53c,
	0xa3c,0xb35,0x83f,0x936,0xe3a,0xf33,0xc39,0xd30,
	0x3a0,0x2a9,0x1a3,0x0aa,0x7a6,0x6af,0x5a5,0x4ac,
	0xbac,0xaa5,0x9af,0x8a6,0xfaa,0xea3,0xda9,0xca0,
	0x460,0x569,0x663,0x76a,0x066,0x16f,0x265,0x36c,
	0xc6c,0xd65,0xe6f,0xf66,0x86a,0x963,0xa69,0xb60,
	0x5f0,0x4f9,0x7f3,0x6fa,0x1f6,0x0ff,0x3f5,0x2fc,
	0xdfc,0xcf5,0xfff,0xef6,0x9fa,0x8f3,0xbf9,0xaf0,
	0x650,0x759,0x453,0x55a,0x256,0x35f,0x055,0x15c,
	0xe5c,0xf55,0xc5f,0xd56,0xa5a,0xb53,0x859,0x950,
	0x7c0,0x6c9,0x5c3,0x4ca,0x3c6,0x2cf,0x1c5,0x0cc,
	0xfcc,0xec5,0xdcf,0xcc6,0xbca,0xac3,0x9c9,0x8c0,
	0x8c0,0x9c9,0xac3,0xbca,0xcc6,0xdcf,0xec5,0xfcc,
	0x0cc,0x1c5,0x2cf,0x3c6,0x4ca,0x5c3,0x6c9,0x7c0,
	0x950,0x859,0xb53,0xa5a,0xd56,0xc5f,0xf55,0xe5c,
	0x15c,0x055,0x35f,0x256,0x55a,0x453,0x759,0x650,
	0xaf0,0xbf9,0x8f3,0x9fa,0xef6,0xfff,0xcf5,0xdfc,
	0x2fc,0x3f5,0x0ff,0x1f6,0x6fa,0x7f3,0x4f9,0x5f0,
	0xb60,0xa69,0x963,0x86a,0xf66,0xe6f,0xd65,0xc6c,
	0x36c,0x265,0x16f,0x066,0x76a,0x663,0x569,0x460,
	0xca0,0xda9,0xea3,0xfaa,0x8a6,0x9af,0xaa5,0xbac,
	0x4ac,0x5a5,0x6af,0x7a6,0x0aa,0x1a3,0x2a9,0x3a0,
	0xd30,0xc39,0xf33,0xe3a,0x936,0x83f,0xb35,0xa3c,
	0x53c,0x435,0x73f,0x636,0x13a,0x033,0x339,0x230,
	0xe90,0xf99,0xc93,0xd9a,0xa96,0xb9f,0x895,0x99c,
	0x69c,0x795,0x49f,0x596,0x29a,0x393,0x099,0x190,
	0xf00,0xe09,0xd03,0xc0a,0xb06,0xa0f,0x905,0x80c,
	0x70c,0x605,0x50f,0x406,0x30a,0x203,0x109,0x000
};

// mc_tri_table[cube_idx]: up to 5 triangles encoded as edge-index triples,
// terminated by -1.  Each group of three values (e0, e1, e2) names the three
// cut edges whose interpolated midpoints form one triangle.
// Winding convention: the triangles are wound so that after the code reverses
// the vertex order (v0,v2,v1) the stored face normal points OUTWARD (toward air).
static const int mc_tri_table[256][16] = {
	{-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{0,8,3,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{0,1,9,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{1,8,3,9,8,1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{1,2,10,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{0,8,3,1,2,10,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{9,2,10,0,2,9,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{2,8,3,2,10,8,10,9,8,-1,-1,-1,-1,-1,-1,-1},
	{3,11,2,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{0,11,2,8,11,0,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{1,9,0,2,3,11,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{1,11,2,1,9,11,9,8,11,-1,-1,-1,-1,-1,-1,-1},
	{3,10,1,11,10,3,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{0,10,1,0,8,10,8,11,10,-1,-1,-1,-1,-1,-1,-1},
	{3,9,0,3,11,9,11,10,9,-1,-1,-1,-1,-1,-1,-1},
	{9,8,10,10,8,11,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{4,7,8,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{4,3,0,7,3,4,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{0,1,9,8,4,7,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{4,1,9,4,7,1,7,3,1,-1,-1,-1,-1,-1,-1,-1},
	{1,2,10,8,4,7,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{3,4,7,3,0,4,1,2,10,-1,-1,-1,-1,-1,-1,-1},
	{9,2,10,9,0,2,8,4,7,-1,-1,-1,-1,-1,-1,-1},
	{2,10,9,2,9,7,2,7,3,7,9,4,-1,-1,-1,-1},
	{8,4,7,3,11,2,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{11,4,7,11,2,4,2,0,4,-1,-1,-1,-1,-1,-1,-1},
	{9,0,1,8,4,7,2,3,11,-1,-1,-1,-1,-1,-1,-1},
	{4,7,11,9,4,11,9,11,2,9,2,1,-1,-1,-1,-1},
	{3,10,1,3,11,10,7,8,4,-1,-1,-1,-1,-1,-1,-1},
	{1,11,10,1,4,11,1,0,4,7,11,4,-1,-1,-1,-1},
	{4,7,8,9,0,11,9,11,10,11,0,3,-1,-1,-1,-1},
	{4,7,11,4,11,9,9,11,10,-1,-1,-1,-1,-1,-1,-1},
	{9,5,4,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{9,5,4,0,8,3,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{0,5,4,1,5,0,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{8,5,4,8,3,5,3,1,5,-1,-1,-1,-1,-1,-1,-1},
	{1,2,10,9,5,4,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{3,0,8,1,2,10,4,9,5,-1,-1,-1,-1,-1,-1,-1},
	{5,2,10,5,4,2,4,0,2,-1,-1,-1,-1,-1,-1,-1},
	{2,10,5,3,2,5,3,5,4,3,4,8,-1,-1,-1,-1},
	{9,5,4,2,3,11,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{0,11,2,0,8,11,4,9,5,-1,-1,-1,-1,-1,-1,-1},
	{0,5,4,0,1,5,2,3,11,-1,-1,-1,-1,-1,-1,-1},
	{2,1,5,2,5,8,2,8,11,4,8,5,-1,-1,-1,-1},
	{10,3,11,10,1,3,9,5,4,-1,-1,-1,-1,-1,-1,-1},
	{4,9,5,0,8,1,8,10,1,8,11,10,-1,-1,-1,-1},
	{5,4,0,5,0,11,5,11,10,11,0,3,-1,-1,-1,-1},
	{5,4,8,5,8,10,10,8,11,-1,-1,-1,-1,-1,-1,-1},
	{9,7,8,5,7,9,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{9,3,0,9,5,3,5,7,3,-1,-1,-1,-1,-1,-1,-1},
	{0,7,8,0,1,7,1,5,7,-1,-1,-1,-1,-1,-1,-1},
	{1,5,3,3,5,7,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{9,7,8,9,5,7,10,1,2,-1,-1,-1,-1,-1,-1,-1},
	{10,1,2,9,5,0,5,3,0,5,7,3,-1,-1,-1,-1},
	{8,0,2,8,2,5,8,5,7,10,5,2,-1,-1,-1,-1},
	{2,10,5,2,5,3,3,5,7,-1,-1,-1,-1,-1,-1,-1},
	{7,9,5,7,8,9,3,11,2,-1,-1,-1,-1,-1,-1,-1},
	{9,5,7,9,7,2,9,2,0,2,7,11,-1,-1,-1,-1},
	{2,3,11,0,1,8,1,7,8,1,5,7,-1,-1,-1,-1},
	{11,2,1,11,1,7,7,1,5,-1,-1,-1,-1,-1,-1,-1},
	{9,5,8,8,5,7,10,1,3,10,3,11,-1,-1,-1,-1},
	{5,7,0,5,0,9,7,11,0,1,0,10,11,10,0,-1},
	{11,10,0,11,0,3,10,5,0,8,0,7,5,7,0,-1},
	{11,10,5,7,11,5,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{10,6,5,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{0,8,3,5,10,6,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{9,0,1,5,10,6,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{1,8,3,1,9,8,5,10,6,-1,-1,-1,-1,-1,-1,-1},
	{1,6,5,2,6,1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{1,6,5,1,2,6,3,0,8,-1,-1,-1,-1,-1,-1,-1},
	{9,6,5,9,0,6,0,2,6,-1,-1,-1,-1,-1,-1,-1},
	{5,9,8,5,8,2,5,2,6,3,2,8,-1,-1,-1,-1},
	{2,3,11,10,6,5,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{11,0,8,11,2,0,10,6,5,-1,-1,-1,-1,-1,-1,-1},
	{0,1,9,2,3,11,5,10,6,-1,-1,-1,-1,-1,-1,-1},
	{5,10,6,1,9,2,9,11,2,9,8,11,-1,-1,-1,-1},
	{6,3,11,6,5,3,5,1,3,-1,-1,-1,-1,-1,-1,-1},
	{0,8,11,0,11,5,0,5,1,5,11,6,-1,-1,-1,-1},
	{3,11,6,0,3,6,0,6,5,0,5,9,-1,-1,-1,-1},
	{6,5,9,6,9,11,11,9,8,-1,-1,-1,-1,-1,-1,-1},
	{5,10,6,4,7,8,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{4,3,0,4,7,3,6,5,10,-1,-1,-1,-1,-1,-1,-1},
	{1,9,0,5,10,6,8,4,7,-1,-1,-1,-1,-1,-1,-1},
	{10,6,5,1,9,7,1,7,3,7,9,4,-1,-1,-1,-1},
	{6,1,2,6,5,1,4,7,8,-1,-1,-1,-1,-1,-1,-1},
	{1,2,5,5,2,6,3,0,4,3,4,7,-1,-1,-1,-1},
	{8,4,7,9,0,5,0,6,5,0,2,6,-1,-1,-1,-1},
	{7,3,9,7,9,4,3,2,9,5,9,6,2,6,9,-1},
	{3,11,2,7,8,4,10,6,5,-1,-1,-1,-1,-1,-1,-1},
	{5,10,6,4,7,2,4,2,0,2,7,11,-1,-1,-1,-1},
	{0,1,9,4,7,8,2,3,11,5,10,6,-1,-1,-1,-1},
	{9,2,1,9,11,2,9,4,11,7,11,4,5,10,6,-1},
	{8,4,7,3,11,5,3,5,1,5,11,6,-1,-1,-1,-1},
	{5,1,11,5,11,6,1,0,11,7,11,4,0,4,11,-1},
	{0,5,9,0,6,5,0,3,6,11,6,3,8,4,7,-1},
	{6,5,9,6,9,11,4,7,9,7,11,9,-1,-1,-1,-1},
	{10,4,9,6,4,10,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{4,10,6,4,9,10,0,8,3,-1,-1,-1,-1,-1,-1,-1},
	{10,0,1,10,6,0,6,4,0,-1,-1,-1,-1,-1,-1,-1},
	{8,3,1,8,1,6,8,6,4,6,1,10,-1,-1,-1,-1},
	{1,4,9,1,2,4,2,6,4,-1,-1,-1,-1,-1,-1,-1},
	{3,0,8,1,2,9,2,4,9,2,6,4,-1,-1,-1,-1},
	{0,2,4,4,2,6,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{8,3,2,8,2,4,4,2,6,-1,-1,-1,-1,-1,-1,-1},
	{10,4,9,10,6,4,11,2,3,-1,-1,-1,-1,-1,-1,-1},
	{0,8,2,2,8,11,4,9,10,4,10,6,-1,-1,-1,-1},
	{3,11,2,0,1,6,0,6,4,6,1,10,-1,-1,-1,-1},
	{6,4,1,6,1,10,4,8,1,2,1,11,8,11,1,-1},
	{9,6,4,9,3,6,9,1,3,11,6,3,-1,-1,-1,-1},
	{8,11,1,8,1,0,11,6,1,9,1,4,6,4,1,-1},
	{3,11,6,3,6,0,0,6,4,-1,-1,-1,-1,-1,-1,-1},
	{6,4,8,11,6,8,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{7,10,6,7,8,10,8,9,10,-1,-1,-1,-1,-1,-1,-1},
	{0,7,3,0,10,7,0,9,10,6,7,10,-1,-1,-1,-1},
	{10,6,7,1,10,7,1,7,8,1,8,0,-1,-1,-1,-1},
	{10,6,7,10,7,1,1,7,3,-1,-1,-1,-1,-1,-1,-1},
	{1,2,6,1,6,8,1,8,9,8,6,7,-1,-1,-1,-1},
	{2,6,9,2,9,1,6,7,9,0,9,3,7,3,9,-1},
	{7,8,0,7,0,6,6,0,2,-1,-1,-1,-1,-1,-1,-1},
	{7,3,2,6,7,2,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{2,3,11,10,6,8,10,8,9,8,6,7,-1,-1,-1,-1},
	{2,0,7,2,7,11,0,9,7,6,7,10,9,10,7,-1},
	{1,8,0,1,7,8,1,10,7,6,7,10,2,3,11,-1},
	{11,2,1,11,1,7,10,6,1,6,7,1,-1,-1,-1,-1},
	{8,9,6,8,6,7,9,1,6,11,6,3,1,3,6,-1},
	{0,9,1,11,6,7,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{7,8,0,7,0,6,3,11,0,11,6,0,-1,-1,-1,-1},
	{7,11,6,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{7,6,11,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{3,0,8,11,7,6,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{0,1,9,11,7,6,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{8,1,9,8,3,1,11,7,6,-1,-1,-1,-1,-1,-1,-1},
	{10,1,2,6,11,7,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{1,2,10,3,0,8,6,11,7,-1,-1,-1,-1,-1,-1,-1},
	{2,9,0,2,10,9,6,11,7,-1,-1,-1,-1,-1,-1,-1},
	{6,11,7,2,10,3,10,8,3,10,9,8,-1,-1,-1,-1},
	{7,2,3,6,2,7,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{7,0,8,7,6,0,6,2,0,-1,-1,-1,-1,-1,-1,-1},
	{2,7,6,2,3,7,0,1,9,-1,-1,-1,-1,-1,-1,-1},
	{1,6,2,1,8,6,1,9,8,8,7,6,-1,-1,-1,-1},
	{10,7,6,10,1,7,1,3,7,-1,-1,-1,-1,-1,-1,-1},
	{10,7,6,1,7,10,1,8,7,1,0,8,-1,-1,-1,-1},
	{0,3,7,0,7,10,0,10,9,6,10,7,-1,-1,-1,-1},
	{7,6,10,7,10,8,8,10,9,-1,-1,-1,-1,-1,-1,-1},
	{6,8,4,11,8,6,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{3,6,11,3,0,6,0,4,6,-1,-1,-1,-1,-1,-1,-1},
	{8,6,11,8,4,6,9,0,1,-1,-1,-1,-1,-1,-1,-1},
	{9,4,6,9,6,3,9,3,1,11,3,6,-1,-1,-1,-1},
	{6,8,4,6,11,8,2,10,1,-1,-1,-1,-1,-1,-1,-1},
	{1,2,10,3,0,11,0,6,11,0,4,6,-1,-1,-1,-1},
	{4,11,8,4,6,11,0,2,9,2,10,9,-1,-1,-1,-1},
	{10,9,3,10,3,2,9,4,3,11,3,6,4,6,3,-1},
	{8,2,3,8,4,2,4,6,2,-1,-1,-1,-1,-1,-1,-1},
	{0,4,2,4,6,2,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{1,9,0,2,3,4,2,4,6,4,3,8,-1,-1,-1,-1},
	{1,9,4,1,4,2,2,4,6,-1,-1,-1,-1,-1,-1,-1},
	{8,1,3,8,6,1,8,4,6,6,10,1,-1,-1,-1,-1},
	{10,1,0,10,0,6,6,0,4,-1,-1,-1,-1,-1,-1,-1},
	{4,6,3,4,3,8,6,10,3,0,3,9,10,9,3,-1},
	{10,9,4,6,10,4,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{4,9,5,7,6,11,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{0,8,3,4,9,5,11,7,6,-1,-1,-1,-1,-1,-1,-1},
	{5,0,1,5,4,0,7,6,11,-1,-1,-1,-1,-1,-1,-1},
	{11,7,6,8,3,4,3,5,4,3,1,5,-1,-1,-1,-1},
	{9,5,4,10,1,2,7,6,11,-1,-1,-1,-1,-1,-1,-1},
	{6,11,7,1,2,10,0,8,3,4,9,5,-1,-1,-1,-1},
	{7,6,11,5,4,10,4,2,10,4,0,2,-1,-1,-1,-1},
	{3,4,8,3,5,4,3,2,5,10,5,2,11,7,6,-1},
	{7,2,3,7,6,2,5,4,9,-1,-1,-1,-1,-1,-1,-1},
	{9,5,4,0,8,6,0,6,2,6,8,7,-1,-1,-1,-1},
	{3,6,2,3,7,6,1,5,0,5,4,0,-1,-1,-1,-1},
	{6,2,8,6,8,7,2,1,8,4,8,5,1,5,8,-1},
	{9,5,4,10,1,6,1,7,6,1,3,7,-1,-1,-1,-1},
	{1,6,10,1,7,6,1,0,7,8,7,0,9,5,4,-1},
	{4,0,10,4,10,5,0,3,10,6,10,7,3,7,10,-1},
	{7,6,10,7,10,8,5,4,10,4,8,10,-1,-1,-1,-1},
	{6,9,5,6,11,9,11,8,9,-1,-1,-1,-1,-1,-1,-1},
	{3,6,11,0,6,3,0,5,6,0,9,5,-1,-1,-1,-1},
	{0,11,8,0,5,11,0,1,5,5,6,11,-1,-1,-1,-1},
	{6,11,3,6,3,5,5,3,1,-1,-1,-1,-1,-1,-1,-1},
	{1,2,10,9,5,11,9,11,8,11,5,6,-1,-1,-1,-1},
	{0,11,3,0,6,11,0,9,6,5,6,9,1,2,10,-1},
	{11,8,5,11,5,6,8,0,5,10,5,2,0,2,5,-1},
	{6,11,3,6,3,5,2,10,3,10,5,3,-1,-1,-1,-1},
	{5,8,9,5,2,8,5,6,2,3,8,2,-1,-1,-1,-1},
	{9,5,6,9,6,0,0,6,2,-1,-1,-1,-1,-1,-1,-1},
	{1,5,8,1,8,0,5,6,8,3,8,2,6,2,8,-1},
	{1,5,6,2,1,6,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{1,3,6,1,6,10,3,8,6,5,6,9,8,9,6,-1},
	{10,1,0,10,0,6,9,5,0,5,6,0,-1,-1,-1,-1},
	{0,3,8,5,6,10,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{10,5,6,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{11,5,10,7,5,11,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{11,5,10,11,7,5,8,3,0,-1,-1,-1,-1,-1,-1,-1},
	{5,11,7,5,10,11,1,9,0,-1,-1,-1,-1,-1,-1,-1},
	{10,7,5,10,11,7,9,8,1,8,3,1,-1,-1,-1,-1},
	{11,1,2,11,7,1,7,5,1,-1,-1,-1,-1,-1,-1,-1},
	{0,8,3,1,2,7,1,7,5,7,2,11,-1,-1,-1,-1},
	{9,7,5,9,2,7,9,0,2,2,11,7,-1,-1,-1,-1},
	{7,5,2,7,2,11,5,9,2,3,2,8,9,8,2,-1},
	{2,5,10,2,3,5,3,7,5,-1,-1,-1,-1,-1,-1,-1},
	{8,2,0,8,5,2,8,7,5,10,2,5,-1,-1,-1,-1},
	{9,0,1,2,3,10,3,5,10,3,7,5,-1,-1,-1,-1},
	// config 203 (0xCB): solid corners 0,1,3,6,7 — cut edges 1,2,5,7,8,9,10
	// 7-sided polygon fan-triangulated from edge 8.
	{8,7,5,8,5,10,8,10,2,8,2,1,8,1,9,-1},
	// config 204 (0xCC): solid corners 2,3,6,7 (z=1 slab) — cut edges 1,3,5,7
	// Rectangle at z≈0.5 split into two triangles.
	{3,5,1,7,5,3,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{0,8,7,0,7,1,1,7,5,-1,-1,-1,-1,-1,-1,-1},
	{9,0,3,9,3,5,5,3,7,-1,-1,-1,-1,-1,-1,-1},
	{9,8,7,5,9,7,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{5,8,4,5,10,8,10,11,8,-1,-1,-1,-1,-1,-1,-1},
	{5,0,4,5,11,0,5,10,11,11,3,0,-1,-1,-1,-1},
	{0,1,9,8,4,10,8,10,11,10,4,5,-1,-1,-1,-1},
	{10,11,4,10,4,5,11,3,4,9,4,1,3,1,4,-1},
	{2,5,1,2,8,5,2,11,8,4,5,8,-1,-1,-1,-1},
	{0,4,11,0,11,3,4,5,11,2,11,1,5,1,11,-1},
	{0,2,5,0,5,9,2,11,5,4,5,8,11,8,5,-1},
	{9,4,5,2,11,3,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{2,5,10,3,5,2,3,4,5,3,8,4,-1,-1,-1,-1},
	{5,10,2,5,2,4,4,2,0,-1,-1,-1,-1,-1,-1,-1},
	{3,10,2,3,5,10,3,8,5,4,5,8,0,1,9,-1},
	{5,10,2,5,2,4,1,9,2,9,4,2,-1,-1,-1,-1},
	{8,4,5,8,5,3,3,5,1,-1,-1,-1,-1,-1,-1,-1},
	{0,4,5,1,0,5,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{8,4,5,8,5,3,9,0,5,0,3,5,-1,-1,-1,-1},
	{9,4,5,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{4,11,7,4,9,11,9,10,11,-1,-1,-1,-1,-1,-1,-1},
	{0,8,3,4,9,7,9,11,7,9,10,11,-1,-1,-1,-1},
	{1,10,11,1,11,4,1,4,0,7,4,11,-1,-1,-1,-1},
	{3,1,4,3,4,8,1,10,4,7,4,11,10,11,4,-1},
	{4,11,7,9,11,4,9,2,11,9,1,2,-1,-1,-1,-1},
	{9,7,4,9,11,7,9,1,11,2,11,1,0,8,3,-1},
	{11,7,4,11,4,2,2,4,0,-1,-1,-1,-1,-1,-1,-1},
	{11,7,4,11,4,2,8,3,4,3,2,4,-1,-1,-1,-1},
	{2,9,10,2,7,9,2,3,7,7,4,9,-1,-1,-1,-1},
	{9,10,7,9,7,4,10,2,7,8,7,0,2,0,7,-1},
	{3,7,10,3,10,2,7,4,10,1,10,0,4,0,10,-1},
	{1,10,2,8,7,4,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{4,9,1,4,1,7,7,1,3,-1,-1,-1,-1,-1,-1,-1},
	{4,9,1,4,1,7,0,8,1,8,7,1,-1,-1,-1,-1},
	{4,0,3,7,4,3,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{4,8,7,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{9,10,8,10,11,8,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{3,0,9,3,9,11,11,9,10,-1,-1,-1,-1,-1,-1,-1},
	{0,1,10,0,10,8,8,10,11,-1,-1,-1,-1,-1,-1,-1},
	{3,1,10,11,3,10,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{1,2,11,1,11,9,9,11,8,-1,-1,-1,-1,-1,-1,-1},
	{3,0,9,3,9,11,1,2,9,2,11,9,-1,-1,-1,-1},
	{0,2,11,8,0,11,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{3,2,11,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{2,3,8,2,8,10,10,8,9,-1,-1,-1,-1,-1,-1,-1},
	{9,10,2,0,9,2,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{2,3,8,2,8,10,0,1,8,1,10,8,-1,-1,-1,-1},
	{1,10,2,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{1,3,8,9,1,8,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{0,9,1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{0,3,8,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
	{-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1}
};

// ---------------------------------------------------------------------------
// Marching Cubes helpers
// ---------------------------------------------------------------------------

// Returns the density at (x,y,z), transparently crossing chunk boundaries.
//
// Single-axis out-of-bounds: queries the appropriate face-neighbour chunk so
// that the isosurface is seamless across boundaries.
//
// Multi-axis out-of-bounds (chunk edge/corner): clamped to the nearest valid
// voxel.  This is critical — a naïve single-axis neighbour lookup for a
// multi-axis position would pass a still-out-of-bounds coordinate into the
// neighbour, which would return 0 (air) and produce phantom pillar geometry
// at every chunk seam corner.
float Chunk::get_density_extended(int x, int y, int z) const {
	// Fast path: within this chunk.
	if (x >= 0 && x < chunk_size_x &&
	    y >= 0 && y < chunk_size_y &&
	    z >= 0 && z < chunk_size_z) {
		return (float)density_data[get_voxel_index(x, y, z)];
	}

	bool ox = (x < 0 || x >= chunk_size_x);
	bool oy = (y < 0 || y >= chunk_size_y);
	bool oz = (z < 0 || z >= chunk_size_z);

	if ((int)ox + (int)oy + (int)oz == 1) {
		// Exactly one axis out of bounds — safe to delegate to the face neighbour.
		Chunk *nb = nullptr;
		int lx = x, ly = y, lz = z;
		if (ox) {
			if (x < 0) { nb = neighbors[NEIGHBOR_NEG_X]; lx = chunk_size_x + x; }
			else       { nb = neighbors[NEIGHBOR_POS_X]; lx = x - chunk_size_x; }
		} else if (oy) {
			if (y < 0) { nb = neighbors[NEIGHBOR_NEG_Y]; ly = chunk_size_y + y; }
			else       { nb = neighbors[NEIGHBOR_POS_Y]; ly = y - chunk_size_y; }
		} else {
			if (z < 0) { nb = neighbors[NEIGHBOR_NEG_Z]; lz = chunk_size_z + z; }
			else       { nb = neighbors[NEIGHBOR_POS_Z]; lz = z - chunk_size_z; }
		}
		if (nb) return (float)nb->get_density(lx, ly, lz);
	}

	// Multi-axis out-of-bounds, or a face-neighbour is missing: clamp to the
	// nearest interior voxel so no artificial surface is generated at the boundary.
	int cx = std::max(0, std::min(chunk_size_x - 1, x));
	int cy = std::max(0, std::min(chunk_size_y - 1, y));
	int cz = std::max(0, std::min(chunk_size_z - 1, z));
	return (float)density_data[get_voxel_index(cx, cy, cz)];
}

// Returns the most common solid material among the 8 corners of the 2×2×2 cell
// rooted at (x, y, z).  Used to assign vertex colour to Marching Cubes triangles.
uint8_t Chunk::get_dominant_material(int x, int y, int z) const {
	int counts[5] = {0, 0, 0, 0, 0};
	const int dx[8] = {0,1,1,0,0,1,1,0};
	const int dy[8] = {0,0,0,0,1,1,1,1};
	const int dz[8] = {0,0,1,1,0,0,1,1};

	for (int i = 0; i < 8; ++i) {
		int cx = x + dx[i], cy = y + dy[i], cz = z + dz[i];
		if (cx >= 0 && cx < chunk_size_x &&
		    cy >= 0 && cy < chunk_size_y &&
		    cz >= 0 && cz < chunk_size_z) {
			uint8_t mat = get_material(cx, cy, cz);
			if (mat < 5) counts[mat]++;
		}
	}

	// Find the highest-count material (skip material 0 = air).
	uint8_t best = 1;
	for (int m = 1; m < 5; ++m) {
		if (counts[m] > counts[best]) best = (uint8_t)m;
	}
	return best;
}

// Linearly interpolates a point on an edge where the isosurface crosses.
// Handles degenerate cases where both endpoints have nearly equal density.
static Vector3 mc_interp(float iso, Vector3 p1, Vector3 p2, float v1, float v2) {
	if (std::abs(v2 - v1) < 1e-6f) return (p1 + p2) * 0.5f;
	float t = (iso - v1) / (v2 - v1);
	t = std::max(0.0f, std::min(1.0f, t));
	return p1 + t * (p2 - p1);
}

// ---------------------------------------------------------------------------
// Marching Cubes mesh builder
// ---------------------------------------------------------------------------

// Extracts a smooth isosurface from density_data using Marching Cubes.
// Returns a non-indexed ArrayMesh (every 3 vertices = 1 flat-shaded triangle).
//
// Winding convention:
//   Triangles from mc_tri_table are emitted as (v0, v2, v1) — i.e. the second
//   and third vertices are swapped.  The stored normal is computed as
//   (v1-v0)×(v2-v0), which — combined with the winding reversal — results in:
//     • Correct GPU face culling (surface visible from outside/above).
//     • Stored normals pointing outward toward air (correct for lighting).
Ref<ArrayMesh> Chunk::build_mesh_from_voxels() {
	PackedVector3Array vertices;
	PackedVector3Array normals;
	PackedColorArray   colors;

	const float iso = 127.0f; // density values above this threshold are solid

	// Corner offsets within a unit cell — index order matches the cube diagram
	// in the lookup-table header comment above.
	static const int cx[8] = {0,1,1,0,0,1,1,0};
	static const int cy[8] = {0,0,0,0,1,1,1,1};
	static const int cz[8] = {0,0,1,1,0,0,1,1};

	// Each edge is defined by the indices of its two endpoint corners.
	static const int edge_v0[12] = {0,1,2,3,4,5,6,7,0,1,2,3};
	static const int edge_v1[12] = {1,2,3,0,5,6,7,4,4,5,6,7};

	// Iterate every cell.  A cell at (x,y,z) spans corners (x,y,z)→(x+1,y+1,z+1).
	// Out-of-chunk corners are resolved by get_density_extended().
	for (int z = 0; z < chunk_size_z; ++z) {
		for (int y = 0; y < chunk_size_y; ++y) {
			for (int x = 0; x < chunk_size_x; ++x) {

				// 1. Sample density at all 8 corners.
				float val[8];
				for (int i = 0; i < 8; ++i) {
					val[i] = get_density_extended(x + cx[i], y + cy[i], z + cz[i]);
				}

				// 2. Build the 8-bit cube configuration index.
				//    Bit i is set when corner i is solid (density > iso).
				int cube_idx = 0;
				for (int i = 0; i < 8; ++i) {
					if (val[i] > iso) cube_idx |= (1 << i);
				}

				// Skip degenerate cases: all air or all solid produce no surface.
				if (cube_idx == 0 || cube_idx == 255) continue;

				int edge_mask = mc_edge_table[cube_idx];
				if (edge_mask == 0) continue;

				// 3. Compute world-space corner positions.
				Vector3 cp[8];
				for (int i = 0; i < 8; ++i) {
					cp[i] = Vector3((float)(x + cx[i]),
					                (float)(y + cy[i]),
					                (float)(z + cz[i]));
				}

				// 4. Interpolate the surface vertex on each active edge.
				Vector3 edge_verts[12];
				for (int e = 0; e < 12; ++e) {
					if (edge_mask & (1 << e)) {
						int a = edge_v0[e], b = edge_v1[e];
						edge_verts[e] = mc_interp(iso, cp[a], cp[b], val[a], val[b]);
					}
				}

				// Material colour is taken from the dominant solid corner.
				Color cell_color = get_material_color(get_dominant_material(x, y, z));

				// 5. Emit triangles specified by the lookup table.
				//    Vertices are pushed as (v0, v2, v1) to reverse winding so the
				//    face is front-facing when viewed from outside.  The normal is
				//    computed before the swap: (v1-v0)×(v2-v0) gives the outward
				//    direction consistent with that reversed winding.
				for (int t = 0; mc_tri_table[cube_idx][t] != -1; t += 3) {
					Vector3 v0 = edge_verts[mc_tri_table[cube_idx][t]];
					Vector3 v1 = edge_verts[mc_tri_table[cube_idx][t + 1]];
					Vector3 v2 = edge_verts[mc_tri_table[cube_idx][t + 2]];

					Vector3 normal = (v1 - v0).cross(v2 - v0).normalized();

					vertices.push_back(v0);
					vertices.push_back(v2); // swapped
					vertices.push_back(v1); // swapped
					normals.push_back(normal);
					normals.push_back(normal);
					normals.push_back(normal);
					colors.push_back(cell_color);
					colors.push_back(cell_color);
					colors.push_back(cell_color);
				}
			}
		}
	}

	// Assemble the ArrayMesh.  No index buffer — flat normals require unique
	// vertices per triangle.
	Array surface_array;
	surface_array.resize(Mesh::ARRAY_MAX);
	surface_array[Mesh::ARRAY_VERTEX] = vertices;
	surface_array[Mesh::ARRAY_NORMAL] = normals;
	surface_array[Mesh::ARRAY_COLOR]  = colors;

	Ref<ArrayMesh> mesh;
	mesh.instantiate();
	if (vertices.size() > 0) {
		mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, surface_array);
	}
	return mesh;
}

// ---------------------------------------------------------------------------
// Perlin noise implementation
// ---------------------------------------------------------------------------
// Self-contained 3D Perlin noise used for terrain height-map generation.
// Seeded by shuffling a 256-entry permutation table using a simple LCG.

float Chunk::fade(float t) {
	// Ken Perlin's improved quintic fade curve: 6t^5 - 15t^4 + 10t^3
	return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
}

float Chunk::lerp(float t, float a, float b) {
	return a + t * (b - a);
}

// Gradient function: projects a pseudo-random unit vector onto (x, y, z).
float Chunk::grad(int hash, float x, float y, float z) {
	int h = hash & 15;
	float u = h < 8 ? x : y;
	float v = h < 4 ? y : (h == 12 || h == 14) ? x : z;
	return ((h & 1) == 0 ? u : -u) + ((h & 2) == 0 ? v : -v);
}

float Chunk::perlin_noise_3d(float x, float y, float z, int seed) {
	// Rebuild the permutation table whenever the seed changes.
	// NOTE: The table is static, so this is not thread-safe.
	static int p[512];
	static int last_seed = -1;

	if (seed != last_seed) {
		for (int i = 0; i < 256; i++) p[i] = i;

		// Fisher-Yates shuffle driven by a linear congruential generator.
		int s = seed;
		for (int i = 255; i > 0; i--) {
			s = (s * 1103515245 + 12345) & 0x7fffffff;
			int j = s % (i + 1);
			int tmp = p[i]; p[i] = p[j]; p[j] = tmp;
		}

		// Duplicate the table to avoid modulo operations during lookup.
		for (int i = 0; i < 256; i++) p[256 + i] = p[i];
		last_seed = seed;
	}

	// Integer cell coordinates (wrapped to [0, 255]).
	int xi = (int)std::floor(x) & 255;
	int yi = (int)std::floor(y) & 255;
	int zi = (int)std::floor(z) & 255;

	// Fractional position within the cell.
	float xf = x - std::floor(x);
	float yf = y - std::floor(y);
	float zf = z - std::floor(z);

	// Fade curves applied to fractional coordinates.
	float u = fade(xf);
	float v = fade(yf);
	float w = fade(zf);

	// Hash the 8 corners of the unit cube.
	int a  = p[xi]     + yi;
	int aa = p[a]      + zi,  ab = p[a + 1] + zi;
	int b  = p[xi + 1] + yi;
	int ba = p[b]      + zi,  bb = p[b + 1] + zi;

	// Trilinearly interpolate the gradient contributions from all 8 corners.
	float x1 = lerp(u, grad(p[aa],     xf,     yf,     zf),
	                   grad(p[ba],     xf - 1, yf,     zf));
	float x2 = lerp(u, grad(p[ab],     xf,     yf - 1, zf),
	                   grad(p[bb],     xf - 1, yf - 1, zf));
	float y1 = lerp(v, x1, x2);

	float x3 = lerp(u, grad(p[aa + 1], xf,     yf,     zf - 1),
	                   grad(p[ba + 1], xf - 1, yf,     zf - 1));
	float x4 = lerp(u, grad(p[ab + 1], xf,     yf - 1, zf - 1),
	                   grad(p[bb + 1], xf - 1, yf - 1, zf - 1));
	float y2 = lerp(v, x3, x4);

	return lerp(w, y1, y2);
}

// Fractional Brownian Motion — sums multiple octaves of Perlin noise.
// Higher octave count adds finer surface detail; lower persistence reduces it.
float Chunk::octave_noise_3d(float x, float y, float z, int seed, int octaves, float persistence) {
	float total     = 0.0f;
	float frequency = 1.0f;
	float amplitude = 1.0f;
	float max_value = 0.0f;

	for (int i = 0; i < octaves; i++) {
		total     += perlin_noise_3d(x * frequency, y * frequency, z * frequency, seed + i) * amplitude;
		max_value += amplitude;
		amplitude *= persistence;
		frequency *= 2.0f;
	}

	return total / max_value; // normalise to [-1, 1]
}

// Returns a [0, 1] multiplier that smoothly falls off toward the island edge,
// driving terrain height to sea level and below outside the island radius.
float Chunk::island_falloff(float distance, float island_radius) {
	if (distance < island_radius * 0.6f) {
		return 1.0f; // full height inside the core
	} else if (distance > island_radius) {
		return 0.0f; // below sea level beyond the edge
	} else {
		// Smoothstep transition in the outer 40% of the radius.
		float edge_start = island_radius * 0.6f;
		float t = (distance - edge_start) / (island_radius - edge_start);
		t = t * t * (3.0f - 2.0f * t); // smoothstep
		return 1.0f - t;
	}
}

// ---------------------------------------------------------------------------
// Terrain generation
// ---------------------------------------------------------------------------

// Fills density_data and material_data with zeros (all air).
void Chunk::initialize_empty() {
	int total_voxels = chunk_size_x * chunk_size_y * chunk_size_z;
	density_data.resize(total_voxels);
	material_data.resize(total_voxels);
	for (int i = 0; i < total_voxels; ++i) {
		density_data[i] = 0;
		material_data[i] = 0;
	}
}

// Convenience wrapper — generates terrain with a large default island so a
// standalone Chunk node produces visible terrain without further configuration.
void Chunk::initialize_with_noise(int seed) {
	initialize_with_noise_and_island(seed, 256.0f, 0.0f, 0.0f);
}

// Fills the chunk with procedural terrain using multi-octave Perlin noise and
// a radial island falloff mask.
//
// Height map: 2D Perlin noise controls terrain_height for each (x,z) column.
// The height is scaled by the island mask so the terrain tapers to sea level
// at the island boundary.
//
// Material assignment (by depth below the surface):
//   depth < 1.5  →  1  (surface / grass / sand)
//   depth < 4.0  →  2  (dirt / soil)
//   depth ≥ 4.0  →  2  (stone — distinct material enum reserved for future use)
//   y    < 8.0   →  3  (deep stone regardless of depth)
//   ore vein     →  4  (noise-based sparse ore deposits)
void Chunk::initialize_with_noise_and_island(int seed,
                                              float island_radius,
                                              float island_center_x,
                                              float island_center_z) {
	initialize_empty();

	// ---- Noise parameters ----
	const float terrain_scale       = 0.01f; // lower = broader terrain features
	const int   terrain_octaves     = 4;     // more octaves = more surface detail
	const float terrain_persistence = 0.5f;  // amplitude decay per octave

	const float base_terrain_height = 32.0f; // world-Y of sea level
	const float terrain_amplitude   = 24.0f; // max height variation above sea level

	for (int z = 0; z < chunk_size_z; ++z) {
		for (int y = 0; y < chunk_size_y; ++y) {
			for (int x = 0; x < chunk_size_x; ++x) {

				// Convert chunk-local voxel coordinates to world coordinates.
				float world_x = (float)(chunk_pos_x * chunk_size_x + x);
				float world_y = (float)(chunk_pos_y * chunk_size_y + y);
				float world_z = (float)(chunk_pos_z * chunk_size_z + z);

				// Radial distance from the island centre (ignoring Y).
				float dx = world_x - island_center_x;
				float dz = world_z - island_center_z;
				float dist = std::sqrt(dx * dx + dz * dz);
				float island_mask = island_falloff(dist, island_radius);

				// 2D height-map noise (Y fixed at 0 to keep it a flat function).
				float noise = octave_noise_3d(
					world_x * terrain_scale,
					0.0f,
					world_z * terrain_scale,
					seed, terrain_octaves, terrain_persistence
				);

				float terrain_height = base_terrain_height + noise * terrain_amplitude * island_mask;

				uint8_t density  = 0;
				uint8_t material = 0;

				if (world_y < terrain_height) {
					density = 255; // solid

					float depth = terrain_height - world_y;

					// Layer-based material assignment.
					if (world_y < 8.0f) {
						material = 3; // deep stone
					} else if (depth < 1.5f) {
						material = 1; // surface
					} else if (depth < 4.0f) {
						material = 2; // dirt
					} else {
						material = 2; // stone (same colour for now)
					}

					// Sparse ore veins using an independent noise channel.
					float ore_noise = octave_noise_3d(
						world_x * 0.08f, world_y * 0.08f, world_z * 0.08f,
						seed + 2000, 2, 0.5f
					);
					if (ore_noise > 0.6f && world_y < terrain_height - 4.0f) {
						material = 4; // ore deposit
					}
				}

				set_density(x, y, z, density);
				set_material(x, y, z, material);
			}
		}
	}
}

// Public entry point — rebuilds the mesh (and collision shape) from the
// current density/material data.
void Chunk::rebuild_mesh() {
	generate_chunk_mesh();
}

// ---------------------------------------------------------------------------
// Property getters / setters
// ---------------------------------------------------------------------------

Ref<StandardMaterial3D> Chunk::get_render_material() const { return material; }
void Chunk::set_render_material(const Ref<StandardMaterial3D> &p_material) {
	material = p_material;
	if (chunk_mesh != nullptr) {
		chunk_mesh->set_material_override(material);
	}
}

// Resizing a chunk dimension clears and rebuilds all voxel data.
int Chunk::get_chunk_size_x() const { return chunk_size_x; }
void Chunk::set_chunk_size_x(int p_size) { chunk_size_x = p_size; initialize_empty(); rebuild_mesh(); }

int Chunk::get_chunk_size_y() const { return chunk_size_y; }
void Chunk::set_chunk_size_y(int p_size) { chunk_size_y = p_size; initialize_empty(); rebuild_mesh(); }

int Chunk::get_chunk_size_z() const { return chunk_size_z; }
void Chunk::set_chunk_size_z(int p_size) { chunk_size_z = p_size; initialize_empty(); rebuild_mesh(); }

// Chunk position setters do NOT trigger a mesh rebuild — the Terrain node
// sets positions before linking neighbours and then does a single rebuild pass.
int Chunk::get_chunk_pos_x() const { return chunk_pos_x; }
void Chunk::set_chunk_pos_x(int p_pos) { chunk_pos_x = p_pos; }

int Chunk::get_chunk_pos_y() const { return chunk_pos_y; }
void Chunk::set_chunk_pos_y(int p_pos) { chunk_pos_y = p_pos; }

int Chunk::get_chunk_pos_z() const { return chunk_pos_z; }
void Chunk::set_chunk_pos_z(int p_pos) { chunk_pos_z = p_pos; }

PackedByteArray Chunk::get_density_data() const { return density_data; }
void Chunk::set_density_data(const PackedByteArray &p_data) {
	density_data = p_data;
	rebuild_mesh();
}

PackedByteArray Chunk::get_material_data() const { return material_data; }
void Chunk::set_material_data(const PackedByteArray &p_data) {
	material_data = p_data;
	// Material data alone does not require a full mesh rebuild; the caller can
	// invoke rebuild_mesh() explicitly when ready.
}

bool Chunk::get_use_material_colors() const { return use_material_colors; }
void Chunk::set_use_material_colors(bool p_use) {
	use_material_colors = p_use;
	rebuild_mesh();
}

// ---------------------------------------------------------------------------
// Material colour mapping
// ---------------------------------------------------------------------------

// Maps a material-type byte to an RGBA vertex colour.
// Colours are baked into the mesh as vertex colours and sampled by the
// FLAG_ALBEDO_FROM_VERTEX_COLOR material flag — no texture required.
Color Chunk::get_material_color(uint8_t material_type) const {
	if (!use_material_colors) {
		return Color(0.7f, 0.7f, 0.7f, 1.0f); // uniform grey when colours are disabled
	}
	switch (material_type) {
		case 0:  return Color(0.5f, 0.5f, 0.5f, 1.0f); // air (fallback, should not render)
		case 1:  return Color(0.6f, 0.4f, 0.2f, 1.0f); // surface — brown
		case 2:  return Color(0.5f, 0.5f, 0.5f, 1.0f); // stone — grey
		case 3:  return Color(0.3f, 0.3f, 0.4f, 1.0f); // deep stone — dark blue-grey
		case 4:  return Color(0.8f, 0.6f, 0.2f, 1.0f); // ore — gold
		default: return Color(0.7f, 0.7f, 0.7f, 1.0f);
	}
}

// ---------------------------------------------------------------------------
// Debug normal visualisation
// ---------------------------------------------------------------------------

// Builds a PRIMITIVE_LINES mesh with one arrow per triangle in the terrain mesh.
// Each arrow runs from the triangle centroid to centroid + normal * scale.
// Colour coding: green = normal has upward component (outward/correct);
//                red   = normal points downward (inward/wrong).
Ref<ArrayMesh> Chunk::build_debug_normals_mesh(const PackedVector3Array &verts,
                                                const PackedVector3Array &norms) {
	const float scale = 0.4f; // arrow length in world units

	int tri_count = verts.size() / 3;
	PackedVector3Array line_verts;
	PackedColorArray   line_colors;
	line_verts.resize(tri_count * 2);  // 2 endpoints per arrow
	line_colors.resize(tri_count * 2);

	for (int t = 0; t < tri_count; ++t) {
		Vector3 centroid = (verts[t*3] + verts[t*3+1] + verts[t*3+2]) / 3.0f;
		Vector3 normal   = norms[t*3].normalized(); // flat shading — all 3 are identical

		// Green for outward (Y ≥ 0), red for inward/wrong direction.
		Color arrow_color = (normal.y >= 0.0f)
		                  ? Color(0.0f, 1.0f, 0.0f)
		                  : Color(1.0f, 0.1f, 0.1f);

		line_verts [t*2]     = centroid;
		line_verts [t*2 + 1] = centroid + normal * scale;
		line_colors[t*2]     = arrow_color;
		line_colors[t*2 + 1] = arrow_color;
	}

	Array arr;
	arr.resize(Mesh::ARRAY_MAX);
	arr[Mesh::ARRAY_VERTEX] = line_verts;
	arr[Mesh::ARRAY_COLOR]  = line_colors;

	Ref<ArrayMesh> mesh;
	mesh.instantiate();
	if (line_verts.size() > 0) {
		mesh->add_surface_from_arrays(Mesh::PRIMITIVE_LINES, arr);
	}
	return mesh;
}

bool Chunk::get_show_normals() const { return show_normals; }
void Chunk::set_show_normals(bool p_show) {
	show_normals = p_show;
	rebuild_mesh();
}
