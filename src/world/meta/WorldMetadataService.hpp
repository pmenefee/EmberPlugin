#pragma once

#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

#include <cstdint>

namespace ember::world::meta {

class WorldMetadataService {
public:
	godot::String describe() const;
	void set_postgres_connection_string(const godot::String &p_connection_string);
	godot::String get_postgres_connection_string() const;
	bool is_postgres_runtime_enabled() const;
	godot::Dictionary get_last_error() const;
	godot::PackedStringArray get_known_migrations() const;
	godot::PackedStringArray get_applied_migrations() const;
	godot::Dictionary apply_migrations();
	godot::String get_bootstrap_schema_sql() const;
	godot::Dictionary upsert_player_profile(const godot::String &p_player_name);
	godot::Dictionary create_world(int64_t p_seed, int32_t p_width_chunks, int32_t p_height_chunks, int32_t p_depth_chunks);
	godot::Dictionary get_world(const godot::String &p_world_id) const;
	godot::PackedStringArray list_world_ids() const;
	godot::Dictionary upsert_chunk(const godot::String &p_world_id, int32_t p_cx, int32_t p_cy, int32_t p_cz, int32_t p_lod, const godot::PackedByteArray &p_density_data, const godot::PackedByteArray &p_material_data);
	godot::Dictionary get_chunk(const godot::String &p_world_id, int32_t p_cx, int32_t p_cy, int32_t p_cz, int32_t p_lod) const;
	godot::Array list_chunks_for_world(const godot::String &p_world_id) const;
	godot::PackedStringArray get_pending_migrations(const godot::PackedStringArray &p_applied_migrations) const;
	godot::String get_upsert_chunk_sql() const;

private:
	void set_error(const godot::String &p_code, const godot::String &p_message, const godot::String &p_detail = "") const;
	void clear_error() const;
	bool matches_chunk_key(const godot::Dictionary &p_chunk, const godot::String &p_world_id, int32_t p_cx, int32_t p_cy, int32_t p_cz, int32_t p_lod) const;
	godot::String make_local_uuid();

	int64_t next_uuid_counter = 1;
	godot::String postgres_connection_string;
	mutable godot::Dictionary last_error;
	godot::Array player_profiles;
	godot::Array worlds;
	godot::Array chunks;
};

} // namespace ember::world::meta
