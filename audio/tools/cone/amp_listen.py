"""Paired listening tests for the standalone AMP and CONE lab."""
import csv
import json
import subprocess
from pathlib import Path

import numpy as np

from listen import db, exe, fs, out, render, rms, save, stimulus, tone


def rig(u, drive=2.4, master=1.25, sag=0, ohms=0, nonlinear=1, heat=0, rate=fs):
    src, dst = out/"rig-in.bin", out/"rig-out.bin"
    np.asarray(u, dtype="float64").tofile(src)
    args = [rate, drive, master, sag, ohms, nonlinear, heat]
    subprocess.run([exe.with_name("amp"+exe.suffix), *map(str, args), src, dst], check=True)
    data = np.fromfile(dst, dtype="float64").reshape(len(u), 6).T
    src.unlink()
    dst.unlink()
    assert np.isfinite(data).all()
    return data


def verify():
    # Linear AC load with the external series resistance outside the thermal model.
    s = 2j*np.pi*220
    impedance = 6.2 + 1.5 + .00055*s + 64*s/(.018*s*s + 2.4*s + 4800)
    _, voltage, _, _, loss, _ = rig(.01*tone(220, 2), ohms=1.5, nonlinear=0)
    expected = 6.2*(rms(voltage[-fs:])/abs(impedance))**2
    assert abs(loss[-fs:].mean()/expected - 1) < .001
    for rate in (44100, 48000, 96000):
        z = np.zeros(rate)
        assert not rig(z, rate=rate)[:5].any()
        test = np.r_[np.full(rate//4, 4.), z]
        values = rig(test, sag=.7, ohms=1.5, heat=1, rate=rate)
        assert np.max(abs(values[:5, -1])) < 1e-6
        assert np.max(abs(values[3])) < .02
    u = np.r_[tone(220, 1), np.zeros(fs)]
    stiff = rig(u, ohms=1.5)
    soft = rig(u, sag=.7, ohms=1.5)
    assert np.array_equal(stiff[0], soft[0])
    assert stiff[5].min() == 24 and 0 < soft[5].min() < 23
    assert soft[5, -1] > 23.9
    print("220 Hz minimum supply, recovered supply, steady source delta dB",
          soft[5].min(), soft[5, -1], db(rms(soft[1, fs//2:fs])/rms(stiff[1, fs//2:fs])))
    rows = [["Path", "Source V RMS", "Coil W", "Travel mm", "Output dB rel."]]
    for name, options in [
        ("Linear", dict(nonlinear=0)), ("CONE", {}), ("1.5 ohm", dict(ohms=1.5)),
        ("Sag", dict(ohms=1.5, sag=.7)), ("Hot", dict(ohms=1.5, sag=.7, heat=1))
    ]:
        data = rig(tone(82, 2), **options)
        _, source, y, x, loss, supply = data[:, -fs:]
        if name == "Linear":
            ref = rms(y)
        rows.append([name, rms(source), loss.mean(), 1000*max(abs(x)), db(rms(y)/ref)])
    with (out/"amp-levels.csv").open("w", newline="", encoding="utf8") as file:
        csv.writer(file).writerows(rows)
    print(*rows, sep="\n")
    return rows


def listen(rows):
    u = stimulus()
    pre, source, full = rig(u)[:3]
    linear = rig(u, nonlinear=0)
    loaded = rig(u, ohms=1.5)
    assert np.array_equal(linear[1], source) and np.array_equal(loaded[1], source)
    assert np.allclose(full, render(source)[0], rtol=1e-10, atol=1e-10)
    # Delay only the taps without a speaker to compensate for the second halfband pair.
    def delay(x, count):
        return np.pad(x, (count, 0))[:len(x)]

    paths = [
        ("Dry", delay(u, 32), "Test stimulus, no processing."),
        ("Pre", delay(pre, 16), "Biased preamp, DC blocking and three-band voicing."),
        ("Power", delay(source, 16), "Power stage open-circuit voltage. No speaker sound."),
        ("Linear", linear[2], "Power into CONE with linear spring and motor. Breakup filters stay on."),
        ("CONE", full, "Same source voltage with nonlinear suspension and motor. Ideal voltage source."),
        ("Load", loaded[2], "Same source, now with 1.5 ohm series resistance. Compare with CONE."),
        ("Sag", rig(u, ohms=1.5, sag=.7)[2], "Same load with supply droop from coil loss. Compare with Load."),
        ("Hot", rig(u, ohms=1.5, sag=.7, heat=1)[2], "Same rig with winding heating from a cold start."),
        ("Bypass", delay(render(16*u)[0], 16), "Direct 16 V peak reference into CONE, bypassing both amp stages.")
    ]

    gain = .87 / max(max(abs(x))/rms(x) for _, x, _ in paths)
    buttons, clips = [], []
    for name, x, _ in paths:
        clips.append(x * (gain/rms(x)))
        data = save("amp-"+name.lower(), clips[-1])
        buttons.append(f'<button data-src="data:audio/wav;base64,{data}">{name}</button>')
    save("amp-comparison", np.concatenate(clips))
    table = "".join("<tr>"+"".join(f"<td>{v if isinstance(v,str) else f'{v:.2f}'}</td>"
                                    for v in row)+"</tr>" for row in rows)
    page = Path("player.html").read_text(encoding="utf8")
    fields = {
        "title": "AMP + CONE", "buttons": "".join(buttons),
        "notes": "const notes="+json.dumps([note for _, _, note in paths])+";",
        "intro": """<header><a href="https://docs.signal-cult.works/">SIGNAL CULT / AUDIO</a>
<small>DSP LAB · 02</small></header><h1>AMP + CONE</h1>
<p>Start at low volume. Switch between Linear and CONE for suspension and motor distortion.
Compare CONE with Load for electrical damping, then Load with Sag for supply droop.</p>""",
        "report": f"""<h2>82 Hz · before listening level matching</h2><article><table>{table}</table></article>
<p>Last second of a two-second sine test. Gain relative to Linear. Source voltage is measured before
the series resistance. Coil loss excludes that resistance.</p>
<footer>48 kHz mono · 2× stages · RMS matched per loop <small>8 S LOOP</small></footer>"""
    }
    for key, value in fields.items():
        page = page.replace("@"+key, value)
    (out/"AMP-CONE.html").write_text(page, encoding="utf8")


if __name__ == "__main__":
    listen(verify())
