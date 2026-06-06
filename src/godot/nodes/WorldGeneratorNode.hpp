#pragma once

#include "world/gen/WorldGeneratorService.hpp"
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/wrapped.hpp>
#include <godot_cpp/variant/dictionary.hpp>

namespace ember::bridge::nodes {

class WorldGeneratorNode : public ::godot::Node {
	GDCLASS(WorldGeneratorNode, ::godot::Node)

protected:
	static void _bind_methods();

private:
	ember::world::gen::WorldGeneratorService generator_service;

public:
	::godot::String ping_generator() const;
	::godot::Dictionary generate_chunk_preview(const ::godot::String &p_world_id, int32_t p_cx, int32_t p_cy, int32_t p_cz, int32_t p_lod) const;
};

} // namespace ember::bridge::nodes
