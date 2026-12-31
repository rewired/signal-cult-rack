"""Calibrate the beam tetrode models using SciPy. All currents here are mA."""

from pathlib import Path
import numpy as np
from scipy.optimize import least_squares, brentq

# Hand-read from GE ET-1914 pp. 3, 5 and Genalex KT88 issue 5 pp. 6, 7.
# (screen, grid, plate sweep, anode mA, screen mA or None)
v = [25, 50, 100, 150, 250, 400]
k = [50, 100, 200, 300, 400, 500]
v6 = [
    (250, 0, v, [87, 98, 103, 108, 112, 115], None),
    (250, -5, v, [70, 76, 80, 82, 84, 85], None),
    (250, -10, v, [41, 46, 52, 55, 57, 58], None),
    (250, -15, v, [28, 29, 33, 35, 36, 37], None),
    (250, -20, v, [17, 16, 20, 22, 23, 24], None),
    (250, -25, v, [7, 7, 9, 11, 12, 12], None),
    (250, -30, v, [4, 3, 4, 4, 4, 4], None),
    (
        250,
        0,
        [10, 15, 20, 30, 50, 100, 150, 200, 300],
        None,
        [64, 46, 33, 23, 19, 16, 13, 12, 10.5],
    ),
    (250, -10, [10, 25, 50, 100, 150, 250], None, [26, 14, 14, 11, 8, 5]),
]
for s, ia, ig in [
    (100, [34, 15, 4], [1.8, 0.7, 0.1]),
    (150, [56, 32, 13], [4, 2.3, 0.7]),
    (200, [84, 55, 31], [7, 4.9, 2.5]),
    (250, [112, 82, 56], [10.8, 8.5, 6]),
]:
    v6.append((s, [0, -5, -10], [250] * 3, ia, ig))

kt = [
    (100, -2, k[:4], [73, 78, 83, 86], None),
    (100, -6, k[:5], [35, 39, 43, 46, 48], None),
    (100, -10, k[:5], [12, 15, 17, 19, 20], None),
    (150, 0, [25, 50, 100, 150], [142, 165, 181, 190], None),
    (150, -4, k[:4], [117, 125, 131, 135], None),
    (150, -8, k[:4], [74, 81, 89, 93], None),
    (150, -12, k[:5], [38, 45, 50, 54, 57], None),
    (150, -16, k, [16, 20, 25, 29, 30, 32], None),
    (200, 0, [20, 30, 50, 100, 200, 250], [177, 225, 258, 276, 285, 289], None),
    (200, -4, k[:4], [193, 210, 223, 232], None),
    (200, -8, k[:5], [139, 154, 165, 172, 178], None),
    (200, -12, k[:5], [88, 98, 109, 119, 125], None),
    (200, -16, k[:5], [45, 52, 62, 72, 79], None),
    (200, -20, k, [20, 28, 36, 40, 43, 45], None),
    (300, 0, [15, 25, 35, 50, 70], [133, 213, 287, 351, 394], None),
    (300, -5, k[:5], [311, 323, 345, 361, 374], None),
    (300, -10, k[:5], [234, 250, 266, 278, 291], None),
    (300, -15, k, [163, 178, 193, 204, 213, 222], None),
    (300, -20, k, [116, 128, 141, 153, 162, 169], None),
    (300, -25, k, [82, 91, 104, 115, 124, 131], None),
    (300, -30, k, [45, 53, 67, 78, 85, 94], None),
    (300, -35, k, [20, 23, 31, 43, 53, 60], None),
    (300, -40, k, [5, 5, 10, 15, 20, 24], None),
    (
        300,
        0,
        [5, 10, 15, 20, 30, 50, 100, 150, 200, 250, 300],
        None,
        [239, 177, 122, 102, 93, 87, 72, 64, 55, 48, 42],
    ),
    (200, 0, [5, 15, 25, 50, 100, 150, 200], None, [125, 85, 62, 46, 30, 24, 21]),
    (100, 0, [10, 25, 50, 100, 200], None, [38, 25, 13, 7, 5]),
]


# ia, ig targets from tabulated idle currents and small signal slopes.
def law(x, a, g, s):
    (
        scale,
        mu,
        offset,
        early,
        roll,
        soft,
        knee,
        floor,
        slope,
        tail,
        width,
        cap,
        length,
        eta,
        theta,
        delta,
    ) = x
    # Positive, softened effective drive and bounded beam knee
    u = (
        s
        + offset
        + mu * g
        + early * a * s / (s + a * roll + 1.0)
        + eta * g * g / (s + 100 - 10 * g)
        + theta * 250 * s / (s + 250)
        - theta * s / 2
    )
    t = 0.5 * (u + np.sqrt(u * u + soft * soft))
    base = scale * t * t * 0.001 * s / ((s + 20) ** 1.5 * (1 + delta * t / (s + 20)))
    v = knee * t + 1.0
    z = a / np.sqrt(np.sqrt(a**4 + v**4))
    q = t / (s + 20)
    ratio = (
        floor
        + slope * (0.68 - q) ** 2
        + tail / (1 + (a / (width * t + 1)) ** 2)
        + cap / (1 + (a / (length * t + 1)) ** 4)
    )
    return base * z, base * ratio


def fit(name, rows, point, gm, rp, pushpull, hold=()):
    print(name)
    a0, g0, s0, i0, j0 = point
    arr = np.hstack(
        [
            np.array(
                np.broadcast_arrays(
                    a, g, s, np.nan if ia is None else ia, np.nan if ig is None else ig
                ),
                dtype=float,
            )
            for s, g, a, ia, ig in rows
        ]
    )
    a, g, s, ia, ig = arr

    def objective(x):
        i, j = law(x, a, g, s)
        i1, j1 = law(x, a0, g0, s0)
        m = (law(x, a0, g0 + 0.001, s0)[0] - i1) * 1000
        r = (law(x, a0 + 0.01, g0, s0)[0] - i1) * 100
        i2, j2 = law(x, *pushpull[:3])
        return np.r_[
            (i2 - pushpull[3]) / 0.4,
            (j2 - pushpull[4]) / 0.1,
            np.nan_to_num((i - ia) / (2 + 0.035 * ia)),
            np.nan_to_num((j - ig) / (0.45 + 0.07 * ig)),
            (i1 - i0) / (0.005 * i0),
            (j1 - j0) / (0.015 * j0),
            (m - gm) / (0.02 * gm),
            (rp * r - 1) / 0.06,
        ]

    x = [30, 8, 2, 0.1, 0.5, 20, 0.14, 0.02, 0.02, 0.1, 0.4, 0.6, 0.05, 10, 0, 0.2]
    bounds = (
        [1, 4, -40, 0.001, 0.01, 0.5, 0.005, 0.001, 0, 0, 0.03, 0, 0.003, -15, -1, 0],
        [500, 20, 40, 0.5, 5, 50, 0.4, 0.3, 0.3, 0.6, 3, 0.65, 0.25, 65, 0.7, 4],
    )
    print("before", np.linalg.norm(objective(x)))
    x = least_squares(objective, x, bounds=bounds, max_nfev=500).x
    print("after", np.linalg.norm(objective(x)))
    print(", ".join("%.11g" % p for p in x))
    # Re-run the numerical comparisons with the exact deployed coefficients.
    header = (Path(__file__).resolve().parents[1] / "src/tubes/beams.hpp").read_text()
    params = header.split(name + "(")[1].split("model{")[1].split("}")[0]
    deployed = np.fromstring(params, sep=",")
    assert (
        len(deployed) == 16
        and np.linalg.norm(objective(deployed)) <= np.linalg.norm(objective(x)) * 1.03
    )
    x = deployed
    for p, r in zip(law(x, a, g, s), [ia, ig]):
        print("rms, worst", np.sqrt(np.nanmean((p - r) ** 2)), np.nanmax(np.abs(p - r)))
    print("pp", law(x, *pushpull[:3]))
    print("nominal", law(x, *point[:3]))
    for h in hold:
        print("held out", h, law(x, *h[:3]))
    return x


def bench(x, a, g, s, r, peak, pp):
    phase = np.arange(1024) * np.pi / 512
    v = peak * np.sin(phase)

    def currents(y, idle):
        i, j = law(x, a - y, g + v, s)
        z = law(x, a + y, g - v, s)[0] if pp else idle
        return i, j, (i - z) * r / (4 if pp else 1)

    def solve(idle):
        lo, hi = -a, a
        for _ in range(50):
            y = (lo + hi) * 0.5
            i, j, u = currents(y, idle)
            lo, hi = np.where(u > y, y, lo), np.where(u > y, hi, y)
        return y

    # In a transformer-coupled SE stage choose mean current to keep
    # the average winding voltage zero, using an outer scalar solve.
    idle = 0 if pp else brentq(lambda dc: solve(dc).mean(), 0, 200)
    y = solve(idle)
    i, j, u = currents(y, idle)
    assert np.max(np.abs(y - u)) < 1e-7 and abs(y.mean()) < 1e-7
    spectrum = np.abs(np.fft.rfft(y))
    print(
        "bench: %.2f mA, %.2f mA, %.3f W %.2f %% THD"
        % (
            i.mean(),
            j.mean(),
            np.mean(y * y) * (4 if pp else 1) / (1000 * r),
            np.linalg.norm(spectrum[2:]) / spectrum[1] * 100,
        )
    )


if __name__ == "__main__":
    A = fit(
        "V6V6GT",
        v6,
        (250, -12.5, 250, 45, 4.5),
        4.1,
        50,
        (285, -19, 285, 35, 2),
        [(180, -8.5, 180, 29, 3), (315, -13, 225, 34, 2.2)],
    )
    B = fit("KT88", kt, (250, -15, 250, 140, 3), 11.5, 12, (552, -34, 300, 60, 1.7))
    bench(A, 250, -12.5, 250, 5, 12.5, False)
    bench(A, 285, -19, 285, 8, 19, True)
    bench(B, 552, -34, 300, 4.5, 33.5, True)
