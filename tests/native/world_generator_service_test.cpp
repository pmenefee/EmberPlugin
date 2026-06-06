#include "doctest.h"

#include "world/gen/WorldGeneratorAlgorithms.hpp"
#include 

#include <stddef.h>
#include <time.h>

namespace {

template <typename TPayload>
bool bytes_match(const TPayload &p_expected, const TPayload &p_actual) {
	for (size_t i = 0; i < p_expected.size(); ++i) {
		if (p_expected[i] != p_actual[i]) {
			return false;
		}
	}
	return true;
}

} // namespace

TEST_CASE("Chunk preview model generation stays non-recursive and deterministic") {
	const char *world_id = "test_world";
	const int world_hash = 123456789;
	const auto cx = 3;
	const auto cy = 5;
	const auto cz = 7;
	const auto lod = 2;

	const clock_t start = clock();

	for (int iteration = 0; iteration < 2000; ++iteration) {
		const ember::world::gen::detail::ChunkPreviewModel model = ember::world::gen::detail::build_chunk_preview_model(
			world_id,
			world_hash,
			cx,
			cy,
			cz,
			lod
		);

		CHECK(model.world_id == world_id);
		CHECK(model.cx == cx);
		CHECK(model.cy == cy);
		CHECK(model.cz == cz);
		CHECK(model.lod == lod);

		const auto expected_density = ember::world::gen::detail::build_density_payload_bytes(world_hash, cx, cy, cz, lod);
		const auto expected_material = ember::world::gen::detail::build_material_payload_bytes(cx, cy, cz, lod);

		CHECK(bytes_match(expected_density, model.density_data));
		CHECK(bytes_match(expected_material, model.material_data));
	}

	const double elapsed_ms = 1000.0 * static_cast<double>(clock() - start) / static_cast<double>(CLOCKS_PER_SEC);
	CHECK_MESSAGE(elapsed_ms < 3000.0, "build_chunk_preview_model took too long; possible recursion or runaway call path detected");
}
