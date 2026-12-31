#pragma once
#include <rack.hpp>
#include <array>
#include <cmath>

namespace nixie {
inline constexpr int stack[] = {1, 6, 2, 7, 5, 0, 4, 9, 8, 3, 10};

// Equal arc intervals in SVG coordinates, shared by discharge and glow.
constexpr int intervals = 192;
constexpr int zones = 16;
struct Site {
    float x, y;
};
struct Coupling {
    float strength = 0, location = .5f;
};
struct Geometry {
    std::array<Site, intervals + 1> wire{};
    std::array<Coupling, 11> neighbors{};
    float length = 0, width = 0, vertical = 0, depth = 0;
};

// Populated once at plugin registration, before any engine thread can read it.
// Index 10 is the alternate five. The point has a separate current limit.
inline std::array<Geometry, 11> geometry{};

inline void measureCathodes(const std::string& path) {
    geometry = {};
    auto bytes = rack::system::readFile(path);
    rack::window::Svg svg;
    svg.loadString(std::string(bytes.begin(), bytes.end()));
    if (!svg.handle)
        throw rack::Exception("Invalid Nixie cathode artwork");
    for (auto* shape = svg.handle->shapes; shape; shape = shape->next) {
        int d = shape->id[1] - '0';
        if (shape->id[0] != 'd' || d < 0 || d > 9)
            continue;
        Geometry g;
        struct Sample {
            float distance, x, y;
        };
        std::vector<Sample> samples;
        float left = svg.handle->width, right = 0;
        // Arc-length weighting makes the centroid independent of how many
        // control points were used to draw a given section.
        for (auto* p = shape->paths; p; p = p->next) {
            float x = p->pts[0], y = p->pts[1];
            samples.push_back({g.length, x, y});
            for (int j = 0; j + 3 < p->npts; j += 3) {
                const auto* a = p->pts + 2 * j;
                for (int k = 1; k <= 64; ++k) {
                    float t = k / 64.f, u = 1 - t;
                    auto cubic = [&](int i) {
                        return u * u * u * a[i] + 3 * u * u * t * a[i + 2] + 3 * u * t * t * a[i + 4] +
                               t * t * t * a[i + 6];
                    };
                    float nx = cubic(0), ny = cubic(1);
                    float ds = std::hypot(nx - x, ny - y);
                    g.length += ds;
                    if (ds > 0)
                        samples.push_back({g.length, nx, ny});
                    g.vertical += ds * (ny + y) * .5f;
                    left = std::min({left, x, nx});
                    right = std::max({right, x, nx});
                    x = nx;
                    y = ny;
                }
            }
        }
        if (!(g.length > 0))
            throw rack::Exception("Empty Nixie cathode");
        size_t hi = 1;
        for (int i = 0; i <= intervals; ++i) {
            float target = g.length * (float(i) / intervals);
            while (hi + 1 < samples.size() && samples[hi].distance < target)
                ++hi;
            auto a = samples[hi - 1], b = samples[hi];
            float span = b.distance - a.distance;
            float t = span > 0 ? (target - a.distance) / span : 0.f;
            g.wire[i] = {a.x + t * (b.x - a.x), a.y + t * (b.y - a.y)};
        }
        g.width = right - left;
        g.vertical = g.vertical / g.length - svg.handle->height * .5f;
        geometry[d] = g;
    }
    for (int i = 0; i < 10; ++i) {
        if (!(geometry[stack[i]].length > 0))
            throw rack::Exception("Missing Nixie cathode");
        geometry[stack[i]].depth = (i - 4.5f) / 4.5f;
    }
    geometry[10] = geometry[2];
    geometry[10].vertical *= -1;
    geometry[10].depth = geometry[5].depth;
    for (auto& site : geometry[10].wire)
        site = {192 - site.x, 288 - site.y};
    // Average proximity to the other wire, with an estimated layer pitch.
    // The strongest overlap also biases where a fresh glow starts.
    for (auto& g : geometry)
        for (int j = 0; j < 11; ++j) {
            auto& other = geometry[j];
            if (&g == &other)
                continue;
            float z = 12.f * (g.depth - other.depth);
            auto& pair = g.neighbors[j];
            float best = 0;
            for (int i = 0; i < intervals; ++i) {
                auto a = g.wire[i];
                float nearest = 1.e6f;
                for (auto b : other.wire) {
                    float x = a.x - b.x, y = a.y - b.y;
                    nearest = std::min(nearest, x * x + y * y);
                }
                float weight = 144.f / (144.f + nearest + z * z);
                pair.strength += weight / intervals;
                if (weight > best) {
                    best = weight;
                    pair.location = float(i) / intervals;
                }
            }
        }
}
} // namespace nixie
