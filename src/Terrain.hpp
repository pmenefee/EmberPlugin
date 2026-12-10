#pragma once

#include "Chunk.hpp"
#include "TerrainMeshSet.hpp"
#include "meshsource/MeshVoxeliser.hpp"
#include "meshsource/MeshValidator.hpp"
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/label3d.hpp>
#include <godot_cpp/classes/standard_material3d.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_vector3_array.hpp>
#include <godot_cpp/variant/packed_color_array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/templates/vector.hpp>
#include "godot_cpp/classes/wrapped.hpp"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <queue>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

using namespace godot;

namespace ember::bridge::nodes {
	class WorldMetadataNode;
}

struct PendingChunk {
	int cx, cy, cz;
	int   lod         = 0;
	float voxel_scale = 1.0f;
	std::vector<uint8_t> density;
	std::vector<uint8_t> material;
};

// Where a Terrain gets the surface of its chunks.
enum ChunkSource {
	CHUNK_SOURCE_VOXEL = 0, // density grid -> Marching Cubes (procedural, unbounded)
	CHUNK_SOURCE_MESH  = 1, // authored mesh per chunk, used as-is (bounded by the set)
};

class Terrain : public Node3D {
	GDCLASS(Terrain, Node3D)

protected:
	static void _bind_methods();

private:
	// Chunk storage — O(1) hash map lookup
	// Key encoding: bits 0-15 cx, 16-31 cy, 32-47 cz, 48-55 lod (all signed 16-bit for xyz)
	std::unordered_map<uint64_t, Chunk*> chunk_map;
	Node3D* chunk_container = nullptr;

	// Fixed-grid dimensions (chunks) — used when streaming_mode = false
	int width  = 2;
	int height = 2;
	int depth  = 1;

	// Chunk Source: one per Terrain.  In Mesh Source the Terrain Mesh Set defines
	// which chunks exist (width/height/depth and the island settings are ignored).
	int                  chunk_source = CHUNK_SOURCE_VOXEL;
	Ref<TerrainMeshSet>  terrain_mesh_set;
	// All of the set's triangles, built lazily on first Conversion.  Voxelising a
	// chunk needs the whole assembly, not just that chunk's mesh.
	std::unique_ptr<ember::meshsource::TriangleAssembly> mesh_assembly;

	// Generation settings
	int seed       = 12345;
	int chunk_size = 16;

	// Island shape
	float island_radius   = 256.0f;
	float island_center_x = 0.0f;
	float island_center_z = 0.0f;

	// Database integration
	NodePath world_metadata_node_path;
	String   world_id;
	ember::bridge::nodes::WorldMetadataNode* world_metadata_node = nullptr;

	bool debug_show_debug_tools = false;

	// --- Thread pool ---
	std::vector<std::thread>          worker_threads;
	std::queue<std::function<void()>> task_queue;
	std::mutex                        task_mutex;
	std::condition_variable           task_cv;
	std::atomic<bool>                 stop_workers{false};

	// --- Async generation results ---
	std::queue<PendingChunk> pending_results;
	std::mutex               results_mutex;
	int                      chunks_expected  = 0;
	int                      chunks_finalized = 0;

	// --- Merged LOD meshes (LOD 2 and 3 only) ---
	// Each node holds the combined geometry of all chunks at that LOD level,
	// reducing draw calls from O(chunks) to O(1) per LOD band.
	static constexpr int MERGE_LOD_MIN = 2;
	MeshInstance3D*         merged_mesh[4]  = {};
	bool                    merged_dirty[4] = {};
	Ref<StandardMaterial3D> merged_material;

	void rebuild_merged_mesh(int lod);

	// Returns the density at any world-space position by sampling the finest
	// available LOD chunk that covers that position.  Used as the cross-LOD
	// callback in get_density_extended to avoid clamping at LOD boundaries.
	float sample_density_world(float wx, float wy, float wz) const;

	// --- Streaming mode ---
	bool     streaming_mode          = false;
	NodePath player_path;
	Node3D*  player_node             = nullptr;
	Vector3  last_player_pos;
	bool     streaming_ready         = false;
	float    stream_update_threshold = 8.0f;
	float    lod_radii[4]            = {64.0f, 256.0f, 512.0f, 1024.0f};
	int      stream_height_chunks    = 3;
	std::unordered_set<uint64_t> pending_keys;
	// Keys of chunks that have been locally modified and need saving on unload.
	std::unordered_set<uint64_t> dirty_chunk_keys;

	// --- Helpers ---
	static uint64_t chunk_key(int cx, int cy, int cz, int lod = 0);

	void start_thread_pool();
	void stop_thread_pool();
	void worker_loop();
	void submit_task(std::function<void()> task);

	// True when chunks stream around the player (either Chunk Source).
	bool    streaming_active() const;
	void    generate_chunks();
	void    spawn_mesh_chunk(int cx, int cy, int cz);
	const ember::meshsource::TriangleAssembly* get_mesh_assembly();
	// Conversion: voxelises a Mesh Chunk against the whole assembly, assigns
	// depth-based materials, and turns it into a normal Voxel Chunk (one-way).
	void    convert_mesh_chunk(Chunk* chunk);
	// Gives every Mesh Chunk in the 26-neighbourhood of (cx, cy, cz) a (cached)
	// read-only sampling grid, so a Voxel Chunk there meshes seamlessly against it.
	void    prepare_mesh_neighbours(int cx, int cy, int cz);
	// Voxelises one Mesh Chunk into its read-only sampling grid (cached).
	void    ensure_sampling_grid(Chunk* mesh_chunk);
	// Logs a warning (never an error, never blocks loading) when the Terrain Mesh
	// Set's assembly is not watertight or adjacent meshes' borders do not match.
	void    warn_if_mesh_set_invalid();
	bool    has_voxel_neighbour(int cx, int cy, int cz) const;
	void    clear_chunks();
	void    link_chunk_neighbors();
	// "This chunk is wanted": the single entry point used by fixed-grid generation
	// and streaming.  Decides how the chunk's data is produced.
	void    request_chunk(int cx, int cy, int cz, int lod, float voxel_scale);
	void    submit_chunk_generation_lod(int cx, int cy, int cz, int lod, float voxel_scale);
	// Chunk assembly, split so each Chunk Source can fill a chunk its own way:
	//   make_chunk_node -> (fill data) -> attach_chunk
	Chunk*  make_chunk_node(int cx, int cy, int cz, int lod, float voxel_scale);
	void    attach_chunk(Chunk* chunk, int cx, int cy, int cz, int lod);
	void    finalize_chunk(PendingChunk pc);
	void    link_new_chunk(Chunk* chunk, int cx, int cy, int cz, int lod);
	void    finish_terrain();

	void    resolve_or_create_world();
	void    init_streaming();
	void    update_streaming(const Vector3& player_pos);
	// Mesh Source streaming: loads the assigned chunks within lod_0_radius of the
	// player (XZ, any height) and unloads the rest.
	void    update_streaming_mesh(const Vector3& player_pos);
	void    unload_chunk_by_key(uint64_t key);

	Chunk*  get_chunk_at(int cx, int cy, int cz, int lod = 0) const;
	Chunk*  load_chunk_from_db(int cx, int cy, int cz);
	void    save_chunk_to_db(Chunk* chunk);
	ember::bridge::nodes::WorldMetadataNode* get_world_metadata_node();

	// Property getters/setters
	int   get_width() const;        void set_width(int p_width);
	int   get_height() const;       void set_height(int p_height);
	int   get_depth() const;        void set_depth(int p_depth);
	int   get_chunk_source() const;     void set_chunk_source(int p_source);
	Ref<TerrainMeshSet> get_terrain_mesh_set() const;
	void  set_terrain_mesh_set(const Ref<TerrainMeshSet> &p_set);
	int   get_seed() const;         void set_seed(int p_seed);
	int   get_chunk_size() const;   void set_chunk_size(int p_size);
	float get_island_radius() const;    void set_island_radius(float p_radius);
	float get_island_center_x() const;  void set_island_center_x(float p_x);
	float get_island_center_z() const;  void set_island_center_z(float p_z);
	NodePath get_world_metadata_node_path() const;
	void     set_world_metadata_node_path(const NodePath& p_path);
	String   get_world_id() const;
	void     set_world_id(const String& p_world_id);
	bool     get_debug_show_debug_tools() const;
	void     set_debug_show_debug_tools(bool p_show);

	bool     get_streaming_mode() const;
	void     set_streaming_mode(bool p);
	NodePath get_player_path() const;
	void     set_player_path(const NodePath& p);
	float    get_stream_update_threshold() const;
	void     set_stream_update_threshold(float p);
	float    get_lod_0_radius() const;   void set_lod_0_radius(float p);
	float    get_lod_1_radius() const;   void set_lod_1_radius(float p);
	float    get_lod_2_radius() const;   void set_lod_2_radius(float p);
	float    get_lod_3_radius() const;   void set_lod_3_radius(float p);
	int      get_stream_height_chunks() const;
	void     set_stream_height_chunks(int p);

public:
	virtual void _ready() override;
	virtual void _process(double delta) override;
	virtual void _exit_tree() override;
	void regenerate_terrain();

	// Mesh Source: checks the Terrain Mesh Set.  Returns
	//   { watertight: bool, open_edges: int, border_open_edges: int, samples: PackedVector3Array }
	// where open edges are edges that do not close up, border_open_edges are the ones
	// on a chunk border (adjacent meshes whose boundary vertices do not coincide) and
	// samples are world positions of some of them.  Advisory only.
	Dictionary validate_mesh_set();

	// Modifies all voxels within a sphere in world space, then rebuilds affected chunks.
	// density_val: 0 = air (dig), 255 = fully solid (build). material_val: see material table.
	void modify_sphere(Vector3 world_pos, float radius, int density_val, int material_val);
};
