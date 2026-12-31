#pragma once
#include "../../audio/src/strangepact/panel.hpp"

namespace video {
// Reader-side caches only. A hidden panel or an unrequested IMAGE never scans
// the field. The sound engine owns the cells and never builds an image.
struct ScarPixels {
    static constexpr int side = strangepact::ScarField::side;
    std::array<unsigned char, side * side * 4> data;
    uint64_t stamp = 0, generation = 0;
    bool valid = false;
    // All decoration stays in the existing underlay. No extra FBO or mask pass.
    void light(float x, float y, float strength, NVGcolor tint) {
        int ix = int(x), iy = int(y);
        for (int j = iy; j <= iy + 1; ++j)
            for (int i = ix; i <= ix + 1; ++i) {
                if (i < 0 || j < 0 || i >= side || j >= side)
                    continue;
                float w = strength * (1 - std::abs(i - x)) * (1 - std::abs(j - y));
                if (w <= 0)
                    continue;
                auto* p = data.data() + 4 * (i + (side - 1 - j) * side);
                for (int c = 0; c < 4; ++c)
                    p[c] = static_cast<unsigned char>(std::min(255.f, p[c] + 255 * w * tint.rgba[c]));
            }
    }
    void strand(int from, int to, float gain, NVGcolor color) {
        float x = from % side, y = from / side, dx = to % side - x, dy = to / side - y;
        int n = std::max(1, int(std::max(std::abs(dx), std::abs(dy))));
        for (int j = 0; j < n; ++j) {
            float t = float(j) / n;
            light(x + dx * t, y + dy * t, gain * (1 - .45f * t), color);
        }
    }
    void halo(int k, float t, float gain, NVGcolor color, bool ring = false) {
        float radius = ring ? 3 + t * 24 : 3 + t * 9;
        int extent = int(radius) + 2;
        for (int y = -extent; y <= extent; ++y)
            for (int x = -extent; x <= extent; ++x) {
                int d = x * x + y * y;
                float v = ring ? 1 - std::abs(std::sqrt(float(d)) - radius) : 1 - d / (radius * radius);
                if (v > 0)
                    light(k % side + x, k / side + y, gain * v * v, color);
            }
    }
    bool refresh(strangepact::StrangePact& m) {
        auto& field = m.scars;
        auto epoch = field.generation.load(std::memory_order_acquire);
        auto now = field.published.load(std::memory_order_acquire);
        if (valid && epoch == generation && (now == stamp || m.choice(strangepact::StrangePact::Freeze)))
            return false;
        const auto a = sc::displayAccent(sc::productAccent(sc::ProductId::Audio));
        const auto b = sc::displayAccent(sc::productAccent(sc::ProductId::Video));
        using E = strangepact::EncounterState;
        using M = strangepact::StrangePact;
        auto event = m.contact.load(std::memory_order_acquire);
        float age = event ? float(now - (event >> 16)) * M::halfLives[m.choice(M::ScarDecay)] /
                                (strangepact::ScarField::unit * E::duration)
                          : 1;
        float gain = std::max(0.f, 1 - age);
        int mode = gain > 0 ? m.choice(M::Encounter) : 0;
        int donor = (event >> 14) & 1;
        auto white = nvgRGB(255, 255, 255);
        bool threads = m.choice(M::Threads), bloom = m.choice(M::Bloom), ghosts = m.choice(M::Ghosts);
        strangepact::Point p{}, q{};
        bool tips = (threads || mode == E::Entangle) && m.trajectory.latest(p, q);
        auto cell = [](strangepact::Point v) {
            auto axis = [](float x) { return std::clamp(int((x + 1) * (.5f * side)), 0, side - 1); };
            return axis(v.x) + side * axis(v.y);
        };
        int heads[] = {cell(p), cell(q)};
        float transfer = mode == E::Exchange ? gain : mode == E::Merge ? .5f * gain : 0;
        for (int y = 0; y < side; ++y)
            for (int x = 0; x < side; ++x) {
                auto ink = field.read(x + y * side, now);
                float va = std::sqrt(ink.a) * .73f, vb = std::sqrt(ink.b) * .73f;
                if (transfer > 0) {
                    float delta = (vb - va) * transfer;
                    va += delta;
                    vb -= delta;
                } else if (mode == E::Inherit) {
                    float& source = donor ? vb : va;
                    float& dest = donor ? va : vb;
                    source += gain * dest;
                    dest *= 1 - gain;
                }
                auto* pixel = data.data() + 4 * (x + (side - 1 - y) * side);
                for (int c = 0; c < 3; ++c)
                    pixel[c] =
                        static_cast<unsigned char>(255.f * std::min(1.f, a.rgba[c] * va + b.rgba[c] * vb));
                pixel[3] = static_cast<unsigned char>(255.f * std::min(1.f, va + vb));
            }
        if (mode) {
            int k = event & 16383;
            if (threads && tips)
                for (int i = 0; i < 2; ++i)
                    strand(k, heads[i], gain * .85f, i ? b : a);
            if (mode == E::Entangle && tips)
                strand(heads[0], heads[1], gain, white);
            if (mode == E::Repel)
                halo(k, age, gain, white, true);
            if (mode == E::Mutate)
                halo(k, age, gain, donor ? b : a, true);
            if (bloom || mode == E::Merge)
                halo(k, age, gain, white);
        }
        if (m.choice(strangepact::StrangePact::Echoes)) {
            auto time = m.echoes.published.load(std::memory_order_acquire);
            for (int i = 0; i < 2; ++i) {
                auto& flash = m.echoes.flash[i];
                auto start = flash.start.load(std::memory_order_acquire);
                if (!start || time - start >= 180)
                    continue;
                float t = float(time - start) / 180;
                auto color = i ? a : b;
                int anchor = flash.cells[0].load(std::memory_order_relaxed);
                if (ghosts) {
                    int last = anchor;
                    for (int j = 1; j < strangepact::EchoMemory::trail; ++j) {
                        int k = flash.cells[j].load(std::memory_order_relaxed);
                        strand(last, k, .48f * (1 - t), color);
                        last = k;
                    }
                }
                if (threads && tips)
                    strand(anchor, heads[i], .8f * (1 - t), color);
                if (bloom)
                    halo(anchor, t, .82f * (1 - t), color);
                // Follow the original voice forward from the crossing, leaving a short fading tail.
                int head = int((time - start) / 10);
                for (int j = std::max(0, head - 6); j <= std::min(head, strangepact::EchoMemory::trail - 1); ++j) {
                    int k = flash.cells[j].load(std::memory_order_relaxed);
                    float brightness = (1 - (head - j) / 7.f) * (1 - float(time - start) / 180);
                    for (int y = std::max(0, k / side - 2); y <= std::min(side - 1, k / side + 2); ++y)
                        for (int x = std::max(0, k % side - 2); x <= std::min(side - 1, k % side + 2); ++x) {
                            int dx = x - k % side, dy = y - k / side;
                            auto v = static_cast<unsigned char>(255 * brightness / (1 + dx * dx + dy * dy));
                            auto* pixel = data.data() + 4 * (x + (side - 1 - y) * side);
                            for (int c = 0; c < 4; ++c)
                                pixel[c] = std::max(pixel[c], v);
                        }
                }
            }
        }
        generation = epoch;
        stamp = now;
        valid = true;
        return true;
    }
};

struct ScarLayer {
    std::shared_ptr<LinkedProgram> program;
    GLuint texture = 0;
    ScarPixels pixels;
    ~ScarLayer() { release(); }
    void release() {
        if (texture)
            glDeleteTextures(1, &texture);
        texture = 0;
        program.reset();
        pixels.valid = false;
    }
    void draw(strangepact::StrangePact& m, const strangepact::ViewSettings& view, float aspect) {
        if (!program)
            program = LinkedProgram::acquire("strange-pact-scars", [] {
                return VideoProgram::link(R"GLSL(#version 120
varying vec2 p;
void main(){p=gl_Vertex.xy; gl_Position=gl_Vertex;}
)GLSL",
                                          R"GLSL(#version 120
varying vec2 p;
uniform sampler2D field;
uniform vec4 transform;
uniform float split;
void main(){
    vec2 v=vec2((p.x-sign(p.x)*split)*transform.x,p.y)*transform.y;
    vec2 uv=vec2(dot(v,transform.zw),v.x*transform.w-v.y*transform.z)*0.5+0.5;
    if(any(lessThan(uv,vec2(0.0)))||any(greaterThan(uv,vec2(1.0))))discard;
    gl_FragColor=vec4(texture2D(field,uv).rgb,1.0);
}
)GLSL");
            });
        if (!program || !program->id)
            return;
        glActiveTexture(GL_TEXTURE0);
        bool fresh = !texture;
        if (fresh)
            glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        if (pixels.refresh(m)) {
            constexpr int n = ScarPixels::side;
            glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
            glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
            glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
            glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
            if (fresh) {
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, n, n, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                             pixels.data.data());
            } else
                glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, n, n, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data.data());
            glPopClientAttrib();
        }
        glUseProgram(program->id);
        glUniform1i(glGetUniformLocation(program->id, "field"), 0);
        glUniform1f(glGetUniformLocation(program->id, "split"), view.view == strangepact::Dual ? .5f : 0);
        glUniform4f(glGetUniformLocation(program->id, "transform"), aspect, 1.f / view.scale(aspect),
                    std::cos(view.angle()), std::sin(view.angle()));
        glBegin(GL_QUADS);
        glVertex2f(-1, -1);
        glVertex2f(1, -1);
        glVertex2f(1, 1);
        glVertex2f(-1, 1);
        glEnd();
    }
};

struct StrangePactEvaluator final : VideoEvaluator {
    using M = strangepact::StrangePact;
    M* source;
    ScarLayer scars;
    strangepact::ViewSettings view;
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
    explicit StrangePactEvaluator(M* source) : source(source) {}
    ~StrangePactEvaluator() { release(); }
    void release() {
        scars.release();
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
            program = LinkedProgram::acquire("strange-pact-trace", [] {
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
            view = source->settingsForFrame();
            source->trajectory.project(paths, view, float(size.width) / size.height);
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
            if (!index && source->visibleScars() && view.axis == strangepact::XY && view.view != strangepact::Spatial)
                scars.draw(*source, view, float(size.width) / size.height);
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
struct StrangePactSampler {
    VideoProgram program;
    RenderTarget target;
    LiveRead transfer;
    // The UI retains the completed readback. Only visible Map draws convert it.
    strangepact::LumaField frame;
    std::unique_ptr<window::Image> image;
    unsigned uploaded = 0;
    bool dirty = false;
    ScarPixels scarPixels;
    std::unique_ptr<window::Image> scarImage;
    bool drawMap(NVGcontext* vg, strangepact::StrangePact* m, const strangepact::ViewSettings& settings) {
        using M = strangepact::StrangePact;
        bool mapped = m->choice(M::Map) && drawField(vg, m, settings);
        if (m->visibleScars()) {
            if (scarPixels.refresh(*m)) {
                if (!scarImage) {
                    constexpr int n = ScarPixels::side;
                    int handle =
                        nvgCreateImageRGBA(vg, n, n, NVG_IMAGE_PREMULTIPLIED, scarPixels.data.data());
                    if (handle) {
                        scarImage = std::make_unique<window::Image>();
                        scarImage->vg = vg;
                        scarImage->handle = handle;
                    } else
                        scarPixels.valid = false;
                } else
                    nvgUpdateImage(vg, scarImage->handle, scarPixels.data.data());
            }
            if (scarImage) {
                drawLayer(vg, settings, scarImage->handle, 1.f);
                mapped = true;
            }
        }
        if (mapped && APP->window->uiFont) {
            nvgFontFaceId(vg, APP->window->uiFont->handle);
            nvgFontSize(vg, 9);
            nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
            nvgFillColor(vg, nvgRGB(255, 255, 255));
            nvgText(vg, strangepact::Layout::screenWidth - 7, 10, "XY", nullptr);
        }
        return mapped;
    }
    bool drawField(NVGcontext* vg, strangepact::StrangePact* m, const strangepact::ViewSettings& settings) {
        using M = strangepact::StrangePact;
        if (!revision || frame.revision != revision ||
            m->revision.load(std::memory_order_acquire) != revision)
            return false;
        constexpr int n = strangepact::LumaField::side;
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
        drawLayer(vg, settings, image->handle, M::opacity[m->choice(M::Brightness)]);
        return true;
    }
    static void drawLayer(NVGcontext* vg, const strangepact::ViewSettings& settings, int handle, float alpha) {
        using L = strangepact::Layout;
        int count = settings.view == strangepact::Dual ? 2 : 1;
        float width = L::screenWidth / count, side = L::screenHeight * settings.scale(L::aspect);

        for (int i = 0; i < count; ++i) {
            nvgSave(vg);
            nvgIntersectScissor(vg, i * width, 0, width, L::screenHeight);
            nvgTranslate(vg, (i + .5f) * width, .5f * L::screenHeight);
            nvgRotate(vg, -settings.angle());
            nvgBeginPath(vg);
            nvgRect(vg, -side / 2, -side / 2, side, side);
            nvgFillPaint(vg, nvgImagePattern(vg, -side / 2, -side / 2, side, side, 0, handle, alpha));
            nvgFill(vg);
            nvgRestore(vg);
        }
    }
    unsigned revision = 0;
    double last = -1;
    void release(strangepact::StrangePact* m) {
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
    void step(strangepact::StrangePact* m) {
        using M = strangepact::StrangePact;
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
        constexpr int n = strangepact::LumaField::side;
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
struct StrangePactPanel final : VideoNode {
    using M = strangepact::StrangePact;
    StrangePactEvaluator evaluator;
    StrangePactSampler sampler;
    void step() override {
        sampler.step(evaluator.source);
        VideoNode::step();
    }
    explicit StrangePactPanel(M* m) : VideoNode(m, 48, "Strange Pact", nullptr, M::Outputs), evaluator(m) {
        brand->footerText = "SIGNAL CULT AUDIO";
        strangepact::Layout controls{*this, m, pluginInstance};
        controls.drawMap = [this, m](NVGcontext* vg, const strangepact::ViewSettings& v) {
            return sampler.drawMap(vg, m, v);
        };
        controls.build();

        const char* labels[] = {"IMAGE", "MASK A", "MASK B"};
        for (int i = 0; i < 3; ++i) {
            float x = strangepact::Layout::outputX(i);
            auto* port = createOutputCentered<VideoPort>({x, sc::ui::rowY(7)}, m, M::Image + i);
            port->previewNeedsCable = true;
            port->kind = i ? VideoKind::Mask : VideoKind::Image;
            addOutput(port);
            controls.caption(x, sc::ui::rowY(7) - 16, labels[i], true);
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
        sampler.scarImage.reset();
        sampler.scarPixels.valid = false;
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
                                                   [mid, id, i] { strangepact::selectValue(mid, id, i); }));
                    }));
            };
            choices(M::Brightness, "Map brightness", M::opacity);
            choices(M::Radius, "Contact distance", M::radii);
            choices(M::ScarDepth, "Scar feedback", M::depths);
            choices(M::Echoes, "Echoes (requires Scars)", M::depths);
            choices(M::Pact, "Harmonic Pact", M::depths);
            auto options = [menu, m](int id, const char* label, const std::vector<std::string>& names) {
                menu->addChild(
                    createSubmenuItem(label, names[m->choice(id)], [mid = m->id, id, &names](ui::Menu* sub) {
                        if (auto* source = sc::findModule<M>(mid))
                            for (int i = 0; i < int(names.size()); ++i)
                                sub->addChild(
                                    createMenuItem(names[i], CHECKMARK(i == source->choice(id)),
                                                   [mid, id, i] { strangepact::selectValue(mid, id, i); }));
                    }));
            };
            options(M::Root, "Root", M::roots);
            options(M::Scale, "Scale", M::scales);
            options(M::Encounter, "Encounter mode", M::encounters);
            options(M::EncounterEdge, "Encounter trigger", M::edges);
            for (int id = M::Ghosts; id <= M::Bloom; ++id) {
                menu->addChild(createMenuItem(id == M::Ghosts    ? "Ghosts (Echoes)"
                                              : id == M::Threads ? "Threads (Scars)"
                                                                 : "Bloom (Scars)",
                                              CHECKMARK(m->choice(id)), [mid = m->id, id] {
                                                  if (auto* source = sc::findModule<M>(mid))
                                                      strangepact::selectValue(mid, id, !source->choice(id));
                                              }));
            }
            auto duration = [](int i) { return std::to_string(int(M::halfLives[i] * 1000)) + " ms"; };
            menu->addChild(createSubmenuItem(
                "Scar half-life", duration(m->choice(M::ScarDecay)), [duration, mid = m->id](ui::Menu* sub) {
                    if (auto* source = sc::findModule<M>(mid))
                        for (int i = 0; i < 6; ++i)
                            sub->addChild(
                                createMenuItem(duration(i), CHECKMARK(i == source->choice(M::ScarDecay)),
                                               [mid, i] { strangepact::selectValue(mid, M::ScarDecay, i); }));
                }));
            menu->addChild(
                createMenuItem("Show scar trails", CHECKMARK(!m->choice(M::HideScars)), [mid = m->id] {
                    if (auto* source = sc::findModule<M>(mid))
                        strangepact::selectValue(mid, M::HideScars, !source->choice(M::HideScars));
                }));
        }
    }
};
} // namespace video
void registerStrangePact(rack::Plugin* plugin) {
    video::pluginInstance = plugin;
    plugin->addModel(rack::createModel<strangepact::StrangePact, video::StrangePactPanel>("StrangePact"));
}
