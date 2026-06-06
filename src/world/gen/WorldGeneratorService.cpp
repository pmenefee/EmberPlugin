#include "world/gen/WorldGeneratorService.hpp"
#include "world/gen/WorldGeneratorAlgorithms.hpp"

#include <godot_cpp/variant/variant.hpp>

namespace ember::world::gen {

godot::String WorldGeneratorService::describe() const {
	return "World generator service phase 2";
}

godot::Dictionary WorldGeneratorService::generate_chunk_preview(const godot::String &p_world_id, int32_t p_cx, int32_t p_cy, int32_t p_cz, int32_t p_lod) const {
	const std::string world_id_utf8 = p_world_id.utf8().get_data();
	const detail::ChunkPreviewModel model = detail::build_chunk_preview_model(world_id_utf8, p_world_id.hash(), p_cx, p_cy, p_cz, p_lod);

	godot::Dictionary chunk;
	chunk.set("world_id", p_world_id);
	chunk.set("cx", model.cx);
	chunk.set("cy", model.cy);
	chunk.set("cz", model.cz);
	chunk.set("lod", model.lod);
	chunk.set("density_data", build_density_payload(p_world_id, p_cx, p_cy, p_cz, p_lod));
	chunk.set("material_data", build_material_payload(p_cx, p_cy, p_cz, p_lod));
	chunk.set("modified_at", "now");
	return chunk;
}

godot::PackedByteArray WorldGeneratorService::build_density_payload(const godot::String &p_world_id, int32_t p_cx, int32_t p_cy, int32_t p_cz, int32_t p_lod) const {
	godot::PackedByteArray payload;
	const auto bytes = ember::world::gen::detail::build_density_payload_bytes(
		p_world_id.hash(),
		p_cx,
		p_cy,
		p_cz,
		p_lod
	);
	payload.resize(static_cast<int>(bytes.size()));
	for (int i = 0; i < payload.size(); ++i) {
		payload.set(i, bytes[static_cast<std::size_t>(i)]);
	}

	return payload;
}

godot::PackedByteArray WorldGeneratorService::build_material_payload(int32_t p_cx, int32_t p_cy, int32_t p_cz, int32_t p_lod) const {
	godot::PackedByteArray payload;
	const auto bytes = ember::world::gen::detail::build_material_payload_bytes(p_cx, p_cy, p_cz, p_lod);
	payload.resize(static_cast<int>(bytes.size()));
	for (int i = 0; i < payload.size(); ++i) {
		payload.set(i, bytes[static_cast<std::size_t>(i)]);
	}

	return payload;
}

} // namespace ember::world::gen
