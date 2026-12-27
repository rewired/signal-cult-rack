#pragma once
#include "../../audio/src/rift/panel.hpp"

namespace video {
struct RiftEvaluator final : VideoEvaluator {
    using M = rift::Rift;
    M* source;
    std::array<RenderTarget, 3> targets;
    std::array<bool, 3> ready{};
    double time = std::numeric_limits<double>::quiet_NaN();
    Size size{};
    std::vector<sc::ui::TracePath> paths;
    struct Vertex {
        float x, y, u, v, level;
    };
    std::vector<Vertex> vertices;
    std::shared_ptr<LinkedProgram> program;
    GLuint stream = 0;
    explicit RiftEvaluator(M* source) : source(source) {}
    ~RiftEvaluator() { release(); }
    void release() {
        if (stream)
            glDeleteBuffers(1, &stream);
        stream = 0;
        program.reset();
        for (auto& t : targets)
            t.release();
        time = std::numeric_limits<double>::quiet_NaN();
        ready.fill(false);
    }
    bool providesVideoOutput(int port) const override { return port >= M::Image && port <= M::MaskB; }
    bool init() {
        if (!program)
            program = LinkedProgram::acquire("rift-trace", [] {
                return VideoProgram::link(R"GLSL(#version 120
varying vec3 stroke;
void main(){
    gl_Position=gl_Vertex;
    stroke=gl_MultiTexCoord0.xyz;
}
)GLSL",
                                          R"GLSL(#version 120
varying vec3 stroke;
uniform vec3 ink;
uniform float edge;
void main(){
    float distance=length(stroke.xy);
    float line=1.0-smoothstep(0.23-edge,0.23+edge,distance);
    float halo=0.28*exp(-4.0*distance*distance);
    gl_FragColor=vec4(ink*stroke.z*max(line,halo),1.0);
}
)GLSL");
            });
        return program && program->id;
    }
    void drawPath(const sc::ui::TracePath& line, bool mask) {
        const auto& p = line.points;
        if (p.empty())
            return;
        int left = int((line.left + 1) * size.width * .5f);
        int right = int((line.right + 1) * size.width * .5f);
        glScissor(left, 0, right - left, size.height);
        float radius = std::max(3.f, size.height * .006f);
        vertices.clear();
        vertices.reserve(2 * p.size() + 4);
        for (size_t i = 0; i < p.size(); ++i) {
            auto& prev = p[i ? i - 1 : 0];
            auto& next = p[std::min(i + 1, p.size() - 1)];
            float dx = (next.x - prev.x) * size.width, dy = (next.y - prev.y) * size.height;
            float norm = std::sqrt(dx * dx + dy * dy);
            if (norm < 1.e-6f) {
                dx = 1;
                dy = 0;
                norm = 1;
            }
            for (float side : {-1.f, 1.f}) {
                float dist = side * radius * 2 / norm;
                vertices.push_back({p[i].x - dist * dy / size.width, p[i].y + dist * dx / size.height, side,
                                    0, p[i].brightness});
            }
        }
        auto& last = p.back();
        for (float y : {-1.f, 1.f})
            for (float x : {-1.f, 1.f})
                vertices.push_back(
                    {last.x + radius * 5 * x / size.width, last.y + radius * 5 * y / size.height, x, y, 1});
        glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(Vertex), vertices.data(), GL_STREAM_DRAW);
        auto ink = glGetUniformLocation(program->id, "ink");
        auto edge = glGetUniformLocation(program->id, "edge");
        auto color = mask ? nvgRGB(255, 255, 255) : line.color;
        glUniform3f(ink, color.r, color.g, color.b);
        glUniform1f(edge, .68f / radius);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 2 * p.size());
        glUniform3f(ink, 1, 1, 1);
        glUniform1f(edge, .32f / radius);
        glDrawArrays(GL_TRIANGLE_STRIP, 2 * p.size(), 4);
    }
    Frame render(const RenderContext& context, int output) override {
        if (!source || source->isBypassed() || !providesVideoOutput(output))
            return {};
        const auto canvas = context.format.canvas({1280, 720});
        if (time != context.time || !(canvas == size)) {
            size = canvas;
            time = context.time;
            ready.fill(false);
            source->trajectory.project(paths, source->settingsForFrame(), float(size.width) / size.height);
        }
        int index = output - M::Image;
        auto& target = targets[index];
        if (!ready[index]) {
            ScopedGlState restore;
            if (!init() || !target.resize(size, GL_RGBA16))
                return {{}, "Strange Pact trace unavailable"};
            glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
            glViewport(0, 0, size.width, size.height);
            glClearColor(0, 0, 0, 1);
            glClear(GL_COLOR_BUFFER_BIT);
            glEnable(GL_SCISSOR_TEST);
            glEnable(GL_BLEND);
            glBlendEquation(GL_MAX);
            glUseProgram(program->id);
            glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
            if (!stream)
                glGenBuffers(1, &stream);
            glBindBuffer(GL_ARRAY_BUFFER, stream);
            glClientActiveTexture(GL_TEXTURE0);
            glEnableClientState(GL_VERTEX_ARRAY);
            glEnableClientState(GL_TEXTURE_COORD_ARRAY);
            glVertexPointer(2, GL_FLOAT, sizeof(Vertex), nullptr);
            glTexCoordPointer(3, GL_FLOAT, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, u)));
            for (int i = 0; i < 2; ++i)
                if (!index || index == i + 1)
                    drawPath(paths[i], index != 0);
            glPopClientAttrib();
            ready[index] = true;
        }
        Frame result{target.texture, nullptr};
        result.opaqueGray = index != 0;
        return result;
    }
};

// Only the UI thread touches GL. The DSP reads a stable, private slot.
struct RiftSampler {
    VideoProgram program;
    RenderTarget target;
    LiveRead transfer;
    // The UI retains the completed readback. Only visible Map draws convert it.
    rift::LumaField frame;
    std::unique_ptr<window::Image> image;
    unsigned uploaded = 0;
    bool dirty = false;
    bool drawMap(NVGcontext* vg, rift::Rift* m, const rift::ViewSettings& settings) {
        using M = rift::Rift;
        using L = rift::Layout;
        if (!revision || frame.revision != revision ||
            m->revision.load(std::memory_order_acquire) != revision)
            return false;
        constexpr int n = rift::LumaField::side;
        if (!image || uploaded != revision || (dirty && !m->choice(M::Freeze))) {
            std::array<unsigned char, 4 * n * n> rgba;
            for (int y = 0; y < n; ++y)
                for (int x = 0; x < n; ++x) {
                    auto l = static_cast<unsigned char>(frame.pixels[(n - 1 - y) * n + x] * 255.f + .5f);
                    auto* pixel = rgba.data() + 4 * (y * n + x);
                    pixel[0] = pixel[1] = pixel[2] = l;
                    pixel[3] = 255;
                }
            if (!image) {
                int handle = nvgCreateImageRGBA(vg, n, n, 0, rgba.data());
                if (!handle)
                    return false;
                image = std::make_unique<window::Image>();
                image->vg = vg;
                image->handle = handle;
            } else
                nvgUpdateImage(vg, image->handle, rgba.data());
            uploaded = revision;
            dirty = false;
        }
        int count = settings.view == rift::Dual ? 2 : 1;
        float width = L::screenWidth / count, side = L::screenHeight * settings.scale(L::aspect);
        float alpha = M::opacity[m->choice(M::Brightness)];
        for (int i = 0; i < count; ++i) {
            nvgSave(vg);
            nvgIntersectScissor(vg, i * width, 0, width, L::screenHeight);
            nvgTranslate(vg, (i + .5f) * width, .5f * L::screenHeight);
            nvgRotate(vg, -settings.angle());
            nvgBeginPath(vg);
            nvgRect(vg, -side / 2, -side / 2, side, side);
            nvgFillPaint(vg, nvgImagePattern(vg, -side / 2, -side / 2, side, side, 0, image->handle, alpha));
            nvgFill(vg);
            nvgRestore(vg);
        }
        if (APP->window->uiFont) {
            nvgFontFaceId(vg, APP->window->uiFont->handle);
            nvgFontSize(vg, 9);
            nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
            nvgFillColor(vg, nvgRGB(255, 255, 255));
            nvgText(vg, L::screenWidth - 7, 10, "XY", nullptr);
        }
        return true;
    }
    unsigned revision = 0;
    double last = -1;
    void release(rift::Rift* m) {
        if (!revision)
            return;
        transfer.release();
        image.reset();
        frame.revision = uploaded = 0;
        target.release();
        program.release();
        if (m)
            m->invalidateField();
        revision = 0;
        last = -1;
    }
    void step(rift::Rift* m) {
        using M = rift::Rift;
        if (!m || !m->inputs[M::VideoIn].isConnected() || m->isBypassed()) {
            if (revision)
                release(m);
            return;
        }
        if (!glfwGetCurrentContext())
            return;
        double time = APP->window->getFrameTime();
        if (last == time || !std::isfinite(time))
            return;
        last = time;
        ScopedGlState restore;
        unsigned current = m->revision.load(std::memory_order_acquire);
        if (revision != current) {
            transfer.release();
            revision = current;
        }
        constexpr int n = rift::LumaField::side;
        Size size{n, n};
        Frame src = program.initialize()
                        ? readSampledVideo(GraphInput{m->graphId(), M::VideoIn}, {program, time})
                        : Frame{};
        if (!src.texture.id || !target.resize(size, GL_RGBA16)) {
            release(m);
            return;
        }
        glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
        glViewport(0, 0, n, n);
        program.draw(Pass::ReadRaster, size, src.texture);
        if (transfer.read(size, GL_RED, GL_FLOAT, frame.pixels.data(), sizeof(frame.pixels), true)) {
            frame.revision = revision;
            dirty = true;
            m->fields.publish(frame);
        }
    }
};
struct RiftPanel final : VideoNode {
    using M = rift::Rift;
    RiftEvaluator evaluator;
    RiftSampler sampler;
    void step() override {
        sampler.step(evaluator.source);
        VideoNode::step();
    }
    explicit RiftPanel(M* m) : VideoNode(m, 48, "Strange Pact", nullptr, M::Outputs), evaluator(m) {
        rift::Layout controls{*this, m, pluginInstance};
        controls.drawMap = [this, m](NVGcontext* vg, const rift::ViewSettings& v) {
            return sampler.drawMap(vg, m, v);
        };
        controls.build();
        controls.caption(rift::Layout::outputX(1), 281, "VIDEO", true);
        const char* labels[] = {"IMAGE", "MASK A", "MASK B"};
        for (int i = 0; i < 3; ++i) {
            float x = rift::Layout::outputX(i);
            auto* port = createOutputCentered<VideoPort>({x, sc::ui::kPrimaryIoY}, m, M::Image + i);
            port->previewNeedsCable = true;
            port->kind = i ? VideoKind::Mask : VideoKind::Image;
            addOutput(port);
            controls.caption(x, 326, labels[i], true);
        }
    }
    bool providesVideoOutput(int port) const override { return evaluator.providesVideoOutput(port); }
    Frame render(const RenderContext& context, int output) override {
        if (!evaluator.source || !evaluator.source->videoConnected())
            return {};
        return VideoNode::render(context, output);
    }
    Frame renderNode(const RenderContext& context, int output) override {
        return evaluator.render(context, output);
    }
    void onContextDestroy(const ContextDestroyEvent& e) override {
        sampler.release(evaluator.source);
        evaluator.release();
        VideoNode::onContextDestroy(e);
    }
    void appendContextMenu(ui::Menu* menu) override {
        VideoNode::appendContextMenu(menu);
        if (auto* m = dynamic_cast<M*>(module)) {
            sc::addAccentMenu(menu, m);
            menu->addChild(new ui::MenuSeparator);
            auto choices = [menu, m](int id, const std::string& label, const float* values) {
                auto percent = [values](int i) { return std::to_string(int(100 * values[i] + .5f)) + "%"; };
                menu->addChild(createSubmenuItem(
                    label, percent(m->choice(id)), [id, percent, mid = m->id](ui::Menu* sub) {
                        if (auto* source = sc::findModule<M>(mid))
                            for (int i = 0; i < 6; ++i)
                                sub->addChild(
                                    createMenuItem(percent(i), CHECKMARK(i == source->choice(id)),
                                                   [mid, id, i] { rift::selectValue(mid, id, i); }));
                    }));
            };
            choices(M::Brightness, "Map brightness", M::opacity);
            choices(M::Radius, "Contact distance", M::radii);
        }
    }
};
} // namespace video
void registerRift(rack::Plugin* plugin) {
    video::pluginInstance = plugin;
    plugin->addModel(rack::createModel<rift::Rift, video::RiftPanel>("Rift"));
}
