#include "Terrain.hpp"
#include "godot/nodes/WorldMetadataNode.hpp"
#include <godot_cpp/core/print_string.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <queue>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

using namespace godot;

// ---------------------------------------------------------------------------
// Chunk key — packs (cx, cy, cz, lod) into a single uint64.
// bits 0-15:  cx  (int16 range = ±32768 chunks per axis)
// bits 16-31: cy
// bits 32-47: cz
// bits 48-55: lod (uint8)
// ---------------------------------------------------------------------------
uint64_t Terrain::chunk_key(int cx, int cy, int cz, int lod) {
	uint64_t kx = (uint64_t)(uint16_t)(int16_t)cx;
	uint64_t ky = (uint64_t)(uint16_t)(int16_t)cy;
	uint64_t kz = (uint64_t)(uint16_t)(int16_t)cz;
	uint64_t kl = (uint64_t)(uint8_t)lod;
	return kx | (ky << 16) | (kz << 32) | (kl << 48);
}

static int key_cx(uint64_t k)  { return (int)(int16_t)(uint16_t)(k & 0xFFFF); }
static int key_cy(uint64_t k)  { return (int)(int16_t)(uint16_t)((k >> 16) & 0xFFFF); }
static int key_cz(uint64_t k)  { return (int)(int16_t)(uint16_t)((k >> 32) & 0xFFFF); }
static int key_lod(uint64_t k) { return (int)((k >> 48) & 0xFF); }

// ---------------------------------------------------------------------------
// Thread pool
// ---------------------------------------------------------------------------
void Terrain::start_thread_pool() {
	int n = (int)std::thread::hardware_concurrency();
	if (n <= 0) n = 2;
	if (n > 8)  n = 8;
	stop_workers.store(false);
	worker_threads.reserve(n);
	for (int i = 0; i < n; ++i)
		worker_threads.emplace_back([this]() { worker_loop(); });
	print_line("Terrain: started ", n, " worker threads");
}

void Terrain::stop_thread_pool() {
	{
		std::lock_guard<std::mutex> lock(task_mutex);
		stop_workers.store(true);
		while (!task_queue.empty()) task_queue.pop();
	}
	task_cv.notify_all();
	for (auto& t : worker_threads) {
		if (t.joinable()) t.join();
	}
	worker_threads.clear();
}

void Terrain::worker_loop() {
	while (true) {
		std::function<void()> task;
		{
			std::unique_lock<std::mutex> lock(task_mutex);
			task_cv.wait(lock, [this] {
				return stop_workers.load() || !task_queue.empty();
			});
			if (stop_workers.load() && task_queue.empty()) break;
			task = std::move(task_queue.front());
			task_queue.pop();
		}
		task();
	}
}

void Terrain::submit_task(std::function<void()> task) {
	{
		std::lock_guard<std::mutex> lock(task_mutex);
		task_queue.push(std::move(task));
	}
	task_cv.notify_one();
}

// ---------------------------------------------------------------------------
// Godot lifecycle
// ---------------------------------------------------------------------------
void Terrain::_ready() {
	if (chunk_container == nullptr) {
		chunk_container = memnew(Node3D);
		chunk_container->set_name("ChunkContainer");
		add_child(chunk_container);
	}

	// One shared material for all merged LOD meshes.
	if (merged_material.is_null()) {
		merged_material.instantiate();
		merged_material->set_albedo(Color(1, 1, 1, 1));
		merged_material->set_shading_mode(BaseMaterial3D::SHADING_MODE_PER_PIXEL);
		merged_material->set_cull_mode(BaseMaterial3D::CULL_BACK);
		merged_material->set_flag(BaseMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR, true);
	}
	for (int lod = MERGE_LOD_MIN; lod < 4; ++lod) {
		if (merged_mesh[lod] == nullptr) {
			merged_mesh[lod] = memnew(MeshInstance3D);
			merged_mesh[lod]->set_name(String("MergedLOD") + String::num_int64(lod));
			merged_mesh[lod]->set_material_override(merged_material);
			add_child(merged_mesh[lod]);
		}
	}

	start_thread_pool();

	if (streaming_active()) {
		init_streaming();
	} else {
		if (chunk_source == CHUNK_SOURCE_VOXEL) {
			print_line("Terrain: fixed-grid ", width, "x", depth, "x", height,
			           " chunks, chunk_size=", chunk_size);
		}
		generate_chunks();
	}
}

void Terrain::_exit_tree() {
	set_process(false);
	stop_thread_pool();

	// Flush any in-memory modifications that never left the streaming radius.
	if (world_metadata_node != nullptr && !world_id.is_empty()) {
		for (uint64_t key : dirty_chunk_keys) {
			auto it = chunk_map.find(key);
			if (it != chunk_map.end() && it->second != nullptr) {
				save_chunk_to_db(it->second);
			}
		}
		dirty_chunk_keys.clear();
	}
}

void Terrain::_process(double delta) {
	// Drain completed chunk results from worker threads
	// Drain up to MAX_FINALIZE_PER_FRAME results per tick so a large burst of
	// completed worker threads never freezes the main thread for a full frame.
	static constexpr int MAX_FINALIZE_PER_FRAME = 4;
	std::vector<PendingChunk> ready;
	ready.reserve(MAX_FINALIZE_PER_FRAME);
	{
		std::lock_guard<std::mutex> lock(results_mutex);
		while (!pending_results.empty() && (int)ready.size() < MAX_FINALIZE_PER_FRAME) {
			ready.push_back(std::move(pending_results.front()));
			pending_results.pop();
		}
	}

	for (auto& pc : ready) {
		uint64_t key = chunk_key(pc.cx, pc.cy, pc.cz, pc.lod);
		pending_keys.erase(key);
		finalize_chunk(std::move(pc));
		chunks_finalized++;
		emit_signal("chunk_ready", pc.cx, pc.cy, pc.cz);
	}

	if (!streaming_active()) {
		// Fixed-grid: stop processing when all chunks are in
		if (chunks_expected > 0 && chunks_finalized >= chunks_expected) {
			chunks_expected  = 0;
			chunks_finalized = 0;
			set_process(false);
			finish_terrain();
		}
	} else {
		// Streaming: fire terrain_ready once when the first batch settles
		if (!streaming_ready && pending_keys.empty() && !chunk_map.empty()) {
			streaming_ready = true;
			finish_terrain();
		}

		// Resolve player node as soon as it enters the tree
		if (player_node == nullptr && !player_path.is_empty()) {
			Node* n = get_node_or_null(player_path);
			if (n) player_node = Object::cast_to<Node3D>(n);
		}

		// Update streaming on first tick (before any chunks exist) or when
		// the player has moved far enough to cross a chunk boundary
		Vector3 pos = player_node
		    ? player_node->get_global_position()
		    : Vector3(0.0f, 0.0f, 0.0f);

		bool first_tick = (!streaming_ready && chunk_map.empty() && pending_keys.empty());
		if (first_tick || (pos - last_player_pos).length() >= stream_update_threshold) {
			last_player_pos = pos;
			update_streaming(pos);

			// A Mesh Source has no async work to wait for: it is ready after its
			// first update, even if no assigned chunk is within range.
			if (chunk_source == CHUNK_SOURCE_MESH && !streaming_ready) {
				streaming_ready = true;
				finish_terrain();
			}
		}

		// Lazily rebuild merged LOD meshes after chunk streams.
		for (int lod = MERGE_LOD_MIN; lod < 4; ++lod) {
			if (merged_dirty[lod]) rebuild_merged_mesh(lod);
		}
	}
}

void Terrain::_bind_methods() {
	ADD_SIGNAL(MethodInfo("chunk_ready",
		PropertyInfo(Variant::INT, "cx"),
		PropertyInfo(Variant::INT, "cy"),
		PropertyInfo(Variant::INT, "cz")));
	ADD_SIGNAL(MethodInfo("terrain_ready"));

	ClassDB::bind_method(D_METHOD("regenerate_terrain"), &Terrain::regenerate_terrain);
	ClassDB::bind_method(D_METHOD("validate_mesh_set"), &Terrain::validate_mesh_set);
	ClassDB::bind_method(
	    D_METHOD("modify_sphere", "world_pos", "radius", "density", "material"),
	    &Terrain::modify_sphere);

	// Fixed-grid properties
	ClassDB::bind_method(D_METHOD("get_width"),  &Terrain::get_width);
	ClassDB::bind_method(D_METHOD("set_width", "width"), &Terrain::set_width);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "width", PROPERTY_HINT_RANGE, "1,100,1"), "set_width", "get_width");

	ClassDB::bind_method(D_METHOD("get_height"), &Terrain::get_height);
	ClassDB::bind_method(D_METHOD("set_height", "height"), &Terrain::set_height);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "height", PROPERTY_HINT_RANGE, "1,100,1"), "set_height", "get_height");

	ClassDB::bind_method(D_METHOD("get_depth"),  &Terrain::get_depth);
	ClassDB::bind_method(D_METHOD("set_depth", "depth"), &Terrain::set_depth);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "depth", PROPERTY_HINT_RANGE, "1,16,1"), "set_depth", "get_depth");

	ClassDB::bind_method(D_METHOD("get_chunk_source"), &Terrain::get_chunk_source);
	ClassDB::bind_method(D_METHOD("set_chunk_source", "source"), &Terrain::set_chunk_source);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "chunk_source", PROPERTY_HINT_ENUM, "Voxel,Mesh"), "set_chunk_source", "get_chunk_source");

	ClassDB::bind_method(D_METHOD("get_terrain_mesh_set"), &Terrain::get_terrain_mesh_set);
	ClassDB::bind_method(D_METHOD("set_terrain_mesh_set", "mesh_set"), &Terrain::set_terrain_mesh_set);
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "terrain_mesh_set", PROPERTY_HINT_RESOURCE_TYPE, "TerrainMeshSet"),
	             "set_terrain_mesh_set", "get_terrain_mesh_set");

	ClassDB::bind_method(D_METHOD("get_seed"),   &Terrain::get_seed);
	ClassDB::bind_method(D_METHOD("set_seed", "seed"), &Terrain::set_seed);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "seed"), "set_seed", "get_seed");

	ClassDB::bind_method(D_METHOD("get_chunk_size"), &Terrain::get_chunk_size);
	ClassDB::bind_method(D_METHOD("set_chunk_size", "size"), &Terrain::set_chunk_size);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "chunk_size", PROPERTY_HINT_RANGE, "8,64,1"), "set_chunk_size", "get_chunk_size");

	ClassDB::bind_method(D_METHOD("get_island_radius"), &Terrain::get_island_radius);
	ClassDB::bind_method(D_METHOD("set_island_radius", "radius"), &Terrain::set_island_radius);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "island_radius", PROPERTY_HINT_RANGE, "64,8192,16"), "set_island_radius", "get_island_radius");

	ClassDB::bind_method(D_METHOD("get_island_center_x"), &Terrain::get_island_center_x);
	ClassDB::bind_method(D_METHOD("set_island_center_x", "x"), &Terrain::set_island_center_x);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "island_center_x"), "set_island_center_x", "get_island_center_x");

	ClassDB::bind_method(D_METHOD("get_island_center_z"), &Terrain::get_island_center_z);
	ClassDB::bind_method(D_METHOD("set_island_center_z", "z"), &Terrain::set_island_center_z);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "island_center_z"), "set_island_center_z", "get_island_center_z");

	ClassDB::bind_method(D_METHOD("get_world_metadata_node_path"), &Terrain::get_world_metadata_node_path);
	ClassDB::bind_method(D_METHOD("set_world_metadata_node_path", "path"), &Terrain::set_world_metadata_node_path);
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "world_metadata_node_path"), "set_world_metadata_node_path", "get_world_metadata_node_path");

	ClassDB::bind_method(D_METHOD("get_world_id"), &Terrain::get_world_id);
	ClassDB::bind_method(D_METHOD("set_world_id", "world_id"), &Terrain::set_world_id);
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "world_id"), "set_world_id", "get_world_id");

	ADD_GROUP("Debug", "debug_");
	ClassDB::bind_method(D_METHOD("get_debug_show_debug_tools"), &Terrain::get_debug_show_debug_tools);
	ClassDB::bind_method(D_METHOD("set_debug_show_debug_tools", "show"), &Terrain::set_debug_show_debug_tools);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "debug_show_debug_tools"), "set_debug_show_debug_tools", "get_debug_show_debug_tools");

	// Streaming properties
	ADD_GROUP("Streaming", "");
	ClassDB::bind_method(D_METHOD("get_streaming_mode"), &Terrain::get_streaming_mode);
	ClassDB::bind_method(D_METHOD("set_streaming_mode", "enabled"), &Terrain::set_streaming_mode);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "streaming_mode"), "set_streaming_mode", "get_streaming_mode");

	ClassDB::bind_method(D_METHOD("get_player_path"), &Terrain::get_player_path);
	ClassDB::bind_method(D_METHOD("set_player_path", "path"), &Terrain::set_player_path);
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "player_path"), "set_player_path", "get_player_path");

	ClassDB::bind_method(D_METHOD("get_stream_update_threshold"), &Terrain::get_stream_update_threshold);
	ClassDB::bind_method(D_METHOD("set_stream_update_threshold", "t"), &Terrain::set_stream_update_threshold);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "stream_update_threshold", PROPERTY_HINT_RANGE, "1,64,1"), "set_stream_update_threshold", "get_stream_update_threshold");

	ClassDB::bind_method(D_METHOD("get_lod_0_radius"), &Terrain::get_lod_0_radius);
	ClassDB::bind_method(D_METHOD("set_lod_0_radius", "r"), &Terrain::set_lod_0_radius);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "lod_0_radius", PROPERTY_HINT_RANGE, "16,512,8"), "set_lod_0_radius", "get_lod_0_radius");

	ClassDB::bind_method(D_METHOD("get_lod_1_radius"), &Terrain::get_lod_1_radius);
	ClassDB::bind_method(D_METHOD("set_lod_1_radius", "r"), &Terrain::set_lod_1_radius);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "lod_1_radius", PROPERTY_HINT_RANGE, "32,1024,16"), "set_lod_1_radius", "get_lod_1_radius");

	ClassDB::bind_method(D_METHOD("get_lod_2_radius"), &Terrain::get_lod_2_radius);
	ClassDB::bind_method(D_METHOD("set_lod_2_radius", "r"), &Terrain::set_lod_2_radius);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "lod_2_radius", PROPERTY_HINT_RANGE, "64,2048,32"), "set_lod_2_radius", "get_lod_2_radius");

	ClassDB::bind_method(D_METHOD("get_lod_3_radius"), &Terrain::get_lod_3_radius);
	ClassDB::bind_method(D_METHOD("set_lod_3_radius", "r"), &Terrain::set_lod_3_radius);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "lod_3_radius", PROPERTY_HINT_RANGE, "128,4096,64"), "set_lod_3_radius", "get_lod_3_radius");

	ClassDB::bind_method(D_METHOD("get_stream_height_chunks"), &Terrain::get_stream_height_chunks);
	ClassDB::bind_method(D_METHOD("set_stream_height_chunks", "n"), &Terrain::set_stream_height_chunks);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "stream_height_chunks", PROPERTY_HINT_RANGE, "1,16,1"), "set_stream_height_chunks", "get_stream_height_chunks");
}

// ---------------------------------------------------------------------------
// World resolution — ensure a valid world_id before any chunk work
// ---------------------------------------------------------------------------
void Terrain::resolve_or_create_world() {
	if (world_metadata_node == nullptr) return;

	// Verify any preset world_id is actually in the DB.
	if (!world_id.is_empty()) {
		Dictionary w = world_metadata_node->get_world(world_id);
		if (w.has("id")) {
			print_line("Terrain: using world '", world_id, "'");
			return;
		}
		print_line("Terrain: world_id '", world_id, "' not found in DB — searching for existing world");
		world_id = "";  // clear so adopt-path runs below
	}

	// Try to adopt the first world already in the DB.
	PackedStringArray ids = world_metadata_node->list_world_ids();
	if (ids.size() > 0) {
		world_id = ids[0];
		print_line("Terrain: adopted existing world '", world_id, "'");
		return;
	}

	// No worlds exist — create one.
	print_line("Terrain: no worlds in DB — creating new world");
	Dictionary result = world_metadata_node->create_world(seed, width, height, depth);
	if (result.has("id")) {
		world_id = result["id"];
		print_line("Terrain: created world '", world_id, "'");
	} else {
		print_line("Terrain: WARNING — failed to create world in DB, running without persistence");
	}
}

// ---------------------------------------------------------------------------
// Chunk generation — fixed-grid mode
// ---------------------------------------------------------------------------
bool Terrain::streaming_active() const {
	return streaming_mode;
}

void Terrain::generate_chunks() {
	clear_chunks();

	chunks_expected  = 0;
	chunks_finalized = 0;

	if (chunk_source == CHUNK_SOURCE_MESH) {
		// Mesh Source: the set defines which chunks exist.  Chunks are built
		// synchronously on the main thread (there is no noise to compute), so
		// there is nothing to wait for.  Saved (converted) chunks win over the set.
		world_metadata_node = get_world_metadata_node();
		resolve_or_create_world();
		if (terrain_mesh_set.is_null()) {
			UtilityFunctions::push_warning("Terrain: chunk_source is Mesh but terrain_mesh_set is not set.");
		} else {
			Array coords = terrain_mesh_set->get_chunk_coords();
			print_line("Terrain: mesh source, ", coords.size(), " assigned chunks, chunk_size=", chunk_size);
			warn_if_mesh_set_invalid();
			for (int i = 0; i < coords.size(); ++i) {
				Vector3i c = coords[i];
				request_chunk(c.x, c.y, c.z, 0, 1.0f);
				if (get_chunk_at(c.x, c.y, c.z, 0) != nullptr) {
					emit_signal("chunk_ready", c.x, c.y, c.z);
				}
			}
		}
		// Finish on the next idle frame, like the Voxel Source's async generation,
		// so a caller can await terrain_ready right after add_child.
		callable_mp(this, &Terrain::finish_terrain).call_deferred();
		return;
	}

	world_metadata_node = get_world_metadata_node();
	resolve_or_create_world();

	print_line("Terrain: queuing ", width * height * depth, " chunks...");

	for (int cy = 0; cy < depth;  ++cy) {
	for (int cz = 0; cz < height; ++cz) {
	for (int cx = 0; cx < width;  ++cx) {

		if (world_metadata_node != nullptr && !world_id.is_empty()) {
			Chunk* chunk = load_chunk_from_db(cx, cy, cz);
			if (chunk != nullptr) {
				chunk->set_position(Vector3(
				    (float)(cx * chunk_size),
				    (float)(cy * chunk_size),
				    (float)(cz * chunk_size)));
				chunk_container->add_child(chunk);
				chunk_map[chunk_key(cx, cy, cz, 0)] = chunk;
				emit_signal("chunk_ready", cx, cy, cz);
				continue;
			}
		}

		chunks_expected++;
		request_chunk(cx, cy, cz, 0, 1.0f);
	}}}

	if (chunks_expected > 0) {
		set_process(true);
	} else {
		finish_terrain();
	}
}

// The single entry point for "this chunk is wanted".  Fixed-grid generation and
// streaming both call it; it decides how the chunk's data is produced.  Today the
// only Chunk Source is Voxel (noise on a worker thread).
void Terrain::request_chunk(int cx, int cy, int cz, int lod, float voxel_scale) {
	if (chunk_source == CHUNK_SOURCE_MESH) {
		spawn_mesh_chunk(cx, cy, cz);
		return;
	}
	submit_chunk_generation_lod(cx, cy, cz, lod, voxel_scale);
}

// Mesh Source: creates the Mesh Chunk for an assigned coordinate.  Synchronous —
// the authored mesh is already a resource, so there is no worker-thread step.
void Terrain::spawn_mesh_chunk(int cx, int cy, int cz) {
	if (terrain_mesh_set.is_null()) return;

	// A saved copy is a previously converted chunk, i.e. an ordinary Voxel Chunk
	// carrying the player's edits; it wins over the authored mesh.
	if (world_metadata_node != nullptr && !world_id.is_empty()) {
		Chunk* saved = load_chunk_from_db(cx, cy, cz);
		if (saved != nullptr) {
			if (saved->get_density_data().size() == chunk_size * chunk_size * chunk_size) {
				saved->set_position(Vector3((float)(cx * chunk_size), (float)(cy * chunk_size), (float)(cz * chunk_size)));
				saved->set_cross_lod_fn([this](float wx, float wy, float wz) {
					return sample_density_world(wx, wy, wz);
				});
				attach_chunk(saved, cx, cy, cz, 0);
				return;
			}
			UtilityFunctions::push_warning(String("Terrain: saved chunk (")
			    + String::num_int64(cx) + ", " + String::num_int64(cy) + ", " + String::num_int64(cz)
			    + ") does not match chunk_size " + String::num_int64(chunk_size)
			    + "; using the authored mesh instead.");
			memdelete(saved);
		}
	}

	Ref<Mesh> mesh = terrain_mesh_set->get_chunk_mesh(Vector3i(cx, cy, cz));
	if (mesh.is_null()) return;

	// Authored meshes are in chunk-local space.  A mesh that leaves its chunk's
	// bounds is allowed (it may be deliberate) but is almost always an authoring
	// mistake, so say so.
	const float tol = 0.001f;
	AABB box = mesh->get_aabb();
	Vector3 lo = box.position;
	Vector3 hi = box.position + box.size;
	if (lo.x < -tol || lo.y < -tol || lo.z < -tol ||
	    hi.x > chunk_size + tol || hi.y > chunk_size + tol || hi.z > chunk_size + tol) {
		UtilityFunctions::push_warning(String("Terrain: mesh for chunk (")
		    + String::num_int64(cx) + ", " + String::num_int64(cy) + ", " + String::num_int64(cz)
		    + ") extends outside the chunk bounds [0, " + String::num_int64(chunk_size)
		    + "]; it is used as authored.");
	}

	Chunk* chunk = make_chunk_node(cx, cy, cz, 0, 1.0f);
	chunk->set_authored_mesh(mesh);
	attach_chunk(chunk, cx, cy, cz, 0);
}

// Builds (once) the triangle assembly of every mesh in the Terrain Mesh Set, in
// the set's world space.  Voxelising one chunk must see its neighbours' triangles
// so that caves can cross chunk borders.
const ember::meshsource::TriangleAssembly* Terrain::get_mesh_assembly() {
	if (mesh_assembly) return mesh_assembly.get();
	if (terrain_mesh_set.is_null()) return nullptr;

	auto assembly = std::make_unique<ember::meshsource::TriangleAssembly>(chunk_size);
	Array coords = terrain_mesh_set->get_chunk_coords();
	for (int i = 0; i < coords.size(); ++i) {
		Vector3i c = coords[i];
		Ref<Mesh> mesh = terrain_mesh_set->get_chunk_mesh(c);
		if (mesh.is_null()) continue;

		PackedVector3Array faces = mesh->get_faces();  // flat triangle list, chunk-local
		std::vector<ember::meshsource::Triangle> tris;
		tris.reserve((size_t)faces.size() / 3);
		for (int f = 0; f + 2 < faces.size(); f += 3) {
			ember::meshsource::Triangle t;
			t.a = { faces[f].x,     faces[f].y,     faces[f].z };
			t.b = { faces[f + 1].x, faces[f + 1].y, faces[f + 1].z };
			t.c = { faces[f + 2].x, faces[f + 2].y, faces[f + 2].z };
			tris.push_back(t);
		}
		assembly->add_chunk(c.x, c.y, c.z, tris);
	}
	mesh_assembly = std::move(assembly);
	return mesh_assembly.get();
}

void Terrain::prepare_mesh_neighbours(int cx, int cy, int cz) {
	const ember::meshsource::TriangleAssembly* assembly = get_mesh_assembly();
	if (assembly == nullptr) return;
	const int cs = chunk_size;

	// Marching Cubes reads density through chains of up to three neighbour hops, so
	// edge and corner neighbours matter as well as face neighbours.
	for (int dz = -1; dz <= 1; ++dz) {
		for (int dy = -1; dy <= 1; ++dy) {
			for (int dx = -1; dx <= 1; ++dx) {
				if (dx == 0 && dy == 0 && dz == 0) continue;
				Chunk* nb = get_chunk_at(cx + dx, cy + dy, cz + dz, 0);
				if (nb == nullptr || !nb->is_mesh_chunk()) continue;
				ensure_sampling_grid(nb);
			}
		}
	}
}

Dictionary Terrain::validate_mesh_set() {
	Dictionary result;
	result["watertight"] = true;
	result["open_edges"] = 0;
	result["border_open_edges"] = 0;
	result["samples"] = PackedVector3Array();

	const ember::meshsource::TriangleAssembly* assembly = get_mesh_assembly();
	if (assembly == nullptr) return result;

	ember::meshsource::ValidationReport report = ember::meshsource::validate_assembly(*assembly);
	PackedVector3Array samples;
	for (const auto& s : report.samples) samples.push_back(Vector3(s.x, s.y, s.z));
	result["watertight"]        = report.watertight();
	result["open_edges"]        = (int64_t)report.open_edges;
	result["border_open_edges"] = (int64_t)report.border_open_edges;
	result["samples"]           = samples;
	return result;
}

void Terrain::warn_if_mesh_set_invalid() {
	Dictionary r = validate_mesh_set();
	if ((bool)r["watertight"]) return;

	PackedVector3Array samples = r["samples"];
	String where = samples.size() > 0 ? String(" First open edge near ") + String(Variant(samples[0])) + "." : String();
	UtilityFunctions::push_warning(String("Terrain: the Terrain Mesh Set is not watertight: ")
	    + String::num_int64((int64_t)r["open_edges"]) + " open edge(s), "
	    + String::num_int64((int64_t)r["border_open_edges"]) + " of them on chunk borders where adjacent meshes' "
	    "boundary vertices do not coincide." + where
	    + " Rendering and collision are unaffected, but deforming (Conversion) may classify solid and air wrongly.");
}

void Terrain::ensure_sampling_grid(Chunk* mesh_chunk) {
	if (mesh_chunk == nullptr || !mesh_chunk->is_mesh_chunk() || mesh_chunk->has_sampling_grid()) return;
	const ember::meshsource::TriangleAssembly* assembly = get_mesh_assembly();
	if (assembly == nullptr) return;
	const int cs = chunk_size;

	std::vector<uint8_t> grid = assembly->voxelize(
	    mesh_chunk->get_chunk_pos_x(), mesh_chunk->get_chunk_pos_y(), mesh_chunk->get_chunk_pos_z(), cs, cs, cs);
	PackedByteArray pba;
	pba.resize((int)grid.size());
	memcpy(pba.ptrw(), grid.data(), grid.size());
	mesh_chunk->set_sampling_grid(pba);
}

bool Terrain::has_voxel_neighbour(int cx, int cy, int cz) const {
	for (int dz = -1; dz <= 1; ++dz) {
		for (int dy = -1; dy <= 1; ++dy) {
			for (int dx = -1; dx <= 1; ++dx) {
				if (dx == 0 && dy == 0 && dz == 0) continue;
				Chunk* nb = get_chunk_at(cx + dx, cy + dy, cz + dz, 0);
				if (nb != nullptr && !nb->is_mesh_chunk()) return true;
			}
		}
	}
	return false;
}

void Terrain::convert_mesh_chunk(Chunk* chunk) {
	const ember::meshsource::TriangleAssembly* assembly = get_mesh_assembly();
	if (assembly == nullptr || chunk == nullptr || !chunk->is_mesh_chunk()) return;

	const int cx = chunk->get_chunk_pos_x();
	const int cy = chunk->get_chunk_pos_y();
	const int cz = chunk->get_chunk_pos_z();
	const int cs = chunk_size;

	std::vector<float> depth;
	std::vector<uint8_t> density = assembly->voxelize(cx, cy, cz, cs, cs, cs, &depth);

	PackedByteArray density_pba, material_pba;
	density_pba.resize((int)density.size());
	material_pba.resize((int)density.size());
	for (int z = 0; z < cs; ++z) {
		for (int y = 0; y < cs; ++y) {
			for (int x = 0; x < cs; ++x) {
				const int i = x + y * cs + z * cs * cs;
				density_pba[i] = density[i];
				material_pba[i] = (density[i] == 0) ? 0
				    : Chunk::material_for_depth(
				          (float)(cx * cs + x), (float)(cy * cs + y), (float)(cz * cs + z),
				          depth[i], seed);
			}
		}
	}

	// Authored neighbours need sampling grids BEFORE this chunk first meshes, or
	// Marching Cubes would treat them as air and wall off the shared border.
	prepare_mesh_neighbours(cx, cy, cz);

	// One-way: from here on this is an ordinary Voxel Chunk.  set_density_data
	// rebuilds the surface (and collision) with Marching Cubes.
	chunk->clear_authored_mesh();
	chunk->set_material_data(material_pba);
	chunk->set_density_data(density_pba);
}

void Terrain::submit_chunk_generation_lod(int cx, int cy, int cz, int lod, float voxel_scale) {
	int   cs  = chunk_size;
	int   s   = seed;
	float ir  = island_radius;
	float icx = island_center_x;
	float icz = island_center_z;
	float vs  = voxel_scale;

	submit_task([this, cx, cy, cz, lod, cs, s, ir, icx, icz, vs]() {
		PendingChunk pc;
		pc.cx          = cx;
		pc.cy          = cy;
		pc.cz          = cz;
		pc.lod         = lod;
		pc.voxel_scale = vs;
		Chunk::compute_noise_data(cx, cy, cz, cs, s, ir, icx, icz,
		                          pc.density, pc.material, vs);
		{
			std::lock_guard<std::mutex> lock(results_mutex);
			pending_results.push(std::move(pc));
		}
	});
}

// Creates and configures a Chunk node (identity, size, transform, cross-LOD
// sampler) without adding it to the scene.  The caller fills in the chunk's data
// and then calls attach_chunk(): data must be set BEFORE the chunk enters the tree,
// because Chunk::_ready() fills an empty chunk with default noise.
Chunk* Terrain::make_chunk_node(int cx, int cy, int cz, int lod, float voxel_scale) {
	Chunk* chunk = memnew(Chunk);
	chunk->set_chunk_pos_x(cx);
	chunk->set_chunk_pos_y(cy);
	chunk->set_chunk_pos_z(cz);
	chunk->set_chunk_size_x(chunk_size);
	chunk->set_chunk_size_y(chunk_size);
	chunk->set_chunk_size_z(chunk_size);
	chunk->set_lod_level(lod);
	chunk->set_name(String("Chunk_")
	    + String::num_int64(lod) + "_"
	    + String::num_int64(cx)  + "_"
	    + String::num_int64(cy)  + "_"
	    + String::num_int64(cz));

	float world_x = (float)cx * chunk_size * voxel_scale;
	float world_y = (float)cy * chunk_size * voxel_scale;
	float world_z = (float)cz * chunk_size * voxel_scale;
	chunk->set_position(Vector3(world_x, world_y, world_z));
	if (voxel_scale != 1.0f) {
		chunk->set_scale(Vector3(voxel_scale, voxel_scale, voxel_scale));
	}

	// Provide a world-space density sampler so get_density_extended can cross
	// LOD band boundaries instead of clamping at transition seams.
	chunk->set_cross_lod_fn([this](float wx, float wy, float wz) {
		return sample_density_world(wx, wy, wz);
	});
	return chunk;
}

// Adds a filled chunk to the scene and registers it.  In streaming mode, also
// does incremental neighbor linking and mesh build.
void Terrain::attach_chunk(Chunk* chunk, int cx, int cy, int cz, int lod) {
	chunk_container->add_child(chunk);
	chunk_map[chunk_key(cx, cy, cz, lod)] = chunk;

	// Mesh Source: a Voxel Chunk and an authored neighbour must agree on the density
	// across their border before either meshes, whichever of the two arrives first.
	if (chunk_source == CHUNK_SOURCE_MESH) {
		if (chunk->is_mesh_chunk()) {
			if (has_voxel_neighbour(cx, cy, cz)) ensure_sampling_grid(chunk);
		} else {
			prepare_mesh_neighbours(cx, cy, cz);
		}
	}

	// In streaming mode: link neighbors immediately and build this chunk's mesh.
	// In fixed-grid mode: finish_terrain() does a single batch link + rebuild.
	if (streaming_active()) {
		link_new_chunk(chunk, cx, cy, cz, lod);
		// For LOD 2+: hide the individual mesh and let the merged mesh show it.
		if (lod >= MERGE_LOD_MIN) {
			chunk->set_mesh_visible(false);
			merged_dirty[lod] = true;
		}
	}
}

// Called on the main thread with a worker's noise result: creates the Chunk,
// fills its voxel data, and attaches it.
void Terrain::finalize_chunk(PendingChunk pc) {
	Chunk* chunk = make_chunk_node(pc.cx, pc.cy, pc.cz, pc.lod, pc.voxel_scale);

	PackedByteArray density_pba, material_pba;
	density_pba.resize((int)pc.density.size());
	material_pba.resize((int)pc.material.size());
	memcpy(density_pba.ptrw(), pc.density.data(), pc.density.size());
	memcpy(material_pba.ptrw(), pc.material.data(), pc.material.size());
	chunk->set_density_data(density_pba);
	chunk->set_material_data(material_pba);

	attach_chunk(chunk, pc.cx, pc.cy, pc.cz, pc.lod);
}

// Incrementally links a newly placed chunk to its existing same-LOD neighbors
// and rebuilds affected meshes so seams update in real time.
//
// Edge-adjacent chunks (2-hop diagonal neighbors) are also rebuilt because
// gradient normals at chunk corners sample density through a chain of two face
// neighbors.  Example: chunk (6,1,3)'s gradient at its -X/+Y corner calls
// density_fn(-1,16,z), which chains (6,1,3)→(5,1,3)→(5,2,3).  When chunk
// (5,2,3) arrives it sets (5,1,3)'s +Y slot, making that chain valid — but
// only (5,1,3) is a face neighbor of (5,2,3) and gets a direct rebuild trigger.
// (6,1,3) is an edge neighbor; without this extra pass it would keep using the
// stale gradient that was computed before (5,2,3) existed.
void Terrain::link_new_chunk(Chunk* chunk, int cx, int cy, int cz, int lod) {
	static const int dx[6] = {-1, 1, 0, 0, 0, 0};
	static const int dy[6] = { 0, 0,-1, 1, 0, 0};
	static const int dz[6] = { 0, 0, 0, 0,-1, 1};
	static const NeighborDirection self_dir[6] = {
	    NEIGHBOR_NEG_X, NEIGHBOR_POS_X,
	    NEIGHBOR_NEG_Y, NEIGHBOR_POS_Y,
	    NEIGHBOR_NEG_Z, NEIGHBOR_POS_Z
	};
	static const NeighborDirection back_dir[6] = {
	    NEIGHBOR_POS_X, NEIGHBOR_NEG_X,
	    NEIGHBOR_POS_Y, NEIGHBOR_NEG_Y,
	    NEIGHBOR_POS_Z, NEIGHBOR_NEG_Z
	};

	// Link this chunk to its 6 face neighbors and rebuild them.
	for (int d = 0; d < 6; ++d) {
		Chunk* nb = get_chunk_at(cx + dx[d], cy + dy[d], cz + dz[d], lod);
		chunk->set_neighbor(self_dir[d], nb);
		if (nb) {
			nb->set_neighbor(back_dir[d], chunk);
			nb->rebuild_mesh();
		}
	}
	chunk->rebuild_mesh();

	// Rebuild the 12 edge-adjacent chunks (2-hop diagonals).  Their gradient
	// chains pass through one of this chunk's face neighbors, so they need a
	// re-bake now that the face neighbor's back-link to this chunk is set.
	static const int edx[12] = {-1,-1, 1, 1,  -1,-1, 1, 1,   0, 0, 0, 0};
	static const int edy[12] = {-1, 1,-1, 1,   0, 0, 0, 0,  -1,-1, 1, 1};
	static const int edz[12] = { 0, 0, 0, 0,  -1, 1,-1, 1,  -1, 1,-1, 1};
	for (int e = 0; e < 12; ++e) {
		Chunk* en = get_chunk_at(cx + edx[e], cy + edy[e], cz + edz[e], lod);
		if (en) en->rebuild_mesh();
	}
}

// Called once the initial batch is done (fixed-grid or first streaming pass).
void Terrain::finish_terrain() {
	if (!streaming_active()) {
		print_line("Terrain: linking neighbors and building meshes...");
		link_chunk_neighbors();
		for (auto& [key, chunk] : chunk_map) {
			if (chunk != nullptr) chunk->rebuild_mesh();
		}
		// Hide per-chunk meshes for merged LODs and build the merged meshes.
		for (auto& [key, chunk] : chunk_map) {
			if (chunk != nullptr && key_lod(key) >= MERGE_LOD_MIN)
				chunk->set_mesh_visible(false);
		}
		for (int lod = MERGE_LOD_MIN; lod < 4; ++lod) {
			rebuild_merged_mesh(lod);
		}
	}
	print_line("Terrain: ready (", chunk_map.size(), " chunks)");
	emit_signal("terrain_ready");
}

// ---------------------------------------------------------------------------
// Streaming mode
// ---------------------------------------------------------------------------
void Terrain::init_streaming() {
	streaming_ready  = false;
	chunks_expected  = 0;
	chunks_finalized = 0;
	pending_keys.clear();

	world_metadata_node = get_world_metadata_node();
	resolve_or_create_world();
	if (chunk_source == CHUNK_SOURCE_MESH) warn_if_mesh_set_invalid();

	if (player_path.is_empty()) {
		UtilityFunctions::push_error("Terrain: streaming_mode is enabled but player_path is not set. "
		           "Set the player_path property to a Node3D in the Inspector, then restart.");
		return;
	}

	Node* n = get_node_or_null(player_path);
	if (!n) {
		UtilityFunctions::push_error(String("Terrain: streaming_mode is enabled but player_path '") +
		           String(player_path) + "' did not resolve to a node. "
		           "Check that the path is correct and the node exists in the scene.");
		return;
	}
	player_node = Object::cast_to<Node3D>(n);
	if (!player_node) {
		UtilityFunctions::push_error(String("Terrain: player_path '") + String(player_path) +
		           "' resolved to a node that is not a Node3D.");
		return;
	}

	set_process(true);
	print_line("Terrain: streaming mode, LOD radii=[",
	    lod_radii[0], ",", lod_radii[1], ",", lod_radii[2], ",", lod_radii[3],
	    "], height_chunks=", stream_height_chunks,
	    ", update_threshold=", stream_update_threshold, "m");
}

// CLIPBOX streaming: for each of 4 LOD rings, compute the desired set of
// chunks (box-shaped shell around the player), submit new ones, unload old ones.
void Terrain::update_streaming(const Vector3& player_pos) {
	if (chunk_source == CHUNK_SOURCE_MESH) {
		update_streaming_mesh(player_pos);
		return;
	}
	for (int lod = 0; lod < 4; ++lod) {
		float vs             = (float)(1 << lod);           // 1, 2, 4, 8
		float chunk_world_sz = (float)chunk_size * vs;
		float outer_r        = lod_radii[lod];
		float inner_r        = (lod > 0) ? lod_radii[lod - 1] : 0.0f;

		// Bounding box in chunk grid coordinates
		int cx_min = (int)std::floor((player_pos.x - outer_r) / chunk_world_sz);
		int cx_max = (int)std::floor((player_pos.x + outer_r) / chunk_world_sz);
		int cz_min = (int)std::floor((player_pos.z - outer_r) / chunk_world_sz);
		int cz_max = (int)std::floor((player_pos.z + outer_r) / chunk_world_sz);

		// Build desired set: chunk centre must be inside outer box, outside inner box
		std::unordered_set<uint64_t> desired;
		for (int cz = cz_min; cz <= cz_max; ++cz) {
			for (int cx = cx_min; cx <= cx_max; ++cx) {
				float cx_world = (cx + 0.5f) * chunk_world_sz;
				float cz_world = (cz + 0.5f) * chunk_world_sz;
				float adx = std::abs(cx_world - player_pos.x);
				float adz = std::abs(cz_world - player_pos.z);
				if (adx > outer_r || adz > outer_r) continue;
				if (lod > 0 && adx < inner_r && adz < inner_r) continue;
				for (int cy = 0; cy < stream_height_chunks; ++cy) {
					desired.insert(chunk_key(cx, cy, cz, lod));
				}
			}
		}

		// Submit newly desired chunks
		for (uint64_t key : desired) {
			if (chunk_map.count(key) == 0 && pending_keys.count(key) == 0) {
				pending_keys.insert(key);
				request_chunk(
				    key_cx(key), key_cy(key), key_cz(key), lod, vs);
			}
		}

		// Unload chunks that are no longer desired at this LOD
		std::vector<uint64_t> to_unload;
		for (auto& [key, chunk] : chunk_map) {
			if (key_lod(key) != lod) continue;
			if (desired.count(key) == 0) to_unload.push_back(key);
		}
		for (uint64_t key : to_unload) unload_chunk_by_key(key);
	}
}

// Mesh Source streaming.  The Terrain Mesh Set says which chunks exist; a chunk is
// wanted when its centre is within lod_0_radius of the player on X and Z.  Height
// is ignored (authored terrain may be multi-level) and so are stream_height_chunks
// and the island settings.  Unassigned coordinates are never requested.
void Terrain::update_streaming_mesh(const Vector3& player_pos) {
	if (terrain_mesh_set.is_null()) return;

	const float radius = lod_radii[0];
	const float cs     = (float)chunk_size;

	std::unordered_set<uint64_t> desired;
	Array coords = terrain_mesh_set->get_chunk_coords();
	for (int i = 0; i < coords.size(); ++i) {
		Vector3i c = coords[i];
		float centre_x = ((float)c.x + 0.5f) * cs;
		float centre_z = ((float)c.z + 0.5f) * cs;
		if (std::abs(centre_x - player_pos.x) > radius || std::abs(centre_z - player_pos.z) > radius) continue;
		desired.insert(chunk_key(c.x, c.y, c.z, 0));
	}

	for (uint64_t key : desired) {
		if (chunk_map.count(key) != 0) continue;
		request_chunk(key_cx(key), key_cy(key), key_cz(key), 0, 1.0f);
		if (chunk_map.count(key) != 0) {
			emit_signal("chunk_ready", key_cx(key), key_cy(key), key_cz(key));
		}
	}

	std::vector<uint64_t> to_unload;
	for (auto& [key, chunk] : chunk_map) {
		if (desired.count(key) == 0) to_unload.push_back(key);
	}
	for (uint64_t key : to_unload) unload_chunk_by_key(key);
}

// Removes a chunk from the scene, clears its neighbor back-references,
// and triggers narrow mesh rebuilds on its former neighbors.
void Terrain::unload_chunk_by_key(uint64_t key) {
	auto it = chunk_map.find(key);
	if (it == chunk_map.end()) return;
	Chunk* chunk = it->second;
	int unloading_lod = key_lod(key);
	chunk_map.erase(it);
	if (chunk == nullptr) return;

	static const NeighborDirection back_dir[6] = {
	    NEIGHBOR_POS_X, NEIGHBOR_NEG_X,
	    NEIGHBOR_POS_Y, NEIGHBOR_NEG_Y,
	    NEIGHBOR_POS_Z, NEIGHBOR_NEG_Z
	};

	for (int d = 0; d < 6; ++d) {
		Chunk* nb = chunk->get_neighbor((NeighborDirection)d);
		if (nb) {
			nb->set_neighbor(back_dir[d], nullptr);
			nb->rebuild_mesh();
		}
	}

	if (world_metadata_node != nullptr && !world_id.is_empty()) {
		if (dirty_chunk_keys.erase(key) > 0) {
			save_chunk_to_db(chunk);
		}
	}

	chunk->queue_free();

	// Distant LOD levels use a merged mesh — mark it for rebuild.
	if (unloading_lod >= MERGE_LOD_MIN) {
		merged_dirty[unloading_lod] = true;
	}
}

// ---------------------------------------------------------------------------
// Chunk management — shared helpers
// ---------------------------------------------------------------------------
void Terrain::clear_chunks() {
	set_process(false);
	mesh_assembly.reset();  // the set may have changed; rebuild on next Conversion
	{
		std::lock_guard<std::mutex> lock(results_mutex);
		while (!pending_results.empty()) pending_results.pop();
	}
	pending_keys.clear();
	dirty_chunk_keys.clear();
	for (auto& [key, chunk] : chunk_map) {
		if (chunk != nullptr) chunk->queue_free();
	}
	chunk_map.clear();
	streaming_ready  = false;
	chunks_expected  = 0;
	chunks_finalized = 0;
	for (int lod = MERGE_LOD_MIN; lod < 4; ++lod) {
		merged_dirty[lod] = false;
		if (merged_mesh[lod]) merged_mesh[lod]->set_mesh(Ref<ArrayMesh>());
	}
}

void Terrain::link_chunk_neighbors() {
	for (auto& [key, chunk] : chunk_map) {
		if (chunk == nullptr) continue;
		int cx  = chunk->get_chunk_pos_x();
		int cy  = chunk->get_chunk_pos_y();
		int cz  = chunk->get_chunk_pos_z();
		int lod = chunk->get_lod_level();
		chunk->set_neighbor(NEIGHBOR_NEG_X, get_chunk_at(cx - 1, cy,     cz,     lod));
		chunk->set_neighbor(NEIGHBOR_POS_X, get_chunk_at(cx + 1, cy,     cz,     lod));
		chunk->set_neighbor(NEIGHBOR_NEG_Y, get_chunk_at(cx,     cy - 1, cz,     lod));
		chunk->set_neighbor(NEIGHBOR_POS_Y, get_chunk_at(cx,     cy + 1, cz,     lod));
		chunk->set_neighbor(NEIGHBOR_NEG_Z, get_chunk_at(cx,     cy,     cz - 1, lod));
		chunk->set_neighbor(NEIGHBOR_POS_Z, get_chunk_at(cx,     cy,     cz + 1, lod));
	}
}

Chunk* Terrain::get_chunk_at(int cx, int cy, int cz, int lod) const {
	auto it = chunk_map.find(chunk_key(cx, cy, cz, lod));
	return (it != chunk_map.end()) ? it->second : nullptr;
}

// ---------------------------------------------------------------------------
// Database helpers
// ---------------------------------------------------------------------------
Chunk* Terrain::load_chunk_from_db(int cx, int cy, int cz) {
	if (world_metadata_node == nullptr || world_id.is_empty()) return nullptr;

	Dictionary result = world_metadata_node->get_chunk(world_id, cx, cy, cz, 0);
	// The service returns the chunk record itself, or an empty Dictionary when there
	// is no such chunk (or on error); it never carries a "success" flag.
	if (!result.has("density_data")) return nullptr;

	print_line("Terrain: loaded chunk (", cx, ",", cy, ",", cz, ") from DB");

	Chunk* chunk = memnew(Chunk);
	chunk->set_chunk_pos_x(cx);
	chunk->set_chunk_pos_y(cy);
	chunk->set_chunk_pos_z(cz);
	chunk->set_chunk_size_x(chunk_size);
	chunk->set_chunk_size_y(chunk_size);
	chunk->set_chunk_size_z(chunk_size);
	chunk->set_name(String("Chunk_0_")
	    + String::num_int64(cx) + "_"
	    + String::num_int64(cy) + "_"
	    + String::num_int64(cz));

	if (result.has("density_data"))  chunk->set_density_data(result["density_data"]);
	if (result.has("material_data")) chunk->set_material_data(result["material_data"]);

	return chunk;
}

void Terrain::save_chunk_to_db(Chunk* chunk) {
	if (world_metadata_node == nullptr || world_id.is_empty() || chunk == nullptr) return;

	Dictionary result = world_metadata_node->upsert_chunk(
	    world_id,
	    chunk->get_chunk_pos_x(),
	    chunk->get_chunk_pos_y(),
	    chunk->get_chunk_pos_z(),
	    0,
	    chunk->get_density_data(),
	    chunk->get_material_data());

	// upsert_chunk returns the stored record, or an empty Dictionary on failure.
	if (result.is_empty()) {
		print_line("Terrain: failed to save chunk (",
		    chunk->get_chunk_pos_x(), ",", chunk->get_chunk_pos_y(), ",", chunk->get_chunk_pos_z(),
		    ") to DB");
	}
}

ember::bridge::nodes::WorldMetadataNode* Terrain::get_world_metadata_node() {
	if (world_metadata_node_path.is_empty()) return nullptr;
	Node* node = get_node_or_null(world_metadata_node_path);
	return node ? Object::cast_to<ember::bridge::nodes::WorldMetadataNode>(node) : nullptr;
}

// True if at least one voxel centre of chunk (cx, cy, cz) lies inside the sphere.
// Voxel centres sit at +0.5 on each axis, so the nearest centre per axis is found by
// clamping the sphere centre's voxel index into the chunk.
static bool sphere_reaches_voxel_centre(int cx, int cy, int cz, int cs, const Vector3& p, float r2) {
	const int   c[3]  = { cx, cy, cz };
	const float pp[3] = { p.x, p.y, p.z };
	float d2 = 0.0f;
	for (int i = 0; i < 3; ++i) {
		const float origin = (float)(c[i] * cs);
		int idx = (int)std::floor(pp[i] - origin);
		idx = std::max(0, std::min(cs - 1, idx));
		const float d = origin + (float)idx + 0.5f - pp[i];
		d2 += d * d;
	}
	return d2 <= r2;
}

// Modifies all voxels within a sphere centred at world_pos, then rebuilds
// only the affected chunks.  Safe to call from the main thread at any time.
void Terrain::modify_sphere(Vector3 world_pos, float radius, int density_val, int material_val) {
	uint8_t d  = (uint8_t)std::max(0, std::min(255, density_val));
	uint8_t m  = (uint8_t)std::max(0, std::min(255, material_val));
	float   r2 = radius * radius;

	std::unordered_set<uint64_t> to_rebuild;

	for (auto& [key, chunk] : chunk_map) {
		if (chunk == nullptr) continue;
		int   lod = chunk->get_lod_level();
		float vs  = (float)(1 << lod);
		int   cx  = chunk->get_chunk_pos_x();
		int   cy  = chunk->get_chunk_pos_y();
		int   cz  = chunk->get_chunk_pos_z();

		// Chunk AABB in world space
		float wmin_x = cx * chunk_size * vs;
		float wmin_y = cy * chunk_size * vs;
		float wmin_z = cz * chunk_size * vs;
		float wmax_x = wmin_x + chunk_size * vs;
		float wmax_y = wmin_y + chunk_size * vs;
		float wmax_z = wmin_z + chunk_size * vs;

		// Broad-phase: skip chunks whose AABB doesn't overlap the sphere AABB
		if (world_pos.x + radius < wmin_x || world_pos.x - radius > wmax_x) continue;
		if (world_pos.y + radius < wmin_y || world_pos.y - radius > wmax_y) continue;
		if (world_pos.z + radius < wmin_z || world_pos.z - radius > wmax_z) continue;

		// A Mesh Chunk converts to a Voxel Chunk the first time an edit reaches one of
		// its voxels; a sphere that merely overlaps its bounds leaves it authored.
		if (chunk->is_mesh_chunk()) {
			if (!sphere_reaches_voxel_centre(cx, cy, cz, chunk_size, world_pos, r2)) continue;
			convert_mesh_chunk(chunk);
			if (chunk->is_mesh_chunk()) continue;  // conversion unavailable
		}

		bool modified = false;
		for (int vz = 0; vz < chunk_size; ++vz) {
			for (int vy = 0; vy < chunk_size; ++vy) {
				for (int vx = 0; vx < chunk_size; ++vx) {
					// World-space centre of this voxel
					float wx = ((float)cx * chunk_size + vx + 0.5f) * vs;
					float wy = ((float)cy * chunk_size + vy + 0.5f) * vs;
					float wz = ((float)cz * chunk_size + vz + 0.5f) * vs;
					float dx = wx - world_pos.x;
					float dy = wy - world_pos.y;
					float dz = wz - world_pos.z;
					if (dx*dx + dy*dy + dz*dz <= r2) {
						chunk->set_density(vx, vy, vz, d);
						if (d > 0) chunk->set_material(vx, vy, vz, m);
						modified = true;
					}
				}
			}
		}

		if (modified) {
			dirty_chunk_keys.insert(key);
			to_rebuild.insert(key);
			// Boundary cells in face-neighbors sample this chunk's voxels via
			// get_density_extended, so those meshes must also be regenerated.
			for (int d = 0; d < 6; ++d) {
				Chunk* nb = chunk->get_neighbor((NeighborDirection)d);
				if (nb) {
					to_rebuild.insert(chunk_key(
						nb->get_chunk_pos_x(),
						nb->get_chunk_pos_y(),
						nb->get_chunk_pos_z(),
						nb->get_lod_level()));
				}
			}
		}
	}

	bool merged_needs_rebuild[4] = {};
	for (uint64_t key : to_rebuild) {
		auto it = chunk_map.find(key);
		if (it != chunk_map.end() && it->second) {
			if (it->second->is_mesh_chunk()) continue;  // authored surface never changes
			it->second->rebuild_mesh();
			int lod = key_lod(key);
			if (lod >= MERGE_LOD_MIN) merged_needs_rebuild[lod] = true;
		}
	}
	for (int lod = MERGE_LOD_MIN; lod < 4; ++lod) {
		if (merged_needs_rebuild[lod]) rebuild_merged_mesh(lod);
	}
}

// Rebuilds the single merged ArrayMesh for one distant LOD level.
// Samples density at an arbitrary world-space position by querying the finest
// LOD chunk that covers it.  Used as the cross-LOD density callback set on
// every chunk so get_density_extended can look across LOD band boundaries
// instead of clamping to the nearest interior voxel.
float Terrain::sample_density_world(float wx, float wy, float wz) const {
	for (int lod = 0; lod < 4; ++lod) {
		float vs  = (float)(1 << lod);
		float csf = (float)chunk_size;
		int cx = (int)floorf(wx / (csf * vs));
		int cy = (int)floorf(wy / (csf * vs));
		int cz = (int)floorf(wz / (csf * vs));
		Chunk* c = get_chunk_at(cx, cy, cz, lod);
		if (!c) continue;
		int lx = (int)floorf(wx / vs) - cx * chunk_size;
		int ly = (int)floorf(wy / vs) - cy * chunk_size;
		int lz = (int)floorf(wz / vs) - cz * chunk_size;
		lx = std::max(0, std::min(chunk_size - 1, lx));
		ly = std::max(0, std::min(chunk_size - 1, ly));
		lz = std::max(0, std::min(chunk_size - 1, lz));
		return (float)c->get_density(lx, ly, lz);
	}
	return 0.0f; // no chunk loaded at this position; treat as air
}

// Reads vertex data from each chunk's hidden per-chunk mesh, applies the
// chunk's world-space offset (position + LOD scale), and assembles one mesh.
// No collision is built — distant LOD terrain is out of player reach.
void Terrain::rebuild_merged_mesh(int lod) {
	merged_dirty[lod] = false;
	if (!merged_mesh[lod]) return;

	PackedVector3Array all_verts;
	PackedVector3Array all_norms;
	PackedColorArray   all_colors;

	float vs = (float)(1 << lod);

	for (auto& [key, chunk] : chunk_map) {
		if (chunk == nullptr || key_lod(key) != lod) continue;

		Array arrs = chunk->get_surface_arrays();
		if (arrs.is_empty()) continue;

		PackedVector3Array verts = arrs[Mesh::ARRAY_VERTEX];
		if (verts.is_empty()) continue;
		PackedVector3Array norms  = arrs[Mesh::ARRAY_NORMAL];
		PackedColorArray   colors = arrs[Mesh::ARRAY_COLOR];

		// Chunks at LOD >= 2 are scaled: mesh local space is 0..chunk_size,
		// but each local unit = vs world units.  Transform to Terrain local space:
		//   world_v = chunk_position + vs * local_v
		Vector3 pos = chunk->get_position();
		for (int i = 0; i < verts.size(); ++i) {
			all_verts.push_back(pos + verts[i] * vs);
		}
		for (int i = 0; i < norms.size(); ++i) {
			all_norms.push_back(norms[i]);  // normals are direction vectors, unaffected by uniform scale
		}
		for (int i = 0; i < colors.size(); ++i) {
			all_colors.push_back(colors[i]);
		}
	}

	Ref<ArrayMesh> mesh;
	mesh.instantiate();
	if (all_verts.size() > 0) {
		Array surface_array;
		surface_array.resize(Mesh::ARRAY_MAX);
		surface_array[Mesh::ARRAY_VERTEX] = all_verts;
		surface_array[Mesh::ARRAY_NORMAL] = all_norms;
		surface_array[Mesh::ARRAY_COLOR]  = all_colors;
		mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, surface_array);
	}
	merged_mesh[lod]->set_mesh(mesh);
}

void Terrain::regenerate_terrain() {
	{
		std::lock_guard<std::mutex> lock(task_mutex);
		while (!task_queue.empty()) task_queue.pop();
	}
	if (streaming_active()) {
		clear_chunks();
		init_streaming();
	} else {
		generate_chunks();
	}
}

// ---------------------------------------------------------------------------
// Property getters / setters
// ---------------------------------------------------------------------------
int  Terrain::get_width()  const { return width; }
void Terrain::set_width(int p_width) {
	width = p_width;
	if (is_inside_tree() && !streaming_mode) regenerate_terrain();
}

int  Terrain::get_height() const { return height; }
void Terrain::set_height(int p_height) {
	height = p_height;
	if (is_inside_tree() && !streaming_mode) regenerate_terrain();
}

int  Terrain::get_depth()  const { return depth; }
void Terrain::set_depth(int p_depth) {
	depth = p_depth;
	if (is_inside_tree() && !streaming_mode) regenerate_terrain();
}

int  Terrain::get_chunk_source() const { return chunk_source; }
void Terrain::set_chunk_source(int p_source) {
	chunk_source = (p_source == CHUNK_SOURCE_MESH) ? CHUNK_SOURCE_MESH : CHUNK_SOURCE_VOXEL;
	if (is_inside_tree()) regenerate_terrain();
}

Ref<TerrainMeshSet> Terrain::get_terrain_mesh_set() const { return terrain_mesh_set; }
void Terrain::set_terrain_mesh_set(const Ref<TerrainMeshSet> &p_set) {
	terrain_mesh_set = p_set;
	if (is_inside_tree() && chunk_source == CHUNK_SOURCE_MESH) regenerate_terrain();
}

int  Terrain::get_seed()   const { return seed; }
void Terrain::set_seed(int p_seed) {
	seed = p_seed;
	if (is_inside_tree()) regenerate_terrain();
}

int  Terrain::get_chunk_size() const { return chunk_size; }
void Terrain::set_chunk_size(int p_size) {
	chunk_size = p_size;
	if (is_inside_tree()) regenerate_terrain();
}

float Terrain::get_island_radius()   const { return island_radius; }
void  Terrain::set_island_radius(float p_radius) {
	island_radius = p_radius;
	if (is_inside_tree()) regenerate_terrain();
}

float Terrain::get_island_center_x() const { return island_center_x; }
void  Terrain::set_island_center_x(float p_x) {
	island_center_x = p_x;
	if (is_inside_tree()) regenerate_terrain();
}

float Terrain::get_island_center_z() const { return island_center_z; }
void  Terrain::set_island_center_z(float p_z) {
	island_center_z = p_z;
	if (is_inside_tree()) regenerate_terrain();
}

NodePath Terrain::get_world_metadata_node_path() const { return world_metadata_node_path; }
void     Terrain::set_world_metadata_node_path(const NodePath& p_path) {
	world_metadata_node_path = p_path;
	// The path can only be resolved inside the tree; _ready/generate re-resolve it.
	world_metadata_node = is_inside_tree() ? get_world_metadata_node() : nullptr;
}

String Terrain::get_world_id()                    const { return world_id; }
void   Terrain::set_world_id(const String& p_world_id) { world_id = p_world_id; }

bool Terrain::get_debug_show_debug_tools() const { return debug_show_debug_tools; }
void Terrain::set_debug_show_debug_tools(bool p_show) {
	debug_show_debug_tools = p_show;
	for (auto& [key, chunk] : chunk_map) {
		if (chunk != nullptr) chunk->set_show_normals(p_show);
	}
}

// Streaming
bool     Terrain::get_streaming_mode() const { return streaming_mode; }
void     Terrain::set_streaming_mode(bool p) { streaming_mode = p; }

NodePath Terrain::get_player_path()         const { return player_path; }
void     Terrain::set_player_path(const NodePath& p) { player_path = p; }

float    Terrain::get_stream_update_threshold() const { return stream_update_threshold; }
void     Terrain::set_stream_update_threshold(float p) { stream_update_threshold = p; }

float    Terrain::get_lod_0_radius() const { return lod_radii[0]; }
void     Terrain::set_lod_0_radius(float p) { lod_radii[0] = p; }
float    Terrain::get_lod_1_radius() const { return lod_radii[1]; }
void     Terrain::set_lod_1_radius(float p) { lod_radii[1] = p; }
float    Terrain::get_lod_2_radius() const { return lod_radii[2]; }
void     Terrain::set_lod_2_radius(float p) { lod_radii[2] = p; }
float    Terrain::get_lod_3_radius() const { return lod_radii[3]; }
void     Terrain::set_lod_3_radius(float p) { lod_radii[3] = p; }

int      Terrain::get_stream_height_chunks() const { return stream_height_chunks; }
void     Terrain::set_stream_height_chunks(int p) { stream_height_chunks = p; }
