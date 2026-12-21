"""Verify the isolated SC_RECORDER_QA run. Pass its Rack user directory."""
from pathlib import Path
import argparse
import hashlib
import json
import struct
import subprocess


def check_gate(folder, path):
    raw = path.read_bytes()
    tag, length = struct.unpack_from('<QQ', raw)
    assert tag == 0x33564B544353
    pos = 16 + length
    graph = json.loads(raw[16:pos])
    assert graph['clock'] == [48000, 24, 1]
    count, = struct.unpack_from('<Q', raw, len(raw) - 16)
    assert count == 24000
    result = bytearray()
    sample = None
    for _ in range(count):
        lanes, params = struct.unpack_from('<II', raw, pos + 8)
        pos += 16
        for _ in range(lanes):
            lane, channels = struct.unpack_from('<IB', raw, pos)
            pos += 5
            if lane == 0:
                assert channels == 1
                sample = raw[pos:pos + 4]
            pos += 4 * channels
        assert sample is not None
        result.extend(sample)
        pos += 8 * params
    assert pos == len(raw) - 16
    assert result == (folder / 'random.cv').read_bytes(), 'Random CV mismatch'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('profile', type=Path)
    folder = parser.parse_args().profile
    assert (folder / 'recorder-result.txt').read_text(encoding='utf8').startswith('PASS ')
    gate, = folder.glob('Projekte Ü/*/Takes/gate.sctake')
    project = gate.parent.parent
    check_gate(folder, gate)
    assert not any((project / 'Temp').iterdir())
    first, second = sorted((project / 'Videos').glob('graph-*.mp4'))
    assert first.read_bytes() == second.read_bytes(), 'Automatic and manual MP4s differ'
    for video in (first, *project.glob('Videos/fixture-*.mp4')):
        info = subprocess.check_output(['ffprobe', '-v', 'error', '-show_streams',
                                        '-of', 'json', str(video)])
        streams = json.loads(info)['streams']
        picture, = (s for s in streams if s['codec_type'] == 'video')
        assert any(s['codec_name'] == 'aac' for s in streams)
        assert picture['codec_name'] == 'hevc' and picture['r_frame_rate'] == '24/1'
        assert picture['height'] == (2160 if '-4K' in video.stem else 1080)
        if video.stem.startswith('fixture-'):
            assert int(picture['nb_frames']) == 300
        print(video.name, hashlib.sha256(video.read_bytes()).hexdigest())
    print('PASS: 24000 random CV samples, RUN gate, automatic and repeat exports')


if __name__ == '__main__':
    main()
