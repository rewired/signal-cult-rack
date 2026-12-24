#include <scv/vector.hpp>
#include <scv/svg_morph.hpp>
#include <cassert>
#include <chrono>
#include <iostream>

using namespace scv;

template <class Error, class Fn>
void rejects(Fn fn) {
    try { fn(); }
    catch (const Error&) { return; }
    assert(false);
}
bool near(double a, double b) { return std::abs(a-b) < 1e-8; }

int main() {
    const auto p = fromImage({0,0}, 16./9.);
    assert(near(p.x, -16./9.) && p.y == 1);
    assert(fromImage({1,1}, .5).y == -1);
    Transform turn;
    turn.pivot = {1,1};
    turn.radians = std::acos(-1.)/2;
    const auto rotated = turn.matrix()({2,1});
    assert(near(rotated.x, 1) && near(rotated.y, 2));
    const auto shape = circle(.1);
    const auto& path = shape.paths.front();
    assert(path.closed && path.segments.size() == 4);
    const Vec mid = path.segments[0].at(path.start, .5);
    assert(near(std::hypot(mid.x, mid.y), .1));
    Segment q{Segment::Type::Quadratic, {2,0}, {1,2}};
    assert(q.at({}, .5).y == 1);
    Segment line{Segment::Type::Line, {2,0}};
    assert(line.at({}, .5).x == 1);

    const auto base = grid(shape, 8, 8, {.25,.25}, 17, 91);
    assert(base.size() == 64 && base.topology().library.size() == 1);
    auto world = base.world();
    assert(world.front().x == -.875 && world.back().y == -.875);
    const auto* idx = base.find("index");
    assert(idx->at(0) == 0 && idx->at(63) == 1);
    const auto selected = base.with("selection", {Domain::Instance, idx->values});
    const auto moved = selected.transform([](size_t) { return Transform{{0,1}}; });
    assert(&moved.topology() == &base.topology() && moved.find("random") == base.find("random"));
    auto other = selected.transform([](size_t) { return Transform{{1,0}}; });
    assert(moved.revisions().transforms != base.revisions().transforms);
    assert(moved.revisions().transforms != other.revisions().transforms);
    assert(moved.revisions().topology == other.revisions().topology);
    auto left = base.with("energy", {Domain::Scene, {.5f}});
    auto right = base.with("energy", {Domain::Scene, {.8f}});
    assert(left.revisions().attributes != right.revisions().attributes);
    assert(left.with("energy", {Domain::Scene, {.1f}}).revisions().schema == left.revisions().schema);
    assert(moved.world()[0].y == world[0].y && moved.world()[63].y == .125);
    assert(near(moved.world()[32].y, world[32].y + idx->at(32)));
    assert(base.world()[63].y == -.875 && base.find("selection")->at(0) == 1);
    const auto next = grid(shape, 9, 8, {.25,.25}, 17, 91);
    assert(base.find("random")->at(8) == next.find("random")->at(9));
    assert(randomUnit(1,2) != randomUnit(1,3));
    assert(!base.find("unknown"));
    assert(grid(shape, 0, 8, {}, 0, 0).size() == 0);
    Geometry hole = shape;
    hole.fill = Geometry::Fill::EvenOdd;
    hole.paths.push_back(circle(.05).paths[0]);
    Scene family(Topology{{hole}, {{1,group},{2,0,0}}});
    const auto nested = family.transform([](size_t i) { return Transform{{double(i+1),0}}; });
    assert(nested.world().back().x == 3 && nested.topology().library[0].paths.size() == 2);
    auto copies = nested.with("weight", {Domain::Object, {.3f,.6f}}).replicate(3, 5,
        [](size_t i) { return Affine::translate({double(i), 0}); });
    assert(copies.size() == 6 && copies.topology().library.size() == 1);
    assert(copies.world()[5].x == 5 && copies.topology().rows[5].parent == 4);
    assert(copies.find("weight")->at(5) == .6f && nested.world()[1].x == 3);
    rejects<std::length_error>([&] { copies.replicate(maxRows, 0, [](size_t) { return Affine{}; }); });
    assert(grid(shape, 1, 1, {}, 0, 0).find("index")->at(0) == .5f);

    rejects<std::invalid_argument>([&] { base.with("selection", {Domain::Object, {1}}); });
    rejects<std::invalid_argument>([&] { base.with("index", {Domain::Scene, {1}}); });
    rejects<std::invalid_argument>([&] { base.with("missing", {Domain::Scene, {NAN}}); });
    rejects<std::invalid_argument>([] { Scene s(Topology{{}, {{1,group,0}}}); });
    rejects<std::invalid_argument>([] { Scene s(Topology{{}, {{1,group},{1,group}}}); });
    rejects<std::invalid_argument>([] { Scene s(Topology{{}, {{1,0}}}); });
    rejects<std::length_error>([&] { grid(shape, size_t(-1), 2, {}, 0, 0); });
    rejects<std::length_error>([] {
        Topology t;
        for (size_t i = 0; i <= maxDepth; ++i)
            t.rows.push_back({i,group,i ? i-1 : noParent});
        Scene s(std::move(t));
    });
    rejects<std::length_error>([] {
        Topology t;
        t.library.resize(1);
        t.library.front().paths.resize(1);
        t.library.front().paths.front().segments.resize(maxPoints/3+1, {Segment::Type::Cubic, {}});
        Scene s(std::move(t));
    });

    for (size_t rows : {1,10,100,1000}) {
        const auto start = std::chrono::steady_clock::now();
        auto scene = grid(shape, 100, rows, {.01,.01}, 1, 2);
        auto random = scene.find("random");
        auto result = scene.transform([&](size_t i) {
            Transform t;
            t.radians = random->at(i);
            return t;
        }).world();
        assert(result.size() == 100*rows && result.back().finite());
        const auto us = std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now() - start);
        std::cout << result.size() << " instances: " << us.count() << " us (CPU smoke test)" << std::endl;
    }

    // New primitives
    {
        const auto r0 = rectangle(.4, .2);
        assert(r0.paths.size() == 1 && r0.paths[0].closed && r0.paths[0].segments.size() == 4);
        const auto r1 = rectangle(.4, .2, .1);
        assert(r1.paths[0].closed && r1.paths[0].segments.size() == 8);
        const auto hex = regularPolygon(.3, 6);
        assert(hex.paths[0].closed && hex.paths[0].segments.size() == 6);
        assert(near(hex.paths[0].start.x, 0.) && near(hex.paths[0].start.y, .3));
        const auto st = star(.5, .4, 5);
        assert(st.paths[0].closed && st.paths[0].segments.size() == 10);
        const auto rg = ring(.5, .5);
        assert(rg.paths.size() == 2 && rg.fill == Geometry::Fill::EvenOdd);
        const auto ln = scv::line(.5);
        assert(ln.paths.size() == 1 && !ln.paths[0].closed && near(ln.paths[0].start.x, -.5));
        const auto ar = arc(.5, 3.14159265358979323846);
        assert(ar.paths.size() == 1 && !ar.paths[0].closed && ar.paths[0].segments.size() == 2);
        const auto cr = cross(.4, .3);
        assert(cr.paths.size() == 1 && cr.paths[0].closed && cr.paths[0].segments.size() == 12);
        rejects<std::invalid_argument>([] { regularPolygon(.5, 2); });
        rejects<std::invalid_argument>([] { star(.5, 0., 5); });
        rejects<std::invalid_argument>([] { ring(.5, 1.); });
        rejects<std::invalid_argument>([] { scv::line(0.); });
        rejects<std::invalid_argument>([] { cross(.5, 1.); });
    }

    // HSL + Style + selection-weighted style + replicate style preservation
    {
        const auto red = hslToRgb(0.f, 1.f, .5f);
        assert(near(red.r, 1.) && near(red.g, 0.) && near(red.b, 0.));
        const auto white = hslToRgb(.3f, 0.f, 1.f);
        assert(near(white.r, 1.) && near(white.g, 1.) && near(white.b, 1.));
        const auto s0 = grid(shape, 4, 1, {.2, 0}, 1, 0);
        const auto sSel = s0.with("selection", {Domain::Object, {0.f, .5f, 1.f, 1.f}});
        const auto styled = sSel.style([](size_t, const Style& cur) {
            Style next = cur;
            next.fill = {1.f, 0.f, 0.f, 1.f};
            next.strokeWidth = .04f;
            next.opacity = .5f;
            return next;
        });
        assert(&styled.topology() == &sSel.topology());
        assert(styled.revisions().appearance != sSel.revisions().appearance);
        assert(styled.revisions().transforms == sSel.revisions().transforms);
        assert(near(styled.styles()[0].fill.g, 1.) && near(styled.styles()[0].strokeWidth, 0.));
        assert(near(styled.styles()[1].fill.g, .5) && near(styled.styles()[1].strokeWidth, .02));
        assert(near(styled.styles()[2].fill.g, 0.) && near(styled.styles()[2].strokeWidth, .04));
        assert(near(styled.styles()[2].opacity, .5));
        // Replicate preserves per-row styles
        const auto rep = styled.replicate(2, 7, [](size_t i) { return Affine::translate({0, double(i)}); });
        assert(rep.size() == 8 && near(rep.styles()[2].strokeWidth, .04) && near(rep.styles()[6].strokeWidth, .04));
        rejects<std::invalid_argument>([&] {
            sSel.style([](size_t, const Style& cur) { Style b = cur; b.strokeWidth = -1.f; return b; });
        });
    }

    // Scene::merge
    {
        assert(Scene::merge({}).size() == 0);
        const auto a = Scene(Topology{{circle(.1)}, {{1, 0}}}).style([](size_t, const Style& s) {
            Style n = s; n.fill = {1.f, 0.f, 0.f, 1.f}; return n;
        }).with("custom", {Domain::Object, {.25f}});
        const auto b = Scene(Topology{{rectangle(.2, .2)}, {{1, group}, {2, 0, 0}}}).transform([](size_t i) {
            return Transform{{double(i + 1), 0}};
        }).style([](size_t, const Style& s) {
            Style n = s; n.fill = {0.f, 0.f, 1.f, 1.f}; return n;
        });
        const auto merged = Scene::merge({&a, nullptr, &b}, 42);
        assert(merged.size() == 3 && merged.topology().library.size() == 2);
        // Row 0 from a, rows 1..2 from b (with remapped parent & geometry)
        assert(merged.topology().rows[0].geometry == 0);
        assert(merged.topology().rows[1].geometry == group && merged.topology().rows[2].geometry == 1);
        assert(merged.topology().rows[2].parent == 1);
        assert(near(merged.world()[2].x, 3.));
        assert(near(merged.styles()[0].fill.r, 1.) && near(merged.styles()[2].fill.b, 1.));
        const auto* layer = merged.find("layer");
        assert(layer && near(layer->at(0), 0.) && near(layer->at(1), 1.) && near(layer->at(2), 1.));
        const auto* custom = merged.find("custom");
        assert(custom && near(custom->at(0), .25) && near(custom->at(1), 0.));
        // Part geometry remapping on merge
        auto parts = std::make_shared<std::vector<Part>>(std::vector<Part>{{0, Affine::translate({.5, 0}), 7, 0}});
        const auto c = Scene(Topology{{circle(.05)}, {{10, group, noParent, parts}}});
        const auto mc = Scene::merge({&a, &c});
        assert(mc.size() == 2 && mc.topology().rows[1].parts && mc.topology().rows[1].parts->at(0).geometry == 1);
    }

    // Morphing changes cubic controls and appearance, retaining object identity.
    {
        const auto a = Scene(Topology{{circle(.2)}, {{41, 0}}});
        const auto b = Scene(Topology{{circle(.6)}, {{41, 0}}}).style([](size_t, const Style& s) {
            Style next = s; next.fill = {1.f, 0.f, 0.f, 1.f}; return next;
        });
        assert(compatibleSvgMorph(a, b));
        const auto mid = interpolateSvgMorph(a, b, .5);
        assert(mid.topology().rows.front().id == 41);
        assert(near(mid.topology().library[0].paths[0].start.x, .4));
        assert(near(mid.topology().library[0].paths[0].segments[0].end.y, .4));
        assert(near(mid.topology().library[0].paths[0].segments[0].c1.y, .4*.5522847498307936));
        assert(near(mid.styles()[0].fill.g, .5));
        assert(interpolateSvgMorph(a, b, 0).revisions().topology == a.revisions().topology);
        assert(interpolateSvgMorph(a, b, 1).revisions().topology == b.revisions().topology);
        assert(interpolateSvgMorph(a, b, .5).topology().library[0].paths[0].start.x ==
            interpolateSvgMorph(b, a, .5).topology().library[0].paths[0].start.x);
        const auto incompatible = Scene(Topology{{rectangle(.2, .2)}, {{41, 0}}});
        assert(!compatibleSvgMorph(a, incompatible));
        rejects<std::invalid_argument>([&] { interpolateSvgMorph(a, incompatible, .5); });
    }

    std::cout << "Vector core passed" << std::endl;
}
