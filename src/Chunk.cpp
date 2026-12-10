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
#include "world/resources/MaterialRegistry.hpp"
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/print_string.hpp>
#include <godot_cpp/classes/mesh.hpp>
#include <cmath>
#include "transvoxel/Transvoxel.hpp"

using namespace godot;

// ---------------------------------------------------------------------------
// Lifecycle
// ---------------------------------------------------------------------------

void Chunk::_ready() {
	// Build the StaticBody3D → CollisionShape3D hierarchy that physics needs.
	// These nodes must exist before generate_chunk_mesh() is called.
	collision_body = memnew(StaticBody3D);
	collision_body->set_name("CollisionBody");
	add_child(collision_body);

	collision_shape = memnew(CollisionShape3D);
	collision_shape->set_name("CollisionShape");
	collision_body->add_child(collision_shape);

	// Auto-initialise only when placed standalone (no data pre-loaded by Terrain).
	// When Terrain sets density/material before add_child(), skip the default fill
	// so we don't overwrite the async-computed voxel data.
	// Mesh Chunks have no voxel data by design and must not be filled with noise.
	if (density_data.size() == 0 && authored_mesh.is_null()) {
		initialize_with_noise(12345);
		rebuild_mesh();
	}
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
	ClassDB::bind_method(D_METHOD("is_mesh_chunk"),       &Chunk::is_mesh_chunk);
	ClassDB::bind_method(D_METHOD("has_sampling_grid"),   &Chunk::has_sampling_grid);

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
	// A Mesh Chunk answers from its read-only sampling grid, when it has one.
	if (density_data.size() == 0 && idx >= 0 && idx < sampling_grid.size()) {
		return sampling_grid[idx];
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

Chunk* Chunk::get_neighbor(NeighborDirection direction) const {
	if (direction >= 0 && direction < 6) return neighbors[direction];
	return nullptr;
}

int  Chunk::get_lod_level() const { return lod_level; }
void Chunk::set_lod_level(int l)  { lod_level = l; }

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
	apply_surface(build_surface());
}

// The Chunk Source-dependent step: produces this chunk's surface mesh.
Ref<Mesh> Chunk::build_surface() {
	if (authored_mesh.is_valid()) {
		return authored_mesh;
	}
	return build_mesh_from_voxels();
}

// The source-independent step: installs `mesh` on the chunk's nodes (visual
// instance, collision shape, material, debug-normal overlay).
void Chunk::apply_surface(const Ref<Mesh> &mesh) {
	// Create the MeshInstance3D on first call.
	if (chunk_mesh == nullptr) {
		chunk_mesh = memnew(MeshInstance3D);
		add_child(chunk_mesh);
	}

	chunk_mesh->set_mesh(mesh);

	if (authored_mesh.is_valid()) {
		// Authored surface: collide with its triangles (the mesh may be indexed),
		// keep its own materials, and skip the voxel-only debug overlay.
		if (collision_shape != nullptr) {
			PackedVector3Array faces = mesh->get_faces();
			if (faces.size() > 0) {
				Ref<ConcavePolygonShape3D> shape;
				shape.instantiate();
				shape->set_faces(faces);
				collision_shape->set_shape(shape);
			} else {
				collision_shape->set_shape(Ref<Shape3D>());
			}
		}
		chunk_mesh->set_material_override(Ref<Material>());
		if (debug_mesh != nullptr) {
			debug_mesh->set_mesh(Ref<ArrayMesh>());
		}
		return;
	}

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
	} else if (collision_shape != nullptr) {
		// No surface (fully carved away, or just converted from an authored mesh):
		// drop the stale collision shape rather than leave invisible geometry behind.
		collision_shape->set_shape(Ref<Shape3D>());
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
// Mesh extraction helpers (used as callbacks by the Transvoxel extractor)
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
		// A Mesh Chunk has no voxel data of its own: answer from its sampling grid
		// (computed when a neighbour is converted), otherwise treat it as air.
		if (density_data.size() == 0) {
			int si = get_voxel_index(x, y, z);
			return (si < sampling_grid.size()) ? (float)sampling_grid[si] : 0.0f;
		}
		return (float)density_data[get_voxel_index(x, y, z)];
	}

	// Resolve the first out-of-bounds axis to its face neighbour, then let that
	// neighbour's get_density_extended handle any remaining OOB axes.  This
	// correctly propagates edge/corner queries through neighbour chains instead
	// of clamping — clamping was the root cause of the raised-edge ridge bug:
	// a corner such as (16, 16, z) was clamped to (15, 15, z) = solid, giving
	// the wrong isosurface position at chunk seams on flat terrain.
	//
	// Priority order: X → Y → Z (arbitrary but consistent; each level reduces
	// OOB count by 1, so the chain terminates in at most 3 hops).
	Chunk *nb  = nullptr;
	int lx = x, ly = y, lz = z;

	if (x < 0) {
		nb = neighbors[NEIGHBOR_NEG_X];
		lx = chunk_size_x + x;
	} else if (x >= chunk_size_x) {
		nb = neighbors[NEIGHBOR_POS_X];
		lx = x - chunk_size_x;
	} else if (y < 0) {
		nb = neighbors[NEIGHBOR_NEG_Y];
		ly = chunk_size_y + y;
	} else if (y >= chunk_size_y) {
		nb = neighbors[NEIGHBOR_POS_Y];
		ly = y - chunk_size_y;
	} else if (z < 0) {
		nb = neighbors[NEIGHBOR_NEG_Z];
		lz = chunk_size_z + z;
	} else {
		nb = neighbors[NEIGHBOR_POS_Z];
		lz = z - chunk_size_z;
	}

	if (nb) return nb->get_density_extended(lx, ly, lz);

	// Neighbour missing — at a LOD transition boundary.  Query the Terrain's
	// world-space sampler so the adjacent LOD band provides the density value
	// rather than clamping to this chunk's edge voxel (which was the root cause
	// of ridge artefacts at every LOD boundary on flat terrain).
	if (cross_lod_fn) {
		float vs = (float)(1 << lod_level);
		float wx = (float)(chunk_pos_x * chunk_size_x + x) * vs;
		float wy = (float)(chunk_pos_y * chunk_size_y + y) * vs;
		float wz = (float)(chunk_pos_z * chunk_size_z + z) * vs;
		return cross_lod_fn(wx, wy, wz);
	}

	// Final fallback (no callback set — e.g. standalone chunk in tests): clamp.
	int cx = std::max(0, std::min(chunk_size_x - 1, x));
	int cy = std::max(0, std::min(chunk_size_y - 1, y));
	int cz = std::max(0, std::min(chunk_size_z - 1, z));
	return (float)density_data[get_voxel_index(cx, cy, cz)];
}

void Chunk::set_cross_lod_fn(std::function<float(float, float, float)> fn) {
	cross_lod_fn = std::move(fn);
}

void Chunk::set_authored_mesh(const Ref<Mesh> &mesh) {
	authored_mesh = mesh;
	if (mesh.is_valid()) {
		density_data = PackedByteArray();
		material_data = PackedByteArray();
	}
}

Ref<Mesh> Chunk::get_authored_mesh() const { return authored_mesh; }
bool Chunk::is_mesh_chunk() const { return authored_mesh.is_valid(); }
void Chunk::clear_authored_mesh() {
	authored_mesh = Ref<Mesh>();
	sampling_grid = PackedByteArray();  // real voxel data replaces it
}
void Chunk::set_sampling_grid(const PackedByteArray &grid) { sampling_grid = grid; }
bool Chunk::has_sampling_grid() const { return sampling_grid.size() > 0; }

// Depth-based material rule (see initialize_with_noise_and_island for the table).
// Shared by compute_noise_data and Mesh Source Conversion.
uint8_t Chunk::material_for_depth(float world_x, float world_y, float world_z, float depth, int seed) {
	uint8_t material;
	if (world_y < 8.0f) {
		material = MaterialID::DeepStone;
	} else if (depth < 1.5f) {
		material = MaterialID::Soil;
	} else if (depth < 4.0f) {
		material = MaterialID::Stone;
	} else {
		material = MaterialID::Stone;
	}

	int px = (int)(world_x * 31 + world_z * 17);
	int pz = (int)(world_x * 37 + world_z * 19);

	float sn = octave_noise_3d(world_x*0.07f, world_y*0.07f, world_z*0.07f, seed+3000, 2, 0.5f);
	if (sn > 0.58f && world_y > 24.0f && depth > 1.5f) {
		const uint8_t shallow[3] = { MaterialID::Coal, MaterialID::Copper, MaterialID::Clay };
		material = shallow[((unsigned)std::abs(px)) % 3];
	}

	float mn = octave_noise_3d(world_x*0.05f, world_y*0.05f, world_z*0.05f, seed+4000, 3, 0.6f);
	if (mn > 0.60f && world_y >= 8.0f && world_y < 32.0f && depth > 2.0f) {
		material = (((unsigned)std::abs(px)) % 2 == 0) ? MaterialID::Iron : MaterialID::Tin;
	}

	float dn = octave_noise_3d(world_x*0.04f, world_y*0.04f, world_z*0.04f, seed+5000, 3, 0.6f);
	if (dn > 0.63f && world_y < 16.0f) {
		const uint8_t deep[3] = { MaterialID::Gold, MaterialID::Silver, MaterialID::Gemstone };
		material = deep[((unsigned)std::abs(pz)) % 3];
	}
	return material;
}

// Returns the most common solid material among the 8 corners of the 2×2×2 cell
// rooted at (x, y, z).  Used to assign vertex colour to Marching Cubes triangles.
uint8_t Chunk::get_dominant_material(int x, int y, int z) const {
	int counts[MaterialID::COUNT] = {};
	const int dx[8] = {0,1,1,0,0,1,1,0};
	const int dy[8] = {0,0,0,0,1,1,1,1};
	const int dz[8] = {0,0,1,1,0,0,1,1};

	for (int i = 0; i < 8; ++i) {
		int cx = x + dx[i], cy = y + dy[i], cz = z + dz[i];
		if (cx >= 0 && cx < chunk_size_x &&
		    cy >= 0 && cy < chunk_size_y &&
		    cz >= 0 && cz < chunk_size_z) {
			uint8_t mat = get_material(cx, cy, cz);
			if (mat < MaterialID::COUNT) counts[mat]++;
		}
	}

	// Find the highest-count material (skip material 0 = air).
	uint8_t best = 1;
	for (int m = 1; m < MaterialID::COUNT; ++m) {
		if (counts[m] > counts[best]) best = (uint8_t)m;
	}
	return best;
}

// ---------------------------------------------------------------------------
// Mesh builder — delegates to Transvoxel extractor
// ---------------------------------------------------------------------------

Ref<ArrayMesh> Chunk::build_mesh_from_voxels() {
	auto density_fn = [this](int x, int y, int z) -> float {
		return get_density_extended(x, y, z);
	};
	auto material_color_fn = [this](int x, int y, int z) -> Color {
		return get_material_color(get_dominant_material(x, y, z));
	};

	TransvoxelMeshData data = extract_regular_cells(
		chunk_size_x, chunk_size_y, chunk_size_z,
		127.0f, density_fn, material_color_fn);

	Array surface_array;
	surface_array.resize(Mesh::ARRAY_MAX);
	surface_array[Mesh::ARRAY_VERTEX] = data.vertices;
	surface_array[Mesh::ARRAY_NORMAL] = data.normals;
	surface_array[Mesh::ARRAY_COLOR]  = data.colors;

	Ref<ArrayMesh> mesh;
	mesh.instantiate();
	if (data.vertices.size() > 0) {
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
	// thread_local gives each worker thread its own table — no lock needed.
	thread_local int p[512];
	thread_local int last_seed = -1;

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
					density = 255;

					float depth = terrain_height - world_y;

					if (world_y < 8.0f) {
						material = MaterialID::DeepStone;
					} else if (depth < 1.5f) {
						material = MaterialID::Soil;
					} else if (depth < 4.0f) {
						material = MaterialID::Stone;
					} else {
						material = MaterialID::Stone;
					}

					// Three-tier ore system: depth determines which ores can spawn.
					// Each tier uses a distinct noise seed to produce independent veins.
					int px = (int)(world_x * 31 + world_z * 17);
					int pz = (int)(world_x * 37 + world_z * 19);

					// Shallow ores (near surface): coal, copper, clay
					float sn = octave_noise_3d(world_x*0.07f, world_y*0.07f, world_z*0.07f, seed+3000, 2, 0.5f);
					if (sn > 0.58f && world_y > 24.0f && depth > 1.5f) {
						const uint8_t shallow[3] = { MaterialID::Coal, MaterialID::Copper, MaterialID::Clay };
						material = shallow[((unsigned)std::abs(px)) % 3];
					}

					// Mid-depth ores (Y 8–32): iron, tin
					float mn = octave_noise_3d(world_x*0.05f, world_y*0.05f, world_z*0.05f, seed+4000, 3, 0.6f);
					if (mn > 0.60f && world_y >= 8.0f && world_y < 32.0f && depth > 2.0f) {
						material = (((unsigned)std::abs(px)) % 2 == 0) ? MaterialID::Iron : MaterialID::Tin;
					}

					// Deep ores (Y < 16): gold, silver, gemstone
					float dn = octave_noise_3d(world_x*0.04f, world_y*0.04f, world_z*0.04f, seed+5000, 3, 0.6f);
					if (dn > 0.63f && world_y < 16.0f) {
						const uint8_t deep[3] = { MaterialID::Gold, MaterialID::Silver, MaterialID::Gemstone };
						material = deep[((unsigned)std::abs(pz)) % 3];
					}
				}

				set_density(x, y, z, density);
				set_material(x, y, z, material);
			}
		}
	}
}

// Pure-C++ noise generation — no Godot types — safe to call from worker threads.
// Fills out_density and out_material with the same algorithm as
// initialize_with_noise_and_island(), but into std::vector<uint8_t>.
void Chunk::compute_noise_data(
		int cx, int cy, int cz, int chunk_size,
		int seed, float island_radius,
		float island_center_x, float island_center_z,
		std::vector<uint8_t>& out_density,
		std::vector<uint8_t>& out_material,
		float voxel_scale) {

	int total = chunk_size * chunk_size * chunk_size;
	out_density.assign(total, 0);
	out_material.assign(total, 0);

	const float terrain_scale       = 0.01f;
	const int   terrain_octaves     = 4;
	const float terrain_persistence = 0.5f;
	const float base_terrain_height = 32.0f;
	const float terrain_amplitude   = 24.0f;

	for (int z = 0; z < chunk_size; ++z) {
		for (int y = 0; y < chunk_size; ++y) {
			for (int x = 0; x < chunk_size; ++x) {
				float world_x = (float)(cx * chunk_size + x) * voxel_scale;
				float world_y = (float)(cy * chunk_size + y) * voxel_scale;
				float world_z = (float)(cz * chunk_size + z) * voxel_scale;

				float dx = world_x - island_center_x;
				float dz = world_z - island_center_z;
				float dist = std::sqrt(dx * dx + dz * dz);
				float island_mask = island_falloff(dist, island_radius);

				float noise = octave_noise_3d(
					world_x * terrain_scale, 0.0f, world_z * terrain_scale,
					seed, terrain_octaves, terrain_persistence);

				float terrain_height = base_terrain_height + noise * terrain_amplitude * island_mask;

				uint8_t density  = 0;
				uint8_t material = 0;

				if (world_y < terrain_height) {
					density = 255;
					float depth = terrain_height - world_y;
					material = material_for_depth(world_x, world_y, world_z, depth, seed);
				}

				int idx = x + y * chunk_size + z * chunk_size * chunk_size;
				out_density[idx]  = density;
				out_material[idx] = material;
			}
		}
	}
}

// Public entry point — rebuilds the mesh (and collision shape) from the
// current density/material data.
void Chunk::rebuild_mesh() {
	generate_chunk_mesh();
}

// Returns the surface arrays (VERTEX, NORMAL, COLOR) from the last rebuild,
// in chunk local space (vertices 0..chunk_size).  Returns empty Array if no
// mesh has been built yet.
Array Chunk::get_surface_arrays() const {
	if (!chunk_mesh) return Array();
	Ref<ArrayMesh> m = chunk_mesh->get_mesh();
	if (m.is_null() || m->get_surface_count() == 0) return Array();
	return m->surface_get_arrays(0);
}

// Shows or hides the individual per-chunk MeshInstance3D.  Called by Terrain
// to hide LOD 2+ chunk meshes in favour of the merged LOD mesh.
void Chunk::set_mesh_visible(bool visible) {
	if (chunk_mesh) chunk_mesh->set_visible(visible);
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
		return Color(0.7f, 0.7f, 0.7f, 1.0f);
	}
	return material_color(material_type);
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
