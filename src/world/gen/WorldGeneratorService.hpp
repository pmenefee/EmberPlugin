#pragma once

#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/string.hpp>

namespace ember::world::gen {

class WorldGeneratorService {
public:
	godot::String describe() const;
	godot::Dictionary generate_chunk_preview(const godot::String &p_world_id, int32_t p_cx, int32_t p_cy, int32_t p_cz, int32_t p_lod) const;

private:
	godot::PackedByteArray build_density_payload(const godot::String &p_world_id, int32_t p_cx, int32_t p_cy, int32_t p_cz, int32_t p_lod) const;
	godot::PackedByteArray build_material_payload(int32_t p_cx, int32_t p_cy, int32_t p_cz, int32_t p_lod) const;
};

} // namespace ember::world::gen
