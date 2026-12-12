#include "godot/nodes/WorldMetadataNode.hpp"

#include <godot_cpp/core/class_db.hpp>

namespace ember::bridge::nodes {

void WorldMetadataNode::_bind_methods() {
	::godot::ClassDB::bind_method(::godot::D_METHOD("ping_metadata"), &WorldMetadataNode::ping_metadata);

	::godot::ClassDB::bind_method(::godot::D_METHOD("set_db_host",     "host"),     &WorldMetadataNode::set_db_host);
	::godot::ClassDB::bind_method(::godot::D_METHOD("get_db_host"),                  &WorldMetadataNode::get_db_host);
	::godot::ClassDB::bind_method(::godot::D_METHOD("set_db_port",     "port"),     &WorldMetadataNode::set_db_port);
	::godot::ClassDB::bind_method(::godot::D_METHOD("get_db_port"),                  &WorldMetadataNode::get_db_port);
	::godot::ClassDB::bind_method(::godot::D_METHOD("set_db_name",     "name"),     &WorldMetadataNode::set_db_name);
	::godot::ClassDB::bind_method(::godot::D_METHOD("get_db_name"),                  &WorldMetadataNode::get_db_name);
	::godot::ClassDB::bind_method(::godot::D_METHOD("set_db_user",     "user"),     &WorldMetadataNode::set_db_user);
	::godot::ClassDB::bind_method(::godot::D_METHOD("get_db_user"),                  &WorldMetadataNode::get_db_user);
	::godot::ClassDB::bind_method(::godot::D_METHOD("set_db_password", "password"), &WorldMetadataNode::set_db_password);
	::godot::ClassDB::bind_method(::godot::D_METHOD("get_db_password"),              &WorldMetadataNode::get_db_password);
	::godot::ClassDB::bind_method(::godot::D_METHOD("set_db_sslmode",  "sslmode"),  &WorldMetadataNode::set_db_sslmode);
	::godot::ClassDB::bind_method(::godot::D_METHOD("get_db_sslmode"),               &WorldMetadataNode::get_db_sslmode);

	::godot::ClassDB::bind_method(::godot::D_METHOD("is_postgres_runtime_enabled"), &WorldMetadataNode::is_postgres_runtime_enabled);
	::godot::ClassDB::bind_method(::godot::D_METHOD("get_last_error"),               &WorldMetadataNode::get_last_error);
	::godot::ClassDB::bind_method(::godot::D_METHOD("get_known_migrations"),         &WorldMetadataNode::get_known_migrations);
	::godot::ClassDB::bind_method(::godot::D_METHOD("get_applied_migrations"),       &WorldMetadataNode::get_applied_migrations);
	::godot::ClassDB::bind_method(::godot::D_METHOD("apply_migrations"),             &WorldMetadataNode::apply_migrations);
	::godot::ClassDB::bind_method(::godot::D_METHOD("get_bootstrap_schema_sql"),     &WorldMetadataNode::get_bootstrap_schema_sql);
	::godot::ClassDB::bind_method(::godot::D_METHOD("upsert_player_profile", "player_name"), &WorldMetadataNode::upsert_player_profile);
	::godot::ClassDB::bind_method(::godot::D_METHOD("create_world", "seed", "width_chunks", "height_chunks", "depth_chunks"), &WorldMetadataNode::create_world);
	::godot::ClassDB::bind_method(::godot::D_METHOD("get_world", "world_id"),        &WorldMetadataNode::get_world);
	::godot::ClassDB::bind_method(::godot::D_METHOD("list_world_ids"),               &WorldMetadataNode::list_world_ids);
	::godot::ClassDB::bind_method(::godot::D_METHOD("upsert_chunk", "world_id", "cx", "cy", "cz", "lod", "density_data", "material_data"), &WorldMetadataNode::upsert_chunk);
	::godot::ClassDB::bind_method(::godot::D_METHOD("get_chunk", "world_id", "cx", "cy", "cz", "lod"), &WorldMetadataNode::get_chunk);
	::godot::ClassDB::bind_method(::godot::D_METHOD("list_chunks_for_world", "world_id"), &WorldMetadataNode::list_chunks_for_world);
	::godot::ClassDB::bind_method(::godot::D_METHOD("get_pending_migrations", "applied_migrations"), &WorldMetadataNode::get_pending_migrations);
	::godot::ClassDB::bind_method(::godot::D_METHOD("get_upsert_chunk_sql"),         &WorldMetadataNode::get_upsert_chunk_sql);

	ADD_GROUP("Database", "db_");
	ADD_PROPERTY(::godot::PropertyInfo(::godot::Variant::STRING, "db_host",     ::godot::PROPERTY_HINT_NONE, ""),                   "set_db_host",     "get_db_host");
	ADD_PROPERTY(::godot::PropertyInfo(::godot::Variant::STRING, "db_port",     ::godot::PROPERTY_HINT_NONE, ""),                   "set_db_port",     "get_db_port");
	ADD_PROPERTY(::godot::PropertyInfo(::godot::Variant::STRING, "db_name",     ::godot::PROPERTY_HINT_NONE, ""),                   "set_db_name",     "get_db_name");
	ADD_PROPERTY(::godot::PropertyInfo(::godot::Variant::STRING, "db_user",     ::godot::PROPERTY_HINT_NONE, ""),                   "set_db_user",     "get_db_user");
	ADD_PROPERTY(::godot::PropertyInfo(::godot::Variant::STRING, "db_password", ::godot::PROPERTY_HINT_PASSWORD, ""),               "set_db_password", "get_db_password");
	ADD_PROPERTY(::godot::PropertyInfo(::godot::Variant::STRING, "db_sslmode",  ::godot::PROPERTY_HINT_ENUM, "disable,require,verify-full"), "set_db_sslmode", "get_db_sslmode");
}

::godot::String WorldMetadataNode::ping_metadata() const { return metadata_service.describe(); }

void            WorldMetadataNode::set_db_host(const ::godot::String &p_host)         { metadata_service.set_db_host(p_host); }
::godot::String WorldMetadataNode::get_db_host() const                                 { return metadata_service.get_db_host(); }
void            WorldMetadataNode::set_db_port(const ::godot::String &p_port)         { metadata_service.set_db_port(p_port); }
::godot::String WorldMetadataNode::get_db_port() const                                 { return metadata_service.get_db_port(); }
void            WorldMetadataNode::set_db_name(const ::godot::String &p_name)         { metadata_service.set_db_name(p_name); }
::godot::String WorldMetadataNode::get_db_name() const                                 { return metadata_service.get_db_name(); }
void            WorldMetadataNode::set_db_user(const ::godot::String &p_user)         { metadata_service.set_db_user(p_user); }
::godot::String WorldMetadataNode::get_db_user() const                                 { return metadata_service.get_db_user(); }
void            WorldMetadataNode::set_db_password(const ::godot::String &p_password) { metadata_service.set_db_password(p_password); }
::godot::String WorldMetadataNode::get_db_password() const                             { return metadata_service.get_db_password(); }
void            WorldMetadataNode::set_db_sslmode(const ::godot::String &p_sslmode)   { metadata_service.set_db_sslmode(p_sslmode); }
::godot::String WorldMetadataNode::get_db_sslmode() const                              { return metadata_service.get_db_sslmode(); }

bool            WorldMetadataNode::is_postgres_runtime_enabled() const { return metadata_service.is_postgres_runtime_enabled(); }

::godot::Dictionary      WorldMetadataNode::get_last_error() const              { return metadata_service.get_last_error(); }
::godot::PackedStringArray WorldMetadataNode::get_known_migrations() const      { return metadata_service.get_known_migrations(); }
::godot::PackedStringArray WorldMetadataNode::get_applied_migrations() const    { return metadata_service.get_applied_migrations(); }
::godot::Dictionary      WorldMetadataNode::apply_migrations()                  { return metadata_service.apply_migrations(); }
::godot::String          WorldMetadataNode::get_bootstrap_schema_sql() const    { return metadata_service.get_bootstrap_schema_sql(); }

::godot::Dictionary WorldMetadataNode::upsert_player_profile(const ::godot::String &p_player_name) {
	return metadata_service.upsert_player_profile(p_player_name);
}

::godot::Dictionary WorldMetadataNode::create_world(int64_t p_seed, int32_t p_width_chunks, int32_t p_height_chunks, int32_t p_depth_chunks) {
	return metadata_service.create_world(p_seed, p_width_chunks, p_height_chunks, p_depth_chunks);
}

::godot::Dictionary        WorldMetadataNode::get_world(const ::godot::String &p_world_id) const { return metadata_service.get_world(p_world_id); }
::godot::PackedStringArray WorldMetadataNode::list_world_ids() const                              { return metadata_service.list_world_ids(); }

::godot::Dictionary WorldMetadataNode::upsert_chunk(const ::godot::String &p_world_id, int32_t p_cx, int32_t p_cy, int32_t p_cz, int32_t p_lod, const ::godot::PackedByteArray &p_density_data, const ::godot::PackedByteArray &p_material_data) {
	return metadata_service.upsert_chunk(p_world_id, p_cx, p_cy, p_cz, p_lod, p_density_data, p_material_data);
}

::godot::Dictionary WorldMetadataNode::get_chunk(const ::godot::String &p_world_id, int32_t p_cx, int32_t p_cy, int32_t p_cz, int32_t p_lod) const {
	return metadata_service.get_chunk(p_world_id, p_cx, p_cy, p_cz, p_lod);
}

::godot::Array             WorldMetadataNode::list_chunks_for_world(const ::godot::String &p_world_id) const          { return metadata_service.list_chunks_for_world(p_world_id); }
::godot::PackedStringArray WorldMetadataNode::get_pending_migrations(const ::godot::PackedStringArray &p_applied) const { return metadata_service.get_pending_migrations(p_applied); }
::godot::String            WorldMetadataNode::get_upsert_chunk_sql() const                                             { return metadata_service.get_upsert_chunk_sql(); }

} // namespace ember::bridge::nodes
