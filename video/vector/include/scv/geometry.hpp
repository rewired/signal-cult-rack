#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <vector>

namespace scv {

struct Vec {
    double x = 0, y = 0;
    Vec operator+(Vec p) const { return {x + p.x, y + p.y}; }
    Vec operator-(Vec p) const { return {x - p.x, y - p.y}; }
    Vec operator*(double s) const { return {x * s, y * s}; }
    Vec operator/(double s) const { return {x / s, y / s}; }
    double dot(Vec p) const { return x * p.x + y * p.y; }
    double cross(Vec p) const { return x * p.y - y * p.x; }
    double length() const { return std::hypot(x, y); }
    bool finite() const { return std::isfinite(x) && std::isfinite(y); }
};

struct Color {
    float r = 1.f, g = 1.f, b = 1.f, a = 1.f;
    bool finite() const {
        return std::isfinite(r) && std::isfinite(g) && std::isfinite(b) && std::isfinite(a);
    }
    bool operator==(const Color& o) const {
        return r == o.r && g == o.g && b == o.b && a == o.a;
    }
    bool operator!=(const Color& o) const { return !(*this == o); }
};

inline Color mixColor(Color a, Color b, float t) {
    const float s = 1.f - t;
    return {a.r*s+b.r*t, a.g*s+b.g*t, a.b*s+b.b*t, a.a*s+b.a*t};
}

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

struct Gradient {
    enum class Type { Linear, Radial };
    enum class Spread { Pad, Reflect, Repeat };
    struct Stop { float offset; Color color; };
    Type type = Type::Linear;
    Spread spread = Spread::Pad;
    Affine localToGradient;
    std::vector<Stop> stops;

    bool finite() const {
        if (!localToGradient.finite() || stops.empty() || stops.size() > 4096) return false;
        float previous = 0;
        for (const auto& stop : stops) {
            if (!stop.color.finite() || !std::isfinite(stop.offset) || stop.offset < previous || stop.offset > 1)
                return false;
            previous = stop.offset;
        }
        return true;
    }
    Color sample(float t, bool before = false) const {
        // Duplicate offsets describe hard edges. The right-hand stop wins at the edge.
        auto next = before
            ? std::lower_bound(stops.begin(), stops.end(), t, [](const Stop& s, float v) { return s.offset < v; })
            : std::upper_bound(stops.begin(), stops.end(), t, [](float v, const Stop& s) { return v < s.offset; });
        if (next == stops.begin()) return next->color;
        if (next == stops.end()) return stops.back().color;
        const auto& prev = *std::prev(next);
        return mixColor(prev.color, next->color, (t-prev.offset)/(next->offset-prev.offset));
    }
    Color representative() const {
        Color c = stops.front().color;
        for (const auto& stop : stops) c.a = std::max(c.a, stop.color.a);
        return c;
    }
};

using GradientPtr = std::shared_ptr<const Gradient>;

inline GradientPtr blendGradient(const GradientPtr& a, const GradientPtr& b, Color ac, Color bc,
                                 bool aPainted, bool bPainted, float w) {
    if (!a && !b) return {};
    if (a && a == b) return a;
    Gradient g = a ? *a : *b;
    if (a && b) {
        if (w >= .5f) { g.type = b->type; g.spread = b->spread; }
        const auto& x = a->localToGradient;
        const auto& y = b->localToGradient;
        auto lerp = [w](double p, double q) { return p*(1.-w)+q*w; };
        g.localToGradient = {lerp(x.a,y.a), lerp(x.b,y.b), lerp(x.c,y.c), lerp(x.d,y.d), lerp(x.x,y.x), lerp(x.y,y.y)};
    }
    // Interpolate corresponding stops when possible, otherwise preserve the
    // union of stop positions (including both sides of any hard edge).
    if (a && b && a->stops.size() == b->stops.size()) {
        for (size_t i = 0; i < g.stops.size(); ++i) {
            g.stops[i] = {a->stops[i].offset*(1.f-w)+b->stops[i].offset*w,
                mixColor(a->stops[i].color, b->stops[i].color, w)};
        }
    } else if (a && b) {
        std::vector<float> positions;
        for (const auto& stop : a->stops) positions.push_back(stop.offset);
        for (const auto& stop : b->stops) positions.push_back(stop.offset);
        std::sort(positions.begin(), positions.end());
        positions.erase(std::unique(positions.begin(), positions.end()), positions.end());
        g.stops.clear();
        for (float position : positions) {
            const auto left = mixColor(a->sample(position, true), b->sample(position, true), w);
            const auto right = mixColor(a->sample(position), b->sample(position), w);
            if (left != right) g.stops.push_back({position, left});
            g.stops.push_back({position, right});
        }
        if (g.stops.size() > 4096) {
            decltype(g.stops) thinned;
            thinned.reserve(4096);
            const size_t n = g.stops.size();
            for (size_t i = 0; i < 4096; ++i)
                thinned.push_back(g.stops[(i * (n - 1)) / 4095]);
            g.stops = std::move(thinned);
        }
    } else {
        for (auto& stop : g.stops) {
            Color transparent = stop.color;
            transparent.a = 0.f;
            stop.color = mixColor(a ? stop.color : aPainted ? ac : transparent,
                                  b ? stop.color : bPainted ? bc : transparent, w);
        }
    }
    return std::make_shared<const Gradient>(std::move(g));
}

enum class LineCap : std::uint8_t { Butt = 0, Round = 1, Square = 2 };
enum class LineJoin : std::uint8_t { Miter = 0, Round = 1, Bevel = 2 };

struct Style {
    Color fill{1.f, 1.f, 1.f, 1.f};
    bool hasFill = true;
    Color stroke{1.f, 1.f, 1.f, 1.f};
    float strokeWidth = 0.f;
    LineCap cap = LineCap::Round;
    LineJoin join = LineJoin::Round;
    float miterLimit = 4.f;
    float opacity = 1.f;
    GradientPtr fillGradient, strokeGradient;

    bool finite() const {
        return fill.finite() && stroke.finite() && std::isfinite(strokeWidth) && strokeWidth >= 0.f &&
               std::isfinite(miterLimit) && miterLimit >= 1.f && std::isfinite(opacity) &&
               (!fillGradient || fillGradient->finite()) && (!strokeGradient || strokeGradient->finite());
    }
    bool isDefault() const {
        return hasFill && !fillGradient && fill == Color{1.f, 1.f, 1.f, 1.f} && strokeWidth <= 0.f && opacity == 1.f;
    }
};

inline Color hslToRgb(float h, float s, float l, float a = 1.f) {
    h = h - std::floor(h);
    s = std::clamp(s, 0.f, 1.f);
    l = std::clamp(l, 0.f, 1.f);
    a = std::clamp(a, 0.f, 1.f);
    const float c = (1.f - std::abs(2.f * l - 1.f)) * s;
    const float hp = h * 6.f;
    const float x = c * (1.f - std::abs(std::fmod(hp, 2.f) - 1.f));
    float r = 0.f, g = 0.f, b = 0.f;
    if (hp < 1.f) { r = c; g = x; }
    else if (hp < 2.f) { r = x; g = c; }
    else if (hp < 3.f) { g = c; b = x; }
    else if (hp < 4.f) { g = x; b = c; }
    else if (hp < 5.f) { r = x; b = c; }
    else { r = c; b = x; }
    const float m = l - .5f * c;
    return {r + m, g + m, b + m, a};
}

inline Style blendStyle(const Style& a, const Style& b, float weight) {
    const float w = std::clamp(weight, 0.f, 1.f);
    if (w <= 0.f) return a;
    if (w >= 1.f) return b;
    const float inv = 1.f - w;
    auto lerpF = [&](float x, float y) { return x * inv + y * w; };
    Style out;
    if (a.hasFill && b.hasFill) {
        out.hasFill = true;
        out.fill = {lerpF(a.fill.r, b.fill.r), lerpF(a.fill.g, b.fill.g),
                    lerpF(a.fill.b, b.fill.b), lerpF(a.fill.a, b.fill.a)};
    } else if (a.hasFill != b.hasFill) {
        const Color& visible = a.hasFill ? a.fill : b.fill;
        const float alpha = lerpF(a.hasFill ? a.fill.a : 0.f, b.hasFill ? b.fill.a : 0.f);
        out.hasFill = alpha > 1e-5f;
        out.fill = {visible.r, visible.g, visible.b, alpha};
    } else {
        out.hasFill = false;
        out.fill = a.fill;
    }
    if (a.strokeWidth > 0.f && b.strokeWidth > 0.f) {
        out.stroke = {lerpF(a.stroke.r, b.stroke.r), lerpF(a.stroke.g, b.stroke.g),
                      lerpF(a.stroke.b, b.stroke.b), lerpF(a.stroke.a, b.stroke.a)};
    } else if (b.strokeWidth > 0.f) {
        out.stroke = {b.stroke.r, b.stroke.g, b.stroke.b, lerpF(0.f, b.stroke.a)};
    } else if (a.strokeWidth > 0.f) {
        out.stroke = {a.stroke.r, a.stroke.g, a.stroke.b, lerpF(a.stroke.a, 0.f)};
    } else {
        out.stroke = b.stroke;
    }
    out.strokeWidth = std::max(0.f, lerpF(a.strokeWidth, b.strokeWidth));
    Color af = a.fill, bf = b.fill, as = a.stroke, bs = b.stroke;
    if (!a.hasFill) af.a = 0.f;
    if (!b.hasFill) bf.a = 0.f;
    if (a.strokeWidth <= 0.f) as.a = 0.f;
    if (b.strokeWidth <= 0.f) bs.a = 0.f;
    out.fillGradient = blendGradient(a.hasFill ? a.fillGradient : nullptr, b.hasFill ? b.fillGradient : nullptr, af, bf, a.hasFill, b.hasFill, w);
    out.strokeGradient = blendGradient(a.strokeWidth > 0.f ? a.strokeGradient : nullptr, b.strokeWidth > 0.f ? b.strokeGradient : nullptr, as, bs,
                                       a.strokeWidth > 0.f, b.strokeWidth > 0.f, w);
    if (out.fillGradient) { out.fill = out.fillGradient->representative(); out.hasFill = out.fill.a > 1e-5f; }
    if (out.strokeGradient) out.stroke = out.strokeGradient->representative();
    out.opacity = std::clamp(lerpF(a.opacity, b.opacity), 0.f, 1.f);
    out.miterLimit = std::max(1.f, lerpF(a.miterLimit, b.miterLimit));
    out.cap = w >= .5f ? b.cap : a.cap;
    out.join = w >= .5f ? b.join : a.join;
    return out;
}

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
    bool fillOpen = false; // SVG fill implicitly closes a contour; its stroke remains open.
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

inline Geometry rectangle(double halfW, double halfH, double cornerRadius = 0.) {
    if (!(halfW > 0) || !(halfH > 0) || !std::isfinite(halfW) || !std::isfinite(halfH) ||
        !(cornerRadius >= 0) || !std::isfinite(cornerRadius))
        throw std::invalid_argument("Invalid rectangle");
    using T = Segment::Type;
    const double cr = std::min(cornerRadius, std::min(halfW, halfH));
    if (cr <= 1e-6) {
        Path p{{-halfW, halfH}, {
            {T::Line, {-halfW, -halfH}},
            {T::Line, {halfW, -halfH}},
            {T::Line, {halfW, halfH}},
            {T::Line, {-halfW, halfH}}
        }, true};
        return {{p}};
    }
    const double k = cr * .5522847498307936;
    const double ix = halfW - cr, iy = halfH - cr;
    Path p{{ix, halfH}, {
        {T::Line, {-ix, halfH}},
        {T::Cubic, {-halfW, iy}, {-ix - k, halfH}, {-halfW, iy + k}},
        {T::Line, {-halfW, -iy}},
        {T::Cubic, {-ix, -halfH}, {-halfW, -iy - k}, {-ix - k, -halfH}},
        {T::Line, {ix, -halfH}},
        {T::Cubic, {halfW, -iy}, {ix + k, -halfH}, {halfW, -iy - k}},
        {T::Line, {halfW, iy}},
        {T::Cubic, {ix, halfH}, {halfW, iy + k}, {ix + k, halfH}}
    }, true};
    return {{p}};
}

inline Geometry regularPolygon(double radius, int sides) {
    if (!(radius > 0) || !std::isfinite(radius) || sides < 3 || sides > 128)
        throw std::invalid_argument("Invalid polygon");
    using T = Segment::Type;
    const double pi2 = 6.28318530717958647692;
    auto pt = [&](int i) -> Vec {
        const double a = pi2 * double(i) / double(sides);
        return {radius * std::sin(a), radius * std::cos(a)};
    };
    Path p{pt(0), {}, true};
    p.segments.reserve(size_t(sides));
    for (int i = 1; i <= sides; ++i)
        p.segments.push_back({T::Line, pt(i % sides)});
    return {{p}};
}

inline Geometry star(double outerRadius, double innerRatio, int points) {
    if (!(outerRadius > 0) || !std::isfinite(outerRadius) ||
        !(innerRatio > 0) || !(innerRatio < 1.5) || !std::isfinite(innerRatio) ||
        points < 3 || points > 128)
        throw std::invalid_argument("Invalid star");
    using T = Segment::Type;
    const double pi2 = 6.28318530717958647692;
    const int verts = points * 2;
    const double inner = outerRadius * innerRatio;
    auto pt = [&](int i) -> Vec {
        const double a = pi2 * double(i) / double(verts);
        const double r = (i & 1) ? inner : outerRadius;
        return {r * std::sin(a), r * std::cos(a)};
    };
    Path p{pt(0), {}, true};
    p.segments.reserve(size_t(verts));
    for (int i = 1; i <= verts; ++i)
        p.segments.push_back({T::Line, pt(i % verts)});
    return {{p}};
}

inline Geometry ring(double outerRadius, double innerRatio) {
    if (!(outerRadius > 0) || !std::isfinite(outerRadius) ||
        !(innerRatio > 0) || !(innerRatio < 1) || !std::isfinite(innerRatio))
        throw std::invalid_argument("Invalid ring");
    Geometry g = circle(outerRadius);
    const double r = outerRadius * innerRatio, k = r * .5522847498307936;
    using T = Segment::Type;
    // Clockwise inner hole for both NonZero and EvenOdd fill rules.
    Path hole{{r, 0}, {
        {T::Cubic, {0, -r}, {r, -k}, {k, -r}},
        {T::Cubic, {-r, 0}, {-k, -r}, {-r, -k}},
        {T::Cubic, {0, r}, {-r, k}, {-k, r}},
        {T::Cubic, {r, 0}, {k, r}, {r, k}}
    }, true};
    g.paths.push_back(std::move(hole));
    g.fill = Geometry::Fill::EvenOdd;
    return g;
}

inline Geometry line(double halfLength) {
    if (!(halfLength > 0) || !std::isfinite(halfLength))
        throw std::invalid_argument("Invalid line");
    Path p{{-halfLength, 0.}, {{Segment::Type::Line, {halfLength, 0.}}}, false};
    return {{p}};
}

inline Geometry arc(double radius, double sweepRadians) {
    if (!(radius > 0) || !std::isfinite(radius) || !std::isfinite(sweepRadians))
        throw std::invalid_argument("Invalid arc");
    const double pi2 = 6.28318530717958647692;
    const double sweep = std::clamp(sweepRadians, 1e-3, pi2);
    const int segs = std::max(1, int(std::ceil(sweep / (pi2 * .25))));
    const double step = sweep / double(segs);
    const double alpha = (4. / 3.) * std::tan(step * .25);
    const double startAngle = -sweep * .5;
    auto onCircle = [&](double a) -> Vec { return {radius * std::sin(a), radius * std::cos(a)}; };
    auto tangent = [&](double a) -> Vec { return {radius * std::cos(a), -radius * std::sin(a)}; };
    Path p{onCircle(startAngle), {}, false};
    p.segments.reserve(size_t(segs));
    for (int i = 0; i < segs; ++i) {
        const double a0 = startAngle + step * i;
        const double a1 = a0 + step;
        const Vec p0 = onCircle(a0), p1 = onCircle(a1);
        const Vec t0 = tangent(a0), t1 = tangent(a1);
        p.segments.push_back({Segment::Type::Cubic, p1, p0 + t0 * alpha, p1 - t1 * alpha});
    }
    return {{p}};
}

inline Geometry cross(double radius, double armRatio) {
    if (!(radius > 0) || !std::isfinite(radius) ||
        !(armRatio > 0) || !(armRatio < 1) || !std::isfinite(armRatio))
        throw std::invalid_argument("Invalid cross");
    using T = Segment::Type;
    const double r = radius, a = radius * armRatio;
    Path p{{-a, r}, {
        {T::Line, {-a, a}}, {T::Line, {-r, a}}, {T::Line, {-r, -a}},
        {T::Line, {-a, -a}}, {T::Line, {-a, -r}}, {T::Line, {a, -r}},
        {T::Line, {a, -a}}, {T::Line, {r, -a}}, {T::Line, {r, a}},
        {T::Line, {a, a}}, {T::Line, {a, r}}, {T::Line, {-a, r}}
    }, true};
    return {{p}};
}

} // namespace scv
