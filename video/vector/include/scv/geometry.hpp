#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace scv {

struct Vec {
    double x = 0, y = 0;
    Vec operator+(Vec p) const { return {x + p.x, y + p.y}; }
    Vec operator*(double s) const { return {x * s, y * s}; }
    bool finite() const { return std::isfinite(x) && std::isfinite(y); }
};

struct Affine {
    double a = 1, b = 0, c = 0, d = 1, x = 0, y = 0;
    Vec operator()(Vec p) const { return {a*p.x + c*p.y + x, b*p.x + d*p.y + y}; }
    Affine operator*(const Affine& r) const {
        const auto origin = (*this)({r.x, r.y});
        return {a*r.a + c*r.b, b*r.a + d*r.b, a*r.c + c*r.d, b*r.c + d*r.d, origin.x, origin.y};
    }
    bool finite() const { return Vec{a,b}.finite() && Vec{c,d}.finite() && Vec{x,y}.finite(); }
    static Affine translate(Vec p) { return {1,0,0,1,p.x,p.y}; }
};

struct Transform {
    Vec position{}, pivot{}, scale{1,1};
    double radians = 0, shear = 0;
    Affine matrix(double weight = 1) const {
        const double w = std::clamp(weight, 0., 1.);
        const double cs = std::cos(w*radians), sn = std::sin(w*radians);
        const double sx = 1 + w*(scale.x-1), sy = 1 + w*(scale.y-1);
        return Affine::translate(position*w + pivot) * Affine{cs,sn,-sn,cs} *
               Affine{sx,0,sy*w*shear,sy} * Affine::translate(pivot*(-1));
    }
};

inline Vec fromImage(Vec uv, double aspect) {
    if (!(aspect > 0) || !std::isfinite(aspect) || !uv.finite())
        throw std::invalid_argument("Invalid image coordinates");
    return {(2*uv.x - 1)*aspect, 1 - 2*uv.y};
}

struct Segment {
    enum class Type { Line, Quadratic, Cubic };
    Type type;
    Vec end, c1{}, c2{};
    Vec at(Vec start, double t) const {
        const double s = 1 - t;
        if (type == Type::Line)
            return start*s + end*t;
        if (type == Type::Quadratic)
            return start*(s*s) + c1*(2*s*t) + end*(t*t);
        return start*(s*s*s) + c1*(3*s*s*t) + c2*(3*s*t*t) + end*(t*t*t);
    }
};

struct Path {
    Vec start{};
    std::vector<Segment> segments;
    bool closed = false;
};

struct Geometry {
    enum class Fill { NonZero, EvenOdd };
    std::vector<Path> paths;
    Fill fill = Fill::NonZero;
    // Optional process-local token for immutable outlines reused across layouts.
    // Producers must clear it when editing a copy.
    std::uint64_t outlineRevision = 0;
};

// Four cubic arcs for the prototype. Endpoints share exact cardinal coordinates.
inline Geometry circle(double radius) {
    if (!(radius > 0) || !std::isfinite(radius))
        throw std::invalid_argument("Invalid circle radius");
    const double r = radius, k = r * .5522847498307936;
    using T = Segment::Type;
    Path p{{r,0}, {
        {T::Cubic, {0,r}, {r,k}, {k,r}},
        {T::Cubic, {-r,0}, {-k,r}, {-r,k}},
        {T::Cubic, {0,-r}, {-r,-k}, {-k,-r}},
        {T::Cubic, {r,0}, {k,-r}, {r,-k}}
    }, true};
    return {{p}};
}

} // namespace scv
