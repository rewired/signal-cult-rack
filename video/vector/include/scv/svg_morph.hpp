#pragma once
#include "vector.hpp"

namespace scv {

// Integrate x dy - y dx exactly for cubic Beziers with three-point
// Gauss-Legendre quadrature. A zero-area contour may grow or shrink to a point.
inline double svgPathArea(const Path& path) {
    constexpr double nodes[] = {.1127016653792583, .5, .8872983346207417};
    constexpr double weights[] = {5./18., 4./9., 5./18.};
    Vec start{};
    double area = 0.;
    for (const auto& segment : path.segments) {
        const Vec end = segment.end-path.start;
        Vec c1 = segment.c1-path.start, c2 = segment.c2-path.start;
        if (segment.type == Segment::Type::Line) {
            c1 = start+(end-start)/3.; c2 = end+(start-end)/3.;
        } else if (segment.type == Segment::Type::Quadratic) {
            c2 = (end+c1*2.)/3.; c1 = (start+c1*2.)/3.;
        }
        for (size_t i = 0; i < 3; ++i) {
            const double t = nodes[i], s = 1.-t;
            const Vec p = start*(s*s*s)+c1*(3*s*s*t)+c2*(3*s*t*t)+end*(t*t*t);
            const Vec d = (c1-start)*(3*s*s)+(c2-c1)*(6*s*t)+(end-c2)*(3*t*t);
            area += weights[i]*p.cross(d);
        }
        start = end;
    }
    return area*.5;
}

inline bool compatibleSvgPath(const Path& p, const Path& q) {
    if (p.closed != q.closed || p.fillOpen != q.fillOpen || p.segments.size() != q.segments.size()) return false;
    for (size_t k = 0; k < p.segments.size(); ++k)
        if (p.segments[k].type != q.segments[k].type) return false;
    if (p.closed || p.fillOpen) {
        const double a = svgPathArea(p), b = svgPathArea(q);
        if ((a < -1e-12 && b > 1e-12) || (a > 1e-12 && b < -1e-12)) return false;
    }
    return true;
}

inline bool compatibleSvgGeometry(const Geometry& g, const Geometry& h) {
    if (g.fill != h.fill || g.paths.size() != h.paths.size()) return false;
    for (size_t j = 0; j < g.paths.size(); ++j)
        if (!compatibleSvgPath(g.paths[j], h.paths[j])) return false;
    return true;
}

// SVG keyframes correspond in document order. Every compound path keeps its
// fill rule, winding, closed state and segment layout across the animation.
inline bool compatibleSvgMorph(const Scene& a, const Scene& b) {
    const auto& x = a.topology();
    const auto& y = b.topology();
    if (x.rows.size() != y.rows.size() || x.library.size() != y.library.size())
        return false;
    for (size_t i = 0; i < x.library.size(); ++i) {
        if (!compatibleSvgGeometry(x.library[i], y.library[i])) return false;
    }
    return true;
}

inline bool sameSvgOutline(const Geometry& a, const Geometry& b) {
    auto equal = [](Vec x, Vec y) { return x.x == y.x && x.y == y.y; };
    for (size_t j = 0; j < a.paths.size(); ++j) {
        const auto& p = a.paths[j];
        const auto& q = b.paths[j];
        if (!equal(p.start,q.start)) return false;
        for (size_t k = 0; k < p.segments.size(); ++k) {
            const auto& x = p.segments[k];
            const auto& y = q.segments[k];
            if (!equal(x.end,y.end) || !equal(x.c1,y.c1) || !equal(x.c2,y.c2)) return false;
        }
    }
    return true;
}

// The importer validates all adjacent keyframes once, before publishing them.
inline Scene interpolateCompatibleSvgMorph(const Scene& a, const Scene& b, double amount) {
    if (!std::isfinite(amount)) throw std::invalid_argument("Invalid SVG morph amount");
    const double t = std::clamp(amount, 0., 1.);
    if (t <= 0.) return a;
    if (t >= 1.) return b;
    auto lerp = [t](Vec x, Vec y) { return x * (1.-t) + y*t; };
    const auto& source = a.topology();
    const auto& target = b.topology();
    std::vector<bool> changed(source.library.size(), false);
    bool anyChanged = false;
    for (size_t i = 0; i < source.library.size(); ++i) {
        changed[i] = !sameSvgOutline(source.library[i], target.library[i]);
        anyChanged = anyChanged || changed[i];
    }
    if (!anyChanged) return a.style([&](size_t i, const Style&) {
        return blendStyle(a.styles()[i], b.styles()[i], float(t));
    });
    Topology topology = source;
    for (size_t i = 0; i < topology.library.size(); ++i) {
        if (!changed[i]) continue; // Keep the original immutable outline token.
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

inline Scene interpolateSvgMorph(const Scene& a, const Scene& b, double amount) {
    if (!compatibleSvgMorph(a, b)) throw std::invalid_argument("Incompatible SVG keyframes");
    return interpolateCompatibleSvgMorph(a, b, amount);
}

} // namespace scv
