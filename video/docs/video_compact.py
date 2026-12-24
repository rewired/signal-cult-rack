"""Compact media for the self-contained manual. Never modify the captures."""
import hashlib
import io
import subprocess
from pathlib import Path
from PIL import Image

# Whole seconds on the original timeline. Keep frame stepping and CV aligned.
START = {'vespers': 150, 'druckkammer': 144, 'labyrinth': 72}
LENGTH = 12

def encode(path, data, mime, lossless=False):
    if mime == 'image/png':
        with Image.open(io.BytesIO(data)) as image:
            out = io.BytesIO()
            image.save(out, 'WEBP', lossless=lossless, quality=86, method=4)
            if out.tell() < len(data):
                return out.getvalue(), 'image/webp'
    if mime != 'video/webm':
        return data, mime

    trailer = path.name == 'score.webm'
    start = START[path.parent.name] if trailer else None
    opts = ['-ss', str(start)] if trailer else []
    filters = 'scale=-2:min(270\\,ih):flags=lanczos,setsar=1'
    if trailer:
        filters += ',fps=24'
    else:
        filters += ',fps=15'
    # Keep random WebM container identifiers out of the embedded manual and its ZIP.
    options = ['-fflags', '+bitexact', '-vf', filters, '-c:v', 'libvpx-vp9', '-pix_fmt', 'yuv420p',
               '-b:v', '0', '-crf', '35' if trailer else '36', '-threads', '4',
               '-row-mt', '1', '-cpu-used', '4', '-g', '24' if trailer else '15',
               '-c:a', 'libopus', '-b:a', '96k']
    if trailer:
        options += ['-t', str(LENGTH), '-af', 'afade=t=in:d=0.15,afade=t=out:st=11.6:d=0.4']
    cache = Path(__file__).resolve().parents[1]/'build'/'manual-cache'
    cache.mkdir(parents=True, exist_ok=True)
    file = cache/(hashlib.sha256(data + repr(opts + options).encode()).hexdigest()+'.webm')
    if not file.exists():
        subprocess.run(['ffmpeg', '-nostdin', '-loglevel', 'error', '-y', *opts, '-i', str(path),
                        *options, str(file.with_suffix('.tmp.webm'))], check=True)
        file.with_suffix('.tmp.webm').replace(file)
    return file.read_bytes(), mime

