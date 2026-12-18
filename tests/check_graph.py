"""Validate captured stereo and both complete offline exports. Run with the job path."""
from pathlib import Path
import json
import re
import struct
import mmap
import subprocess as sp
import sys
import numpy as np

def read_take(path):
    with path.open('rb') as f, mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as data:
        magic,n=struct.unpack_from('<QQ',data)
        assert magic==0x33564b544353
        meta=json.loads(data[16:16+n])
        rate,num,den=meta['clock']
        count,checksum=struct.unpack_from('<QQ',data,len(data)-16)
        raw=np.empty((count,2),dtype='<f4')
        offset=16+n
        for i in range(count):
            left,right,lanes,params=struct.unpack_from('<ffII',data,offset)
            raw[i]=left,right
            offset+=16
            for _ in range(lanes):
                offset+=5+4*data[offset+4]
            offset+=8*params
        assert offset==len(data)-16
        return raw,rate,num/den,(count*num+rate*den-1)//(rate*den)

def inspect(job):
    source=json.loads((job/'graph.vcv').read_text(encoding='utf8'))
    loaded=json.loads((job/'rack/autosave/patch.json').read_text(encoding='utf8'))
    def graph(patch):
        modules=sorted((m['id'],m['plugin'],m['model']) for m in patch['modules'])
        wires=sorted(tuple(c[k] for k in ('outputModuleId','outputId','inputModuleId','inputId')) for c in patch['cables'])
        return modules,wires
    assert graph(source)==graph(loaded), 'Rack did not restore the full graph'
    def take_hash(mode):
        return re.search(r'take_hash=(\d+)',(job/(mode+'.log')).read_text()).group(1)
    file=job/'performance.scgraph'
    current=(job/'performance.sctake').exists()
    if current:
        raw,rate,fps,count=read_take(job/'performance.sctake')
    else:
        raw=np.memmap(file,mode='r',dtype='<f4',offset=file.stat().st_size-480000*8-8,shape=(480000,2))
        rate,fps,count=48000,24,240
    assert np.isfinite(raw).all()
    rms=np.sqrt(np.mean(raw.astype('f8')**2,axis=0))
    print(job,'RMS',rms,'peak',np.max(np.abs(raw),axis=0))
    assert rms.min()>1e-5
    previous=None
    for mode,size in [('1080p',(1920,1080)),('4k',(3840,2160))]:
        path=job/(mode+'.mp4')
        if current and not path.exists():
            path=job/('performance-'+('4K' if mode=='4k' else '1080p')+'.mp4')
        if not path.exists():
            if '--audio' in sys.argv or '--available' in sys.argv: continue
            raise FileNotFoundError(path)
        if not current: assert take_hash(mode)==take_hash('capture')
        streams=json.loads(sp.check_output(['ffprobe','-v','error','-show_streams','-show_packets',
            '-show_entries','packet=stream_index,pts_time','-of','json',path]))
        v,a=streams['streams']
        assert (v['width'],v['height'])==size and v['pix_fmt']=='yuv444p10le'
        assert a['channels']==2 and int(a['sample_rate'])==48000
        assert all(abs(float(s['duration'])-count/fps)<.002 and float(s['start_time'])==0 for s in (v,a))
        pts=sorted(float(p['pts_time']) for p in streams['packets'] if p['stream_index']==v['index'])
        assert len(pts)==count and np.max(np.abs(np.array(pts)-np.arange(count)/fps))<1e-6
        def decode(*args):
            return sp.check_output(['ffmpeg','-v','error','-xerror','-i',path,*args,'pipe:1'])
        audio=np.frombuffer(decode('-vn','-ar',str(rate),'-f','f32le'),dtype='<f4').reshape(-1,2)[:len(raw)]
        corr=[round(float(np.corrcoef(x,y)[0,1]),5) for x,y in zip(raw.T,audio.T)]
        assert min(corr)>.9
        if previous is not None: assert np.array_equal(audio,previous)
        previous=audio
        rgb=np.frombuffer(decode('-an','-vf','scale=320:180:flags=area','-pix_fmt','rgb24',
            '-f','rawvideo'),dtype='u1').reshape(count,180,320,3)
        different=np.any(rgb[1:]!=rgb[:-1],axis=(1,2,3))
        print(mode,count,'frames',count/fps,'s, audio correlation',corr,'changing frames',different.sum(),
            'mean RGB',round(float(rgb.mean()),1))
        assert np.any(different) and rgb.max()>10

for arg in sys.argv[1:]:
    if not arg.startswith('--'): inspect(Path(arg))
