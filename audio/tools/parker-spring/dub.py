"""Run build.cmd, then python dub.py <folder containing the original WAVs>."""
import numpy as np
import soundfile as sf
from pathlib import Path
import tempfile, subprocess, sys
root=Path(sys.argv[1])
out=root/'Dub'
out.mkdir(exist_ok=True)
fs=48000

def save(name,y):
    assert np.isfinite(y).all() and abs(y).max()<1
    sf.write(out/(name+'.wav'),y,fs,subtype='PCM_24')
    z,s=sf.read(out/(name+'.wav'))
    assert s==fs and abs(z-y).max()<2e-7

ab=[]
dub=[]
for n in ('Snare','Rimshot','Plucks'):
    dry,s=sf.read(root/(n+'-Dry.wav'))
    ref,r=sf.read(root/(n+'-Spring.wav'))
    wet,_=sf.read(root/(n+'-Wet.wav'))
    assert s==r==fs and np.array_equal(dry[:,0],dry[:,1])
    x=np.pad(dry,((0,8*fs),(0,0)))
    with tempfile.TemporaryDirectory() as d:
        src,dst=Path(d)/'mono',Path(d)/'stereo'
        x[:,0].astype('<f4').tofile(src)
        subprocess.run([Path(__file__).resolve().with_name('dub.exe'),src,dst],check=True)
        y=np.fromfile(dst,'<f4').reshape(-1,2).astype(float)
    y*=1.32*np.linalg.norm(x)/np.linalg.norm(y)
    gain=.90/max(abs(x+y).max(),abs(y).max(),abs(ref).max())
    mix=gain*(x+y)
    save(n+'-Dub',mix)
    save(n+'-Dub-Wet',gain*y)
    ab.extend([gain*ref,mix])
    dub.append(mix)
    for a in (wet,y):
        tail=a[5*fs:]
        print(n,'tail dB relative to wet peak',np.round(20*np.log10(1e-10+abs(tail.reshape(-1,fs,2)).max(axis=(1,2))/abs(a).max()),1))
    print('gain',gain,flush=True)
save('01-Dub',np.concatenate(dub))
save('02-Original-vs-Dub',np.concatenate(ab))
