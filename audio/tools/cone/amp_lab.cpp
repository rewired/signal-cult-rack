#include "../../src/ampcone/amp.hpp"
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace cone;
struct Rig {
    Amp amp;
    Speaker<2> cone;
    double source = 0;
    Rig(int fs, AmpSettings settings, Driver d) : amp(fs, settings), cone(fs, d) {}
    double process(double u) {
        source = amp.process(u, cone.power);
        return cone.process(source);
    }
};

template <class Process> void bench(int fs, const char *path, Process tick) {
    std::vector<double> samples(fs), times;
    for (int n = 0; n < fs; ++n) {
        const double t = 6.283185307179586 * n / fs;
        samples[n] = .75 * std::sin(82 * t) + .2 * std::sin(2317 * t);
    }
    double sum = 0;
    for (int pass = -2; pass < 21; ++pass) {
        const auto start = std::chrono::steady_clock::now();
        for (int j = 0; j < 4; ++j)
            for (double u : samples)
                sum += tick(u);
        const auto end = std::chrono::steady_clock::now();
        if (pass >= 0)
            times.push_back(std::chrono::duration<double, std::nano>(end - start).count() / (4 * fs));
    }
    if (!std::isfinite(sum) || sum == 0)
        throw std::runtime_error("invalid benchmark");
    std::sort(times.begin(), times.end());
    std::cout << fs << ',' << path << ',' << times[10] << ',' << times[19] << ','
              << times[10] * fs / 1e7 << ',' << sum << '\n';
}

int main(int argc, char **argv) {
    if (argc == 1) {
        std::cout << "Hz,path,median_ns,p95_ns,core_percent,checksum\n";
        for (int fs : {44100, 48000, 96000}) {
            Driver d;
            d.sourceOhms = 1.5;
            Amp amp(fs, {});
            Rig rig(fs, {}, d);
            bench(fs, "amp", [&](double u) { return amp.process(u, 10); });
            bench(fs, "rig", [&](double u) { return rig.process(u); });
        }
        return 0;
    }
    if (argc != 10)
        return 2;
    const int fs = std::stoi(argv[1]);
    AmpSettings settings;
    settings.drive = std::stod(argv[2]);
    settings.master = std::stod(argv[3]);
    settings.sag = std::stod(argv[4]);
    Driver d;
    d.sourceOhms = std::stod(argv[5]);
    d.nonlinear = std::stod(argv[6]);
    d.heat = std::stod(argv[7]);
    Rig rig(fs, settings, d);
    std::ifstream in(argv[8], std::ios::binary);
    std::ofstream out(argv[9], std::ios::binary);
    out.exceptions(std::ios::failbit | std::ios::badbit);
    double u;
    while (in.read(reinterpret_cast<char *>(&u), sizeof u)) {
        const double y = rig.process(u);
        const double row[] = {rig.amp.pre, rig.source, y, rig.cone.x, rig.cone.power, rig.amp.supply};
        for (double value : row)
            if (!std::isfinite(value))
                throw std::runtime_error("nonfinite state");
        out.write(reinterpret_cast<const char *>(row), sizeof row);
    }
    if (!in.eof() || in.gcount())
        throw std::runtime_error("bad input");
    out.close();
}
