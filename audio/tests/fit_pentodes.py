"""Reproduce the two pentode fits. Python 3, SciPy, NumPy. See pentodes.md."""
import argparse
import hashlib
import io
from pathlib import Path
import re
from urllib.request import urlopen
import zipfile

import numpy as np
from scipy.optimize import least_squares

URL = 'https://www.dos4ever.com/uTracer3/EL84_Vs_300V.zip'


def el84(path):
    raw = Path(path).read_bytes() if path else urlopen(URL, timeout=15).read()
    with zipfile.ZipFile(io.BytesIO(raw)) as z:
        data = z.read('EL84_Vs_300V.utd')
    assert hashlib.sha256(data).hexdigest() == '7e020d3fe08c4054bb18eac0d1c20059b4b199df5924c37e0ff2daaa6bcd4827'
    rows = np.loadtxt(io.BytesIO(data), skiprows=1)
    return rows[:, [5, 4, 6, 2, 3]]


def el34():
    # Philips Jan 1969 p.6. Rounded manual readings, Ua, Ug1, Ug2, Ia, Ig2.
    rows = []
    for s, voltages, curves in [
        (250, [20, 50, 100, 150, 200, 250, 350, 450], [
            (0, 144, 210, 250, 264, 271, 275),
            (-5, 92, 141, 175, 188, 195, 199, 205),
            (-10, 48, 76, 108, 121, 126, 130, 137, 142),
            (-15, 25, 33, 54, 62, 65, 68, 73, 78),
            (-20, 14, 14, 22, 28, 29, 32, 34, 37),
            (-25, 8, 4, 7, 11, 12, 12, 13, 14)]),
        (360, [20, 50, 100, 150, 200, 300, 450, 600], [
            (0, 215, 332, 405, 443, 460),
            (-4, 151, 261, 330, 361, 377),
            (-8, 101, 182, 248, 276, 291, 310),
            (-12, 78, 118, 177, 205, 221, 239, 249),
            (-16, 73, 87, 124, 151, 164, 179, 189, 199),
            (-20, 42, 48, 77, 102, 113, 124, 132, 143),
            (-24, 34, 32, 44, 64, 74, 81, 87, 95),
            (-28, 18, 19, 28, 39, 45, 50, 55, 59),
            (-32, 14, 10, 17, 23, 26, 29, 33, 36)])]:
        for g, *currents in curves:
            rows.extend([a, g, s, ia, np.nan] for a, ia in zip(voltages, currents))
    # p.5 transfer curves, with p.2 DC anchor added separately.
    rows.extend([[250, -20, 250, 30, 4], [250, -15, 250, 77, 13],
                 [250, -10, 250, 137, 20], [250, -7, 250, 177, 24],
                 [350, -35, 375, 22, 4], [350, -30, 375, 46, 7],
                 [350, -25, 375, 85, 13], [350, -20, 375, 137, 19],
                 [400, -40, 425, 26, 4], [400, -35, 425, 53, 7],
                 [400, -30, 425, 89, 14], [400, -25, 425, 146, 21]])
    return np.array(rows)


def model(p, a, g, s):
    mu, bias, soft, gain, slope, k0, k1, roll, width, ratio, decline, surge, wide, flatten, shoulder, trim = p
    x = s / mu + g + bias + trim/(1 + ((g+.054*s)/6)**2)
    u = .5 * (x + np.sqrt(x*x + soft*soft))
    emit = gain * u * np.sqrt(u) * s/(s + 1) * (1 + flatten*u)/(1 + .04*u)
    t = a / (k0 + k1*u)
    knee = 1 / (1 + t*(t + roll))
    v = a / (width * s + 1)
    wing = 1 / (1 + v*v)
    ia = emit * (1-knee) * (1-wide*wing) * (1 + slope*(a-s)/(1+u+slope*s))
    ig = emit * (ratio / (1 + decline*a) + surge*knee + shoulder*wing)
    return ia, ig


def fit(rows, anchor, initial):
    a0, g0, s0, ia0, ig0, gm, rp = anchor
    a, g, s, ia, ig = rows.T
    valid = np.isfinite(ig)
    train = (np.arange(len(a)) % 5) != 0

    def loss(p):
        ya, yg = model(p, a, g, s)
        da, dg = model(p, a0, g0, s0)
        trans = (model(p, a0, g0+.01, s0)[0] - da) * 100
        ri = model(p, a0+1, g0, s0)[0] - da
        return np.r_[(ya-ia)[train] / ((2 if ia0 < 60 else 5) + .02*ia[train]),
                     ((yg-ig)/(1 + .03*ig))[valid & train],
                     3*(da-ia0), 10*(dg-ig0), 2*(trans-gm), 260*(ri-1/rp)]
    bounds = ([8, -8, .2, .5, 0, .1, 0, .1, .02, .05, 0, .15, .001, 0, 0, -1.5],
              [26, 8, 12, 14, .008, 40, 4, 10, .6, .3, .003, 1, .5, .5, .25, 2])

    def stats(p):
        ya, yg = model(p, a, g, s)
        rms = lambda y: np.sqrt(np.nanmean(y**2))
        for test in (train, ~train):
            print(test.sum(), 'Ia/Ig2 RMS mA', rms((ya-ia)[test]), rms((yg-ig)[test]))
    stats(initial)
    p = least_squares(loss, initial, bounds=bounds, x_scale='jac', max_nfev=500).x
    stats(p)
    print('fit', ', '.join(f'{v:.10g}' for v in p))
    print('anchor', model(p, a0, g0, s0))
    assert np.sqrt(np.mean((model(p, a, g, s)[0] - ia)[~train]**2)) < (2 if ia0 < 60 else 14)
    assert np.sqrt(np.nanmean((model(p, a, g, s)[1] - ig)[~train]**2)) < (1 if ia0 < 60 else 3.5)
    # Check the shipped rounded parameters on the whole sample set.
    header = (Path(__file__).resolve().parents[1] / 'src/tubes/pentodes.hpp').read_text()
    fit = re.findall(r'Fit fit\{([^}]+)\}', header)[0 if ia0 < 60 else 1]
    rounded = np.array([float(x) for x in fit.split(',')])
    for y_fit, y_shipped in zip(model(p, a, g, s), model(rounded, a, g, s)):
        assert np.max(np.abs(y_fit - y_shipped)) < .1
    return rounded



def single(p, g, load, rms):
    # Ideal midband transformer, fixed grid bias and stiff 250 V supply.
    phase = np.arange(512) * (2*np.pi / 512)
    grid = g + rms*np.sqrt(2)*np.sin(phase)
    lo, hi = 0, 1000
    for _ in range(18):
        center = (lo + hi) / 2
        l, h = np.zeros_like(phase), np.full_like(phase, 1000)
        for _ in range(24):
            a = (l+h) / 2
            mask = a + load*.001*model(p, a, grid, 250)[0] < center
            l, h = np.where(mask, a, l), np.where(mask, h, a)
        if a.mean() < 250:
            lo = center
        else:
            hi = center
    ia, ig = model(p, a, grid, 250)
    spec = np.abs(np.fft.rfft(a))/len(a)
    out = 2 * spec[1]**2 / load
    thd = 100 * np.linalg.norm(spec[2:]) / spec[1]
    print(load, 'Ia Ig2 P1 THD H2 H3', ia.mean(), ig.mean(), out, thd, *(100*spec[2:4]/spec[1]))
    return np.array([ia.mean(), ig.mean(), out, thd, *(100*spec[2:4]/spec[1])])

if __name__ == '__main__':
    args = argparse.ArgumentParser()
    args.add_argument('--zip')
    args = args.parse_args()
    p84 = fit(el84(args.zip), (250, -7.3, 250, 48, 5.5, 11.3, 38),
              [19, 0, 2, 3.4, .003, 1, .8, 1, .25, .14, .0006, .5, .15, .04, .15, 0])
    p34 = fit(el34(), (250, -13.5, 250, 100, 14.9, 12.5, 17),
              [11, 0, 4, 3.2, .004, 4, 1, 1, .25, .15, .0001, .6, .15, .04, .08, 0])
    a = single(p84, -7.3, 5200, 4.3)
    b = single(p84, -7.3, 4500, 4.4)
    c = single(p34, -13.5, 2000, 8.7)
    for values, expected, tolerance in [
        (a, [49.5, 10.8, 5.7, 10, 2, 9.5], [3, .5, .3, 1, 2, 1]),
        (b, [50.6, 10, 5.7, 10, 5, 8], [4, .5, .4, 1, 2.5, 1]),
        (c[2:4], [11, 10], [2, 1]),
    ]:
        assert np.all(np.abs(values - expected) < tolerance)
    print('EL34 PP idle', model(p34,332.5,-22.49,341.7))
