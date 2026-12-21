#include <scv/vector.hpp>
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
    std::cout << "Vector core passed" << std::endl;
}
