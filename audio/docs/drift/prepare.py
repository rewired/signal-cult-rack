"""Collect the compositions and lesson downloads for Drift.

Web builds serve lossless FLAC assets. Offline single-file builds transcode
FLACs to cached 128 kbps MP3s via ffmpeg (cached in audio/build/offline-audio/).
"""
import base64
import hashlib
import json
import shutil
import subprocess
from build_manual import write_site_asset
from composition_patch import load_composition


def prepare(config, *, site, project_root):
    root = project_root
    kit = root / '../shared/kit'
    docs = root / 'docs/drift'
    examples = root / 'examples'
    media = docs / 'media'
    cache = root / 'build/offline-audio'

    def offline_mp3(path):
        cache.mkdir(parents=True, exist_ok=True)
        stat = path.stat()
        key = hashlib.sha256(f'{path.name}:{stat.st_size}:{stat.st_mtime_ns}:mp3-128k'.encode('utf-8')).hexdigest()[:16]
        out = cache / f'{path.stem}-{key}.mp3'
        if not out.exists():
            ffmpeg = shutil.which('ffmpeg')
            if not ffmpeg:
                raise RuntimeError(
                    'ffmpeg is required to build the compact offline Drift manual (128 kbps MP3). '
                    'Install ffmpeg and add it to PATH, or build the web manual with --site.'
                )
            subprocess.run(
                [ffmpeg, '-hide_banner', '-loglevel', 'error', '-y', '-i', str(path),
                 '-codec:a', 'libmp3lame', '-b:a', '128k', str(out)],
                check=True,
            )
        return out

    def uri(path, mime='image/png'):
        if site:
            return write_site_asset(site, path.read_bytes(), path.stem, path.suffix[1:])
        if mime == 'audio/flac':
            path = offline_mp3(path)
            mime = 'audio/mpeg'
        data = base64.b64encode(path.read_bytes()).decode('ascii')
        return f'data:{mime};base64,{data}'


    def read(path):
        return path.read_text(encoding='utf-8')


    def js(value):
        return json.dumps(value, ensure_ascii=False, separators=(',', ':')).replace('</', '<\\/')


    manifest = json.loads(read(root.parent / 'plugin.json'))
    config['version'] = manifest['version']
    song = 'Drift - Blacker Vespers'
    tech = 'Drift - Druckkammer'
    records = ['Drift - ' + t for t in ['The Architecture of Silence', 'Saints in Static', 'Betonherz']]
    assets = {
        'NEWPATCHES': js([load_composition(examples / (name + '.vcv')) for name in records]),
        'NEWAUDIO': js([uri(media / (name + '.flac'), 'audio/flac') for name in records]),
        'RELAYPATCH': js(load_composition(examples / 'Drift - Velvet Relay.vcv')),
        'RELAYAUDIO': uri(media / 'Drift - Velvet Relay.flac', 'audio/flac'),
        'MERCYAUDIO': uri(media / 'Drift - Mercy Circuit.flac', 'audio/flac'),
        'MERCYPATCH': js(load_composition(examples / 'Drift - Mercy Circuit.vcv')),
        'TECHAUDIO': uri(media / f'{tech}.flac', 'audio/flac'),
        'TECHCUT': uri(media / f'{tech} - 16 Bars.flac', 'audio/flac'),
        'TECHIMAGE': uri(media / f'{tech}.svg', 'image/svg+xml'),
        'TECHPATCH': js(load_composition(examples / f'{tech}.vcv')),
        'SONGAUDIO': uri(media / f'{song}.flac', 'audio/flac'),
        'SONGIMAGE': uri(media / f'{song}.svg', 'image/svg+xml'),
        'SONGMIDI': uri(media / f'{song} - Bass.mid', 'audio/midi'),
        'SONGPATCH': js(load_composition(examples / f'{song}.vcv')),
        'VERSION': manifest['version'],
        'ABI': manifest['version'],
        'PALETTE': uri(kit / 'docs' / 'signal cult.vcvm', 'application/json'),
        'VESPERIMAGE': uri(media / 'Drift - Black Vespers.png'),
        'ALBUM': js([uri(media / f'Drift - {name}.flac', 'audio/flac') for name in ['Four Scenes', 'Stereo Canon', 'Call and Response', 'Black Vespers']]),
        'RACKS': js([uri(media / f'{slug}.png') for slug in ['four-scenes', 'stereo-canon', 'call-and-response']]),
        'LABPATCH': js(load_composition(docs / 'lab-template.vcv')),
        'PATCHES': js([load_composition(examples / f'Drift - {name}.vcv') for name in ['Four Scenes', 'Stereo Canon', 'Call and Response', 'Black Vespers']]),
    }
    assets['INSTALL'] = read(root / 'docs/install.html')
    assets['METERPATCHES'] = js([load_composition(root.parent / 'docs/score' / (name+'.vcv'))
                                    for name in ['Five and Seven','Three against Five']])
    rhythm = (root / 'docs/rhythm-workshops.html').read_text('utf8')
    capture = (root / 'docs/drift/rhythm.png').read_bytes()
    src = (write_site_asset(site, capture, 'drift-rhythm', 'png') if site
           else 'data:image/png;base64,' + base64.b64encode(capture).decode('ascii'))
    heading = '<h2>Use the Rhythm editor</h2>'
    rhythm = rhythm.replace(heading, heading + f'<figure><img src="{src}" style="width:100%;height:auto" '
                            'alt="Rhythm editor in drift showing seven hits across 26 sixteenths.">'
                            '<figcaption>A full bar of 13/8 grouped 3+2+3+2+3. The second row continues the first.</figcaption></figure>')
    names = ['Five - Moving Weight', 'Seven - Long Ending', 'Nine - Three Pulses', 'Eleven - Short Ending', 'Thirteen - Mirror', 'Three over Five in Seven', 'Dotted and Triplet', 'Five and Seven', 'Three against Five',
             'Sixty Four - Last Light', 'Thirteen - Twenty Six']
    assets['RHYTHMPATCHES'] = js([[name, load_composition(root.parent / 'docs/score' / (name+'.vcv'))]
                                    for name in names])
    assets['RHYTHMLAB'] = js(rhythm)
    return assets
