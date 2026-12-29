"""Run from the lab directory after building out/cone."""
import base64
import csv
import subprocess
import sys
from pathlib import Path

import numpy as np
from scipy import signal
from scipy.io import wavfile

out = Path("out")
exe = out / ("cone.exe" if sys.platform == "win32" else "cone")
fs = 48000
tau = 2*np.pi


def render(u, factor=2, nonlinear=1, modes=1, heat=0, seconds=12, mass=.018, asym=.22, rate=fs):
    src, dst = out/"input.bin", out/"output.bin"
    np.asarray(u, dtype="float64").tofile(src)
    subprocess.run([exe, *map(str, [rate, factor, nonlinear, modes, heat, seconds, mass, asym]),
                    src, dst], check=True)
    data = np.fromfile(dst, dtype="float64").reshape(len(u), 6)
    src.unlink()
    dst.unlink()
    assert np.isfinite(data).all()
    return data.T


def rms(x):
    return np.sqrt(np.mean(x*x))


def db(x):
    return 20*np.log10(max(x, 1e-14))


def tone(freq, duration):
    return np.sin(tau*freq*np.arange(round(fs*duration))/fs)


def tests():
    for rate in [44100, 48000, 96000]:
        for f in [1, 2]:
            t = np.arange(rate)/rate
            u = np.where(t < .2, 1., 0.)
            y, x, v, a, temp, power = render(u, f, nonlinear=0, rate=rate)
            assert abs(x[rate//6] - 8/(6.2*4800)) < 1e-10
            assert np.max(abs(x[-100:])) < 1e-12
            assert np.max(abs(y[-100:])) < 1e-6
            assert not temp.any() and power.min() >= 0
            stress = np.sign(np.sin(tau*37*t))*60
            hot = render(stress, f, heat=1, rate=rate)
            assert np.max(abs(hot[1])) < .02
    # Analytic small-signal displacement including reflected electrical damping.
    for hz in [40, 82, 200, 1000]:
        s = 1j*tau*hz
        expected = 8 / abs((6.2 + s*.00055)*(.018*s*s + 2.4*s + 4800) + 64*s)
        x = render(tone(hz, 1), nonlinear=0)[1]
        assert abs(np.sqrt(2)*rms(x[fs//2:])/expected - 1) < .003
    print("DC, decay, stress and linear response passed")


def measure():
    rows = []
    for volts in [1, 5, 10, 20, 35]:
        u = volts*tone(82, 1.25)
        y, x = render(u)[:2, -fs:]
        h = abs(np.fft.rfft(y))[82:82*11:82]
        rows.append([volts, 1000*max(abs(x)), 100*np.linalg.norm(h[1:])/h[0],
                     db(h[1]/h[0]), db(h[2]/h[0]), db(h[0]/volts)])
    for row in rows[::-1]:
        row[-1] -= rows[0][-1]
    header = ["V peak", "mm peak", "THD %", "H2 dBc", "H3 dBc", "gain delta dB"]
    with (out/"drive.csv").open("w", newline="") as file:
        csv.writer(file).writerows([header, *rows])
    print(header, np.round(rows, 3), sep="\n")
    u = 25*tone(220, 8)
    hot = render(np.r_[u, np.zeros(fs*4)], heat=1, seconds=2)
    cold = render(u)[0]
    change = db(rms(hot[0, 7*fs:8*fs])/rms(cold[-fs:]))
    print("thermal rise, after cooling, gain dB", hot[4].max(), hot[4,-1], change)
    assert change < -1 and hot[4,-1] < .15*hot[4].max()
    assert rows[-1][2] > rows[0][2]
    return [header, *[[f"{v:.2f}" for v in row] for row in rows]], change


def stimulus():
    # Unpitched impacts, low-frequency chirps, a held buzzer and a swept sine.
    rng = np.random.default_rng(42)
    t = np.arange(fs*2)/fs
    k = t % .5
    noise = rng.normal(size=len(t))
    drum = np.sin(tau*(55*k + 4*(1-np.exp(-55*k))))*np.exp(-9*k)
    drum += .14*noise*np.exp(-150*k)
    burst = signal.sosfilt(signal.butter(2, 7400, fs=fs, output="sos"), noise)*np.exp(-10*k)
    buzz = sum(np.sin(tau*n*82*t)/n for n in range(1, 112))
    sweep = signal.chirp(t, 35, 2, 6000, method="logarithmic")
    return np.concatenate([s*signal.windows.tukey(len(s), .015)/max(abs(s))
                           for s in [drum, burst, buzz, sweep]])


def save(name, y):
    wavfile.write(out/(name+".wav"), fs, np.rint(y*32767).astype("<i2"))
    return base64.b64encode((out/(name+".wav")).read_bytes()).decode()


def listen(rows, change):
    u = stimulus()
    ref = render(24*u, nonlinear=0)[0]
    delay = 16
    tracks = {"Dry": np.roll(u, delay), "Linear": ref,
              "Mild": render(5*u)[0], "Drive": render(24*u)[0], "No modes": render(24*u, modes=0)[0],
              "Heavy": render(24*u, mass=.05)[0], "Asymmetric": render(24*u, asym=.85)[0]}
    normalized = {k: v/rms(v) for k,v in tracks.items()}
    gain = .87/max(max(abs(v)) for v in normalized.values())
    buttons = ""
    audio = []
    for i, (name, y) in enumerate(normalized.items()):
        y = y*gain
        audio.append(y)
        data = save(name.lower().replace(" ", "-"), y)
        buttons += f'<button data-src="data:audio/wav;base64,{data}">{name}</button>'
    save("comparison", np.concatenate(audio))
    table = "".join("<tr>"+"".join(f"<td>{v}</td>" for v in row)+"</tr>" for row in rows)
    page = Path("player.html").read_text(encoding="utf8")
    page = (page.replace("@title", "CONE")
            .replace("@intro", """<header><a href="https://docs.signal-cult.works/">SIGNAL CULT / AUDIO</a><small>DSP LAB · 01</small></header>
<h1>CONE</h1>
<p>One driver, seven listening paths. Switch during playback to compare the same instant in the loop. Start at low volume.</p>""")
            .replace("@report", """<h2>Drive sweep · 82 Hz</h2>
<article><table>@rows</table></article>
<p>Harmonics 2–10 relative to the fundamental. Gain change is referenced to 1 V. The listening tracks share the same full-loop RMS. Heat is off in these clips.</p>
<h2>Thermal compression</h2>
<p>@heat dB in the last second of an 8 s, 220 Hz test at 25 V peak, compared with the cold model. Accelerated 2 s thermal time constant.</p>
<footer>Illustrative driver · 48 kHz mono · 2× mechanics <small>8 S LOOP</small></footer>""")
            .replace("@notes", """const notes=['Input with no driver processing.','Linear suspension and motor with six breakup modes.',
 '5 V peak. Mild excursion-dependent harmonics.','24 V peak. Progressive spring and reduced motor force at high excursion.',
 'Same drive, with all six breakup filters disabled.','Same drive, moving mass raised from 18 g to 50 g.',
 'Same drive, with stronger suspension asymmetry.'];"""))
    (out/"CONE.html").write_text(page.replace("@buttons", buttons).replace("@rows", table)
                                  .replace("@heat", f"{change:.2f}"), encoding="utf8")


if __name__ == "__main__":
    tests()
    listen(*measure())
