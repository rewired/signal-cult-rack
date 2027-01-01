#pragma once
#include "luma_codec.hpp"
#include <array>
#include "../vector/include/scv/mesh.hpp"

namespace video {

// UI-side outline sampling. Never join separate pen strokes with a drawn line.
// The audio thread only consumes the finished, fixed-size table.
struct VectorScan {
	struct Edge {
		scv::Vec start, delta;
		double end;
	};
	std::vector<Edge> edges;

	bool encode(const scv::Scene& scene, luma::Picture& picture) {
		edges.clear();
		double length = 0.;
		auto add = [&](scv::Vec a, scv::Vec b) {
			const auto delta = b-a;
			const double next = length + delta.length();
			if (next > length && std::isfinite(next)) {
				edges.push_back({a, delta, next});
				length = next;
			}
		};
		const auto& topology = scene.topology();
		const auto world = scene.world();
		// Cap expansion of instanced outlines independently of the scene's
		// source point limit. Keep the first complete paths in scene order.
		constexpr size_t budget = 65536;
		// Array instances share local curves. Keep a small, per-scan cache so
		// animated geometry never reuses a previous frame's points. The slot
		// is only a hint: check both path identity and flattening tolerance.
		struct Outline {
			const scv::Path* path = nullptr;
			double tolerance = 0.;
			size_t cost = 0;
			std::vector<scv::Vec> line;
		};
		std::array<Outline, 32> outlines;
		size_t points = 0;
		auto trace = [&](size_t index, const scv::Affine& matrix) {
			const double scale = std::max(std::hypot(matrix.a, matrix.b), std::hypot(matrix.c, matrix.d));
			if (!(scale > 0.)) return;
			const double tolerance = .0002 / scale;
			size_t slot = index;
			for (const auto& path : topology.library[index].paths) {
				if (points >= budget) return;
				auto& entry = outlines[slot++ % outlines.size()];
				if (entry.path != &path || entry.tolerance != tolerance) {
					const auto before = points;
					entry.line = scv::flattenPath(path, tolerance, points);
					entry.path = &path;
					entry.tolerance = tolerance;
					// Closed paths can discard a duplicate endpoint after counting it.
					entry.cost = points - before;
				} else {
					points += entry.cost;
					if (points > scv::maxPoints)
						throw std::length_error("Flattening limit");
				}
				const auto& line = entry.line;
				if (line.size() < 2) continue;
				auto first = matrix(line.front()), prev = first;
				for (size_t j = 1; j < line.size(); ++j) {
					const auto next = matrix(line[j]);
					add(prev, next);
					prev = next;
				}
				if (path.closed) add(prev, first);
			}
		};
		for (size_t i = 0; i < world.size() && points < budget; ++i) {
			const auto& style = scene.styles()[i];
			if (style.opacity <= 0.f || (!(style.hasFill && style.fill.a > 0.f)
					&& !(style.strokeWidth > 0.f && style.stroke.a > 0.f))) continue;
			const auto& row = topology.rows[i];
			if (row.geometry != scv::group) trace(row.geometry, world[i]);
			if (row.parts) for (const auto& part : *row.parts) {
				if (points >= budget) break;
				trace(part.geometry, world[i] * part.placement);
			}
		}
		if (edges.empty()) return false;
		size_t k = 0;
		for (int i = 0; i < luma::count; ++i) {
			const double s = length * (double(i) / luma::count);
			while (k+1 < edges.size() && s >= edges[k].end) ++k;
			const double begin = k ? edges[k-1].end : 0.;
			const auto& edge = edges[k];
			const auto p = edge.start + edge.delta * ((s-begin)/(edge.end-begin));
			picture.blocks[i][0] = float(5. * std::clamp(p.x, -1., 1.));
			picture.blocks[i][1] = float(5. * std::clamp(p.y, -1., 1.));
		}
		return true;
	}
};

} // namespace video
