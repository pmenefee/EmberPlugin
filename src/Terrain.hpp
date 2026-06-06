#pragma once

#include "Chunk.hpp"
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/label3d.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/standard_material3d.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_vector3_array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/templates/vector.hpp>
#include "godot_cpp/classes/wrapped.hpp"

using namespace godot;

// Forward declaration
namespace ember::bridge::nodes {
	class WorldMetadataNode;
}

class Terrain: public Node3D {
	GDCLASS(Terrain, Node3D)

	protected:
		static void _bind_methods();

	private:
		// Chunk management
		Vector<Chunk *> chunks;
		Node3D *chunk_container = nullptr;

		// Terrain dimensions (in chunks, not voxels)
		int width = 2;   // Number of chunks in X direction
		int height = 2;  // Number of chunks in Z direction
		int depth = 1;   // Number of chunks in Y direction (vertical)

		// Generation settings
		int seed = 12345;
		int chunk_size = 16;  // Voxels per chunk dimension

		// Island shape settings
		float island_radius = 256.0f;    // Radius in voxels
		float island_center_x = 0.0f;    // X center in world coordinates
		float island_center_z = 0.0f;    // Z center in world coordinates

		// Database integration
		NodePath world_metadata_node_path;
		String world_id;
		ember::bridge::nodes::WorldMetadataNode *world_metadata_node = nullptr;

		// Debug visualization (legacy, may remove)
		bool debug_show_debug_tools = false;

		// Chunk generation and management
		void generate_chunks();
		void clear_chunks();
		void link_chunk_neighbors();
		Chunk* create_chunk(int cx, int cy, int cz);
		Chunk* get_chunk_at(int cx, int cy, int cz) const;
		Chunk* load_chunk_from_db(int cx, int cy, int cz);
		void save_chunk_to_db(Chunk *chunk);
		ember::bridge::nodes::WorldMetadataNode* get_world_metadata_node();

		// Property getters/setters
		int get_width() const;
		void set_width(int p_width);
		int get_height() const;
		void set_height(int p_height);
		int get_depth() const;
		void set_depth(int p_depth);
		int get_seed() const;
		void set_seed(int p_seed);
		int get_chunk_size() const;
		void set_chunk_size(int p_size);
		float get_island_radius() const;
		void set_island_radius(float p_radius);
		float get_island_center_x() const;
		void set_island_center_x(float p_x);
		float get_island_center_z() const;
		void set_island_center_z(float p_z);
		NodePath get_world_metadata_node_path() const;
		void set_world_metadata_node_path(const NodePath &p_path);
		String get_world_id() const;
		void set_world_id(const String &p_world_id);
		bool get_debug_show_debug_tools() const;
		void set_debug_show_debug_tools(bool p_show);

	public:
		virtual void _ready() override;
		void regenerate_terrain();
};
