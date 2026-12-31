#pragma once
#include "engine.hpp"
#include <sc/trajectory.hpp>
#include <atomic>

namespace strangepact {
enum View { Dual, Overlay, Spatial };
enum Axis { XY, XZ, YZ };
enum DisplayControl { History, Persistence, Zoom, Rotation, Tilt, DisplayCount };
struct ViewSettings {
    int view = Dual, axis = XZ;
    float scale(float aspect) const {
        return std::exp2(4 * control[Zoom] - 2) * std::min(1.f, aspect * (view == Dual ? .5f : 1.f));
    }
    float angle() const { return (control[Rotation] - .5f) * 6.2831853f; }
    float control[DisplayCount] = {.52f, .65f, .5f, .5f, 2.f / 3.f};
};

// Single writer, independent readers. Each coordinate triplet is one atomic
// word. The publication counter protects a pair and invalidates pre-reset data.
class Trajectory {
    static constexpr unsigned capacity = 16384;
    static_assert(std::atomic<uint64_t>::is_always_lock_free);
    using Word = std::atomic<uint64_t>;
    std::array<std::array<Word, 2>, capacity> samples{};
    Word published{0};
    uint32_t sequence = 0;
    unsigned valid = 0, skip = 0;
    float rate = 0;
    static uint64_t pack(Point p) {
        auto channel = [](float v) { return uint64_t((soft(v) + 1) * 32767.f + .5f); };
        return channel(p.x) | (channel(p.y) << 16) | (channel(p.z) << 32);
    }
    static Point unpack(uint64_t xyz) {
        auto channel = [&](int bit) { return float((xyz >> bit) & 65535) / 32767.f - 1; };
        return {channel(0), channel(16), channel(32)};
    }

  public:
    void reset() {
        valid = skip = 0;
        published.store(uint64_t(sequence) << 32, std::memory_order_release);
    }
    void push(const Engine& core, float sampleRate) {
        if (rate != sampleRate) {
            reset();
            rate = sampleRate;
        }
        if (skip) {
            --skip;
            return;
        }
        unsigned stride = unsigned(std::ceil(rate / 48000.f));
        skip = stride - 1;
        for (int i = 0; i < 2; ++i)
            samples[sequence % capacity][i].store(pack(core.voice[i].pos), std::memory_order_relaxed);
        ++sequence;
        valid = std::min(capacity, valid + 1);
        uint64_t hz = uint64_t(rate / stride + .5f);
        published.store((uint64_t(sequence) << 32) | (hz << 16) | valid, std::memory_order_release);
    }
    bool latest(Point& a, Point& b) const {
        auto cursor = published.load(std::memory_order_acquire);
        if (!(cursor & 65535))
            return false;
        auto& p = samples[(unsigned(cursor >> 32) - 1) % capacity];
        a = unpack(p[0].load(std::memory_order_relaxed));
        b = unpack(p[1].load(std::memory_order_relaxed));
        return true;
    }
    void project(std::vector<sc::ui::TracePath>& traces, const ViewSettings& s, float aspect) const {
        const auto cursor = published.load(std::memory_order_acquire);
        unsigned end = cursor >> 32;
        float rate = float((cursor >> 16) & 65535);
        float seconds = .005f + .245f * s.control[History] * s.control[History];
        unsigned count = std::min(unsigned(cursor & 65535), unsigned(rate * seconds));
        unsigned stride = std::max(1u, (count + 4095) / 4096);
        float angle = s.angle();
        float sn = std::sin(angle), cs = std::cos(angle);
        float tilt = (s.control[Tilt] - .5f) * 3.14159265f;
        float st = std::sin(tilt), ct = std::cos(tilt);
        bool dual = s.view == Dual;
        float zoom = s.scale(aspect);
        float decay = std::exp2(5 - 6 * s.control[Persistence]);
        traces.resize(2);
        for (int i = 0; i < 2; ++i) {
            auto& line = traces[i];
            line.color =
                sc::displayAccent(sc::productAccent(i ? sc::ProductId::Video : sc::ProductId::Audio));
            line.label = i ? "B" : "A";
            line.left = dual ? float(i - 1) : -1;
            line.right = dual ? float(i) : 1;
            line.points.clear();
            float offset = (line.left + line.right) * .5f;
            for (unsigned age = count ? (count - 1) / stride * stride : 0; count; age -= stride) {
                auto p = unpack(samples[(end - 1 - age) % capacity][i].load(std::memory_order_relaxed));
                float a = s.axis == YZ ? p.y : p.x, b = s.axis == XY ? p.y : p.z,
                      c = s.axis == XY   ? p.z
                          : s.axis == YZ ? p.x
                                         : p.y;
                float x, y, depth = 1;
                if (s.view == Spatial) {
                    x = a * cs - c * sn;
                    float z = a * sn + c * cs;
                    y = ct * b - st * z;
                    depth = 1.f / (1.25f - .32f * (st * b + ct * z));
                } else {
                    x = a * cs - b * sn;
                    y = a * sn + b * cs;
                }
                float brightness = std::exp2(-decay * age / count);
                line.points.push_back({offset + zoom * x * depth / aspect, zoom * y * depth, brightness});
                if (!age)
                    break;
            }
        }
        // At least 4k spare slots keep ordinary concurrent appends harmless.
        auto now = published.load(std::memory_order_acquire);
        unsigned added = unsigned(now >> 32) - end;
        if (added > capacity - count || (now & 65535) < count + added)
            for (auto& line : traces)
                line.points.clear();
    }
};
} // namespace strangepact
