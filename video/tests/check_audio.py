"""Check both channels and the exact location of a deliberately dropped interval."""
import array
import subprocess
import sys
from pathlib import Path

folder = Path(sys.argv[1]) if len(sys.argv) > 1 else Path.cwd()

for path, marker in [('normal.mkv', 240000), ('over.mkv', 288000)]:
    samples = array.array('f', subprocess.check_output([
        'ffmpeg', '-v', 'error', '-i', folder / path, '-vn', '-f', 'f32le', '-']))
    assert len(samples) == 2 * (marker + 48000)
    for channel, sign in enumerate([1, -1]):
        values = samples[channel::2]
        change = next(i for i, v in enumerate(values) if sign * v > 0.4)
        assert change == marker, (path, channel, change)
        assert all(abs(sign * v - .1) < .0001 for v in values[:min(262144, marker)])
        assert not any(values[262144:marker])
        assert all(abs(sign * v - .6) < .0001 for v in values[marker:])
    print(path, marker, 'stereo samples aligned')
