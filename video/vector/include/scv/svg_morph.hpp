#pragma once
#include "vector.hpp"

namespace scv {

// SVG keyframes correspond in document order. Every compound path keeps its
// fill rule, winding, closed state and segment layout across the animation.
inline bool compatibleSvgMorph(const Scene& a, const Scene& b) {
    const auto& x = a.topology();
    const auto& y = b.topology();
    if (x.rows.size() != y.rows.size() || x.library.size() != y.library.size())
        return false;
    for (size_t i = 0; i < x.library.size(); ++i) {
        const auto& g = x.library[i];
        const auto& h = y.library[i];
        if (g.fill != h.fill || g.paths.size() != h.paths.size()) return false;
        for (size_t j = 0; j < g.paths.size(); ++j) {
            const auto& p = g.paths[j];
            const auto& q = h.paths[j];
            if (p.closed != q.closed || p.segments.size() != q.segments.size())
                return false;
            for (size_t k = 0; k < p.segments.size(); ++k)
                if (p.segments[k].type != q.segments[k].type) return false;
        }
    }
    return true;
}

inline Scene interpolateSvgMorph(const Scene& a, const Scene& b, double amount) {
    if (!compatibleSvgMorph(a, b)) throw std::invalid_argument("Incompatible SVG keyframes");
    const double t = std::clamp(amount, 0., 1.);
    if (t <= 0.) return a;
    if (t >= 1.) return b;
    auto lerp = [t](Vec x, Vec y) { return x * (1.-t) + y*t; };
    Topology topology = a.topology();
    const auto& target = b.topology();
    for (size_t i = 0; i < topology.library.size(); ++i) {
        auto& geometry = topology.library[i];
        geometry.outlineRevision = 0;
        for (size_t j = 0; j < geometry.paths.size(); ++j) {
            auto& p = geometry.paths[j];
            const auto& q = target.library[i].paths[j];
            p.start = lerp(p.start, q.start);
            for (size_t k = 0; k < p.segments.size(); ++k) {
                auto& s = p.segments[k];
                const auto& d = q.segments[k];
                s.end = lerp(s.end, d.end);
                s.c1 = lerp(s.c1, d.c1);
                s.c2 = lerp(s.c2, d.c2);
            }
        }
    }
    std::vector<Style> styles;
    styles.reserve(a.size());
    for (size_t i = 0; i < a.size(); ++i)
        styles.push_back(blendStyle(a.styles()[i], b.styles()[i], float(t)));
    return Scene(std::move(topology), 0, std::move(styles));
}

} // namespace scv
