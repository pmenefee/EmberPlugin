#include "Terrain.hpp"
#include "godot/nodes/WorldMetadataNode.hpp"
#include "godot_cpp/classes/mesh_instance3d.hpp"
#include "godot_cpp/classes/standard_material3d.hpp"
#include "godot_cpp/core/class_db.hpp"
#include <godot_cpp/core/print_string.hpp>

using namespace godot;

void Terrain::_ready() {
	print_line("Terrain initialized: ", width, "x", height, " chunks");

	if (chunk_container == nullptr) {
	chunk_container = memnew(Node3D);
	chunk_container->set_name("ChunkContainer");
	add_child(chunk_container);
}

generate_chunks();
}

void Terrain::generate_chunks() {
	clear_chunks();

	print_line("Generating ", width * height * depth, " chunks...");

	world_metadata_node = get_world_metadata_node();

	for (int cy = 0; cy < depth; ++cy) {
	for (int cz = 0; cz < height; ++cz) {
	for (int cx = 0; cx < width; ++cx) {
	Chunk *chunk = nullptr;

	if (world_metadata_node != nullptr && !world_id.is_empty()) {
	chunk = load_chunk_from_db(cx, cy, cz);
	}

	if (chunk == nullptr) {
	chunk = create_chunk(cx, cy, cz);
	}

	if (chunk != nullptr) {
	chunk->set_position(Vector3(cx * chunk_size, cy * chunk_size, cz * chunk_size));
	chunk_container->add_child(chunk);
	chunks.push_back(chunk);
}
	}
	}
}

print_line("Terrain generation complete: ", chunks.size(), " chunks created");

// Link neighbors for inter-chunk culling
link_chunk_neighbors();

// Rebuild all chunk meshes now that neighbors are linked
print_line("Rebuilding chunk meshes with neighbor culling...");
for (int i = 0; i < chunks.size(); ++i) {
	if (chunks[i] != nullptr) {
		chunks[i]->rebuild_mesh();
	}
}

print_line("Terrain generation complete with inter-chunk culling");
}

void Terrain::link_chunk_neighbors() {
	// For each chunk, find and link its 6 neighbors
	for (int i = 0; i < chunks.size(); ++i) {
		Chunk *chunk = chunks[i];
		if (chunk == nullptr) continue;

		int cx = chunk->get_chunk_pos_x();
		int cy = chunk->get_chunk_pos_y();
		int cz = chunk->get_chunk_pos_z();

		// Link each of the 6 neighbors
		chunk->set_neighbor(NEIGHBOR_NEG_X, get_chunk_at(cx - 1, cy, cz));
		chunk->set_neighbor(NEIGHBOR_POS_X, get_chunk_at(cx + 1, cy, cz));
		chunk->set_neighbor(NEIGHBOR_NEG_Y, get_chunk_at(cx, cy - 1, cz));
		chunk->set_neighbor(NEIGHBOR_POS_Y, get_chunk_at(cx, cy + 1, cz));
		chunk->set_neighbor(NEIGHBOR_NEG_Z, get_chunk_at(cx, cy, cz - 1));
		chunk->set_neighbor(NEIGHBOR_POS_Z, get_chunk_at(cx, cy, cz + 1));
	}
}

Chunk* Terrain::get_chunk_at(int cx, int cy, int cz) const {
	// Linear search through chunks to find one at the given coordinates
	for (int i = 0; i < chunks.size(); ++i) {
		Chunk *chunk = chunks[i];
		if (chunk != nullptr &&
			chunk->get_chunk_pos_x() == cx &&
			chunk->get_chunk_pos_y() == cy &&
			chunk->get_chunk_pos_z() == cz) {
			return chunk;
		}
	}
	return nullptr;
}

void Terrain::clear_chunks() {
for (int i = 0; i < chunks.size(); ++i) {
if (chunks[i] != nullptr) {
chunks[i]->queue_free();
}
}
chunks.clear();
}

Chunk* Terrain::create_chunk(int cx, int cy, int cz) {
	Chunk *chunk = memnew(Chunk);
	chunk->set_chunk_pos_x(cx);
	chunk->set_chunk_pos_y(cy);
	chunk->set_chunk_pos_z(cz);
	chunk->set_chunk_size_x(chunk_size);
	chunk->set_chunk_size_y(chunk_size);
	chunk->set_chunk_size_z(chunk_size);
	chunk->set_name(String("Chunk_") + String::num_int64(cx) + "_" + String::num_int64(cy) + "_" + String::num_int64(cz));

	// Use the new island-aware generation method
	chunk->initialize_with_noise_and_island(seed, island_radius, island_center_x, island_center_z);
	chunk->rebuild_mesh();

	if (world_metadata_node != nullptr && !world_id.is_empty()) {
		save_chunk_to_db(chunk);
	}

	return chunk;
}

Chunk* Terrain::load_chunk_from_db(int cx, int cy, int cz) {
if (world_metadata_node == nullptr || world_id.is_empty()) {
return nullptr;
}

Dictionary result = world_metadata_node->get_chunk(world_id, cx, cy, cz, 0);

if (result.has("success") && (bool)result["success"]) {
print_line("Loaded chunk (", cx, ", ", cy, ", ", cz, ") from database");

Chunk *chunk = memnew(Chunk);
chunk->set_chunk_pos_x(cx);
chunk->set_chunk_pos_y(cy);
chunk->set_chunk_pos_z(cz);
chunk->set_chunk_size_x(chunk_size);
chunk->set_chunk_size_y(chunk_size);
chunk->set_chunk_size_z(chunk_size);
chunk->set_name(String("Chunk_") + String::num_int64(cx) + "_" + String::num_int64(cy) + "_" + String::num_int64(cz));

if (result.has("density_data")) {
chunk->set_density_data(result["density_data"]);
}
if (result.has("material_data")) {
chunk->set_material_data(result["material_data"]);
}

return chunk;
}

return nullptr;
}

void Terrain::save_chunk_to_db(Chunk *chunk) {
if (world_metadata_node == nullptr || world_id.is_empty() || chunk == nullptr) {
return;
}

Dictionary result = world_metadata_node->upsert_chunk(
world_id,
chunk->get_chunk_pos_x(),
chunk->get_chunk_pos_y(),
chunk->get_chunk_pos_z(),
0,
chunk->get_density_data(),
chunk->get_material_data()
);

if (result.has("success") && (bool)result["success"]) {
print_line("Saved chunk to database");
}
}

ember::bridge::nodes::WorldMetadataNode* Terrain::get_world_metadata_node() {
if (world_metadata_node_path.is_empty()) {
return nullptr;
}

Node *node = get_node_or_null(world_metadata_node_path);
if (node != nullptr) {
return Object::cast_to<ember::bridge::nodes::WorldMetadataNode>(node);
}

return nullptr;
}

void Terrain::regenerate_terrain() {
generate_chunks();
}

void Terrain::_bind_methods() {
ClassDB::bind_method(D_METHOD("regenerate_terrain"), &Terrain::regenerate_terrain);

ClassDB::bind_method(D_METHOD("get_width"), &Terrain::get_width);
ClassDB::bind_method(D_METHOD("set_width", "width"), &Terrain::set_width);
ADD_PROPERTY(PropertyInfo(Variant::INT, "width", PROPERTY_HINT_RANGE, "1,100,1"), "set_width", "get_width");

ClassDB::bind_method(D_METHOD("get_height"), &Terrain::get_height);
ClassDB::bind_method(D_METHOD("set_height", "height"), &Terrain::set_height);
ADD_PROPERTY(PropertyInfo(Variant::INT, "height", PROPERTY_HINT_RANGE, "1,100,1"), "set_height", "get_height");

ClassDB::bind_method(D_METHOD("get_depth"), &Terrain::get_depth);
ClassDB::bind_method(D_METHOD("set_depth", "depth"), &Terrain::set_depth);
ADD_PROPERTY(PropertyInfo(Variant::INT, "depth", PROPERTY_HINT_RANGE, "1,16,1"), "set_depth", "get_depth");

ClassDB::bind_method(D_METHOD("get_seed"), &Terrain::get_seed);
ClassDB::bind_method(D_METHOD("set_seed", "seed"), &Terrain::set_seed);
ADD_PROPERTY(PropertyInfo(Variant::INT, "seed"), "set_seed", "get_seed");

ClassDB::bind_method(D_METHOD("get_chunk_size"), &Terrain::get_chunk_size);
ClassDB::bind_method(D_METHOD("set_chunk_size", "size"), &Terrain::set_chunk_size);
ADD_PROPERTY(PropertyInfo(Variant::INT, "chunk_size", PROPERTY_HINT_RANGE, "8,64,1"), "set_chunk_size", "get_chunk_size");

ClassDB::bind_method(D_METHOD("get_island_radius"), &Terrain::get_island_radius);
ClassDB::bind_method(D_METHOD("set_island_radius", "radius"), &Terrain::set_island_radius);
ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "island_radius", PROPERTY_HINT_RANGE, "64,2048,16"), "set_island_radius", "get_island_radius");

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
}

int Terrain::get_width() const { return width; }
void Terrain::set_width(int p_width) {
width = p_width;
if (is_inside_tree()) {
regenerate_terrain();
}
}

int Terrain::get_height() const { return height; }
void Terrain::set_height(int p_height) {
height = p_height;
if (is_inside_tree()) {
regenerate_terrain();
}
}

int Terrain::get_depth() const { return depth; }
void Terrain::set_depth(int p_depth) {
depth = p_depth;
if (is_inside_tree()) {
regenerate_terrain();
}
}

int Terrain::get_seed() const { return seed; }

void Terrain::set_seed(int p_seed) {
	seed = p_seed;
	if (is_inside_tree()) {
		regenerate_terrain();
	}
}

int Terrain::get_chunk_size() const { return chunk_size; }
void Terrain::set_chunk_size(int p_size) {
	chunk_size = p_size;
	if (is_inside_tree()) {
		regenerate_terrain();
	}
}

float Terrain::get_island_radius() const { return island_radius; }
void Terrain::set_island_radius(float p_radius) {
	island_radius = p_radius;
	if (is_inside_tree()) {
		regenerate_terrain();
	}
}

float Terrain::get_island_center_x() const { return island_center_x; }
void Terrain::set_island_center_x(float p_x) {
	island_center_x = p_x;
	if (is_inside_tree()) {
		regenerate_terrain();
	}
}

float Terrain::get_island_center_z() const { return island_center_z; }
void Terrain::set_island_center_z(float p_z) {
	island_center_z = p_z;
	if (is_inside_tree()) {
		regenerate_terrain();
	}
}

NodePath Terrain::get_world_metadata_node_path() const { return world_metadata_node_path; }
void Terrain::set_world_metadata_node_path(const NodePath &p_path) {
world_metadata_node_path = p_path;
world_metadata_node = get_world_metadata_node();
}

String Terrain::get_world_id() const { return world_id; }
void Terrain::set_world_id(const String &p_world_id) {
world_id = p_world_id;
}

bool Terrain::get_debug_show_debug_tools() const { return debug_show_debug_tools; }
void Terrain::set_debug_show_debug_tools(bool p_show) {
	debug_show_debug_tools = p_show;
	for (int i = 0; i < chunks.size(); ++i) {
		if (chunks[i] != nullptr) {
			chunks[i]->set_show_normals(p_show);
		}
	}
}
