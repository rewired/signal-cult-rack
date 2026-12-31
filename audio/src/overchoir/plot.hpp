// Included in namespace overchoir. Only one side owns the snapshot at a time.
struct Trace {
    static constexpr int length = 256;
    std::array<Engine::Pair, length> samples{};
    int next = 0;
    void push(Engine::Pair p) {
        samples[next] = p;
        next = (next + 1) % length;
    }
};

struct Snapshot {
    Engine engine;
    Trace trace;
    float scan = 0, shear = 0, bend = 0, beat = 0;
    bool held = false;
    int count = 1;
    std::array<float, 16> roots{};
    float peak[2]{};
    std::array<float, 16> strikes{};
    std::array<unsigned, 16> slots{};
    std::array<Engine::Frame, 16> amplitudes{};
};

struct Meter {
    static_assert(std::atomic<bool>::is_always_lock_free);
    Snapshot frame;
    Trace trace;
    std::atomic<bool> ready{false};
    int countdown = 0;
    float left = 0, right = 0;

    std::array<float, 16> roots{};
    std::array<unsigned, 16> lastStrike{};
    const Engine* voices[16]{};
    void observe(int ch, const Engine& e, Engine::Pair pair) {
        if (!ch)
            trace.push(pair);
        // Keep per-channel state on the producer side until the mailbox is free.
        voices[ch] = &e;
        roots[ch] = e.increment[0] * e.rate;
        left = std::max(left, std::abs(pair.left));
        right = std::max(right, std::abs(pair.right));
    }
    static void copyEngineSnapshot(Engine& dst, const Engine& src) {
        if (!src.seeded) {
            dst = src;
            return;
        }
        dst.head = src.head;
        dst.available = src.available;
        dst.rate = src.rate;
        dst.seeded = src.seeded;
        dst.increment = src.increment;
        dst.gain = src.gain;
        dst.shape = src.shape;
        dst.memoryAB = src.memoryAB;
        dst.excite = src.excite;
        dst.response = src.response;
        dst.levels = src.levels;
    }
    void publish(const Engine& e, int count, bool hold, float scan, float shear, float bend, float beat) {
        if (--countdown > 0)
            return;
        countdown = int(e.rate / 30);
        if (!ready.load(std::memory_order_acquire)) {
            copyEngineSnapshot(frame.engine, e);
            for (int i = 0; i < count; ++i) {
                frame.amplitudes[i] = voices[i]->gain;
                const auto& exc = voices[i]->excite;
                frame.strikes[i] = exc.patched && lastStrike[i] != exc.serial ? 1.f : exc.envelope[0];
                lastStrike[i] = exc.serial;
                auto& memory = voices[i]->memoryAB;
                frame.slots[i] = unsigned(memory.valid[0]) + 2 * unsigned(memory.valid[1]);
            }
            frame.count = count;
            frame.roots = roots;
            frame.trace = trace;
            frame.held = hold;
            frame.scan = scan;
            frame.shear = shear;
            frame.bend = bend;
            frame.beat = beat;
            frame.peak[0] = left;
            frame.peak[1] = right;
            ready.store(true, std::memory_order_release);
        }
        left = right = 0;
    }
};

struct Plot {
    Snapshot data;

    Plot() {
        for (int i = 0; i < 4096; i++)
            data.trace.push(data.engine.process(48000, 0, false, false, 0, 0, 0, .08f, .32f));
        data.amplitudes[0] = data.engine.gain;
        data.bend = .08f;
        data.beat = .32f;
    }

    void articulation(NVGcontext* vg) {
        if (!APP->window->uiFont)
            return;
        auto& e = data.engine;
        auto& m = e.memoryAB;
        auto& exc = e.excite;
        auto pal = sc::surfacePalette(true);
        auto ink = sc::displayAccent(sc::productAccent(sc::ProductId::Audio));
        nvgFontFaceId(vg, APP->window->uiFont->handle);
        auto text = [&](float x, float y, const char* s, NVGcolor c, bool right = false) {
            nvgTextAlign(vg, (right ? NVG_ALIGN_RIGHT : NVG_ALIGN_LEFT) | NVG_ALIGN_MIDDLE);
            nvgFontSize(vg, 8.5f);
            nvgFillColor(vg, c);
            nvgText(vg, x, y, s, nullptr);
        };
        auto rect = [&](float x, float y, float w, float h, NVGcolor c) {
            nvgBeginPath(vg);
            nvgRect(vg, x, y, w, h);
            nvgFillColor(vg, c);
            nvgFill(vg);
        };
        char buf[40];
        text(7, 11, exc.patched ? "EXCITE" : "DRONE", pal.panelInk);
        std::snprintf(buf, sizeof buf, "%.2f s", exc.seconds);
        text(102, 11, buf, ink, true);
        for (int i = 0; i < 24; i++) {
            float power = exc.patched ? exc.envelope[i] : 1.f;
            float h = std::min(1.f, std::sqrt(power)) * 20;
            rect(7 + 4 * i, 20, 3, 21, pal.divider);
            if (h > .1f)
                rect(7 + 4 * i, 41 - h, 3, h, exc.patched ? ink : pal.mutedInk);
        }
        float dx = 96.f / data.count;
        for (int i = 0; i < data.count; i++)
            rect(7 + i * dx, 45, dx - 1, 4, nvgLerpRGBA(pal.divider, ink, std::sqrt(data.strikes[i])));
        std::snprintf(buf, sizeof buf, "DAMP %.0f%%", exc.damp * 100);
        text(7, 61, buf, pal.panelInk);
        std::snprintf(buf, sizeof buf, "%d CH", data.count);
        text(102, 61, buf, pal.mutedInk, true);
        rect(109, 7, 1, 60, pal.divider);
        std::snprintf(buf, sizeof buf, "MEM %.0f%%", 100 * m.mix);
        text(116, 11, buf, pal.panelInk);
        std::snprintf(buf, sizeof buf, "FLOW %+.0f%%", 100 * m.flow);
        text(226, 11, buf, ink, true);
        for (int s = 0; s < 2; s++) {
            float y = 20 + s * 18;
            text(116, y + 6, s ? "B" : "A", m.valid[s] ? ink : pal.mutedInk);
            if (m.valid[s]) {
                float maximum = .0001f;
                for (float value : m.slot[s])
                    maximum = std::max(maximum, value);
                for (int i = 0; i < 24; i++) {
                    float h = 12 * std::sqrt(m.slot[s][i] / maximum);
                    auto c = nvgLerpRGBA(pal.mutedInk, ink, s ? m.position[i] : 1 - m.position[i]);
                    rect(129 + 4 * i, y + 12 - h, 3, h + .5f, c);
                }
            } else
                text(129, y + 6, "EMPTY", pal.mutedInk);
            for (int ch = 0; ch < data.count; ch++)
                rect(129 + dx * ch, y + 14, dx - 1, 1.4f, (data.slots[ch] & (1u << s)) ? ink : pal.divider);
        }
        text(116, 63, "A", pal.panelInk);
        text(226, 63, "B", pal.panelInk, true);
        rect(129, 63, 86, 1, pal.mutedInk);
        for (float pos : m.position)
            rect(129 + 85 * pos, 61, 1, 5, ink);
        rect(128 + 85 * m.morph, 59, 3, 9, pal.panelInk);
    }

    void details(NVGcontext* vg) {
        if (!APP->window->uiFont)
            return;
        auto& e = data.engine;
        auto& shape = e.shape;
        auto pal = sc::surfacePalette(true);
        auto ink = sc::displayAccent(sc::productAccent(sc::ProductId::Audio));
        nvgFontFaceId(vg, APP->window->uiFont->handle);
        auto text = [&](float x, float y, const char* s, NVGcolor c, bool right = false, float size = 9.f) {
            nvgTextAlign(vg, (right ? NVG_ALIGN_RIGHT : NVG_ALIGN_LEFT) | NVG_ALIGN_MIDDLE);
            nvgFontSize(vg, size);
            nvgFillColor(vg, c);
            nvgText(vg, x, y, s, nullptr);
        };
        auto rect = [&](float x, float y, float w, float h, NVGcolor c) {
            nvgBeginPath(vg);
            nvgRect(vg, x, y, w, h);
            nvgFillColor(vg, c);
            nvgFill(vg);
        };
        char buf[32];
        auto header = [&](float y, const char* name, float v) {
            text(8, y, name, pal.panelInk);
            std::snprintf(buf, sizeof buf, "%.0f%%", v * 100);
            text(107, y, buf, ink, true);
        };
        header(12, "BODY", shape.body);
        for (int i = 0; i < 24; i++) {
            float x = 9 + 4.2f * i;
            float y = 48 - 24 * std::min(e.response[i], 1.1f);
            rect(x, y, 2.4f, 50 - y, nvgTransRGBAf(ink, .3f));
            rect(x, y, 2.4f, 1.8f, ink);
        }
        rect(8, 57, 99, 1, pal.divider);
        header(69, "MATERIAL", shape.material);
        int a = shape.section();
        text(8, 84, Shape::names[a], shape.mix() < .5f ? ink : pal.panelInk, false, 8.f);
        text(107, 84, Shape::names[a + 1], shape.mix() >= .5f ? ink : pal.panelInk, true, 8.f);
        rect(9, 94, 97, 1, pal.mutedInk);
        rect(8 + 97 * shape.mix(), 92, 3, 5, ink);
        rect(8, 105, 99, 1, pal.divider);
        header(117, "WEAVE", shape.weave);
        float dy = 44.f / data.count;
        for (int ch = 0; ch < data.count; ch++) {
            for (int i = 0; i < 24; i++) {
                float level = std::min(1.f, std::sqrt(data.amplitudes[ch][i] * .7f));
                auto c = nvgLerpRGBA(pal.divider, ink, level);
                float h = data.count == 1 ? 2 + 42 * level : dy - .55f;
                rect(8 + 4.15f * i, 127 + dy * (ch + 1) - h, 3.3f, h, c);
            }
        }
        text(8, 179, "1", pal.mutedInk, false, 8);
        text(39, 179, "PARTIAL", pal.mutedInk, false, 8);
        text(107, 179, "24", pal.mutedInk, true, 8);
    }

    void draw(NVGcontext* vg, Meter* meter) {
        if (meter && meter->ready.load(std::memory_order_acquire)) {
            Meter::copyEngineSnapshot(data.engine, meter->frame.engine);
            data.trace = meter->frame.trace;
            data.scan = meter->frame.scan;
            data.shear = meter->frame.shear;
            data.bend = meter->frame.bend;
            data.beat = meter->frame.beat;
            data.held = meter->frame.held;
            data.count = meter->frame.count;
            data.roots = meter->frame.roots;
            data.peak[0] = meter->frame.peak[0];
            data.peak[1] = meter->frame.peak[1];
            data.strikes = meter->frame.strikes;
            data.slots = meter->frame.slots;
            data.amplitudes = meter->frame.amplitudes;
            meter->ready.store(false, std::memory_order_release);
        }
        auto& e = data.engine;
        auto pal = sc::surfacePalette(true);
        auto accent = sc::displayAccent(sc::productAccent(sc::ProductId::Audio));
        if (!APP->window->uiFont)
            return;
        nvgFontFaceId(vg, APP->window->uiFont->handle);
        auto text = [&](float x, float y, const char* s, NVGcolor color, float size = 9, bool right = false) {
            nvgTextAlign(vg, (right ? NVG_ALIGN_RIGHT : NVG_ALIGN_LEFT) | NVG_ALIGN_MIDDLE);
            nvgFontSize(vg, size);
            nvgFillColor(vg, color);
            nvgText(vg, x, y, s, nullptr);
        };
        auto rect = [&](float x, float y, float w, float h, NVGcolor c) {
            nvgBeginPath(vg);
            nvgRect(vg, x, y, w, h);
            nvgFillColor(vg, c);
            nvgFill(vg);
        };
        auto line = [&](NVGcolor color, float width) {
            nvgStrokeWidth(vg, width);
            nvgStrokeColor(vg, color);
            nvgStroke(vg);
        };
        char buf[64];
        text(9, 13, data.held ? "HOLD" : e.seeded ? "INTERNAL" : "LIVE", accent, 10);
        if (data.count > 1) {
            std::snprintf(buf, sizeof buf, "1/%d", data.count);
            text(72, 13, buf, pal.panelInk, 9);
            for (int ch = 0; ch < data.count; ch++) {
                float x = 9 + 15.5f * std::log2(std::clamp(data.roots[ch], 16.f, 16384.f) / 16);
                rect(x - 1.5f, 22, 3, 4, ch ? pal.panelInk : accent);
            }
        }
        std::snprintf(buf, sizeof buf, "%.1f Hz", e.increment[0] * e.rate);
        text(165, 13, buf, pal.panelInk, 12, true);
        // Fixed log-frequency scale, 16 Hz to 16.384 kHz.
        for (int j = 0; j <= 10; j++)
            rect(9 + j * 15.5f, 28, 0.6f, 55, pal.divider);
        rect(9, 83, 156, 1, pal.mutedInk);
        for (int i = 0; i < Engine::bands; ++i) {
            float hz = e.increment[i] * e.rate;
            if (hz < 16 || hz > 16384 || e.gain[i] < .0001f)
                continue;
            float x = 9 + 15.5f * std::log2(hz / 16);
            float h = 54 * std::min(1.f, std::sqrt(e.gain[i] / 2.8f));
            rect(x - 0.8f, 83 - h, 1.6f, h, accent);
            rect(x - 1.25f, 82 - h, 2.5f, 1.5f, pal.panelInk);
        }
        text(9, 92, "16", pal.mutedInk, 8);
        text(63, 92, "256", pal.mutedInk, 8);
        text(102, 92, "1k", pal.mutedInk, 8, true);
        text(165, 92, "16k", pal.mutedInk, 8, true);
        std::snprintf(buf, sizeof buf, "BEND %.0f%%", 100 * data.bend);
        text(9, 109, buf, pal.panelInk);
        std::snprintf(buf, sizeof buf, "BEAT %.0f%%", 100 * data.beat);
        text(165, 109, buf, pal.panelInk, 9, true);
        rect(9, 120, 156, 1, pal.divider);
        if (e.seeded) {
            text(9, 134, "WAVE", pal.panelInk);
            text(165, 134, "L / R", accent, 9, true);
            for (int ch = 0; ch < 2; ch++) {
                float y = 157 + ch * 31;
                rect(9, y, 156, .65f, pal.divider);
                nvgBeginPath(vg);
                for (int i = 0; i < Trace::length; i++) {
                    auto p = data.trace.samples[(data.trace.next + i) % Trace::length];
                    float x = 9 + 156.f * i / (Trace::length - 1);
                    float v = y - std::clamp(ch ? p.right : p.left, -7.f, 7.f) * 2;
                    if (i == 0)
                        nvgMoveTo(vg, x, v);
                    else
                        nvgLineTo(vg, x, v);
                }
                line(ch ? pal.panelInk : accent, 1.2f);
            }
            std::snprintf(buf, sizeof buf, "SCAN %.0f%%", data.scan * 100);
            text(9, 212, buf, pal.panelInk);
            std::snprintf(buf, sizeof buf, "SHEAR %+.0f%%", data.shear * 100);
            text(165, 212, buf, pal.panelInk, 9, true);
        } else {
            std::snprintf(buf, sizeof buf, "SCAN %.2fs", data.scan * 4);
            text(9, 134, buf, pal.panelInk);
            std::snprintf(buf, sizeof buf, "SHEAR %+.2fs", data.shear * 4);
            text(165, 134, buf, pal.panelInk, 9, true);
            for (int i = 0; i < Engine::bands; i++) {
                for (int j = 0; j < 78; j++) {
                    auto c = accent;
                    c.a = std::min(1.f, std::sqrt(e.read(i, 1 - j / 77.f) * .65f));
                    if (c.a > .015f)
                        rect(9 + 2 * j, 199 - i * 2.4f, 2, 2.4f, c);
                }
            }
            for (int pass = 0; pass < 2; pass++) {
                nvgBeginPath(vg);
                for (int i = 0; i < Engine::bands; i++) {
                    float age = data.scan + data.shear * i / (Engine::bands - 1);
                    float x = 164 - 154 * std::clamp(age, 0.f, 1.f), y = 200 - i * 2.4f;
                    if (!i)
                        nvgMoveTo(vg, x, y);
                    else
                        nvgLineTo(vg, x, y);
                }
                line(pass ? pal.panelInk : pal.displayGlass, pass ? 1.5f : 3.5f);
            }
            text(9, 212, "−4 s", pal.mutedInk, 8);
            text(165, 212, data.held ? "HELD" : "NOW", pal.mutedInk, 8, true);
        }
    }
};
