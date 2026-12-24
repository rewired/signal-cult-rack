#pragma once
#include "vector.hpp"
#include "../../../vendor/libtess2/Include/tesselator.h"

namespace scv {
using Mesh = std::vector<Vec>;

inline std::vector<Vec> flattenPath(const Path& path, double tolerance, size_t& count) {
    std::vector<Vec> points;
    const double tol = std::max(tolerance, 1e-6);
    auto add = [&](Vec p) {
        if (!points.empty() && (p - points.back()).length() <= 1e-9)
            return;
        if (++count > maxPoints)
            throw std::length_error("Flattening limit");
        points.push_back(p);
    };
    Vec start = path.start;
    add(start);
    for (const auto& s : path.segments) {
        // A Bezier curve stays inside its control polygon. Split until both
        // controls are within tolerance of the corresponding chord points.
        auto split = [&](auto& self, Vec a, Vec b, Vec c, Vec d, int depth) -> void {
            auto near = [&](Vec p, Vec q) { return std::hypot(p.x - q.x, p.y - q.y) <= tol; };
            if (depth == 12 || (near(b, (a * 2 + d) * (1. / 3)) && near(c, (a + d * 2) * (1. / 3)))) {
                add(d);
                return;
            }
            Vec e = (a + b) * .5, f = (b + c) * .5, h = (c + d) * .5,
                i = (e + f) * .5, j = (f + h) * .5, k = (i + j) * .5;
            self(self, a, e, i, k, depth + 1);
            self(self, k, j, h, d, depth + 1);
        };
        if (s.type == Segment::Type::Line)
            add(s.end);
        else if (s.type == Segment::Type::Quadratic)
            split(split, start, (start + s.c1 * 2) * (1. / 3), (s.end + s.c1 * 2) * (1. / 3), s.end, 0);
        else
            split(split, start, s.c1, s.c2, s.end, 0);
        start = s.end;
    }
    if (path.closed && points.size() > 1 && (points.back() - points.front()).length() <= 1e-9)
        points.pop_back();
    return points;
}

inline Mesh triangulate(const Geometry& g, double tolerance) {
    // A strict convex contour can be triangulated directly. Its edge
    // directions turn consistently by less than pi and make exactly one
    // revolution. Multiple revolutions (e.g. pentagrams) and nonconvex or
    // compound contours still use the general winding-rule tessellator.
    std::vector<Vec> single;
    size_t count = 0;
    if (g.paths.size() == 1) {
        const auto& path = g.paths.front();
        if (!(path.closed || path.fillOpen) || path.segments.empty()) return {};
        single = flattenPath(path, tolerance, count);
        auto& points = single;
        if (points.size() > 1 && (points.back()-points.front()).length() <= 1e-9) points.pop_back();
        if (points.size() < 3) return {};
        const auto n = points.size();
        Vec previous = points[0]-points.back();
        const double turn = previous.cross(points[1]-points[0]);
        const bool ccw = turn > 0.;
        bool convex = turn != 0.;
        size_t revolutions = 0;
        auto upper = [](Vec v) { return v.y > 0. || (v.y == 0. && v.x >= 0.); };
        for (size_t i = 0; i < n && convex; ++i) {
            const Vec edge = points[(i+1)%n]-points[i];
            const double cross = previous.cross(edge);
            if (ccw ? cross <= 0. : cross >= 0.) { convex = false; break; }
            if (ccw ? (!upper(previous) && upper(edge)) : (upper(previous) && !upper(edge))) ++revolutions;
            previous = edge;
        }
        if (convex && revolutions == 1) {
            Mesh result;
            result.reserve(3*(n-2));
            for (size_t i = 1; i+1 < n; ++i)
                result.insert(result.end(), {points[0], points[i], points[i+1]});
            return result;
        }
    }
    std::unique_ptr<TESStesselator, decltype(&tessDeleteTess)> tess(tessNewTess(nullptr), tessDeleteTess);
    if (!tess) throw std::bad_alloc();
    for (const auto& path : g.paths) {
        if (!(path.closed || path.fillOpen) || path.segments.empty()) continue;
        auto pts = g.paths.size() == 1 ? std::move(single) : flattenPath(path, tolerance, count);
        if (pts.size() > 1 && (pts.back()-pts.front()).length() <= 1e-9) pts.pop_back();
        if (pts.size() < 3) continue;
        std::vector<TESSreal> coords;
        coords.reserve(pts.size() * 2);
        for (const auto& p : pts) {
            coords.push_back(TESSreal(p.x));
            coords.push_back(TESSreal(p.y));
        }
        tessAddContour(tess.get(), 2, coords.data(), 2 * sizeof(TESSreal), int(pts.size()));
    }
    Mesh result;
    if (!count) return result;
    const auto winding = g.fill == Geometry::Fill::NonZero ? TESS_WINDING_NONZERO : TESS_WINDING_ODD;
    if (!tessTesselate(tess.get(), winding, TESS_POLYGONS, 3, 2, nullptr))
        throw std::runtime_error("Invalid fill");
    auto vertices = tessGetVertices(tess.get());
    auto indices = tessGetElements(tess.get());
    const int nTris = tessGetElementCount(tess.get());
    for (int t = 0; t < nTris; ++t) {
        const TESSindex i0 = indices[t * 3 + 0];
        const TESSindex i1 = indices[t * 3 + 1];
        const TESSindex i2 = indices[t * 3 + 2];
        if (i0 == TESS_UNDEF || i1 == TESS_UNDEF || i2 == TESS_UNDEF) continue;
        result.push_back({vertices[i0 * 2], vertices[i0 * 2 + 1]});
        result.push_back({vertices[i1 * 2], vertices[i1 * 2 + 1]});
        result.push_back({vertices[i2 * 2], vertices[i2 * 2 + 1]});
    }
    return result;
}

inline Mesh triangulateStroke(const Geometry& g, double width, LineCap cap, LineJoin join,
                              double miterLimit, double tolerance) {
    Mesh result;
    if (!(width > 0.) || !std::isfinite(width))
        return result;
    const double hw = width * .5;
    const double tol = std::max(tolerance, 1e-5);
    const double mLim = std::max(1., std::isfinite(miterLimit) ? miterLimit : 4.);
    constexpr double pi = 3.14159265358979323846;
    constexpr double pi2 = 6.28318530717958647692;
    const size_t maxVerts = maxPoints * 6;
    auto emitTri = [&](Vec a, Vec b, Vec c) {
        if (result.size() + 3 > maxVerts)
            throw std::length_error("Stroke mesh limit");
        result.push_back(a);
        result.push_back(b);
        result.push_back(c);
    };
    auto emitQuad = [&](Vec a, Vec b, Vec c, Vec d) {
        emitTri(a, b, c);
        emitTri(a, c, d);
    };
    auto emitArcFan = [&](Vec center, Vec r0, Vec r1, bool ccw) {
        double a0 = std::atan2(r0.y, r0.x);
        double a1 = std::atan2(r1.y, r1.x);
        double da = a1 - a0;
        if (ccw) {
            while (da <= 0.) da += pi2;
        } else {
            while (da >= 0.) da -= pi2;
        }
        const double maxStep = hw > tol ? 2. * std::acos(std::clamp(1. - tol / hw, -1., 1.)) : pi * .5;
        const int steps = std::clamp(int(std::ceil(std::abs(da) / std::max(maxStep, .05))), 1, 32);
        Vec prev = center + r0;
        for (int s = 1; s <= steps; ++s) {
            const double ang = a0 + da * (double(s) / double(steps));
            const Vec next = (s == steps) ? (center + r1) : (center + Vec{std::cos(ang), std::sin(ang)} * hw);
            emitTri(center, prev, next);
            prev = next;
        }
    };
    size_t flatCount = 0;
    for (const auto& path : g.paths) {
        const auto pts = flattenPath(path, tol, flatCount);
        if (pts.empty()) continue;
        if (pts.size() == 1) {
            if (!path.closed) {
                const Vec p = pts[0];
                if (cap == LineCap::Square) {
                    emitQuad({p.x - hw, p.y - hw}, {p.x + hw, p.y - hw},
                             {p.x + hw, p.y + hw}, {p.x - hw, p.y + hw});
                } else if (cap == LineCap::Round) {
                    emitArcFan(p, {hw, 0.}, {-hw, 0.}, true);
                    emitArcFan(p, {-hw, 0.}, {hw, 0.}, true);
                }
            }
            continue;
        }
        const bool closed = path.closed && pts.size() >= 2;
        const size_t segCount = closed ? pts.size() : pts.size() - 1;
        std::vector<Vec> tangents(segCount), normals(segCount);
        for (size_t i = 0; i < segCount; ++i) {
            const Vec p0 = pts[i];
            const Vec p1 = pts[(i + 1) % pts.size()];
            const Vec d = p1 - p0;
            const double len = d.length();
            tangents[i] = len > 1e-12 ? d / len : Vec{1., 0.};
            normals[i] = {-tangents[i].y, tangents[i].x};
            const Vec n = normals[i] * hw;
            emitQuad(p0 - n, p1 - n, p1 + n, p0 + n);
        }
        // Joins at interior vertices (and start/end vertex if closed)
        const size_t joinStart = closed ? 0 : 1;
        const size_t joinEnd = closed ? pts.size() : pts.size() - 1;
        for (size_t v = joinStart; v < joinEnd; ++v) {
            const size_t prevSeg = (v + segCount - 1) % segCount;
            const size_t currSeg = v % segCount;
            const Vec t0 = tangents[prevSeg], t1 = tangents[currSeg];
            const double cr = t0.cross(t1);
            const double dt = t0.dot(t1);
            if (std::abs(cr) < 1e-6 && dt > 0.)
                continue;
            const double sign = cr > 0. ? -1. : 1.;
            const Vec p = pts[v];
            const Vec n0 = normals[prevSeg] * (sign * hw);
            const Vec n1 = normals[currSeg] * (sign * hw);
            if (join == LineJoin::Round) {
                if (std::abs(cr) < 1e-6 && dt < 0.) {
                    // 180-degree reversal: semicircle around -t0
                    emitArcFan(p, normals[prevSeg] * (-hw), normals[prevSeg] * hw, true);
                } else {
                    emitArcFan(p, n0, n1, sign < 0.);
                }
            } else if (join == LineJoin::Miter && dt > -1. + 1e-6) {
                const double halfCos = std::sqrt(.5 * (1. + dt));
                const Vec bis = n0 + n1;
                const double bisLen = bis.length();
                if (halfCos > 1e-6 && bisLen > 1e-9 && (1. / halfCos) <= mLim) {
                    const Vec miter = p + bis * ((hw / halfCos) / bisLen);
                    emitTri(p, p + n0, miter);
                    emitTri(p, miter, p + n1);
                } else {
                    emitTri(p, p + n0, p + n1);
                }
            } else {
                emitTri(p, p + n0, p + n1);
            }
        }
        // Open-path caps
        if (!closed) {
            const Vec pStart = pts.front(), tStart = tangents.front(), nStart = normals.front() * hw;
            const Vec pEnd = pts.back(), tEnd = tangents.back(), nEnd = normals.back() * hw;
            if (cap == LineCap::Square) {
                const Vec ext0 = tStart * (-hw);
                emitQuad(pStart + nStart, pStart - nStart, pStart - nStart + ext0, pStart + nStart + ext0);
                const Vec ext1 = tEnd * hw;
                emitQuad(pEnd - nEnd, pEnd + nEnd, pEnd + nEnd + ext1, pEnd - nEnd + ext1);
            } else if (cap == LineCap::Round) {
                emitArcFan(pStart, nStart, nStart * (-1.), true);
                emitArcFan(pEnd, nEnd * (-1.), nEnd, true);
            }
        }
    }
    return result;
}
}
