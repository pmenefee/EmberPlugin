#pragma once

#include "world/meta/WorldMetadataService.hpp"
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/wrapped.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>

namespace ember::bridge::nodes {

class WorldMetadataNode : public ::godot::Node {
	GDCLASS(WorldMetadataNode, ::godot::Node)

protected:
	static void _bind_methods();

private:
	ember::world::meta::WorldMetadataService metadata_service;

public:
	::godot::String ping_metadata() const;
	void set_db_host(const ::godot::String &p_host);
	::godot::String get_db_host() const;
	void set_db_port(const ::godot::String &p_port);
	::godot::String get_db_port() const;
	void set_db_name(const ::godot::String &p_name);
	::godot::String get_db_name() const;
	void set_db_user(const ::godot::String &p_user);
	::godot::String get_db_user() const;
	void set_db_password(const ::godot::String &p_password);
	::godot::String get_db_password() const;
	void set_db_sslmode(const ::godot::String &p_sslmode);
	::godot::String get_db_sslmode() const;
	bool is_postgres_runtime_enabled() const;
	::godot::Dictionary get_last_error() const;
	::godot::PackedStringArray get_known_migrations() const;
	::godot::PackedStringArray get_applied_migrations() const;
	::godot::Dictionary apply_migrations();
	::godot::String get_bootstrap_schema_sql() const;
	::godot::Dictionary upsert_player_profile(const ::godot::String &p_player_name);
	::godot::Dictionary create_world(int64_t p_seed, int32_t p_width_chunks, int32_t p_height_chunks, int32_t p_depth_chunks);
	::godot::Dictionary get_world(const ::godot::String &p_world_id) const;
	::godot::PackedStringArray list_world_ids() const;
	::godot::Dictionary upsert_chunk(const ::godot::String &p_world_id, int32_t p_cx, int32_t p_cy, int32_t p_cz, int32_t p_lod, const ::godot::PackedByteArray &p_density_data, const ::godot::PackedByteArray &p_material_data);
	::godot::Dictionary get_chunk(const ::godot::String &p_world_id, int32_t p_cx, int32_t p_cy, int32_t p_cz, int32_t p_lod) const;
	::godot::Array list_chunks_for_world(const ::godot::String &p_world_id) const;
	::godot::PackedStringArray get_pending_migrations(const ::godot::PackedStringArray &p_applied_migrations) const;
	::godot::String get_upsert_chunk_sql() const;
};

} // namespace ember::bridge::nodes
