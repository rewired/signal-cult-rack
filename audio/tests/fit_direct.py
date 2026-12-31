"""Fit and check the WE 300B A1 model. Run from audio with NumPy and SciPy."""
from pathlib import Path
import subprocess
import sys
import tempfile

import numpy as np
from scipy.optimize import least_squares


# Western Electric 300A/300B, p. 4, with AC filament reference.
# Operating points (plate V, grid V, mA) and full-swing tests
# (plate V, grid V, load kOhm, W, H2 dBc, H3 dBc).
dc = np.array([
    [200, -42, 30], [200, -39, 40], [200, -37, 50],
    [250, -55, 30], [250, -52, 40], [250, -50, 50], [250, -48, 60], [250, -45, 80],
    [300, -65, 40], [300, -63, 50], [300, -61, 60], [300, -58, 80],
    [350, -76, 50], [350, -74, 60], [350, -71, 80],
    [400, -91, 40], [400, -89, 50], [400, -87, 60], [400, -84, 80],
    [450, -104, 40], [450, -102, 50], [450, -100, 60], [450, -97, 80]
], dtype=float)
ac = np.array([
    [250, -48, 2, 4.7, -26, -38], [250, -48, 2.7, 4.1, -30, -45],
    [300, -63, 2, 7.2, -21, -29], [300, -61, 2.4, 6.6, -26, -37],
    [300, -61, 3.4, 5.6, -30, -44], [300, -58, 1.7, 7.5, -26, -37],
    [350, -74, 2, 10.2, -21, -30], [350, -74, 3, 8.3, -26, -38],
    [350, -74, 4, 7, -30, -44],
    [400, -89, 3, 11.5, -21, -31], [400, -87, 3.5, 10.5, -26, -38],
    [400, -87, 5, 8.3, -30, -46], [450, -100, 4, 12.5, -26, -38],
    [450, -100, 5.5, 10.1, -30, -44],
    # Further validation rows outside the optimization.
    [200, -42, 2, 3, -20, -31], [200, -39, 2.5, 2.6, -26, -38],
    [200, -37, 2.5, 2.5, -30, -45], [250, -55, 2, 4.9, -18, -27],
    [250, -55, 4.5, 3.2, -27, -40], [250, -52, 3, 4, -26, -36],
    [250, -50, 2.5, 4.4, -26, -39], [250, -45, 1.5, 5, -26, -41],
    [300, -65, 2.5, 6.7, -20, -30], [300, -63, 3, 6.1, -26, -37],
    [350, -76, 3.6, 7.8, -26, -38], [350, -76, 5, 6.2, -30, -45],
    [350, -71, 2.2, 9.6, -26, -39], [400, -91, 5, 8.4, -26, -37],
    [400, -89, 4, 9.4, -25, -38], [400, -84, 2.5, 12.5, -25, -37],
    [450, -104, 6, 9.5, -26, -38], [450, -102, 5, 10.7, -27, -39],
    [450, -102, 6.5, 9, -30, -45], [450, -97, 2, 17.8, -21, -30],
    [450, -97, 3, 14.6, -26, -37], [450, -97, 4.5, 11.5, -31, -45]
])
train = (dc[:, 0] != 350) & (dc[:, 0] < 450)
fit = np.zeros(len(ac), dtype=bool)
fit[[0, 1, 2, 3, 4, 5, 9, 10, 11]] = True
seed = np.array([3.85, 0., .87, 8., 0., 0.])
shipped = np.array([3.92385025, -1.91133509, 1.04728159, 85.49423667, .38397793, 1.99286111])


def law(x, a, g):
    mu, bias, scale, k, slope, beta = x
    d = (a - 300.) / 300.
    v = g + a / mu + bias + beta * d**2
    y = .5 * (v + np.sqrt(v*v + k * (1 + slope * d)**2))
    return scale * y * np.sqrt(y) * a / (a + 2.)


def slopes(x):
    gm = (law(x, 300, -60.999) - law(x, 300, -61.001)) / .002
    rp = 20 / (law(x, 300.01, -61) - law(x, 299.99, -61))
    return gm, rp


def sweep(x, rows, n=128):
    # Mid-band ideal transformer, mean plate voltage = supply.
    a0, g0, load = rows[:, :3].T[:, :, None]
    g = g0 * (1 - np.cos(np.arange(n) * (2 * np.pi / n)))
    a = a0 - 3 * (g - g0)
    for _ in range(12):
        i = law(x, a, g)
        residual = a - a0 + load * (i - i.mean(axis=1, keepdims=True))
        if np.max(np.abs(residual)) < 1e-8:
            break
        # Eliminate mean current from the Newton correction.
        di = (law(x, a + .001, g) - i) / .001
        w = 1 / (1 + load * di)
        step = (residual + load * (di * w * residual).sum(axis=1, keepdims=True)
                / w.sum(axis=1, keepdims=True)) * w
        a -= step
    else:
        raise ArithmeticError("load line failed to settle")
    h = np.abs(np.fft.rfft(a, axis=1)[:, 1:4]) * (2 / n)
    return np.column_stack((h[:, 0]**2 / (2000 * load[:, 0]),
                            20 * np.log10(h[:, 1:] / h[:, :1])))


def cost(x):
    a, g, i = dc[train].T
    gm, rp = slopes(x)
    err = (sweep(x, ac[fit]) - ac[fit, 3:]) / [.25, 1.5, 2.]
    return np.r_[(law(x, a, g) - i) / 2., (gm - 5.5) / .08, (rp - 700) / 12,
                 (law(x, 300, -61) - 60) / .7, err.ravel()]


def verify_header(x):
    """Compile the shipped curve and check grid, plate and current units."""
    src = r"""
#include "direct.hpp"
#include <cstdio>
int main() {
    for (double g : {NAN, INFINITY, -INFINITY}) {
        if (tubes::V300B(350, g, 0)[0] || tubes::V300B(g, -74, 0)[0])
            return 1;
    }
    for (int a = 0; a <= 1200; a += 5)
        for (int g = -300; g <= 40; ++g) {
            auto i = tubes::V300B(a, g, 0);
            if (i[1] != 0. || i != tubes::V300B(a, g, 500))
                return 2;
            std::printf("%.14g\n", i[0] * 1000.);
        }
}
"""
    audio = Path(__file__).resolve().parents[1]
    with tempfile.TemporaryDirectory() as d:
        exe = Path(d) / "direct-test.exe"
        subprocess.run(["g++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-O3",
                        "-I", str(audio / "src/tubes"), "-x", "c++", "-", "-o", str(exe)],
                       input=src, text=True, check=True)
        values = subprocess.check_output([str(exe)], text=True)
    actual = np.fromstring(values, sep=" ").reshape(241, 341)
    wanted = law(x, np.arange(0, 1201, 5)[:, None], np.arange(-300, 41))
    np.testing.assert_allclose(actual, wanted, rtol=1e-10, atol=1e-8)
    assert np.all(np.diff(actual, axis=0) >= 0) and np.all(np.diff(actual, axis=1) >= 0)
    print("C++ curve matches on", actual.size, "points")


def rms(err):
    return np.sqrt(np.mean(err**2, axis=0))


if __name__ == "__main__":
    result = least_squares(cost, seed, bounds=([3, -10, .1, .01, -.3, 0.], [5, 10, 4, 280, .75, 4.]))
    assert result.success
    print("Evaluations", result.nfev, "refitted parameters", result.x)
    # Solver termination can differ by platform. Report the exact shipped curve.
    assert np.linalg.norm(cost(shipped)) <= np.linalg.norm(result.fun) * 1.001
    x = shipped
    gm, rp = slopes(x)
    print(f"300 V: {gm:.4f} mS, {rp:.2f} ohm, {law(x, 300, -61):.3f} mA")
    print(f"350 V: {law(x, 350, -74):.3f} mA")
    for label, p in (("initial", seed), ("shipped", x)):
        a, g, i = dc.T
        dc_error = law(p, a, g) - i
        y = sweep(p, ac, 2048)
        error = y - ac[:, 3:]
        print(label, "DC RMS mA, fit / held out", rms(dc_error[train]), rms(dc_error[~train]))
        print(label, "AC RMS W, dB, dB, fit / held out", rms(error[fit]), rms(error[~fit]))
    assert rms(dc_error[~train]) < 1.8
    assert np.all(rms(error[~fit]) < [.22, .8, 2.])
    print("Held out: Ua Ug load(kOhm), WE (W H2 H3), simulation (W H2 H3)")
    print(np.round(np.column_stack((ac[~fit], y[~fit])), 2))
    if "--check-header" in sys.argv:
        verify_header(x)
