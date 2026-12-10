#include "MeshValidator.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_map>

namespace ember::meshsource {

namespace {

struct QVertex {
	int64_t x, y, z;
	bool operator==(const QVertex &o) const { return x == o.x && y == o.y && z == o.z; }
	bool operator<(const QVertex &o) const {
		if (x != o.x) return x < o.x;
		if (y != o.y) return y < o.y;
		return z < o.z;
	}
};

struct EdgeKey {
	QVertex a, b; // a < b
	bool operator==(const EdgeKey &o) const { return a == o.a && b == o.b; }
};

struct EdgeKeyHash {
	size_t operator()(const EdgeKey &k) const {
		auto mix = [](uint64_t h, int64_t v) {
			h ^= (uint64_t)v + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2);
			return h;
		};
		uint64_t h = 0;
		h = mix(h, k.a.x); h = mix(h, k.a.y); h = mix(h, k.a.z);
		h = mix(h, k.b.x); h = mix(h, k.b.y); h = mix(h, k.b.z);
		return (size_t)h;
	}
};

QVertex quantise(const Vec3f &v, double tolerance) {
	return { std::llround((double)v.x / tolerance), std::llround((double)v.y / tolerance),
		std::llround((double)v.z / tolerance) };
}

// True if both coordinates lie on the same chunk-border plane on `axis`
// (a multiple of chunk_size), within the tolerance.
bool on_common_border_plane(double a, double b, double chunk_size, double tolerance) {
	if (std::fabs(a - b) > tolerance) return false;
	const double k = std::round(a / chunk_size);
	return std::fabs(a - k * chunk_size) <= tolerance;
}

} // namespace

ValidationReport validate_assembly(const TriangleAssembly &assembly, float tolerance, size_t max_samples) {
	ValidationReport report;
	const double tol = tolerance > 0.0f ? (double)tolerance : 1e-3;
	const double cs = (double)assembly.chunk_size();

	struct EdgeInfo {
		int count = 0;
		Vec3f p, q; // original endpoints of the first triangle that used it
	};
	std::unordered_map<EdgeKey, EdgeInfo, EdgeKeyHash> edges;
	edges.reserve(assembly.triangles().size() * 2);

	for (const Triangle &t : assembly.triangles()) {
		const Vec3f *v[3] = { &t.a, &t.b, &t.c };
		for (int i = 0; i < 3; ++i) {
			const Vec3f &p = *v[i];
			const Vec3f &q = *v[(i + 1) % 3];
			QVertex qa = quantise(p, tol), qb = quantise(q, tol);
			if (qa == qb) continue; // degenerate edge
			EdgeKey key = (qa < qb) ? EdgeKey{ qa, qb } : EdgeKey{ qb, qa };
			EdgeInfo &info = edges[key];
			if (info.count == 0) {
				info.p = p;
				info.q = q;
			}
			info.count++;
		}
	}

	std::vector<Vec3f> midpoints;
	for (const auto &kv : edges) {
		const EdgeInfo &e = kv.second;
		if ((e.count & 1) == 0) continue; // closes up

		report.open_edges++;
		const bool on_border =
				on_common_border_plane(e.p.x, e.q.x, cs, tol) ||
				on_common_border_plane(e.p.y, e.q.y, cs, tol) ||
				on_common_border_plane(e.p.z, e.q.z, cs, tol);
		if (on_border) report.border_open_edges++;
		midpoints.push_back({ (e.p.x + e.q.x) * 0.5f, (e.p.y + e.q.y) * 0.5f, (e.p.z + e.q.z) * 0.5f });
	}

	std::sort(midpoints.begin(), midpoints.end(), [](const Vec3f &a, const Vec3f &b) {
		if (a.x != b.x) return a.x < b.x;
		if (a.y != b.y) return a.y < b.y;
		return a.z < b.z;
	});
	if (midpoints.size() > max_samples) midpoints.resize(max_samples);
	report.samples = std::move(midpoints);
	return report;
}

} // namespace ember::meshsource
