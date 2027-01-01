#pragma once
#include "luma_codec.hpp"
#include "../vector/include/scv/vector.hpp"

namespace video::geometryInput {

// Internal decoder IDs above Luma Drive's public range. Keep its saved parameter IDs unchanged.
enum Mode { Closed = 8, Open, Gated, Distance, RawDistance, DistributedDistance };
inline bool vectorMode(int mode) { return mode >= Closed && mode <= Gated; }
inline bool analysisMode(int mode) { return mode >= luma::Adaptive && mode <= luma::Phase; }
// A scan describes positions only. Give it one stable object and start a new subpath after each pen lift.
inline scv::Scene trace(const luma::Picture& picture) {
    scv::Geometry geometry;
    scv::Path path;
    scv::Vec previous{};
    bool drawing = false;
    auto finish = [&] {
        if (!drawing) return;
        path.closed = picture.mode == Closed;
        if (path.closed && !path.segments.empty() && (previous - path.start).length() < 1e-7)
            path.segments.pop_back();
        if (path.segments.size() >= (path.closed ? 2u : 1u))
            geometry.paths.push_back(std::move(path));
        path = {};
        drawing = false;
    };
    for (const auto& sample : picture.blocks) {
        if (picture.mode == Gated && sample[2] < 1.f) {
            finish();
            continue;
        }
        scv::Vec point{std::clamp(sample[0] * .2, -1., 1.), std::clamp(sample[1] * .2, -1., 1.)};
        if (!drawing) {
            path.start = point;
            drawing = true;
        } else if ((point - previous).length() > 1e-7) {
            path.segments.push_back({scv::Segment::Type::Line, point});
        }
        previous = point;
    }
    finish();
    if (geometry.paths.empty()) return scv::Scene{};
    scv::Topology topology;
    topology.rows.push_back({1, 0});
    topology.library.push_back(std::move(geometry));
    scv::Style style;
    style.hasFill = picture.mode == Closed;
    style.strokeWidth = style.hasFill ? 0.f : .012f;
    return scv::Scene(std::move(topology), 0, {style});
}
} // namespace video::geometryInput
