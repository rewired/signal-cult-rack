#include "../vector/include/scv/mesh.hpp"
#include <cassert>
#include <cmath>
#include <iostream>

using namespace scv;

static double signedArea2(const Mesh& m) {
    double sum = 0.;
    for (size_t i = 0; i + 2 < m.size(); i += 3) {
        const Vec& a = m[i], &b = m[i + 1], &c = m[i + 2];
        sum += std::abs((b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y));
    }
    return sum * .5;
}

int main() {
    // 1. Filled ring has hole: area ~ pi * (R^2 - r^2)
    {
        const auto rg = ring(1.0, 0.5);
        const auto m = triangulate(rg, 0.002);
        assert(!m.empty() && m.size() % 3 == 0);
        const double area = signedArea2(m);
        const double expected = 3.14159265358979323846 * (1.0 - 0.25);
        assert(std::abs(area - expected) < 0.05);
    }

    // 2. Open line fill is empty, stroke has exact area = length * width (Butt cap)
    {
        const auto ln = scv::line(0.5);
        assert(triangulate(ln, 0.002).empty());
        const auto butt = triangulateStroke(ln, 0.2, LineCap::Butt, LineJoin::Miter, 4., 0.002);
        assert(butt.size() == 6); // 1 quad = 2 tris = 6 verts
        assert(std::abs(signedArea2(butt) - 0.2) < 1e-6);

        // Square cap extends both ends by half-width (0.1 each -> length 1.2 * 0.2 = 0.24)
        const auto sq = triangulateStroke(ln, 0.2, LineCap::Square, LineJoin::Miter, 4., 0.002);
        assert(sq.size() == 18); // 3 quads
        assert(std::abs(signedArea2(sq) - 0.24) < 1e-6);

        // Round cap adds two semicircles = 1 full circle of radius 0.1 (area pi * 0.01)
        const auto rd = triangulateStroke(ln, 0.2, LineCap::Round, LineJoin::Round, 4., 0.001);
        assert(rd.size() > 18 && rd.size() % 3 == 0);
        const double expectedRound = 0.2 + 3.14159265358979323846 * 0.01;
        assert(std::abs(signedArea2(rd) - expectedRound) < 0.005);
    }

    // 3. Closed rectangle stroke with Miter, Bevel, and Round joins
    {
        const auto rect = rectangle(0.5, 0.5);
        const auto miter = triangulateStroke(rect, 0.2, LineCap::Butt, LineJoin::Miter, 4., 0.002);
        const auto bevel = triangulateStroke(rect, 0.2, LineCap::Butt, LineJoin::Bevel, 4., 0.002);
        const auto round = triangulateStroke(rect, 0.2, LineCap::Butt, LineJoin::Round, 4., 0.002);
        assert(!miter.empty() && !bevel.empty() && !round.empty());
        // Miter covers full outer corners -> larger area than Bevel
        assert(signedArea2(miter) > signedArea2(bevel));
        assert(signedArea2(round) > signedArea2(bevel));
        // Miter with tight limit (1.0) falls back to Bevel on 90-degree corners
        const auto miterFallback = triangulateStroke(rect, 0.2, LineCap::Butt, LineJoin::Miter, 1.0, 0.002);
        assert(std::abs(signedArea2(miterFallback) - signedArea2(bevel)) < 1e-6);
    }

    // 4. Open arc stroke and zero-width guard
    {
        const auto ar = arc(0.5, 3.14159265358979323846);
        assert(triangulate(ar, 0.002).empty());
        assert(triangulateStroke(ar, 0.0, LineCap::Round, LineJoin::Round, 4., 0.002).empty());
        const auto sm = triangulateStroke(ar, 0.04, LineCap::Round, LineJoin::Round, 4., 0.002);
        assert(!sm.empty() && sm.size() % 3 == 0);
        for (const auto& v : sm) assert(v.finite());
    }

    // 5. Rounded rectangle, star, polygon, cross fills
    {
        for (const auto& g : {rectangle(0.4, 0.3, 0.1), regularPolygon(0.4, 7),
                              star(0.5, 0.4, 5), cross(0.4, 0.3)}) {
            const auto m = triangulate(g, 0.002);
            assert(!m.empty() && m.size() % 3 == 0 && signedArea2(m) > 0.01);
        }
    }

    // The convex fast path must defer self-intersections and multiple turns
    // to the winding-rule tessellator. An empty second contour forces the same
    // geometry through the general path for a reference comparison.
    {
        Geometry g;
        Path p;
        p.closed = true;
        p.start = {1.,0.};
        for (int i = 1; i <= 5; ++i) {
            const double angle = 4.*3.14159265358979323846*i/5.;
            p.segments.push_back({Segment::Type::Line,{std::cos(angle),std::sin(angle)}});
        }
        g.paths.push_back(p);
        for (auto rule : {Geometry::Fill::NonZero,Geometry::Fill::EvenOdd}) {
            g.fill = rule;
            Geometry reference = g;
            reference.paths.push_back({});
            assert(std::abs(signedArea2(triangulate(g,.001))-signedArea2(triangulate(reference,.001)))<1e-6);
        }
        const auto shape = circle(.8);
        Geometry reference = shape;
        reference.paths.push_back({});
        assert(std::abs(signedArea2(triangulate(shape,.001))-signedArea2(triangulate(reference,.001)))<1e-6);
    }

    std::cout << "Vector mesh & stroke tests passed" << std::endl;
    return 0;
}
