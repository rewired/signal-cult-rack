// Adapter contract test. The core itself never includes a Rack or kit header.
#include <scv/vector.hpp>
#include <sc/attributes.hpp>
#include <cassert>
#include <iostream>

int main() {
    const auto scene = scv::grid(scv::circle(.08), 8, 8, {.25,.25}, 101, 42);
    const std::vector<sc::AttributeDescriptor> schema{{"random","Random"}, {"index","Index"}};
    const auto shift = sc::resolveAttribute({"index"}, schema);
    const auto rotate = sc::resolveAttribute({"random", sc::MappingMode::Modulate}, schema);
    const auto* index = scene.find(schema.at(shift.column).id);
    const auto* random = scene.find(schema.at(rotate.column).id);
    const auto result = scene.transform([&](size_t i) {
        scv::Transform t;
        t.position.y = shift.evaluate(.5f, 0.f, index->at(i), .5f) - .5f;
        t.radians = rotate.evaluate(.5f, .1f, random->at(i), -.5f) - .5f;
        return t;
    }).world();
    assert(result.size() == 64);
    assert(result.front().y == .625 && result.back().y == -.625);
    for (size_t i = 0; i < result.size(); ++i) {
        const double angle = std::atan2(result[i].b, result[i].a);
        assert(std::abs(angle - (.15 - .1 * random->at(i))) < 1e-6);
    }
    std::cout << "Kit mapping passed for 64 instances" << std::endl;
}
