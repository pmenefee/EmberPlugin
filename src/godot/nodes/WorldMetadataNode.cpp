#include "godot/nodes/WorldMetadataNode.hpp"

#include <godot_cpp/core/class_db.hpp>

namespace ember::bridge::nodes {

void WorldMetadataNode::_bind_methods() {
	::godot::ClassDB::bind_method(::godot::D_METHOD("ping_metadata"), &WorldMetadataNode::ping_metadata);
	::godot::ClassDB::bind_method(::godot::D_METHOD("set_postgres_connection_string", "connection_string"), &WorldMetadataNode::set_postgres_connection_string);
	::godot::ClassDB::bind_method(::godot::D_METHOD("get_postgres_connection_string"), &WorldMetadataNode::get_postgres_connection_string);
	::godot::ClassDB::bind_method(::godot::D_METHOD("is_postgres_runtime_enabled"), &WorldMetadataNode::is_postgres_runtime_enabled);
	::godot::ClassDB::bind_method(::godot::D_METHOD("get_last_error"), &WorldMetadataNode::get_last_error);
	::godot::ClassDB::bind_method(::godot::D_METHOD("get_known_migrations"), &WorldMetadataNode::get_known_migrations);
	::godot::ClassDB::bind_method(::godot::D_METHOD("get_applied_migrations"), &WorldMetadataNode::get_applied_migrations);
	::godot::ClassDB::bind_method(::godot::D_METHOD("apply_migrations"), &WorldMetadataNode::apply_migrations);
	::godot::ClassDB::bind_method(::godot::D_METHOD("get_bootstrap_schema_sql"), &WorldMetadataNode::get_bootstrap_schema_sql);
	::godot::ClassDB::bind_method(::godot::D_METHOD("upsert_player_profile", "player_name"), &WorldMetadataNode::upsert_player_profile);
	::godot::ClassDB::bind_method(::godot::D_METHOD("create_world", "seed", "width_chunks", "height_chunks", "depth_chunks"), &WorldMetadataNode::create_world);
	::godot::ClassDB::bind_method(::godot::D_METHOD("get_world", "world_id"), &WorldMetadataNode::get_world);
	::godot::ClassDB::bind_method(::godot::D_METHOD("list_world_ids"), &WorldMetadataNode::list_world_ids);
	::godot::ClassDB::bind_method(::godot::D_METHOD("upsert_chunk", "world_id", "cx", "cy", "cz", "lod", "density_data", "material_data"), &WorldMetadataNode::upsert_chunk);
	::godot::ClassDB::bind_method(::godot::D_METHOD("get_chunk", "world_id", "cx", "cy", "cz", "lod"), &WorldMetadataNode::get_chunk);
	::godot::ClassDB::bind_method(::godot::D_METHOD("list_chunks_for_world", "world_id"), &WorldMetadataNode::list_chunks_for_world);
	::godot::ClassDB::bind_method(::godot::D_METHOD("get_pending_migrations", "applied_migrations"), &WorldMetadataNode::get_pending_migrations);
	::godot::ClassDB::bind_method(::godot::D_METHOD("get_upsert_chunk_sql"), &WorldMetadataNode::get_upsert_chunk_sql);

	ADD_GROUP("Database", "db_");
	ADD_PROPERTY(::godot::PropertyInfo(::godot::Variant::STRING, "db_postgres_connection_string", ::godot::PROPERTY_HINT_PLACEHOLDER_TEXT, "postgres://user:pass@host:5432/dbname"), "set_postgres_connection_string", "get_postgres_connection_string");
}

::godot::String WorldMetadataNode::ping_metadata() const {
	return metadata_service.describe();
}

void WorldMetadataNode::set_postgres_connection_string(const ::godot::String &p_connection_string) {
	metadata_service.set_postgres_connection_string(p_connection_string);
}

::godot::String WorldMetadataNode::get_postgres_connection_string() const {
	return metadata_service.get_postgres_connection_string();
}

bool WorldMetadataNode::is_postgres_runtime_enabled() const {
	return metadata_service.is_postgres_runtime_enabled();
}

::godot::Dictionary WorldMetadataNode::get_last_error() const {
	return metadata_service.get_last_error();
}

::godot::PackedStringArray WorldMetadataNode::get_known_migrations() const {
	return metadata_service.get_known_migrations();
}

::godot::PackedStringArray WorldMetadataNode::get_applied_migrations() const {
	return metadata_service.get_applied_migrations();
}

::godot::Dictionary WorldMetadataNode::apply_migrations() {
	return metadata_service.apply_migrations();
}

::godot::String WorldMetadataNode::get_bootstrap_schema_sql() const {
	return metadata_service.get_bootstrap_schema_sql();
}

::godot::Dictionary WorldMetadataNode::upsert_player_profile(const ::godot::String &p_player_name) {
	return metadata_service.upsert_player_profile(p_player_name);
}

::godot::Dictionary WorldMetadataNode::create_world(int64_t p_seed, int32_t p_width_chunks, int32_t p_height_chunks, int32_t p_depth_chunks) {
	return metadata_service.create_world(p_seed, p_width_chunks, p_height_chunks, p_depth_chunks);
}

::godot::Dictionary WorldMetadataNode::get_world(const ::godot::String &p_world_id) const {
	return metadata_service.get_world(p_world_id);
}

::godot::PackedStringArray WorldMetadataNode::list_world_ids() const {
	return metadata_service.list_world_ids();
}

::godot::Dictionary WorldMetadataNode::upsert_chunk(const ::godot::String &p_world_id, int32_t p_cx, int32_t p_cy, int32_t p_cz, int32_t p_lod, const ::godot::PackedByteArray &p_density_data, const ::godot::PackedByteArray &p_material_data) {
	return metadata_service.upsert_chunk(p_world_id, p_cx, p_cy, p_cz, p_lod, p_density_data, p_material_data);
}

::godot::Dictionary WorldMetadataNode::get_chunk(const ::godot::String &p_world_id, int32_t p_cx, int32_t p_cy, int32_t p_cz, int32_t p_lod) const {
	return metadata_service.get_chunk(p_world_id, p_cx, p_cy, p_cz, p_lod);
}

::godot::Array WorldMetadataNode::list_chunks_for_world(const ::godot::String &p_world_id) const {
	return metadata_service.list_chunks_for_world(p_world_id);
}

::godot::PackedStringArray WorldMetadataNode::get_pending_migrations(const ::godot::PackedStringArray &p_applied_migrations) const {
	return metadata_service.get_pending_migrations(p_applied_migrations);
}

::godot::String WorldMetadataNode::get_upsert_chunk_sql() const {
	return metadata_service.get_upsert_chunk_sql();
}

} // namespace ember::bridge::nodes
