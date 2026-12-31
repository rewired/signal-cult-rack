#include <sc/ui.hpp>
#include <sc/passive_display.hpp>

#include <sc/trajectory.hpp>

#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>

#ifdef SC_KIT_PURE_RUN
extern "C" {
NVGcolor nvgRGBA(unsigned char r, unsigned char g, unsigned char b, unsigned char a) {
    return NVGcolor{{{r / 255.f, g / 255.f, b / 255.f, a / 255.f}}};
}
NVGcolor nvgRGB(unsigned char r, unsigned char g, unsigned char b) { return nvgRGBA(r, g, b, 255); }
}
#endif

namespace {

bool approx(float a, float b, float eps = 1e-4f) {
    return std::fabs(a - b) <= eps;
}

void testAttributes() {
    using namespace sc;
    AttributeMapping mapping{"index", MappingMode::Add, true};
    const auto a = resolveAttribute(mapping, {{"random", "Random"}, {"index", "Index"}});
    assert(a.column == 1);
    for (int i = 0; i < 5; ++i)
        assert(approx(a.evaluate(.5f, 0.f, i * .25f, .5f), .25f + i * .125f));
    assert(approx(a.evaluate(.5f, .1f, 1.f, -.5f), .35f));
    assert(approx(a.evaluate(.9f, .4f, 0.f, 1.f), .8f));
    assert(approx(a.evaluate(.5f, .1f, NAN, 1.f), .6f));
    assert(approx(resolveAttribute(mapping, {}).evaluate(.5f, .1f, 1.f, 1.f), .6f));
    assert(mapping.source == "index");
    mapping.mode = MappingMode::Modulate;
    const auto m = resolveAttribute(mapping, {{"index", "Reordered"}});
    assert(m.column == 0);
    assert(approx(m.evaluate(.5f, .2f, 0.f, 1.f), .5f));
    assert(approx(m.evaluate(.5f, .2f, 1.f, 1.f), .9f));
    assert(approx(m.evaluate(.5f, .2f, 1.f, 0.f), .7f));
    assert(approx(m.evaluate(.5f, 0.f, 1.f, 1.f), .5f));
    mapping.bipolar = false;
    const auto uni = resolveAttribute(mapping, {{"index", "Index"}});
    assert(approx(uni.evaluate(.5f, .2f, 0.f, 1.f), .7f));
    assert(approx(uni.evaluate(.5f, .4f, 2.f, 2.f), 1.f));
    assert(approx(uni.evaluate(.5f, -.4f, 1.f, 1.f), 0.f));
#ifdef SC_TEST_JSON
    auto* data = attributeToJson(mapping);
    assert(attributeFromJson(data) == mapping);
    json_object_set_new(data, "version", json_integer(2));
    assert(attributeFromJson(data) == AttributeMapping{});
    json_decref(data);
    assert(attributeFromJson(nullptr) == AttributeMapping{});
#endif
}

void testPalette() {
    assert(sc::kAccentColors.size() == 6);
    assert(sc::findAccentIndexById("red") == 0);
    assert(sc::findAccentIndexById("yellow") == 1);
    assert(sc::findAccentIndexById("green") == 2);
    assert(sc::findAccentIndexById("blue") == 3);
    assert(sc::findAccentIndexById("turquoise") == 4);
    assert(sc::findAccentIndexById("purple") == 5);
    assert(sc::findAccentIndexById("unknown") == -1);
    assert(sc::findAccentById("signal-cult-red") == &sc::kSignalCultRed);
    assert(std::strcmp(sc::productAccent(sc::ProductId::Audio).id, "turquoise") == 0);
    assert(std::strcmp(sc::productAccent(sc::ProductId::Video).id, "signal-cult-red") == 0);
    assert(std::strcmp(sc::productAccent(sc::ProductId::Link).id, "blue") == 0);
    assert(std::strcmp(sc::productAccent(sc::ProductId::Patchport).id, "turquoise") == 0);

    const auto darkPal = sc::surfacePalette(true);
    const auto lightPal = sc::surfacePalette(false);
    // Output surface contrast inversion check
    assert(darkPal.outputSurface.r > 0.9f);
    assert(lightPal.outputSurface.r < 0.2f);
    assert(darkPal.outputInk.r < 0.2f);
    assert(lightPal.outputInk.r > 0.9f);
}

void testSchmittGate() {
    sc::SchmittGate gate;
    assert(!gate.isHigh());
    assert(!gate.process(0.0f)); // UNINITIALIZED -> LOW
    assert(!gate.isHigh());
    assert(!gate.process(0.5f));
    assert(!gate.isHigh());
    assert(gate.process(1.0f));
    assert(gate.isHigh());
    assert(!gate.process(1.0f));
    assert(!gate.process(0.2f));
    assert(gate.isHigh());
    assert(!gate.process(0.1f));
    assert(!gate.isHigh());
    assert(gate.process(1.05f));
    assert(gate.isHigh());

    // Disconnecting a cable while HIGH must reset the gate to LOW.
    rack::engine::Input input;
    input.channels = 1;
    input.voltages[0] = 5.0f;
    gate.reset();
    assert(!gate.process(0.0f)); // UNINITIALIZED -> LOW
    assert(gate.process(input));
    assert(gate.isHigh());
    input.channels = 0;
    assert(!gate.process(input));
    assert(!gate.isHigh());
    input.channels = 1;
    assert(gate.process(input));
    assert(gate.isHigh());
}

void testCvModulation() {
    // Bipolar -5..+5 V, base 50%, influence +20%, voltage +5 V => 70%
    const auto r1 = sc::ui::evaluateCvModulation(0.5f, 0.2f, 5.f, -5.f, 5.f, false);
    assert(approx(r1.spanLow, 0.3f));
    assert(approx(r1.spanHigh, 0.7f));
    assert(approx(r1.liveNorm, 0.7f));

    // Negative influence reverses sweep
    const auto r2 = sc::ui::evaluateCvModulation(0.5f, -0.2f, 5.f, -5.f, 5.f, false);
    assert(approx(r2.spanLow, 0.3f));
    assert(approx(r2.spanHigh, 0.7f));
    assert(approx(r2.liveNorm, 0.3f));

    // Unipolar 0..10 V, base 40%, influence +50%, voltage 5 V => 65%
    const auto r3 = sc::ui::evaluateCvModulation(0.4f, 0.5f, 5.f, 0.f, 10.f, false);
    assert(approx(r3.spanLow, 0.4f));
    assert(approx(r3.spanHigh, 0.9f));
    assert(approx(r3.liveNorm, 0.65f));

    // Direct CV mode ignores base & influence
    const auto r4 = sc::ui::evaluateCvModulation(0.1f, -0.8f, 0.f, -5.f, 5.f, true);
    assert(approx(r4.spanLow, 0.f));
    assert(approx(r4.spanHigh, 1.f));
    assert(approx(r4.liveNorm, 0.5f));

    // Angle sweep: 0 -> 135 deg (0.375 * 2pi), 1 -> 405 deg (1.125 * 2pi)
    const sc::ui::CvKnobGeometry standard;
    for (float v : {0.f, .5f, 1.f})
        assert(approx(standard.angle(v), sc::ui::cvKnobAngle(v)));
    sc::ui::CvKnobGeometry custom;
    custom.startAngle = -4.08f;
    custom.sweep = 5.02f;
    assert(approx(custom.angle(-.1f), -4.08f));
    assert(approx(custom.angle(.5f), -1.57f));
    assert(approx(custom.angle(1.1f), .94f));
    assert(approx(sc::ui::cvKnobAngle(0.f), sc::kFullRotation * 0.375f));
    assert(approx(sc::ui::cvKnobAngle(1.f), sc::kFullRotation * 1.125f));
}

void testScrewAnglesBounds() {
    for (int i = 0; i < 16; ++i) {
        const auto angles = sc::randomScrewAngles();
        for (float a : angles) {
            assert(a >= 0.f && a <= sc::kFullRotation);
        }
    }
}

void testLayoutGrid() {
    assert(approx(sc::ui::rowY(0), 66.f));
    assert(approx(sc::ui::rowY(1), 104.f));
    assert(approx(sc::ui::rowY(2), 142.f));
    sc::ui::PlateStrips strips;
    assert(strips.emission(1.f) == 0.f && strips.emission(2.f) == 0.f);
    assert(strips.emission(0.f) == .32f && strips.emission(.5f) == .08f);
    strips.vertical(15.f, 54.f, 343.f, sc::rgbHex(0x6491ff));
    assert(strips.count == 1 && strips.bars[0].size.y == 289.f);
    strips.horizontal(60.f, 124.5f, 291.f, sc::rgbHex(0xe5334b));
    assert(strips.count == 2 && strips.bars[0].pos.y == 123.f && strips.bars[1].pos.y == 289.5f);
    assert(strips.color.r > strips.color.b);

    assert(sc::ui::isSignalCultPlatePlugin("SignalCultAudio"));
    assert(sc::ui::isSignalCultPlatePlugin("SignalCultVideo"));
    assert(sc::ui::isSignalCultPlatePlugin("SignalCultLink"));
    assert(!sc::ui::isSignalCultPlatePlugin("Fundamental"));
    assert(std::string(sc::ui::plateBadge("SignalCult", "Plate4P")) == "4P");
    assert(std::string(sc::ui::plateBadge("SignalCult", "Plate8P")) == "8P");
    assert(std::string(sc::ui::plateBadge("SignalCult", "Plate2P")) == "2P");
    assert(!sc::ui::plateBadge("SignalCultRack", "Plate4P"));
    assert(!sc::ui::plateBadge("SignalCult", "Plate"));
    assert(!sc::ui::plateBadge("SignalCult", "Monitor"));
    assert(!sc::ui::plateBadge("Fundamental", "Plate4P"));
}

#ifndef SC_KIT_PURE_RUN
// Compile-time instantiation check for all sc::ui widget types (checked by -c build)
[[maybe_unused]] void compileCheckAllWidgets(rack::app::ModuleWidget* panel, sc::ModuleBase* mod,
                                             rack::plugin::Plugin* plug) {
    sc::ui::addPanelScrews(*panel, mod);
    sc::ui::addPanelBrand(*panel, plug, "Test", 12.f);
    sc::ui::addCvKnobPair(*panel, rack::math::Vec(30.f, 66.f), mod, 0, 1,
                          [] { return sc::ui::CvKnobVisualState{}; },
                          []() -> const sc::AccentSpec& { return sc::kAccentColors[4]; });
    sc::ui::CvVoiceDisplay::configure(*mod, 5);
    rack::ui::Menu menu;
    sc::ui::CvVoiceDisplay::appendMenu(&menu, mod, 5);
    auto* layerSwitch = new sc::ui::AttributeSwitch;
    auto binding = sc::ui::bindAttribute(layerSwitch->layer, mod,
        [](sc::ModuleBase*) { return sc::AttributeMapping{}; },
        [](sc::ModuleBase*, const sc::AttributeMapping&) {},
        [](sc::ModuleBase*) { return std::vector<sc::AttributeDescriptor>{{"index", "Index"}}; });
    sc::ui::addAttributeKnobPair(*panel, {30.f, 96.f}, mod, 2, 3, 4, binding,
        [] { return sc::ui::CvKnobVisualState{}; },
        []() -> const sc::AccentSpec& { return sc::kSignalCultRed; }, [] { return 0.f; });
    panel->addChild(new sc::ui::AttributeCaption(binding, [] { return "0%"; }, [] { return 0.f; }));
    auto* dyn = new sc::ui::DynamicCvKnob;
    auto* btn = new sc::ui::PanelButton;
    auto* pill = new sc::ui::PillToggle;
    auto* card = new sc::ui::SectionCard(rack::math::Vec(0, 0), rack::math::Vec(60, 100));
    auto* cap = new sc::ui::Caption(rack::math::Vec(0, 0), rack::math::Vec(60, 12), "IN");
    auto* out = new sc::ui::OutputPort;
    auto* plate = new sc::PlateModule;
    auto* plateWidget = new sc::ui::PlateWidget(plate, sc::ui::PlateConfig{plug});
    (void)dyn;
    (void)btn;
    (void)pill;
    (void)card;
    (void)cap;
    (void)out;
    (void)plateWidget;
}
#endif

} // namespace

int main() {
    testAttributes();
    testPalette();
    testSchmittGate();
    testCvModulation();
    testScrewAnglesBounds();
    testLayoutGrid();
    std::puts("signal-cult-kit C++ tests PASSED");
    return 0;
}
