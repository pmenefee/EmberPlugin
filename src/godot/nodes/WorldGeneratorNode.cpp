#include "godot/nodes/WorldGeneratorNode.hpp"

#include <godot_cpp/core/class_db.hpp>

namespace ember::bridge::nodes {

void WorldGeneratorNode::_bind_methods() {
	::godot::ClassDB::bind_method(::godot::D_METHOD("ping_generator"), &WorldGeneratorNode::ping_generator);
	::godot::ClassDB::bind_method(::godot::D_METHOD("generate_chunk_preview", "world_id", "cx", "cy", "cz", "lod"), &WorldGeneratorNode::generate_chunk_preview);
}

::godot::String WorldGeneratorNode::ping_generator() const {
	return generator_service.describe();
}

::godot::Dictionary WorldGeneratorNode::generate_chunk_preview(const ::godot::String &p_world_id, int32_t p_cx, int32_t p_cy, int32_t p_cz, int32_t p_lod) const {
	return generator_service.generate_chunk_preview(p_world_id, p_cx, p_cy, p_cz, p_lod);
}

} // namespace ember::bridge::nodes
