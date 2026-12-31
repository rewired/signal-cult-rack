"""Render an original two-bar stereo percussion loop for Simpliciter."""
import wave
import numpy as np


def write_loop(path):
    sr = 44100
    size = 196000  # eight beats at 108 BPM
    out = np.zeros((size, 2))
    rng = np.random.default_rng(744)
    t = np.arange(sr) / sr
    tau = 2*np.pi

    def hit(step, x, pan=0):
        start = round(step * size/32)
        out[(start+np.arange(sr)) % size] += x[:, None] * np.array([1-pan, 1+pan])

    def noise(low, high):
        x = rng.standard_normal(sr)
        freq = np.fft.rfftfreq(sr, 1/sr)
        filt = (1-np.exp(-(freq/low)**4))*np.exp(-(freq/high)**4)
        return np.fft.irfft(np.fft.rfft(x)*filt)

    def env(a, d):
        return (1-np.exp(-t/a))*np.exp(-t/d)

    for step in (0, 3, 6, 8, 11, 16, 19, 22, 24, 27, 30):
        pitch = 49*t+2.55*(1-np.exp(-t/.017))
        body = np.sin(tau*pitch) + .21*np.sin(tau*2*pitch)
        x = np.tanh(body*2.15)*env(.0014, .117)+.22*noise(1400, 6800)*env(.0008, .009)
        hit(step, x*(.68 if step%4==3 else 1.))
    for step in (4, 12, 20, 28):
        snap = sum(np.roll(noise(900, 8300)*env(.0007, .021), d) for d in (0, 443, 900))
        metal = np.sin(tau*(185*t+.87*(1-np.exp(-t/.012))))*env(.0015, .065)
        hit(step, .5*metal+.31*snap+.32*noise(800, 6700)*env(.003, .095))
    for step in range(32):
        if step%4 == 0 or step in (5, 13, 17, 25):
            continue
        length = .106 if step in (10, 26) else .027
        hit(step+.038*(step%2), noise(4900, 13200)*env(.001, length)
            * (.163 if step%2==0 else .082), .28 if step%2 else -.22)
    for step in (7, 14, 15, 23, 29, 31):
        rim = sum(np.sin(tau*f*t) for f in (467, 740, 1288, 2103))
        hit(step+.04, .094*rim*env(.001, .042), .36 if step%3 else -.36)
    # Circular early reflections keep the tails intact at either loop boundary.
    dry = out.copy()
    for delay, gain in [(1788, .086), (3325, .067), (9190, .057), (18375, .082)]:
        out += gain*np.roll(dry[:, ::-1], delay, axis=0)
    out = np.roll(np.tanh(out*1.35), size//16, axis=0)
    # Leave a short quiet seam for the sampler's first and last samples.
    out *= np.minimum(1, np.minimum(np.arange(size), np.arange(size)[::-1])/48)[:, None]
    with wave.open(str(path), 'wb') as f:
        f.setparams((2, 2, sr, size, 'NONE', 'not compressed'))
        f.writeframes((out*31000).astype('<i2').tobytes())
