#pragma once
#include "../vector/include/scv/vector.hpp"

namespace video::motion {

using scv::Vec;
using scv::Segment;
// Advisory thresholds, not clipping limits. In a 720p Rack sweep
// (VEC scan plus filled rendering), strong motion on a dense polygon
// took ~4 ms at 512 anchors and ~20 ms at 1024. Intersections matter.
constexpr uint64_t warning = 512;
constexpr uint64_t highLoad = 1024;

inline bool same(Vec a, Vec b) {
	return a.x == b.x && a.y == b.y;
}

// NanoSVG appends a final line to a closed path, even if the last
// cubic already ends at the starting anchor. Keep the seam welded.
inline size_t anchors(const scv::Path& path) {
	size_t n = path.segments.size();
	if (!path.closed) return n+1;
	while (n && same(path.segments[n-1].end,path.start)) {
		const auto& s = path.segments[--n];
		if ((s.type != Segment::Type::Line && !same(s.c1,path.start)) ||
			(s.type == Segment::Type::Cubic && !same(s.c2,path.start))) break;
	}
	return n+1;
}

// Count actual input instances, including glyph parts. Shared outlines
// only need a single scan even if thousands of rows reference them.
inline uint64_t count(const scv::Topology& t) {
	std::vector<uint64_t> sizes(t.library.size());
	for (size_t i=0; i<t.library.size(); ++i)
		for (const auto& path : t.library[i].paths) sizes[i] += anchors(path);
	uint64_t total = 0;
	for (const auto& row : t.rows) {
		if (row.geometry != scv::group) total += sizes[row.geometry];
		if (row.parts)
			for (const auto& part : *row.parts) total += sizes[part.geometry];
	}
	return total;
}

struct Motion {
	double jitter, tick, radius, turn, handles;
	static constexpr double tau = 6.283185307179586;

	static Vec unit(uint64_t seed) {
		const double angle = tau*scv::randomUnit(seed,42);
		return {std::cos(angle),std::sin(angle)};
	}
	Vec delta(uint64_t id) const {
		Vec v{};
		if (jitter > 0) {
			const auto k = uint64_t(tick);
			double u = tick-double(k);
			u = u*u*(3.-2.*u);
			auto sample = [id](uint64_t t) {
				const auto key = scv::mix(id)^scv::mix(t);
				return unit(key)*std::sqrt(scv::randomUnit(key,17));
			};
			v = (sample(k)*(1.-u) + sample(k+1)*u)*jitter;
		}
		if (radius > 0) {
			double angle = tau*(turn+scv::randomUnit(id,71));
			v = v + Vec{std::cos(angle),std::sin(angle)}*radius;
		}
		return v;
	}

	void operator()(scv::Path& path, uint64_t seed) const {
		const size_t n = anchors(path);
		const Vec first = delta(seed);
		Vec from = first;
		Vec previous = path.start;
		path.start = path.start+first;
		for (size_t i=0; i<path.segments.size(); ++i) {
			auto& s = path.segments[i];
			const Vec to = i+1 < n ? delta(seed+i+1) : first;
			const Vec chord = s.end-previous;
			const uint64_t key = (seed+i) ^ (uint64_t(1)<<63);
			if (s.type == Segment::Type::Cubic) {
				// Imported straight SVG edges also use cubic encoding.
				// Preserve straightness until handle modulation is requested.
				const double eps = 1e-6*(1.+chord.length());
				bool line = (s.c1-(previous+chord/3.)).length()<eps &&
					(s.c2-(s.end-chord/3.)).length()<eps;
				s.c1 = s.c1 + (line ? (from*2.+to)/3. : from);
				s.c2 = s.c2 + (line ? (from+to*2.)/3. : to);
				if (handles > 0 && !(line && same(previous,s.end))) {
					s.c1 = s.c1 + delta(key)*handles;
					s.c2 = s.c2 + delta(key^(uint64_t(1)<<62))*handles;
				}
			} else if (s.type == Segment::Type::Quadratic) {
				s.c1 = s.c1 + (from+to)*.5;
				if (handles > 0) s.c1 = s.c1 + delta(key)*handles;
			}
			previous = s.end;
			s.end = s.end+to;
			from = to;
		}
	}
};

} // namespace video::motion
