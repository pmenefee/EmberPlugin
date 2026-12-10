#include "MeshVoxeliser.hpp"

#include <algorithm>
#include <cmath>

namespace ember::meshsource {

namespace {
// Sub-voxel offsets applied to every sample point.  Distinct, small and not
// representable as simple fractions of the lattice, so authored geometry on
// integer coordinates (and shared edges on diagonals) can never be hit exactly.
constexpr double kEpsX = 0.00137;
constexpr double kEpsY = 0.00113;
constexpr double kEpsZ = 0.00071;
} // namespace

TriangleAssembly::TriangleAssembly(int chunk_size) :
		chunk_size_(chunk_size > 0 ? chunk_size : 1) {}

uint64_t TriangleAssembly::column_key(int colx, int colz) {
	return (uint64_t)(uint32_t)colx | ((uint64_t)(uint32_t)colz << 32);
}

void TriangleAssembly::add_chunk(int cx, int cy, int cz, const std::vector<Triangle> &local_triangles) {
	const float ox = (float)(cx * chunk_size_);
	const float oy = (float)(cy * chunk_size_);
	const float oz = (float)(cz * chunk_size_);
	const double cs = (double)chunk_size_;

	for (const Triangle &lt : local_triangles) {
		Triangle t = lt;
		t.a = { lt.a.x + ox, lt.a.y + oy, lt.a.z + oz };
		t.b = { lt.b.x + ox, lt.b.y + oy, lt.b.z + oz };
		t.c = { lt.c.x + ox, lt.c.y + oy, lt.c.z + oz };

		const uint32_t index = (uint32_t)triangles_.size();
		triangles_.push_back(t);

		// Register the triangle in every XZ column its bounds touch.
		const double minx = std::min({ t.a.x, t.b.x, t.c.x });
		const double maxx = std::max({ t.a.x, t.b.x, t.c.x });
		const double minz = std::min({ t.a.z, t.b.z, t.c.z });
		const double maxz = std::max({ t.a.z, t.b.z, t.c.z });
		const int col_x0 = (int)std::floor(minx / cs);
		const int col_x1 = (int)std::floor(maxx / cs);
		const int col_z0 = (int)std::floor(minz / cs);
		const int col_z1 = (int)std::floor(maxz / cs);
		for (int colz = col_z0; colz <= col_z1; ++colz) {
			for (int colx = col_x0; colx <= col_x1; ++colx) {
				columns_[column_key(colx, colz)].push_back(index);
			}
		}
	}
}

void TriangleAssembly::collect_hits(double px, double pz, std::vector<double> &hits) const {
	const double cs = (double)chunk_size_;
	const int colx = (int)std::floor(px / cs);
	const int colz = (int)std::floor(pz / cs);
	auto it = columns_.find(column_key(colx, colz));
	if (it == columns_.end()) {
		return;
	}

	for (uint32_t index : it->second) {
		const Triangle &t = triangles_[index];

		const double ax = t.a.x, az = t.a.z;
		const double e1x = (double)t.b.x - ax, e1z = (double)t.b.z - az;
		const double e2x = (double)t.c.x - ax, e2z = (double)t.c.z - az;

		// Projected (XZ) signed area; ~0 means a vertical wall, which a vertical
		// ray can never cross.
		const double det = e1x * e2z - e2x * e1z;
		if (std::fabs(det) < 1e-12) {
			continue;
		}

		const double dx = px - ax, dz = pz - az;
		const double wb = (dx * e2z - e2x * dz) / det;
		const double wc = (e1x * dz - dx * e1z) / det;
		const double wa = 1.0 - wb - wc;
		if (wa <= 0.0 || wb <= 0.0 || wc <= 0.0) {
			continue;
		}

		hits.push_back(wa * t.a.y + wb * t.b.y + wc * t.c.y);
	}
}

std::vector<uint8_t> TriangleAssembly::voxelize(int cx, int cy, int cz, int sx, int sy, int sz,
		std::vector<float> *depth_out) const {
	std::vector<uint8_t> density((size_t)sx * sy * sz, 0);
	if (depth_out) {
		depth_out->assign(density.size(), 0.0f);
	}
	if (triangles_.empty() || sx <= 0 || sy <= 0 || sz <= 0) {
		return density;
	}

	const double ox = (double)cx * chunk_size_;
	const double oy = (double)cy * chunk_size_;
	const double oz = (double)cz * chunk_size_;

	std::vector<double> hits;
	for (int z = 0; z < sz; ++z) {
		for (int x = 0; x < sx; ++x) {
			hits.clear();
			collect_hits(ox + x + kEpsX, oz + z + kEpsZ, hits);
			if (hits.empty()) {
				continue; // whole column is air
			}
			std::sort(hits.begin(), hits.end());

			for (int y = 0; y < sy; ++y) {
				const double py = oy + y + kEpsY;
				// Crossings strictly above the sample point.
				auto first_above = std::upper_bound(hits.begin(), hits.end(), py);
				const size_t above = (size_t)(hits.end() - first_above);
				if (above & 1u) {
					const size_t index = (size_t)x + (size_t)y * sx + (size_t)z * sx * sy;
					density[index] = 255;
					if (depth_out) {
						// An odd count means the nearest crossing above is where this
						// solid ends: that is the surface the point is "below".
						(*depth_out)[index] = (float)(*first_above - py);
					}
				}
			}
		}
	}
	return density;
}

} // namespace ember::meshsource
