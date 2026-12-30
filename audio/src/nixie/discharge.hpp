#pragma once
#include "geometry.hpp"
#include <algorithm>
#include <cmath>

namespace nixie {
// V, mA, kOhm, nF, microseconds. The reference cold start is ~18 us at
// 200 V. Shape coefficients are sound design estimates, not measured curves.
struct Discharge {
    static constexpr int factor = 8;
    struct Controls {
        float drive, bias, ballast, capacitance, memory;
        int digit;
        float character = 0;
        bool rotated = false;
        int second = -1, third = -1;
        int gateMask = -1;
        float point = 0;
    };
    struct Block {
        float current[factor], voltage[factor], dry[factor];
        float mean = 0, light[11]{};
        bool strike = false, quench = false;
    };
    struct Path {
        bool burning = false;
        float conductance = 0, progress = 0, delay = 1;
    };
    // These states survive a gate falling, unlike the conductive path.
    struct Surface {
        float ions = 0, coverage = 0, center = .5f;
        float charge[zones]{}, visible[zones]{};
        float energy = 0, area = 0, peak = 0, drift = 0;
        bool fading = false;

        // Slower spatial envelope on equal lengths of wire. Distribute the
        // emitting length between the strike site and a second nucleus near
        // another electrode. Both grow until they meet. Local charge biases
        // subsequent ignition and persists independently of visual afterglow.
        void spread(float elapsed, float memory, float amount, float adjacent) {
            if (!fading && energy == 0)
                return;
            float fraction = energy > 0 ? std::min(1.f, area / energy) : 0.f;
            float decay = memory / (memory + elapsed);
            float eye = elapsed / (12500.f + elapsed);
            drift += (fraction - drift) * elapsed / (65000.f + elapsed);
            if (energy == 0) {
                peak = 0;
                fading = false;
                for (int j = 0; j < zones; ++j) {
                    charge[j] *= decay;
                    visible[j] *= 1.f - eye;
                    if (visible[j] < .0001f)
                        visible[j] = 0;
                    if (charge[j] < 1.e-6f)
                        charge[j] = 0;
                    peak = std::max(peak, charge[j]);
                    fading |= visible[j] > 0 || charge[j] > 0;
                }
                if (!fading)
                    drift = 0;
                return;
            }
            float a = std::clamp(center + amount * .32f * (drift - .5f), 0.f, 1.f);
            float b = std::abs(adjacent - a) > .32f ? adjacent : (a > .5f ? .16f : .84f);
            float width[zones];
            float lo = -1.f / zones, hi = 1.f;
            for (int j = 0; j < zones; ++j) {
                float x = (j + .5f) / zones;
                width[j] = std::min(std::abs(x - a), std::abs(x - b) * 1.3f + 1.f - amount * .94f) -
                           .05f * amount * charge[j];
            }
            // Find a common front radius conserving the available area.
            for (int pass = 0; pass < 9; ++pass) {
                float r = (lo + hi) * .5f, sum = 0;
                for (float distance : width)
                    sum += std::clamp((r - distance) * zones + .5f, 0.f, 1.f);
                if (sum < fraction * zones)
                    lo = r;
                else
                    hi = r;
            }
            float brightness = energy * 1.e3f / elapsed;
            float density = brightness / std::max(.05f, fraction);
            peak = 0;
            fading = false;
            for (int j = 0; j < zones; ++j) {
                float part = fraction >= .997f ? 1.f
                             : fraction <= 0   ? 0.f
                                               : std::clamp((hi - width[j]) * zones + .5f, 0.f, 1.f);
                float dose = part * density * elapsed / 180.f;
                charge[j] = (decay * charge[j] + dose) / (1.f + dose);
                peak = std::max(peak, charge[j]);
                visible[j] += eye * (part * std::min(1.f, density / 3.5f) - visible[j]);
                if (visible[j] < .0001f)
                    visible[j] = 0;
                if (charge[j] < 1.e-6f)
                    charge[j] = 0;
                fading |= visible[j] > 0 || charge[j] > 0;
            }
            energy = area = 0;
        }
    };
    Surface surfaces[10]{};
    float elapsed = 0;
    uint32_t noise = 0x7d13ac91u;
    float uniform() {
        // One independent draw per ignition attempt, never audio-rate hiss.
        noise ^= noise << 13;
        noise ^= noise >> 17;
        noise ^= noise << 5;
        return float(noise >> 8) * (1.f / 16777216.f);
    }
    static int shape(int d, bool rotated) { return d == 5 && rotated ? 10 : d; };
    struct Response {
        float knee, ignition, lag, rise, gain, holding, capacitance;
        Response() = default;
        Response(const Geometry& g, float amount) {
            // Centre and scale the IN-12 drawing in SVG units. Length is
            // a surface proxy for constant wire gauge. The centroid models
            // asymmetry relative to the mount, depth follows the anode.
            float area = amount * std::clamp((g.length - 400.f) / 180.f, -1.f, 1.f);
            float span = amount * std::clamp((g.width - 95.f) / 60.f, -1.f, 1.f);
            float offset = amount * std::clamp(g.vertical / 30.f, -1.f, 1.f);
            float front = amount * g.depth;
            knee = 139.f - 1.5f * area - .6f * front + offset;
            ignition = 170.f - 2 * area - 1.4f * front + 1.5f * offset;
            lag = 18.f * (1 - .35f * area - .2f * front + .12f * offset);
            rise = 4.f * (1 + .4f * area + .2f * span);
            gain = .5f * (1 + .65f * area + .1f * span);
            holding = .45f * (1 + .5f * area);
            capacitance = 1 + .4f * area + .25f * span + .15f * front;
        }
    };
    struct Cached {
        float amount = -1, fullCurrent = 0;
        Response response{};
    };
    Cached curves[11]{};
    Path paths[11]{};
    unsigned active = 0;
    float node = 0, gas = 0, previous = 0;

    Block step(float input, float sampleTime, const Controls& c, int steps = factor) {
        Block out{};
        steps = steps == 2 || steps == 4 ? steps : factor;
        input = std::isfinite(input) ? std::clamp(input, -12.f, 12.f) : 0.f;
        const float dt = sampleTime * (1.e6f / steps);
        const float leak = dt / (c.memory + dt);
        const float feed = 1.f / c.ballast;
        int digits[11]{}, count = 0;
        unsigned mask = 0;
        if (c.gateMask >= 0)
            mask = unsigned(c.gateMask) & 0x7ff;
        else
            for (int d : {c.digit, c.second, c.third})
                if (d >= 0 && d < 10)
                    mask |= 1u << d;
        // Decimal point has its own limited return. It contributes to
        // supply current and ionisation without competing for the digit node.
        float point = c.point;
        if ((mask & 1024u) && point <= 0)
            point = .5f / .7f;
        if (point > 0)
            mask |= 1024u;
        for (int d = 0; d < 10; ++d)
            if (mask & (1u << d))
                digits[count++] = d;
        // A held digit keeps its discharge even if the CV lanes are reordered.
        if (active != mask) {
            for (int d = 0; d < 11; ++d) {
                if ((active & ~mask) & (1u << d)) {
                    out.quench |= paths[d].burning;
                    paths[d] = {};
                }
            }
            active = mask;
        }
        std::array<Response, 11> response;
        float capacitance = 0;
        float priming[11]{}, seed[11]{}, fullCurrent[11]{}, effectiveGain[11]{};
        // Freeze the ion field for one host sample so the result does not
        // depend on which cathode we advance first within a substep.
        for (int k = 0; k < count; ++k) {
            int d = digits[k];
            int index = shape(d, c.rotated);
            const auto& g = geometry[index];
            auto& cache = curves[index];
            if (cache.amount != c.character) {
                cache.amount = c.character;
                cache.response = Response(g, c.character);
                cache.fullCurrent =
                    2.4f * (1.f + c.character * (std::clamp(g.length / 400.f, .65f, 1.2f) - 1.f));
            }
            response[k] = cache.response;
            fullCurrent[k] = cache.fullCurrent;
            if (c.character > 0) {
                float neighbor = 0, strongest = 0;
                seed[k] = .5f;
                for (int n = 0; n < 10; ++n) {
                    if (n == d || surfaces[n].ions == 0)
                        continue;
                    auto pair = g.neighbors[shape(n, c.rotated)];
                    float influence = surfaces[n].ions * pair.strength;
                    neighbor += influence;
                    if (influence > strongest) {
                        strongest = influence;
                        seed[k] = pair.location;
                    }
                }
                priming[k] = c.character * (.64f * surfaces[d].ions + .04f * surfaces[d].peak +
                                            .32f * std::min(1.f, neighbor));
                seed[k] = .5f + (seed[k] - .5f) * std::min(1.f, 3 * strongest);
            }
            capacitance += response[k].capacitance;
        }
        const float storage = c.capacitance * (count ? capacitance / count : 1.f) / dt;
        const float invSteps = 1.f / steps;
        // With the cathodes open the anode still follows the input through
        // the RC network. Keep the dry and voltage filter histories valid.
        if (mask == 0) {
            for (int j = 0; j < steps; ++j) {
                float x = previous + (input - previous) * ((j + 1.f) * invSteps);
                float supply = std::clamp(c.bias + c.drive * x, 0.f, 320.f);
                node = (storage * node + feed * supply) / (storage + feed);
                gas -= gas * leak;
                out.voltage[j] = node;
                out.dry[j] = x;
            }
            if (gas < 1.e-20f)
                gas = 0;
        } else {
            for (int j = 0; j < steps; ++j) {
                float x = previous + (input - previous) * ((j + 1.f) * invSteps);
                float supply = std::clamp(c.bias + c.drive * x, 0.f, 320.f);
                const float rhs = storage * node + feed * supply;
                const float denom = storage + feed;
                for (int k = 0; k < count; ++k) {
                    auto& p = paths[digits[k]];
                    const auto& r = response[k];
                    int d = digits[k];
                    float amount = c.character;
                    // A smaller emitting area presents less conductance. Leave
                    // a finite starting patch so a cold wire can strike.
                    float gain = r.gain;
                    gain *= 1.f - .62f * amount * (1.f - surfaces[d].coverage);
                    effectiveGain[k] = gain;
                    if (!p.burning) {
                        float over = node - (r.ignition - (22.f - amount * 3.f) * gas - 7.f * priming[k]);
                        if (over > 0) {
                            if (p.progress == 0 && amount > 0)
                                p.delay = 1.f + amount * (2.5f * uniform() - .88f);
                            else if (amount == 0)
                                p.delay = 1;
                            p.progress += dt * (1.f + 3.f * gas) * std::min(2.f, over / 30.f) *
                                          (1.f + .5f * priming[k]) / r.lag;
                            if (p.progress >= p.delay) {
                                if (surfaces[d].coverage < .01f && surfaces[d].ions < .05f)
                                    surfaces[d].center =
                                        std::clamp(seed[k] + amount * .65f * (uniform() - .5f), .05f, .95f);
                                p.burning = true;
                                out.strike = true;
                                p.progress = 0;
                            }
                        } else
                            p.progress = 0;
                    }
                    p.conductance += (float(p.burning) * gain - p.conductance) * dt / (dt + r.rise);
                    if (p.conductance < 1.e-20f)
                        p.conductance = 0;
                }
                // Shared anode, one ballast. Solve the implicit RC equation,
                // dropping reverse-biased paths until the active set is stable.
                node = rhs / denom;
                for (int pass = 0; pass < count; ++pass) {
                    float numerator = rhs, divisor = denom;
                    float highest = 0.f;
                    for (int k = 0; k < count; ++k) {
                        float knee = response[k].knee;
                        if (node > knee) {
                            highest = std::max(highest, knee);
                            float g = paths[digits[k]].conductance;
                            numerator += g * knee;
                            divisor += g;
                        }
                    }
                    node = numerator / divisor;
                    if (node >= highest)
                        break;
                }
                float ma = 0;
                for (int k = 0; k < count; ++k) {
                    auto& p = paths[digits[k]];
                    const auto& r = response[k];
                    float branch = p.conductance * std::max(0.f, node - r.knee);

                    {
                        auto& s = surfaces[digits[k]];

                        float target = std::min(1.f, branch / fullCurrent[k]);
                        s.coverage +=
                            (target - s.coverage) * dt / (dt + (target > s.coverage ? 85.f : 320.f));
                        if (s.coverage < 1.e-20f)
                            s.coverage = 0;
                    }
                    if (p.burning && p.conductance > .8f * effectiveGain[k] && branch < r.holding) {
                        p.burning = false;
                        out.quench = true;
                    }
                    ma += branch;
                    out.light[digits[k]] += branch * invSteps;
                }
                if (point > 0) {
                    auto& dot = paths[10];
                    if (!dot.burning && supply >= 160.f - 12.f * gas) {
                        dot.burning = true;
                        out.strike = true;
                    }
                    if (dot.burning && supply < 130.f) {
                        dot.burning = false;
                        out.quench = true;
                    }
                    float current =
                        dot.burning ? .7f * point * std::clamp((supply - 130.f) / 30.f, 0.f, 1.f) : 0.f;
                    out.light[10] += current * invSteps;
                    ma += current;
                }
                gas += (1.f - gas) * (ma * dt) / (100.f + ma * dt);
                gas -= gas * leak;
                if (gas < 1.e-20f)
                    gas = 0;
                out.current[j] = ma;
                out.voltage[j] = node;
                out.dry[j] = x;
                out.mean += ma * invSteps;
            }
        }
        const float us = dt * steps;
        elapsed += us;
        bool update = elapsed >= 500.f;
        for (int k = 0; k < count; ++k) {
            int d = digits[k];
            auto& surface = surfaces[d];
            float energy = out.light[d] * us * .001f;
            surface.energy += energy;
            surface.area += energy * surface.coverage;
            if (update)
                surface.spread(elapsed, c.memory, c.character, seed[k]);
        }
        for (int d = 0; d < 10; ++d) {
            auto& s = surfaces[d];
            if (update && !(mask & (1u << d)))
                s.spread(elapsed, c.memory, c.character, .5f);
            if (s.ions == 0 && s.coverage == 0 && out.light[d] == 0)
                continue;
            float charge = out.light[d] * us / 180.f;
            s.ions = (s.ions + charge) / (1.f + charge + us / c.memory);
            if (!(mask & (1u << d)))
                s.coverage *= 320.f / (320.f + us);
            if (s.ions < 1.e-20f)
                s.ions = 0;
            if (s.coverage < 1.e-20f)
                s.coverage = 0;
        }
        if (update)
            elapsed = 0;
        previous = input;
        return out;
    }
};
} // namespace nixie
