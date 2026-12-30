"""Run after build.cmd with Python, NumPy, SciPy and SoundFile."""
from pathlib import Path
import subprocess, sys, tempfile
import numpy as np
import soundfile as sf
from scipy.signal import butter, sosfilt

fs = 48000
out = Path(sys.argv[1]).resolve()
out.mkdir(parents=True, exist_ok=True)
rng = np.random.default_rng(411)
t = np.arange(fs*2)/fs
tau = np.pi*2

def noise(lo, hi):
    return sosfilt(butter(2, [lo, hi], fs=fs, btype='bandpass', output='sos'),
                   rng.standard_normal(len(t)))

def hit(name, pitch):
    def mode(f, duration, bend=0):
        phase = tau*(f*pitch*t + bend*(1-np.exp(-t/.009)))
        return np.sin(phase)*np.exp(-t/duration)
    if name == 'Snare':
        skin = mode(188,.073,1.25) + .43*mode(326,.055,.65)
        wires = noise(1250,13300)*(.85*np.exp(-t/.088)+.65*np.exp(-t/.017))
        x = np.tanh(1.32*(skin+wires+noise(500,8500)*np.exp(-t/.003)))
    elif name == 'Rimshot':
        x = np.tanh(1.6*(mode(481,.029,.55)+.68*mode(834,.021,.28)
            +.51*mode(1660,.013)+.32*mode(2443,.008)
            +1.45*noise(800,12000)*np.exp(-t/.0027)))
    else:
        x = sum(mode(220*h,.32/(1+.24*h),.008*h)/h**.87
                for h in range(1,38))
        x += .34*mode(220.9,.25)+.17*noise(1400,8000)*np.exp(-t/.008)
        x *= 1-np.exp(-t/.001)
    x[-240:] *= np.linspace(1,0,240)
    return x/np.max(abs(x))

def process(x):
    with tempfile.TemporaryDirectory() as d:
        src, dst = Path(d)/'mono', Path(d)/'wet'
        x.astype('<f4').tofile(src)
        subprocess.run([Path(__file__).with_name('spring.exe').resolve(), src, dst],check=True)
        y = np.fromfile(dst,'<f4').reshape(-1,2)
    assert len(y)==len(x) and np.isfinite(y).all()
    return y

def save(name,x):
    sf.write(out/(name+'.wav'),x,fs,subtype='PCM_24')
    check,sr=sf.read(out/(name+'.wav'))
    assert sr==fs and np.max(abs(check-x))<2e-7
    print(name, 'peak / last 250ms peak dBFS',np.round(20*np.log10(
        [np.max(abs(check)),max(1e-10,np.max(abs(check[-12000:])))]),1))

ir=process(np.r_[1.,np.zeros(fs*6-1)])
print('IR per second dB',20*np.log10(np.max(abs(ir.reshape(6,fs,2)),axis=(1,2))))
assert np.max(abs(ir[-fs:]))<.001*np.max(abs(ir))
ab=[]
for name in ['Snare','Rimshot','Plucks']:
    x=np.zeros(fs*9)
    events=[(.18,1,1),(1.78,.74,1.012),(2.14,.42,.975),(2.54,.9,1.02),(4,1,1)]
    if name=='Plucks':
        events=[(.18,1,.75),(1.78,.9,1),(2.19,.76,1.5),(2.6,.72,2),(4,1,.75)]
    for start,velocity,pitch in events:
        i=round(start*fs)
        x[i:i+len(t)] += velocity*hit(name,pitch)
    dry=np.column_stack([x,x])
    wet=process(x)
    # Equal dry gain in each pair. Return energy about 3 dB below dry.
    wet *= .71*np.linalg.norm(dry)/np.linalg.norm(wet)
    gain=.84/max(np.max(abs(a)) for a in (dry,wet,dry+wet))
    dry*=gain
    wet*=gain
    for suffix,data in [('Dry',dry),('Spring',dry+wet),('Wet',wet)]:
        save(name+'-'+suffix,data)
    ab.extend([dry[:int(5.5*fs)],dry+wet])
save('01-AB',np.concatenate(ab))
