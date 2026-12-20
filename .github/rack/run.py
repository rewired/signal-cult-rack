"""Run the public packages in an isolated copy of VCV Rack Free 2.6.6."""
from pathlib import Path
import hashlib
import json
import os
import platform
import shutil
import subprocess as sp
import tempfile

from PIL import Image

HERE = Path(__file__).resolve().parent
OUT = Path.cwd() / 'evidence'
OUT.mkdir()
ARCH = os.environ['ARCH']
MAC = ARCH.startswith('mac-')
ROOT = Path(tempfile.mkdtemp(prefix='sc-rack-'))
USER = ROOT / 'user'
PLUGINS = USER / ('plugins-' + ARCH)
PLUGINS.mkdir(parents=True)
os.chdir(ROOT)


def fetch(url, digest, path):
    print(url)
    sp.run(['curl', '-fsSL', '--retry', '3', url, '-o', path], check=True)
    if hashlib.sha256(path.read_bytes()).hexdigest() != digest:
        raise ValueError(f'Checksum mismatch for {path}')


def install():
    base = 'https://vcvrack.com/downloads/RackFree-2.6.6-'
    if MAC:
        fetch(base + 'mac-x64+arm64.pkg',
              '5ecbe5c0c1e66c8628c98d7902e6c7542204e0199168907a74e812d08423096c', ROOT / 'Rack.pkg')
        sp.run(['pkgutil', '--expand-full', 'Rack.pkg', 'expanded'], check=True)
        app, = Path('expanded').rglob('*.app')
        exe, = (app / 'Contents/MacOS').glob('Rack*')
        system = app / 'Contents/Resources'
        print(app, exe, list(system.iterdir())[:10])
    else:
        fetch(base + 'lin-x64.zip',
              '69acf0c98d47db381291a115d609dcfbb99887bd7bd8641f0489da063fb0fc6e', ROOT / 'Rack.zip')
        sp.run(['unzip', '-q', 'Rack.zip'], check=True)
        system = Path('Rack2Free')
        exe = system / 'Rack'
    return exe.resolve(), system.resolve()


def packages():
    result = {}
    for line in (HERE / 'packages.sha256').read_text().splitlines():
        digest, name = line.split()
        if not name.endswith('-' + ARCH + '.vcvplugin'):
            continue
        slug, version, *_ = name.split('-')
        repo = 'rewired/signal-cult-' + slug.removeprefix('SignalCult').lower() + '-vcv'
        tag = 'v' + version.removeprefix('2.')
        fetch(f'https://github.com/{repo}/releases/download/{tag}/{name}', digest, PLUGINS / name)
        result[slug] = version
    assert len(result) == 3
    return result


def launch(name, *args):
    log = USER / 'log.txt'
    log.unlink(missing_ok=True)
    with (OUT / (name + '-console.txt')).open('wb') as console:
        try:
            sp.run([EXE, '-s', SYSTEM, '-u', USER, *args], cwd=EXE.parent, timeout=150,
                   stdout=console, stderr=sp.STDOUT, stdin=sp.DEVNULL, check=True)
        finally:
            print((OUT / (name + '-console.txt')).read_text(errors='replace')[-1000:])
            if log.exists():
                shutil.copyfile(log, OUT / (name + '.log'))
                lines = log.read_text(errors='replace').splitlines()
                for line in lines:
                    if any(w in line for w in ['Loaded plugin', 'OpenGL:', 'warn ', 'fatal ', 'VCV Rack Free']):
                        print(line)
                print('\n'.join(lines[-8:]))
            print('Profile:', list(USER.iterdir()))
    text = log.read_text(errors='replace')
    assert 'VCV Rack Free 2.6.6' in text and 'OpenGL:' in text
    for slug, version in VERSIONS.items():
        assert f'Loaded plugin {slug} {version}' in text


def panels():
    launch('panels', '-t', '1')
    for slug in VERSIONS:
        manifest = json.loads((PLUGINS / slug / 'plugin.json').read_text())
        folder = OUT / slug
        folder.mkdir()
        for model in manifest['modules']:
            filename = model['slug'] + '.png'
            png = USER / 'screenshots' / slug / filename
            with Image.open(png) as image:
                lo, hi = image.convert('L').getextrema()
                assert image.height >= 300 and hi - lo > 32, png
            shutil.copyfile(png, folder / filename)
        print(slug, len(manifest['modules']), 'panels rendered')


assert platform.machine() == ('arm64' if ARCH == 'mac-arm64' else 'x86_64')
EXE, SYSTEM = install()
VERSIONS = packages()
panels()
