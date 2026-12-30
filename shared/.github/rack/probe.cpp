// Transient test fixture in Rack's own process. No patch files or audio device required.
#include <sc/ui.hpp>
#include <fstream>
#include <filesystem>
#include <cstdlib>
using namespace rack;
namespace fs = std::filesystem;

namespace {
fs::path report;
bool peer = false;

struct Meter : sc::ModuleBase {
    std::atomic<int> clocks{0}, samples{0}, received{0}, invalid{0};
    float phase = 0;
    bool high = false;
    Meter() { config(0, 3, 2, 0); }
    void process(const ProcessArgs& a) override {
        phase += 220.f * a.sampleTime;
        phase -= std::floor(phase);
        outputs[0].setVoltage(3.f * std::sin(phase * 2.f * M_PI));
        outputs[1].setVoltage(peer ? -2.25f : 3.75f);
        bool next = inputs[0].getVoltage() > 5;
        if (!high && next) ++clocks;
        high = next;
        float v = inputs[1].getVoltage();
        if (!std::isfinite(v)) ++invalid;
        if (std::abs(v) > .01f) ++samples;
        if (std::abs(inputs[2].getVoltage() - (peer ? 3.75f : -2.25f)) < .001f) ++received;
    }
};

struct MeterPanel : ModuleWidget {
    MeterPanel(Meter* module) {
        setModule(module);
        box.size = Vec(45, 380);
        for (int i = 0; i < 3; ++i)
            addInput(createInputCentered<PJ301MPort>(Vec(22, 60 + i * 45), module, i));
        for (int i = 0; i < 2; ++i)
            addOutput(createOutputCentered<sc::ui::OutputPort>(Vec(22, 240 + i * 45), module, i));
    }
};

using Panel = app::ModuleWidget;
Panel* add(std::string plugin, std::string slug, int& x, int row) {
    if (std::getenv("SC_TEST_COMBINED") &&
        (plugin == "SignalCultAudio" || plugin == "SignalCultVideo" || plugin == "SignalCultLink"))
        plugin = "SignalCult";
    auto* model = plugin::getModel(plugin, slug);
    if (!model) throw Exception("Missing model %s", slug.c_str());
    auto* module = model->createModule();
    APP->engine->addModule(module);
    auto* panel = model->createModuleWidget(module);
    panel->box.pos = app::RACK_OFFSET.plus(Vec(x, row * 380));
    APP->scene->rack->addModule(panel);
    x += int(panel->box.size.x);
    return panel;
}

void cable(Panel* from, int output, Panel* to, int input, const char* color) {
    auto* c = new app::CableWidget;
    c->outputPort = from->getOutput(output);
    c->inputPort = to->getInput(input);
    c->color = color::fromHexString(color);
    c->updateCable();
    APP->scene->rack->addCable(c);
}

ui::MenuItem* item(ui::Menu& menu, const std::string& label) {
    for (auto* child : menu.children) {
        auto* entry = dynamic_cast<ui::MenuItem*>(child);
        if (entry && entry->text == label) return entry;
    }
    return nullptr;
}

bool subscribe(Panel* receiver) {
    ui::Menu menu;
    receiver->appendContextMenu(&menu);
    auto* all = item(menu, "All eight outputs");
    if (!all) return false;
    std::unique_ptr<ui::Menu> sources(all->createChildMenu());
    for (auto* child : sources->children) {
        auto* artist = dynamic_cast<ui::MenuItem*>(child);
        if (!artist || artist->text == "Disconnect") continue;
        std::unique_ptr<ui::Menu> banks(artist->createChildMenu());
        if (!banks) continue;
        for (auto* bank : banks->children) {
            auto* entry = dynamic_cast<ui::MenuItem*>(bank);
            if (entry && entry->rightText == "1-8") {
                entry->doAction(false);
                return true;
            }
        }
    }
    return false;
}

struct Driver : widget::Widget {
    Meter* meter = nullptr;
    Panel *receiver = nullptr, *monitor = nullptr, *pattern = nullptr;
    int frame = 0, readyFrame = 0, ringsFrame = 0;
    bool stripesCaptured = false;
    bool routed = false, done = false;
    int64_t start = 0;
    void setup() {
        APP->scene->rack->clear();
        int x = 0;
        if (!peer) {
            pattern = add("SignalCultVideo", "Pattern", x, 0);
            monitor = add("SignalCultVideo", "Monitor", x, 0);
            APP->engine->setParamValue(pattern->module, 5, 320);
            APP->engine->setParamValue(pattern->module, 6, 180);
            APP->engine->setParamValue(pattern->module, 4, 15);
        }
        auto* session = add("SignalCultLink", "Session", x, 0);
        auto* sender = add("SignalCultLink", "Send", x, 0);
        receiver = add("SignalCultLink", "Receive", x, 0);
        auto* rig = add("SignalCultTest", "Meter", x, 0);
        meter = static_cast<Meter*>(rig->module);
        x = 0;
        auto* drift = add("SignalCultAudio", "Drift", x, 1);
        auto* filter = add("SignalCultAudio", "FilterRite", x, 1);
        if (!peer) cable(pattern, 0, monitor, 0, "#e548d0");
        cable(drift, 32, rig, 0, "#3695ef");
        // New Drift instances start paused. Both peers need a running clock.
        APP->engine->setParamValue(drift->module, 0, 1.f); // RUN
        cable(rig, 0, filter, 7, "#f3374b");
        cable(filter, 0, rig, 1, "#f3374b");
        cable(rig, 1, sender, 0, "#00b56e");
        cable(receiver, 0, rig, 2, "#00b56e");
        APP->scene->rackScroll->zoomToModules();
        ui::Menu menu;
        session->appendContextMenu(&menu);
        auto* connect = item(menu, "Connect encrypted session");
        if (!connect) throw Exception("No Link connect action");
        connect->doAction(false);
        start = APP->engine->getFrame();
        INFO("SC probe: connected fixture, starting measurements");
    }

    bool capture(const char* label) {
        auto* preview = monitor->getFirstDescendantOfType<widget::OpenGlWidget>();
        // Hosted Macs can finish several UI steps before the first GL draw.
        // Leave the pattern unchanged until its texture has had time to render.
        if (!preview || !preview->getFramebuffer() || !preview->getFramebuffer()->texture) {
            readyFrame = 0;
            return false;
        }
        if (!readyFrame) readyFrame = frame;
        if (frame < readyFrame + 2) return false;
        GLint previous = 0, w = 0, h = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &previous);
        glBindTexture(GL_TEXTURE_2D, preview->getFramebuffer()->texture);
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &w);
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &h);
        if (w <= 0 || h <= 0) {
            glBindTexture(GL_TEXTURE_2D, previous);
            readyFrame = 0;
            return false;
        }
        std::vector<unsigned char> pixels(size_t(w) * h * 4);
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        glBindTexture(GL_TEXTURE_2D, previous);
        INFO("SC probe: Monitor %s %dx%d", label, w, h);
        std::ofstream out(report / (std::string(label) + ".rgba"), std::ios::binary);
        out << w << " " << h << "\n";
        out.write(reinterpret_cast<char*>(pixels.data()), pixels.size());
        out.close();
        if (!out) throw Exception("Could not save Monitor capture");
        return true;
    }

    void step() override {
        if (done) return;
        ++frame;
        if (frame == 1) setup();
        if (frame <= 10 || frame % 30 == 0)
            INFO("SC probe: step %d routed %d", frame, int(routed));
        if (frame >= 2 && !routed) routed = subscribe(receiver);
        if (!peer && !stripesCaptured) {
            if (!ringsFrame && frame >= 10 && capture("rings")) {
                ringsFrame = frame;
                APP->engine->setParamValue(pattern->module, 0, 1.f);
            }
            if (ringsFrame && frame >= ringsFrame + 5)
                stripesCaptured = capture("stripes");
            if (!stripesCaptured && frame >= 120)
                throw Exception("Monitor texture unavailable after 120 UI steps");
        }

        auto frames = APP->engine->getFrame() - start;
        if (frame <= 10 || frame % 30 == 0)
            INFO("SC probe: frames %lld clocks %d audio %d received %d", (long long)frames,
                 meter->clocks.load(), meter->samples.load(), meter->received.load());
        if ((peer || stripesCaptured) && frame >= 16 && meter->clocks >= 3 && meter->samples > 10000 && !meter->invalid && meter->received > 4096) {
            std::ofstream out(report / "passed.txt");
            out << "Engine frames " << frames << ", Drift clocks " << meter->clocks
                << ", Filter Rite non-silent samples " << meter->samples
                << ", Link matched samples " << meter->received << "\n";
            if (fs::exists(report.parent_path() / (peer ? "A" : "B") / "passed.txt")) {
                done = true;
                APP->window->close();
            }
        }
    }
};
} // namespace
#ifdef __APPLE__
void toggleSoftwareFallback();
#endif

void init(Plugin* p) {
    p->addModel(createModel<Meter, MeterPanel>("Meter"));
#ifdef __APPLE__
    if (std::getenv("SC_TEST_SOFTWARE_GL"))
        toggleSoftwareFallback();
#endif
}

void destroy() {
#ifdef __APPLE__
    if (std::getenv("SC_TEST_SOFTWARE_GL"))
        toggleSoftwareFallback();
#endif
}

// Settings are saved from Rack's UI thread after the scene has been created.
json_t* settingsToJson() {
    static bool installed = false;
    const char* path = std::getenv("SC_TEST_LIVE");
    if (!installed && path && APP && APP->scene && APP->window) {
        installed = true;
        report = path;
        peer = report.filename() == "B";
        auto* driver = new Driver;
        driver->box.size = Vec(0, 0);
        APP->scene->addChild(driver);
        INFO("SC probe: installed scene driver");
    }
    return json_object();
}
