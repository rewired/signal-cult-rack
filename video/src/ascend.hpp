#pragma once

namespace video {

struct Ascend : VectorControls<12> {
    enum { VEL, HUE, WIDTH, SPEED, GLOW, BURST, BEND, TWIST, DEPTH, ANGLE, LOW, KEYS, PITCH, GATE, RESET_IN };
    enum { MODE = 24, RESPONSE, COLOR, KEYBOARD, GRID, BACKDROP };
    enum { CLASSIC, NEON, RIBBON, COMET, EMBERS, CRYSTAL, RAIN, RADIAL };
    inline static const std::vector<std::string> options[6] = {
        {"Classic", "Neon", "Ribbon", "Comet", "Embers", "Crystal", "Rain", "Radial"},
        {"Latch", "Live", "Trace"},
        {"Pitch", "Class", "Voice", "Hue CV"},
        {"Hidden", "Piano"},
        {"Grid off", "Octaves", "Notes"},
        {"Clear", "Black"}};
    Ascend()
        : VectorControls({{{"Velocity", 0, 1, .8f},
                           {"Hue", 0, 1, .48f},
                           {"Width", .05f, 2, .75f},
                           {"Speed", .15f, 2, .36f},
                           {"Glow", 0, 1, .45f},
                           {"Burst", 0, 1, .18f},
                           {"Bend", -1, 1, 0},
                           {"Twist", -180, 180, 0},
                           {"Perspective", 0, 1, 0},
                           {"Direction", -180, 180, 0},
                           {"Lowest MIDI note", 0, 127, 21},
                           {"Keys", 1, 128, 88}}},
                         false, false, true, {}, 6, 3) {
        const char* names[] = {"Style", "Response", "Color source", "Keyboard", "Grid", "Background"};
        for (int i = 0; i < 6; i++)
            configSwitch(MODE + i, 0, options[i].size() - 1, i == 3, names[i], options[i]);
        for (int i : {LOW, KEYS})
            paramQuantities[i]->snapEnabled = true;
        configInput(PITCH, "Pitch (1 V/oct, 0 V = C4)");
        configInput(GATE, "Note gate");
        configInput(RESET_IN, "Clear history");
        configOutput(0, "RGBA image");
        configOutput(1, "Note silhouette");
        configOutput(2, "Image alpha");
        configOutput(3, "Note vector scene");
    }
    int choice(int i) {
        return clamp(int(std::round(params[MODE + i].getValue())), 0, int(options[i].size()) - 1);
    }

    // Always publish both gate edges, even between two regular trace samples.
    // Readers never consume events, so simultaneous monitors can seek independently.
    using Values = std::array<float, 9>; // pitch plus eight voice controls
    struct Point {
        int64_t frame;
        uint64_t note;
        Values v;
        bool end;
    };
    struct Slot {
        std::atomic<int64_t> tag{-1}, frame{0};
        std::atomic<uint64_t> code{0};
        std::atomic<float> data[9]{};
        void put(int64_t index, const Point& p) {
            tag.store(-1, std::memory_order_relaxed);
            std::atomic_thread_fence(std::memory_order_release);
            frame.store(p.frame, std::memory_order_relaxed);
            code.store(2 * p.note + p.end, std::memory_order_relaxed);
            for (int i = 0; i < 9; i++)
                data[i].store(p.v[i], std::memory_order_relaxed);
            tag.store(index, std::memory_order_release);
        }
        bool get(int64_t index, Point& p) const {
            if (tag.load(std::memory_order_acquire) != index)
                return false;
            p.frame = frame.load(std::memory_order_relaxed);
            auto bits = code.load(std::memory_order_relaxed);
            p.note = bits >> 1;
            p.end = bits & 1;
            for (int i = 0; i < 9; i++)
                p.v[i] = data[i].load(std::memory_order_relaxed);
            std::atomic_thread_fence(std::memory_order_acquire);
            return tag.load(std::memory_order_relaxed) == index;
        }
    };
    static constexpr int capacity = 1024;
    struct Lane {
        sc::SchmittGate gate;
        Values held{};
        Slot events[capacity];
        int64_t written = 0;
        std::atomic<int64_t> first{0};
        uint64_t note = 0;
        std::atomic<int64_t> published{0};
    };
    Lane lanes[16];
    std::atomic<int64_t> now{-1}, cleared{-1};
    std::atomic<float> rate{0};
    std::atomic<bool> clearRequested{false};
    int countdown = 0;
    int64_t previous = -1;
    void onReset(const ResetEvent& e) override {
        StyledModule::onReset(e);
        clearRequested = true;
    }
    void process(const ProcessArgs& a) override {
        const bool previousReset = resetGate.isHigh();
        resetGate.process(inputs[RESET_IN].getNormalVoltage(0));
        const bool reset = resetGate.isHigh() && !previousReset;
        if (clearRequested.exchange(false) || reset || previous + 1 != a.frame ||
            rate.load() != a.sampleRate) {
            cleared = a.frame;
            rate = a.sampleRate;
            countdown = 0;
            for (auto& l : lanes) {
                l.gate.reset();
                l.first.store(l.written, std::memory_order_release);
            }
        }
        previous = a.frame;
        const bool tick = countdown-- <= 0;
        const bool capture =
            a.frame % CaptureClock::stride == 0 && CaptureClock::readers.load(std::memory_order_relaxed);
        if (tick)
            countdown = int(a.sampleRate / 60) - 1;
        if (tick || capture) {
            for (int i = 0; i < 12; i++) {
                connected[i].store(inputs[i].isConnected(), std::memory_order_relaxed);
                volts[i].store(inputs[i].getNormalVoltage(0), std::memory_order_relaxed);
                if (capture)
                    volts[i].sampleAt(a.frame);
            }
        }
        int count = std::max(inputs[PITCH].getChannels(), inputs[GATE].getChannels());
        auto voltage = [&](int port, int c) {
            auto& in = inputs[port];
            return c < in.getChannels() || in.getChannels() == 1 ? in.getPolyVoltage(c) : 0.f;
        };
        for (int c = 0; c < 16; c++) {
            auto& l = lanes[c];
            bool was = l.gate.isHigh();
            l.gate.process(!reset && c < count ? voltage(GATE, c) : 0);
            bool high = l.gate.isHigh();
            if (was == high && (!high || !tick))
                continue;
            if (high && (!was || choice(1) != 0)) {
                Values v{};
                for (int i = 0; i < 8; i++) {
                    float cv = clamp(voltage(i, c) * .1f, -1.f, 1.f);
                    auto& s = specs[i];
                    v[i] =
                        s.low + (s.high - s.low) * clamp(base(i) + cv * params[12 + i].getValue(), 0.f, 1.f);
                }
                v[8] = 60 + 12 * voltage(PITCH, c);
                l.held = v;
            }
            if (!was)
                ++l.note;
            l.events[l.written % capacity].put(l.written, {a.frame, l.note, l.held, !high});
            l.published.store(++l.written, std::memory_order_release);
        }
        now.store(a.frame, std::memory_order_release);
    }
};

// Reuse a small shape library across every note, spark and key in a frame.
struct AscendArt {
    using Color = scv::Color;
    using XY = scv::Vec;
    enum { BOX, DOT, GEM, FACET };
    struct Item {
        size_t shape;
        scv::Transform t;
        Color color;
    };
    std::vector<Item> background, halo, notes, sparks, keys;
    static void add(std::vector<Item>& layer, size_t shape, XY p, double w, double h, Color color,
                    double angle = 0) {
        if (w <= 0 || h <= 0 || color.a <= 0)
            return;
        scv::Transform t;
        // The layout uses screen coordinates. VEC and the OpenGL surface use Y up.
        t.position = {p.x, -p.y};
        t.scale = {w, -h};
        t.radians = -angle;
        layer.push_back({shape, t, color});
    }
    scv::Scene scene(bool image) const {
        scv::Topology topology;
        topology.library = {scv::rectangle(1, 1), scv::circle(1), scv::regularPolygon(1, 4),
                            scv::regularPolygon(1, 3)};
        std::vector<scv::Style> styles;
        std::vector<scv::Transform> poses;
        auto append = [&](const std::vector<Item>& items, size_t maxCount) {
            const size_t limit = std::min(items.size(), maxCount);
            for (size_t idx = 0; idx < limit; ++idx) {
                const auto& item = items[idx];
                topology.rows.push_back({poses.size() + 1, item.shape});
                scv::Style s;
                s.fill = item.color;
                styles.push_back(s);
                poses.push_back(item.t);
            }
        };
        const size_t budget = scv::maxRows;
        const size_t bgCount = image ? std::min(background.size(), budget) : 0;
        const size_t noteCount = std::min(notes.size(), budget - bgCount);
        const size_t keyCount = image ? std::min(keys.size(), budget - bgCount - noteCount) : 0;
        const size_t spare = budget - bgCount - noteCount - keyCount;
        const size_t sparkCount = image ? std::min(sparks.size(), spare) : 0;
        const size_t haloCount = image ? std::min(halo.size(), spare - sparkCount) : 0;
        if (image) {
            append(background, bgCount);
            append(halo, haloCount);
        }
        append(notes, noteCount);
        if (image) {
            append(sparks, sparkCount);
            append(keys, keyCount);
        }
        return scv::Scene(std::move(topology), 0, std::move(styles)).transform([&](size_t i) {
            return poses[i];
        });
    }
};

struct AscendPaint : AscendArt {
    using A = Ascend;
    using Values = A::Values;
    using Point = A::Point;
    int mode, low, count, colorMode;
    double aspect, unit, start, depth, angle;
    bool piano;
    std::array<Color, 128> lit{};
    static constexpr double tau = 6.283185307179586;
    static bool accidental(int pitch) { return (0x54a >> (pitch % 12)) & 1; }
    AscendPaint(A& m, Size size) {
        mode = m.choice(0);
        colorMode = m.choice(2);
        low = int(std::round(m.value(A::LOW)));
        count = std::min(128 - low, int(std::round(m.value(A::KEYS))));
        aspect = double(size.width) / size.height;
        unit = 2 * aspect / count;
        depth = m.value(A::DEPTH);
        angle = m.value(A::ANGLE) * tau / 360;
        piano = m.choice(3) != 0;
        start = piano ? .79 : 1.;
        for (auto& c : lit)
            c.a = 0;
        if (m.choice(5))
            add(background, BOX, {0, 0}, aspect, 1, {0, 0, 0, 1});
        int grid = m.choice(4);
        for (int i = 0; grid && i < count; i++) {
            bool octave = (low + i) % 12 == 0;
            if (!octave && grid == 1)
                continue;
            auto a = position(i + .5, 0), b = position(i + .5, 1);
            bar(background, a, b, octave ? .0014 : .0007, {.53f, .68f, .84f, octave ? .32f : .12f});
        }
    }
    XY position(double key, double d) const {
        if (mode == A::RADIAL) {
            double theta = tau * key / count + angle;
            double r = (.09 + .91 * d) * std::min(1., aspect);
            return {sin(theta) * r, -cos(theta) * r};
        }
        double sign = mode == A::RAIN ? -1 : 1;
        return {(key * unit - aspect) * (1 - depth * d) + sin(angle) * d * (start + 1),
                sign * (start - cos(angle) * d * (start + 1))};
    }
    void keyboard() {
        if (!piano)
            return;
        for (int black = 0; black < 2; black++)
            for (int i = 0; i < count; i++) {
                int k = i + low;
                if (accidental(k) != bool(black))
                    continue;
                double left = i, right = i + 1;
                if (!black) {
                    if (i && accidental(k - 1))
                        left -= .5;
                    if (i + 1 < count && accidental(k + 1))
                        right += .5;
                }
                double w = black ? .38 : (right - left) * .485;
                Color c = lit[k].a > 0 ? lit[k]
                                       : (black ? Color{.022f, .027f, .045f, 1} : Color{.78f, .83f, .9f, 1});
                if (mode == A::RADIAL) {
                    double t = tau * (left + right) * .5 / count + angle;
                    double r = std::min(1., aspect) * .09;
                    double h = black ? .17 : .32;
                    add(keys, BOX, {r * (1 - h) * sin(t), -r * (1 - h) * cos(t)}, r * w * tau / count * .76,
                        r * h, c, t);
                } else {
                    double h = black ? .066 : .105;
                    add(keys, BOX,
                        {(left + right) * .5 * unit - aspect, (start + h) * (mode == A::RAIN ? -1 : 1)},
                        w * unit, h, c);
                }
            }
    }
    static void bar(std::vector<Item>& layer, XY a, XY b, double w, Color c) {
        double x = b.x - a.x, y = b.y - a.y;
        add(layer, BOX, {(a.x + b.x) * .5, (a.y + b.y) * .5}, w, .5 * std::hypot(x, y) + .0005, c,
            atan2(-x, y));
    }
    Color tint(const Values& v, int ch) const {
        double h = v[A::HUE];
        if (colorMode == 0)
            h += (v[8] - low) / count * .72;
        if (colorMode == 1)
            h += v[8] / 12;
        if (colorMode == 2)
            h += ch * .618034;
        auto rgb = [&](double shift) {
            double f = h + shift;
            double x = std::abs(6 * (f - floor(f)) - 3);
            return float((.13 + .87 * std::clamp(x - 1., 0., 1.)) * (.15 + .85 * v[A::VEL]));
        };
        return {rgb(0), rgb(2. / 3), rgb(1. / 3), 1};
    }
    void note(const std::vector<Point>& points, int ch, int64_t now, double rate, bool trace) {
        // Newest sample first. Integrate speed backwards so adjacent sections meet.
        auto& latest = points.front();
        bool held = !latest.end;
        double age = held ? 0 : (now - latest.frame) / rate;
        double d = age * latest.v[A::SPEED];
        if (d > 1.2)
            return;
        int pitch = int(std::round(latest.v[8]));
        if (!trace && (pitch < low || pitch >= low + count))
            return;
        if (held && pitch >= low && pitch < low + count)
            lit[pitch] = tint(latest.v, ch);
        auto point = [&](const Values& v, double dist) {
            double key = v[8] - low + .5 + v[A::BEND] * count * .22;
            if (mode == A::RIBBON)
                key += .9 * sin(16 * dist + ch);
            return position(key, dist);
        };
        auto last = point(latest.v, d);
        int64_t cursor = held ? now : latest.frame;
        bool firstSection = true;
        bool curved = trace || mode == A::RIBBON || mode == A::COMET || mode == A::EMBERS;
        for (size_t i = 0; i < points.size() && d <= 1.2; i++) {
            if (!curved && i + 1 != points.size())
                continue;
            auto& p = points[i];
            auto& v = trace ? p.v : latest.v;
            double step = (cursor - p.frame) / rate * v[A::SPEED];
            if (step <= 0 && i + 1 < points.size())
                continue;
            if (mode == A::CRYSTAL && i + 1 < points.size() && step < .043) {
                continue;
            }
            cursor = p.frame;
            d += step;
            auto next = point(v, d);
            if (v[8] < low - .5 || v[8] >= low + count - .5) {
                last = next;
                continue;
            }
            auto c = tint(v, ch);
            double w = std::min(unit * .5, .12) * v[A::WIDTH] * std::max(.08, 1 - d * depth);
            if (mode == A::RADIAL)
                w = std::min(w, (.1 + d) * tau / count * .42);
            double twist = v[A::TWIST] * tau / 360;
            double x = next.x - last.x, y = next.y - last.y;
            double a = atan2(-x, y) + twist, h = std::max(.001, .5 * std::hypot(x, y));
            XY mid{(last.x + next.x) * .5, (last.y + next.y) * .5};
            if (mode == A::COMET) {
                w *= .15 + .85 * std::exp(-double(points.size() - i - 1) * .065);
                c.a = float(std::min(1., w * 4 / unit));
            }
            if (mode == A::EMBERS) {
                for (int j = 0; j < 3; j++) {
                    double r = scv::randomUnit(p.frame, j + ch * 3) - .5;
                    add(notes, DOT, {mid.x + r * w * (2 + 10 * d), mid.y + r * .04}, w * .13, w * .27, c,
                        a + r);
                }
            } else if (mode == A::NEON) {
                for (double side : {-1., 1.})
                    add(notes, BOX, {mid.x + side * w * cos(a), mid.y + side * w * sin(a)}, w * .1, h + .001,
                        c, a);
                if (firstSection)
                    add(notes, BOX, last, w, w * .1, c, a);
                if (i + 1 == points.size())
                    add(notes, BOX, next, w, w * .1, c, a);
            } else if (mode == A::CRYSTAL) {
                add(notes, GEM, mid, w * 1.35, h + w, c, a);
                add(notes, FACET, mid, w * .65, h * .86, {1, 1, 1, .42f}, a);
            } else {
                add(notes, BOX, mid, w, h + .0006, c, a);
                double cap = mode == A::COMET ? 1.6 : 1;
                if (!curved || i + 1 == points.size() || mode == A::RIBBON)
                    add(notes, DOT, {mid.x - h * sin(a), mid.y + h * cos(a)}, w * cap, w * cap, c);
                if (firstSection)
                    add(notes, DOT, {mid.x + h * sin(a), mid.y - h * cos(a)}, w, w, c);
            }
            for (int j = 1; j <= 4 && v[A::GLOW] > 0; j++) {
                auto glow = c;
                glow.a *= v[A::GLOW] * .24f * (5 - j) / 4 * float(h / (h + w * j * .48));
                if (mode == A::NEON) {
                    for (double side : {-1., 1.})
                        add(halo, BOX, {mid.x + side * w * cos(a), mid.y + side * w * sin(a)}, w * j * .35,
                            h + w * j * .48, glow, a);
                } else
                    add(halo, mode == A::EMBERS ? DOT : BOX, mid, w * (1 + j * .68), h + w * j * .48, glow,
                        a);
            }
            firstSection = false;
            last = next;
        }
        auto& onset = points.back();
        double t = (now - onset.frame) / rate;
        if (t < .78 && onset.v[8] >= low - .5 && onset.v[8] < low + count - .5) {
            auto& v = onset.v;
            auto c = tint(v, ch);
            for (int j = 0; j < int(40 * v[A::BURST] * v[A::VEL]); j++) {
                double r = scv::randomUnit(onset.note, j + ch * 47);
                auto pos = point(v, t * (.22 + .67 * r));
                pos.x += sin(j * 3.86) * t * .22;
                c.a = float(1 - t / .78);
                add(sparks, DOT, pos, .0015 + .003 * r, .004 + .005 * r, c, j);
            }
        }
    }
};

struct AscendState : VectorState {
    static constexpr int outputCount = 4;
    VectorRenderState raster;
    std::shared_ptr<const scv::Scene> geometry, image;
    std::unique_ptr<AscendPaint> art;
    uint64_t version = 0, pictureVersion = 0;
    double at = NAN;
    Size preparedSize{};
    const char* error = nullptr;
    void resetVideo() override {
        at = NAN;
        geometry.reset();
        image.reset();
        art.reset();
    }
    void releaseState() override {
        resetVideo();
        raster.releaseState();
        VectorState::releaseState();
    }
    void prepare(Ascend& m, Size size) {
        using A = Ascend;
        image.reset();
        geometry.reset();
        error = nullptr;
        version = contentVersion();
        pictureVersion = contentVersion();
        art = std::make_unique<AscendPaint>(m, size);
        int64_t now = m.now.load(std::memory_order_acquire);
        if (CaptureClock::sample >= 0)
            now = std::min(now, CaptureClock::sample);
        const double rate = m.rate.load();
        const auto cleared = m.cleared.load();
        const auto cutoff = std::max(cleared, now - int64_t(9 * rate));
        std::vector<A::Point> points;
        for (int ch = 0; ch < 16 && rate > 0; ch++) {
            auto& l = m.lanes[ch];
            auto head = l.published.load(std::memory_order_acquire);
            const auto first = l.first.load(std::memory_order_acquire);
            for (int64_t j = head - 1; j >= first; j--) {
                A::Point p;
                if (head - j > A::capacity || !l.events[j % A::capacity].get(j, p)) {
                    error = "Pitch Halo history overflow";
                    return;
                }
                if (p.frame > now)
                    continue;
                if (p.frame < cutoff)
                    break;
                if (!points.empty() && p.note != points.back().note) {
                    art->note(points, ch, now, rate, m.choice(1) == 2);
                    points.clear();
                }
                points.push_back(p);
            }
            if (!points.empty())
                art->note(points, ch, now, rate, m.choice(1) == 2);
            points.clear();
        }
        art->keyboard();
    }
    Frame evaluateVector(const RenderContext& context, int output, const scv::Scene*) override {
        auto size = context.format.canvas({1280, 720});
        if (at != context.time || !art || !(preparedSize == size)) {
            preparedSize = size;
            prepare(*static_cast<Ascend*>(module), size);
            at = context.time;
        }
        if (error)
            return {{}, error};
        bool picture = output == 0 || output == 2;
        auto& scene = picture ? image : geometry;
        if (!scene)
            scene = std::make_shared<const scv::Scene>(art->scene(picture));
        if (output == 3)
            return {{}, nullptr, version, scene};
        ScopedGlState guard;
        raster.sourceVersion = picture ? pictureVersion : version;
        if (!raster.ensurePrograms() || !raster.renderWorkSurface(*scene, size, 1, 1, 1, 1) ||
            !raster.resolveSurface(targets[output], size, output != 0))
            return {{}, "Pitch Halo rasterization failed"};
        return {targets[output].texture, nullptr, contentVersion()};
    }
};

struct AscendPanel : EvaluationPanel<VectorPanel, AscendState> {
    using Adapter = EvaluationPanel<VectorPanel, AscendState>;
    explicit AscendPanel(Ascend* m) : Adapter(m, "Pitch Halo", 27) {
        using A = Ascend;
        const char* labels[] = {"VEL",  "HUE",   "WIDTH",       "SPEED",     "GLOW",     "BURST",
                                "BEND", "TWIST", "PERSPECTIVE", "DIRECTION", "LOW NOTE", "KEYS"};
        for (int col = 0; col < 2; col++) {
            float left = 201 * col;
            controlBank(left + inset, 180, 6, col ? "PATH / RANGE" : "LIGHT / MOTION");
            for (int row = 0; row < 6; row++) {
                int i = 6 * col + row;
                float y = rowY(row), x = left + 174;
                auto* in = createInputCentered<CvPort>({left + 31, y}, m, i);
                addInput(in);
                auto knobs = sc::ui::addCvKnobPair(
                    *this, {x, y}, m, i, 12 + i,
                    [m, i] { return m ? m->visual(i) : sc::ui::CvKnobVisualState{}; }, accent);
                registerCvRow(in, x, knobs);
                addChild(new Caption({left + 49, y}, labels[i], NVG_ALIGN_LEFT));
            }
        }
        const char* names[] = {"STYLE", "RESPONSE", "COLORS", "KEYS", "GRID", "CANVAS"};
        for (int i = 0; i < 6; i++) {
            float x = 12 + 201 * (i / 3), y = 227 + 28 * (i % 3);
            if (i % 3 == 2) {
                x = 128;
                y = 285 + (i / 3) * 28;
            } else
                addChild(new Caption({x, y + 12}, names[i], NVG_ALIGN_LEFT));
            selectionButton(
                *this, {i % 3 == 2 ? x : x + 73, y}, {i % 3 == 2 ? 126.f : 107.f, 24},
                [m, i] { return A::options[i][m ? m->choice(i) : int(i == 3)]; },
                [m, i] {
                    if (!m)
                        return;
                    auto* menu = createMenu();
                    int64_t id = m->id;
                    for (int j = 0; j < int(A::options[i].size()); j++) {
                        menu->addChild(createCheckMenuItem(
                            A::options[i][j], "",
                            [id, i, j] {
                                auto* a = sc::findModule<A>(id);
                                return a && a->choice(i) == j;
                            },
                            [id, i, j] {
                                if (auto* a = sc::findModule<A>(id)) {
                                    auto* action = new history::ParamChange;
                                    action->name = "change Pitch Halo setting";
                                    action->moduleId = id;
                                    action->paramId = A::MODE + i;
                                    action->oldValue = a->params[A::MODE + i].getValue();
                                    action->newValue = j;
                                    a->getParamQuantity(A::MODE + i)->setValue(j);
                                    APP->history->push(action);
                                }
                            }));
                    }
                });
        }
        inputSection(3);
        signalIn(A::PITCH, 0, "V/OCT");
        signalIn(A::GATE, 1, "GATE");
        signalIn(A::RESET_IN, 2, "RST");
        outputSection(4);
        videoOutput(0, 0, 4, "IMAGE");
        videoOutput(1, 1, 4, "MASK", VideoKind::Mask);
        videoOutput(2, 2, 4, "ALPHA", VideoKind::Channel);
        videoOutput(3, 3, 4, "VEC", VideoKind::Vector);
    }
};

} // namespace video
