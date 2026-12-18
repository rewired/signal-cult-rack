"""Validate the full decoded output of a Take Lab export against the original test capture."""
from pathlib import Path
import json
import subprocess
import sys
import numpy as np

source, *files = map(Path, sys.argv[1:])
assert files
ref = np.memmap(source/'frames.rgba16f', mode='r', dtype='<f2', shape=(240,180,320,4))
audio = np.fromfile(source/'observed.f32', dtype='<f4').reshape(-1,2)/5
for path in files:
    info = json.loads(subprocess.check_output(['ffprobe','-v','error','-show_streams',
        '-show_packets','-show_entries','packet=stream_index,pts_time','-of','json',path]))
    v,a = info['streams']
    assert v['pix_fmt']=='yuv444p10le' and v['r_frame_rate']=='24/1'
    assert (v['width'],v['height']) in [(1920,1080),(3840,2160)]
    assert a['channels']==2 and int(a['sample_rate'])==48000
    assert all(float(s['duration'])==10 and float(s['start_time'])==0 for s in (v,a))
    pts = sorted(float(x['pts_time']) for x in info['packets'] if x['stream_index']==v['index'])
    assert len(pts)==240 and np.max(np.abs(np.array(pts)-np.arange(240)/24))<1e-6
    def decode(*args):
        return subprocess.check_output(['ffmpeg','-v','error','-xerror','-i',path,*args,'pipe:1'])
    pcm = np.frombuffer(decode('-vn','-f','f32le'),dtype='<f4').reshape(-1,2)[:len(audio)]
    correlations = [np.corrcoef(x,y)[0,1] for x,y in zip(audio.T,pcm.T)]
    assert min(correlations)>.99
    rgb = np.frombuffer(decode('-an','-vf','scale=320:180:flags=area','-pix_fmt','rgb24',
                              '-f','rawvideo'),dtype='u1').reshape(240,180,320,3)
    assert np.all(np.any(rgb[1:]!=rgb[:-1],axis=(1,2,3)))
    mae = [np.abs(frame.astype('f4')/255 - raw[::-1,:,:3].astype('f4')).mean()
           for frame,raw in zip(rgb,ref)]
    print(path, v['width'], v['height'], '240 frames, 10 s, audio correlation', correlations,
          'mean RGB difference vs 320x180 reference',round(float(np.mean(mae)),5))
