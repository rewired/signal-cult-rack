#include "../../src/ampcone/cone.hpp"
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

using namespace cone;
constexpr double tau = 6.283185307179586;

template <int F> void bench(int fs) {
    std::vector<double> input(fs);
    for (int n = 0; n < fs; ++n)
        input[n] = 18 * std::sin(tau * 82 * n / fs) + 4 * std::sin(tau * 2317 * n / fs);
    Speaker<F> driver(fs, {});
    std::vector<double> times;
    double sum = 0;
    for (int pass = -2; pass < 21; ++pass) {
        const auto start = std::chrono::steady_clock::now();
        for (int j = 0; j < 4; ++j)
            for (double u : input)
                sum += driver.process(u);
        const auto end = std::chrono::steady_clock::now();
        if (pass >= 0)
            times.push_back(std::chrono::duration<double, std::nano>(end - start).count() / (4 * fs));
    }
    if (!std::isfinite(sum) || sum == 0)
        throw std::runtime_error("invalid benchmark");
    std::sort(times.begin(), times.end());
    std::cout << fs << ',' << F << ',' << times[10] << ',' << times[19] << ','
              << times[10] * fs / 1e7 << ',' << sum << '\n';
}

template <int F> void render(int fs, Driver p, const char *src, const char *dst) {
    std::ifstream in(src, std::ios::binary);
    std::ofstream out(dst, std::ios::binary);
    out.exceptions(std::ios::failbit | std::ios::badbit);
    Speaker<F> driver(fs, p);
    double u;
    while (in.read(reinterpret_cast<char *>(&u), sizeof u)) {
        const double y = driver.process(u);
        const double row[] = {y, driver.x, driver.v, driver.acceleration, driver.temperature, driver.power};
        for (double value : row)
            if (!std::isfinite(value))
                throw std::runtime_error("nonfinite state");
        out.write(reinterpret_cast<const char *>(row), sizeof row);
    }
    if (!in.eof() || in.gcount())
        throw std::runtime_error("bad input");
    out.close();
}

int main(int argc, char **argv) {
    if (argc == 1) {
        std::cout << "Hz,factor,median_ns,p95_ns,core_percent,checksum\n";
        for (int fs : {44100, 48000, 96000}) {
            bench<1>(fs);
            bench<2>(fs);
        }
        return 0;
    }
    if (argc != 11)
        return 2;
    const int fs = std::stoi(argv[1]);
    Driver p;
    p.nonlinear = std::stod(argv[3]);
    p.breakup = std::stod(argv[4]);
    p.heat = std::stod(argv[5]);
    p.thermalSeconds = std::stod(argv[6]);
    p.mass = std::stod(argv[7]);
    p.asymmetry = std::stod(argv[8]);
    if (std::stoi(argv[2]) == 2)
        render<2>(fs, p, argv[9], argv[10]);
    else
        render<1>(fs, p, argv[9], argv[10]);
}
