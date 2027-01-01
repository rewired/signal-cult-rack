#pragma once
#include "../vector/include/scv/vector.hpp"

namespace video::contours {

using scv::Vec;
struct Curve {
	std::vector<Vec> points;
	bool closed = false;
};

// Each grid edge is a shared vertex. Links never cross from one pen
// stroke to the next, even when two crossings land on the same pixel.
inline std::vector<Curve> trace(const std::vector<float>& pixels, int w, int h,
	double aspect, float threshold, double minimum) {
	if (w < 2 || h < 2 || w > 384 || h > 384 || pixels.size() != size_t(w*h))
		throw std::invalid_argument("Invalid contour field");
	struct Node {
		int a = -1, b = -1;
		bool seen = false;
		void add(int i) { (a < 0 ? a : b) = i; }
	};
	std::vector<Node> nodes(2*w*h);
	auto join = [&](int a, int b) {
		nodes[a].add(b);
		nodes[b].add(a);
	};
	for (int y = 0; y < h-1; ++y) {
		for (int x = 0; x < w-1; ++x) {
			int i = y*w+x;
			double f[] = {pixels[i]-threshold, pixels[i+1]-threshold,
				pixels[i+w+1]-threshold, pixels[i+w]-threshold};
			int edges[] = {2*i, 2*i+3, 2*(i+w), 2*i+1};
			int hit[4], count = 0;
			for (int k = 0; k < 4; ++k)
				if ((f[k]<0) != (f[(k+1)%4]<0)) hit[count++] = edges[k];
			if (count == 2) join(hit[0], hit[1]);
			if (count == 4) {
				// Bilinear asymptotic decider for a saddle.
				if (f[0]*f[2] >= f[1]*f[3]) {
					join(hit[0], hit[1]); join(hit[2], hit[3]);
				} else {
					join(hit[0], hit[3]); join(hit[1], hit[2]);
				}
			}
		}
	}
	auto point = [&](int edge) {
		int i = edge/2;
		bool vertical = edge%2;
		double t = (threshold-pixels[i]) / double(pixels[i+(vertical ? w : 1)]-pixels[i]);
		return Vec{((i%w+.5+(vertical ? 0 : t))*2/w-1)*aspect,
			(i/w+.5+(vertical ? t : 0))*2/h-1};
	};
	std::vector<Curve> curves;
	size_t budget = 65536;
	// Reassign IDs in discovery order on every new field. Walk from
	// an endpoint on clipped contours so an open arc stays in one piece.
	for (int seed = 0; seed < int(nodes.size()); ++seed) {
		if (nodes[seed].seen || nodes[seed].a < 0) continue;
		int start = seed, prev = -1;
		while (nodes[start].b >= 0) {
			auto& n = nodes[start];
			int next = n.a == prev ? n.b : n.a;
			prev = start;
			start = next;
			if (start == seed) break;
		}
		Curve curve;
		int current = start;
		prev = -1;
		double length = 0;
		auto& p = curve.points;
		while (current >= 0 && !nodes[current].seen) {
			auto& n = nodes[current];
			n.seen = true;
			Vec v = point(current);
			if (p.empty() || (v-p.back()).length() > 1e-8) {
				if (!p.empty()) length += (v-p.back()).length();
				p.push_back(v);
			}
			int next = n.a == prev ? n.b : n.a;
			prev = current;
			current = next;
		}
		curve.closed = current == start;
		if (curve.closed) {
			double gap = (p.back()-p.front()).length();
			if (gap < 1e-8) p.pop_back();
			length += gap;
		}
		if (p.size() < (curve.closed ? 3u : 2u) || length < minimum) continue;
		// Choose a common winding without moving the first crossing.
		// Otherwise two equal loops can collapse halfway through a morph.
		if (curve.closed) {
			double area = 0;
			for (size_t j = 0; j < p.size(); ++j)
				area += p[j].cross(p[(j+1)%p.size()]);
			if (area < 0) std::reverse(p.begin()+1, p.end());
		}
		if (p.size() > budget) break;
		budget -= p.size();
		curves.push_back(std::move(curve));
		if (curves.size() == 512) break;
	}
	return curves;
}

inline std::vector<Vec> sample(const Curve& curve, size_t count) {
	const auto& p = curve.points;
	size_t n = p.size();
	std::vector<double> distance(n + curve.closed);
	for (size_t j = 1; j < distance.size(); ++j)
		distance[j] = distance[j-1] + (p[j%n]-p[j-1]).length();
	std::vector<Vec> result;
	size_t edge = 1;
	for (size_t i = 0; i < count; ++i) {
		double d = distance.back()*i/(count-1+curve.closed);
		while (edge+1 < distance.size() && distance[edge] < d) ++edge;
		double t = (d-distance[edge-1])/(distance[edge]-distance[edge-1]);
		result.push_back(p[edge-1]*(1-t) + p[edge%n]*t);
	}
	return result;
}

struct MorphPosition {
	size_t a = 0, b = 0;
	double mix = 0.;
};

// The number of contours can change between frames. Resolve both indices
// from this frame only, including the last stop at exactly 10 V.
inline MorphPosition morphPosition(size_t count, double sweep) {
	if (count < 2 || !std::isfinite(sweep)) return {};
	const double position = std::clamp(sweep, 0., 1.) * (count - 1);
	const size_t a = size_t(position);
	return {a, std::min(a+1, count-1), position-a};
}

inline scv::Scene scene(const std::vector<Curve>& curves, int mode, size_t a, size_t b, double mix) {
	scv::Topology topology;
	std::vector<Vec> centers;
	auto append = [&](const Curve& c, size_t index) {
		const auto& points = c.points;
		Vec center{};
		for (auto p : points) center = center+p;
		center = center/double(points.size());
		centers.push_back(center);
		scv::Path path;
		path.start = points.front()-center;
		path.closed = c.closed;
		for (size_t i = 1; i < points.size(); ++i)
			path.segments.push_back({scv::Segment::Type::Line, points[i]-center});
		topology.rows.push_back({index+1, topology.library.size()});
		topology.library.emplace_back().paths.push_back(std::move(path));
	};
	if (curves.empty()) return scv::Scene{};
	if (mode == 0) {
		for (size_t i = 0; i < curves.size(); ++i) append(curves[i], i);
	} else if (mode == 1 || a == b || mix <= 0.) append(curves[a], a);
	else if (mix >= 1.) append(curves[b], b);
	else {
		const auto& left = curves[a];
		const auto& right = curves[b];
		size_t count = std::max(left.points.size(), right.points.size());
		Curve blend{sample(left,count), left.closed && right.closed};
		auto target = sample(right,count);
		for (size_t i = 0; i < count; ++i)
			blend.points[i] = blend.points[i]*(1.-mix) + target[i]*mix;
		append(blend, a);
	}
	scv::Style stroke;
	stroke.hasFill = false;
	stroke.strokeWidth = .012f;
	std::vector<scv::Style> styles(centers.size(),stroke);
	return scv::Scene(std::move(topology),0,std::move(styles)).transform([&](size_t i) {
		scv::Transform t;
		t.position = centers[i];
		return t;
	});
}

} // namespace video::contours
