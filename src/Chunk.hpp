#pragma once

#include <functional>
#include <vector>
#include <cstdint>

#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/standard_material3d.hpp>
#include <godot_cpp/classes/static_body3d.hpp>
#include <godot_cpp/classes/collision_shape3d.hpp>
#include <godot_cpp/classes/concave_polygon_shape3d.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/packed_vector3_array.hpp>
#include <godot_cpp/templates/vector.hpp>
#include "godot_cpp/classes/wrapped.hpp"

using namespace godot;

// Neighbor direction indices
enum NeighborDirection {
	NEIGHBOR_NEG_X = 0,  // Left (-X)
	NEIGHBOR_POS_X = 1,  // Right (+X)
	NEIGHBOR_NEG_Y = 2,  // Down (-Y)
	NEIGHBOR_POS_Y = 3,  // Up (+Y)
	NEIGHBOR_NEG_Z = 4,  // Back (-Z)
	NEIGHBOR_POS_Z = 5   // Forward (+Z)
};

class Chunk : public Node3D {
	GDCLASS(Chunk, Node3D)

protected:
	static void _bind_methods();

private:
	MeshInstance3D *chunk_mesh = nullptr;
	Ref<StandardMaterial3D> material;

	// Collision nodes
	StaticBody3D *collision_body = nullptr;
	CollisionShape3D *collision_shape = nullptr;

	// Chunk dimensions (number of voxels in each direction)
	int chunk_size_x = 16;
	int chunk_size_y = 16;
	int chunk_size_z = 16;

	// Chunk position in world chunk coordinates
	int chunk_pos_x = 0;
	int chunk_pos_y = 0;
	int chunk_pos_z = 0;

	// LOD level: 0 = full resolution, 1+ = progressively coarser
	int lod_level = 0;

	// Voxel data (stored as 1D array: index = x + y*size_x + z*size_x*size_y)
	PackedByteArray density_data;   // 0 = air, 255 = solid
	PackedByteArray material_data;  // Material type for each voxel

	// Neighbor chunks for inter-chunk culling (6 directions: -X, +X, -Y, +Y, -Z, +Z)
	Chunk *neighbors[6] = {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};

	// Material visualization
	bool use_material_colors = true;

	// Mesh generation (private)
	//
	// generate_chunk_mesh() = build_surface() + apply_surface().
	//   build_surface()  — the Chunk Source-dependent step: produces the chunk's mesh.
	//   apply_surface()  — source-independent: installs the mesh, collision, material
	//                      and debug-normal overlay on the chunk's nodes.
	void generate_chunk_mesh();
	Ref<Mesh> build_surface();
	void apply_surface(const Ref<Mesh> &mesh);
	Ref<ArrayMesh> build_mesh_from_voxels();

	// Mesh Source: the authored mesh that is this chunk's surface, used as-is.
	// When set, the chunk has no voxel data and build_surface() returns it.
	Ref<Mesh> authored_mesh;

	// Read-only voxelisation of a Mesh Chunk's authored surface, used only to answer
	// density queries from neighbouring Voxel Chunks so Marching Cubes seams stay
	// continuous.  Never rendered, never edited, never saved.  Empty until needed.
	PackedByteArray sampling_grid;
	Ref<ArrayMesh> build_debug_normals_mesh(const PackedVector3Array &verts, const PackedVector3Array &norms);
	Color get_material_color(uint8_t material_type) const;

	// Mesh extraction helpers — used as density/material callbacks by Transvoxel extractor
	float get_density_extended(int x, int y, int z) const;
	uint8_t get_dominant_material(int x, int y, int z) const;

	// World-space density callback for cross-LOD boundary queries.
	// Set by Terrain after chunk creation. Called by get_density_extended when the
	// face neighbour in a given direction is NULL (LOD transition boundary).
	std::function<float(float, float, float)> cross_lod_fn;

	// Debug visualization
	MeshInstance3D *debug_mesh = nullptr;
	bool show_normals = false;

	// Voxel data access helpers (private)
	int get_voxel_index(int x, int y, int z) const;

	// Noise generation helpers (private)
	static float fade(float t);
	static float lerp(float t, float a, float b);
	static float grad(int hash, float x, float y, float z);
	static float perlin_noise_3d(float x, float y, float z, int seed);
	static float octave_noise_3d(float x, float y, float z, int seed, int octaves, float persistence);
	static float island_falloff(float distance, float island_radius);

public:
	virtual void _ready() override;

	// Public API for chunk generation
	void initialize_empty();
	void initialize_with_noise(int seed);
	void initialize_with_noise_and_island(int seed, float island_radius, float island_center_x, float island_center_z);
	void rebuild_mesh();

	// LOD level
	int  get_lod_level() const;
	void set_lod_level(int l);

	// Thread-safe noise computation into raw buffers (no Godot types).
	// Call from worker threads; pass results to set_density_data / set_material_data on the main thread.
	static void compute_noise_data(
		int cx, int cy, int cz, int chunk_size,
		int seed, float island_radius,
		float island_center_x, float island_center_z,
		std::vector<uint8_t>& out_density,
		std::vector<uint8_t>& out_material,
		float voxel_scale = 1.0f);

	// Neighbor management for inter-chunk culling
	void    set_neighbor(NeighborDirection direction, Chunk *neighbor);
	Chunk*  get_neighbor(NeighborDirection direction) const;
	bool    is_neighbor_solid(int nx, int ny, int nz) const;

	// Voxel data access
	uint8_t get_density(int x, int y, int z) const;
	uint8_t get_material(int x, int y, int z) const;
	void set_density(int x, int y, int z, uint8_t value);
	void set_material(int x, int y, int z, uint8_t value);
	bool is_solid(int x, int y, int z) const;

	// Property getters/setters
	Ref<StandardMaterial3D> get_render_material() const;
	void set_render_material(const Ref<StandardMaterial3D> &p_material);

	int get_chunk_size_x() const;
	void set_chunk_size_x(int p_size);
	int get_chunk_size_y() const;
	void set_chunk_size_y(int p_size);
	int get_chunk_size_z() const;
	void set_chunk_size_z(int p_size);

	int get_chunk_pos_x() const;
	void set_chunk_pos_x(int p_pos);
	int get_chunk_pos_y() const;
	void set_chunk_pos_y(int p_pos);
	int get_chunk_pos_z() const;
	void set_chunk_pos_z(int p_pos);

	PackedByteArray get_density_data() const;
	void set_density_data(const PackedByteArray &p_data);
	PackedByteArray get_material_data() const;
	void set_material_data(const PackedByteArray &p_data);

	bool get_use_material_colors() const;
	void set_use_material_colors(bool p_use);

	bool get_show_normals() const;
	void set_show_normals(bool p_show);

	// Mesh Source: makes this a Mesh Chunk whose surface is `mesh`, rendered with its
	// own normals/colours/UVs/materials.  Drops any voxel data; does not rebuild —
	// call rebuild_mesh() once the chunk is in the tree.
	void  set_authored_mesh(const Ref<Mesh> &mesh);
	Ref<Mesh> get_authored_mesh() const;
	bool  is_mesh_chunk() const;
	// Conversion: drops the authored mesh so the chunk becomes a normal Voxel Chunk.
	// The caller supplies density/material data (set_density_data rebuilds the mesh).
	void  clear_authored_mesh();

	void  set_sampling_grid(const PackedByteArray &grid);
	bool  has_sampling_grid() const;

	// The depth-below-surface material rule shared by procedural generation and
	// Conversion: picks a material for a solid voxel from its world position, its
	// depth below the surface, and the world seed (ore veins).
	static uint8_t material_for_depth(float world_x, float world_y, float world_z, float depth, int seed);

	// Cross-LOD density callback — set by Terrain after chunk creation.
	void set_cross_lod_fn(std::function<float(float, float, float)> fn);

	// LOD mesh merging — Terrain calls these when assembling the merged mesh.
	Array get_surface_arrays() const;
	void  set_mesh_visible(bool visible);
};
