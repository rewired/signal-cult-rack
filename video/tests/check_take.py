"""Compare every byte, including half-float alpha, before video encoding."""
import hashlib
import json
import sys
from pathlib import Path
import numpy as np

capture, *replays = map(Path,sys.argv[1:])
assert replays
take = next(capture.glob("Take-*.sctake"))
samples = 480000
assert take.stat().st_size == 38 + samples*48 + 8
p = np.memmap(take,mode='r',offset=38,dtype='<f4',shape=(samples,5))
e = np.memmap(take,mode='r',offset=38+samples*20,dtype='<f4',shape=(samples,5))
assert set(p[:,1]) == {8.,17.25}
assert np.ptp(p[:,3])>.7 and np.ptp(e[:,1])>20
edges = np.flatnonzero(np.diff(e[:,4].view('<u4')))+1
assert edges.tolist()==[105732,105741,301124],edges
pcm=np.memmap(take,mode='r',offset=38+samples*40,dtype='<f4',shape=(samples,2))
assert np.isfinite(pcm).all() and np.max(np.abs(pcm),axis=0).min()>.2
assert not np.array_equal(pcm[:,0],pcm[:,1])
def read_frames(folder):
    assert (folder/'frames.rgba16f').stat().st_size==240*320*180*8
    return np.memmap(folder/'frames.rgba16f',mode='r',dtype='<u2',shape=(240,180,320,4))
ref=read_frames(capture)
assert len({hashlib.sha256(frame).digest() for frame in ref})==240
assert np.isfinite(ref.view('<f2')).all()
patch=json.loads(Path(__file__).with_name('Take Lab.vcv').read_text())
for folder in [capture,*replays]:
    print(folder)
    log=(folder/'host.log').read_text(errors='replace')
    assert 'RUN=0 RST=0' in log
    assert (folder/'result.txt').read_text().endswith('240 480000')
    a=(folder/'observed.f32').read_bytes()
    assert a==pcm.tobytes()
    frames=read_frames(folder)
    errors=np.flatnonzero(np.any(frames!=ref,axis=(1,2,3)))
    assert not len(errors),errors
    print('Stereo',hashlib.sha256(a).hexdigest(),'RGBA16F',hashlib.sha256(frames).hexdigest())
    saved=json.loads((folder/'autosave/patch.json').read_text())
    mods={m['id']:m for m in saved['modules']}
    assert len(mods)==8
    assert all(mods[i]['plugin'] == 'SignalCult' for i in (1, 2, 3, 4))
    assert {m['id']:m['pos'] for m in patch['modules']}=={i:m['pos'] for i,m in mods.items()}
    assert not mods[5].get('data',{}).get('audio',{}).get('deviceName')
    assert [j['moduleIds'] for j in mods[6]['data']['jumpPoints']]==[[3],[],[],[],[2],[],[],[],[],[]]
    assert [l['text'] for l in mods[7]['data']['labels']]==['Rings','Echo','Transport','Take preview','Stereo']
    def wiring(d):
        return sorted(tuple(c[k] for k in ('outputModuleId','outputId','inputModuleId','inputId','color')) for c in d['cables'])
    assert wiring(saved)==wiring(patch)
    assert all(v['value']==0 for v in mods[3]['params'] if v['id'] in (0,1))
print('PASS: 240 frames and 480000 stereo pairs, all bit-identical. Reset samples:',edges)
