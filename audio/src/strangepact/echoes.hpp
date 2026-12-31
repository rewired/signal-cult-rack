#pragma once
#include "scars.hpp"

namespace strangepact {
// Pitch is a rate reference (0 V = C4), not a pitch detector for chaotic audio.
struct EchoMemory {
    static constexpr int side = ScarField::side, length = 16384, trail = 16;
    static constexpr float c4 = 8.03136f;
    struct Note {
        uint64_t tick = 0, stamp = 0;
        float pitch = 0, fold = 0, energy = 0, dx = 0, dy = 0;
    };
    struct Part {
        Note recalled;
        Point last{};
        float amount = 0, pulse = 0, age = 0, density = 0, pitch = 0;
        uint64_t next = 0;
        bool inside = false;
    };
    // Only the DSP touches the archive. Publish short fragments for the two renderers.
    struct Flash {
        std::atomic<uint64_t> start{0};
        std::array<std::atomic<unsigned>, trail> cells{};
    } flash[2];
    Note archive[2][side * side]{};
    unsigned short path[2][length]{};
    Part part[2];
    uint64_t tick = 0, first = 1, nextNote = 0, firstVisible = 1;
    std::atomic<uint64_t> published{0};
    double elapsed = 0;
    bool active = false, recording = false;
    void reset() {
        firstVisible = first = tick + 1;
        nextNote = 0;
        part[0] = part[1] = {};
        elapsed = 0;
        active = recording = false;
        for (auto& f : flash)
            f.start.store(0, std::memory_order_release);
        published.store(0, std::memory_order_release);
    }
    static int quantize(int n, int root, int scale) {
        constexpr int masks[] = {0xfff, 0xab5, 0x5ad, 0x295, 0x4a9};
        auto ok = [&](int k) { return masks[scale] & (1 << ((k - root + 120) % 12)); };
        for (int d = 0; d <= 6; ++d) {
            if (ok(n - d))
                return n - d;
            if (ok(n + d))
                return n + d;
        }
        return n;
    }
    static float base(const Settings& s, int i) { return 16 * s.p[i * Width + Rate] - 4 + s.pitch[i] - c4; }
    void tune(const Settings& s, const Point* pos, int root, int scale, float bind) {
        float x = pos[0].x - pos[1].x, y = pos[0].y - pos[1].y, z = pos[0].z - pos[1].z;
        float distance = std::sqrt(x * x + y * y + z * z);
        float dx = part[0].last.x - part[1].last.x, dy = part[0].last.y - part[1].last.y;
        float alignment = 0;
        for (int i = 0; i < 2; ++i) {
            auto& p = part[i];
            auto& r = p.recalled;
            float v = clamp(base(s, i), -4.f, 3.f) + .55f * pos[i].y + .32f * pos[i].z;
            p.pitch = v + p.amount * (r.pitch - v);
        }
        auto motion = [&](int i) { return Point{pos[i].x - part[i].last.x, pos[i].y - part[i].last.y, 0}; };
        Point a = motion(0), b = motion(1);
        alignment =
            (a.x * b.x + a.y * b.y) / std::sqrt((a.x * a.x + a.y * a.y) * (b.x * b.x + b.y * b.y) + 1e-12f);
        int interval = distance < .22f                            ? 0
                       : alignment > .86f                         ? 12
                       : alignment < -.65f                        ? 6
                       : x * x + y * y > dx * dx + dy * dy + .18f ? 1
                       : distance < .9f                           ? 4
                                                                  : 7;
        int n = quantize(int(std::round(12 * part[0].pitch)), root, scale);
        float independent = 12 * part[1].pitch;
        int other = quantize(int(std::round(independent + bind * (n + interval - independent))), root, scale);
        part[0].pitch = clamp(n / 12.f, -5.f, 5.f);
        part[1].pitch = clamp(other / 12.f, -5.f, 5.f);
        nextNote = tick + 160;
    }
    template <class Visible>
    void process(Settings& s, const Engine& engine, const ScarField& scars, float dt, bool write, float depth,
                 float bind, int root, int scale, Visible visible) {
        if (recording != write)
            reset();
        recording = write;
        elapsed += dt;
        for (auto& p : part)
            p.pulse = std::max(0.f, p.pulse - dt);
        if (!active || elapsed >= .001) {
            elapsed -= std::min(.001, elapsed);
            active = true;
            ++tick;
            bool draw = write && depth > 0 && visible();
            if (!draw)
                firstVisible = tick + 1;
            Point pos[2];
            int cell[2]{};
            bool update = tick >= nextNote;
            uint64_t now = write ? scars.published.load(std::memory_order_relaxed) : 0;
            for (int i = 0; i < 2; ++i) {
                auto v = engine.voice[i].pos;
                pos[i] = {soft(v.x), soft(v.y), soft(v.z)};
                if (!write)
                    continue;
                auto& p = part[i];
                auto axis = [](float v) { return clamp(int((v + 1) * (.5f * side)), 0, side - 1); };
                int k = cell[i] = axis(pos[i].x) + side * axis(pos[i].y);
                auto ink = scars.read(k, now);
                p.density = 5 * (ink.a + ink.b);
                p.amount = depth > 0 ? p.amount * .994f : 0.f;
                const auto& note = archive[1 - i][k];
                uint64_t age = tick - note.tick;
                bool hit =
                    note.tick >= first && age >= 40 && age < length && now - note.stamp < 4 * ScarField::unit;
                if (hit && !p.inside && tick >= p.next) {
                    p.next = tick + 180;
                    p.age = std::min(10.f, float(age) * .001f);
                    p.pulse = .001f;
                    p.recalled = note;
                    p.amount = depth * std::exp2(-float(now - note.stamp) / ScarField::unit);
                    update = update || depth > 0;
                    if (draw) {
                        auto& f = flash[i];
                        for (int j = 0; j < trail; ++j) {
                            auto t = note.tick + j;
                            f.cells[j].store(note.tick >= firstVisible ? path[1 - i][t % length] : k,
                                             std::memory_order_relaxed);
                        }
                        f.start.store(tick, std::memory_order_release);
                    }
                }
                p.inside = hit;
            }
            if (update)
                tune(s, pos, root, scale, bind);
            for (int i = 0; i < 2; ++i) {
                auto& p = part[i];
                if (write) {
                    if (draw)
                        path[i][tick % length] = cell[i];
                    auto& n = archive[i][cell[i]];
                    if (n.tick < first || tick - n.tick >= 120) {
                        float v = base(s, i);
                        v += p.amount * (p.recalled.pitch - v);
                        v += bind * (p.pitch - v);
                        n = {tick,
                             now,
                             clamp(v, -5.f, 5.f),
                             s.p[i * Width + Fold],
                             s.p[i * Width + Energy],
                             pos[i].x - p.last.x,
                             pos[i].y - p.last.y};
                    }
                }
                p.last = pos[i];
            }
            if (draw)
                published.store(tick, std::memory_order_release);
        }
        for (int i = 0; i < 2; ++i) {
            auto& p = part[i];
            auto& n = p.recalled;
            float v = base(s, i);
            if (p.amount > 0) {
                auto* k = s.p + i * Width;
                k[Fold] += p.amount * (n.fold - k[Fold]);
                k[Energy] += p.amount * (n.energy - k[Energy]);
                s.in[i] += 3 * p.amount * (n.dx + n.dy);
                v += p.amount * (n.pitch - v);
                if (p.amount < .00001f)
                    p.amount = 0;
            }
            if (bind > 0 || p.amount > 0)
                s.pitch[i] += v - base(s, i) + bind * (p.pitch - v);
        }
    }
};
} // namespace strangepact
