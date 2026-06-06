#pragma once

#include <array>
#include <cstdint>
#include <string>

namespace ember::world::gen::detail {

inline constexpr std::size_t kChunkPreviewPayloadSize = 64;

struct ChunkPreviewModel {
	std::string world_id;
	int32_t cx = 0;
	int32_t cy = 0;
	int32_t cz = 0;
	int32_t lod = 0;
	std::array<std::uint8_t, kChunkPreviewPayloadSize> density_data {};
	std::array<std::uint8_t, kChunkPreviewPayloadSize> material_data {};
};

inline std::array<std::uint8_t, kChunkPreviewPayloadSize> build_density_payload_bytes(
	int world_hash,
	int32_t p_cx,
	int32_t p_cy,
	int32_t p_cz,
	int32_t p_lod
) {
	std::array<std::uint8_t, kChunkPreviewPayloadSize> payload{};
	for (std::size_t i = 0; i < payload.size(); ++i) {
		payload[i] = static_cast<std::uint8_t>((world_hash + (p_cx * 11) + (p_cy * 17) + (p_cz * 23) + (p_lod * 31) + static_cast<int>(i)) & 0xFF);
	}
	return payload;
}

inline std::array<std::uint8_t, kChunkPreviewPayloadSize> build_material_payload_bytes(
	int32_t p_cx,
	int32_t p_cy,
	int32_t p_cz,
	int32_t p_lod
) {
	std::array<std::uint8_t, kChunkPreviewPayloadSize> payload{};
	for (std::size_t i = 0; i < payload.size(); ++i) {
		payload[i] = static_cast<std::uint8_t>(((p_cx * 3) + (p_cy * 5) + (p_cz * 7) + (p_lod * 13) + (static_cast<int>(i) * 2)) & 0xFF);
	}
	return payload;
}

inline ChunkPreviewModel build_chunk_preview_model(
	const std::string &p_world_id,
	int world_hash,
	int32_t p_cx,
	int32_t p_cy,
	int32_t p_cz,
	int32_t p_lod
) {
	ChunkPreviewModel model;
	model.world_id = p_world_id;
	model.cx = p_cx;
	model.cy = p_cy;
	model.cz = p_cz;
	model.lod = p_lod;

	model.density_data = build_density_payload_bytes(world_hash, p_cx, p_cy, p_cz, p_lod);
	model.material_data = build_material_payload_bytes(p_cx, p_cy, p_cz, p_lod);
	return model;
}

} // namespace ember::world::gen::detail
