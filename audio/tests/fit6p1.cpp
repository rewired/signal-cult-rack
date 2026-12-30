// Offline midband approximation. The transient bench validates the result.
#include "../src/tubes/basic.hpp"
#include "../src/tubes/surface.hpp"
using namespace tubes;
#ifdef _WIN32
#define EXPORT __declspec(dllexport)
#else
#define EXPORT
#endif
extern "C" EXPORT void sweep(const double* c, double bias, double pinch, double idss,
                             int count, const double* cases, double* out) {
    Follower fet{pinch, idss};
    double w = bias / 3.3, rg = 33e3 + 10e3 * w * (1 - w);
    constexpr int n = 32;
    for (int k = 0; k < count; ++k, cases += 3, out += n) {
        double rail = cases[0], load = cases[1], input = cases[2];
        double gate[n], p[n], g[n], q[n]{}, mean = bias - .2, post = 0;
        for (int i = 0; i < n; ++i) {
            gate[i] = rail * .5 + input * std::sqrt(2.) * std::sin(i * 6.283185307179586 / n);
            p[i] = rail * .5;
        }
        // Iterate the mean charge on C3, retaining the grid current load on Q1.
        for (int pass = 0; pass < 9; ++pass) {
            double avg = 0, err = 0, sum = 0;
            for (int i = 0; i < n; ++i) {
                g[i] = fet.source(gate[i], rail, 1.e-4, -q[i]);
                avg += g[i] / n;
            }
            for (int i = 0; i < n; ++i) {
                g[i] += mean - avg;
                double x = p[i], lo = 0, hi = rail;
                for (int step = 0; step < 12; ++step) {
                    auto a = Surface::read(c, x, g[i]);
                    double e = x + load * a.plate - rail;
                    if (std::abs(e) < 1e-10)
                        break;
                    double derivative = (Surface::read(c, x + 1.e-5, g[i]).plate - a.plate) * 1.e5;
                    (e < 0 ? lo : hi) = x;
                    x -= e / (1 + load * std::max(0., derivative));
                    if (x < lo || x > hi)
                        x = (lo + hi) / 2;
                }
                p[i] = x;
                q[i] = Surface::read(c, x, g[i]).grid + (g[i] - bias) / rg;
                err += q[i] / n;
                out[i] = fet.source(x, rail, .00011, post * .00001);
                sum += out[i] / n;
            }
            post = sum;
            mean -= err * rg * .52;
        }
    }
}
