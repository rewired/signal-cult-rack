"""Run Signal Cult packages in an isolated copy of VCV Rack Free 2.6.6."""
from pathlib import Path
import hashlib
import json
import os
import platform
import shutil
import subprocess as sp
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor

from PIL import Image, ImageChops, ImageStat

HERE = Path(__file__).resolve().parent
WORK = Path.cwd()
TARGET = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else None
OUT = WORK / 'evidence'
OUT.mkdir()
ARCH = os.environ['ARCH']
MAC = ARCH.startswith('mac-')
WIN = ARCH == 'win-x64'
temporary = tempfile.TemporaryDirectory(prefix='sc-rack-')
ROOT = Path(temporary.name)
USER = ROOT / 'user'
PLUGINS = USER / ('plugins-' + ARCH)
PLUGINS.mkdir(parents=True)


def fetch(url, digest, path):
    print(url)
    sp.run(['curl', '-fsSL', '--retry', '3', url, '-o', path], check=True)
    if hashlib.sha256(path.read_bytes()).hexdigest() != digest:
        raise ValueError(f'Checksum mismatch for {path}')


def install():
    base = 'https://vcvrack.com/downloads/RackFree-2.6.6-'
    if WIN:
        # Extract NSIS without installing Rack or writing to the user's profile.
        fetch(base + 'win-x64.exe',
              '2852c52c052155af8fa8690ae763f78778eebf1dcacfcea2743c0d4e1c76111c', ROOT / 'Rack.exe')
        fetch('https://github.com/pal1000/mesa-dist-win/releases/download/26.3.3/mesa3d-26.3.3-release-msvc.7z',
              '13e1eac06eae95235d9fc539479e76249aae620073db2a9f3724c25a4d92f48c', ROOT / 'mesa.7z')
        system = ROOT / 'Rack2Free'
        exe = system / 'Rack.exe'
        seven = os.environ.get('SC_7ZIP', '7z')
        sp.run([seven, 'x', '-y', '-oRack2Free', 'Rack.exe'], check=True)
        sp.run([seven, 'e', '-y', '-oRack2Free', 'mesa.7z',
                'x64/opengl32.dll', 'x64/libgallium_wgl.dll'], check=True)
        for library in ('opengl32.dll', 'libgallium_wgl.dll'):
            if not (system / library).is_file():
                raise FileNotFoundError(library)
        os.environ['GALLIUM_DRIVER'] = 'llvmpipe'
    elif MAC:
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
    if TARGET:
        manifest = json.loads((WORK / 'plugin.json').read_text())
        slug, version = manifest['slug'], manifest['version']
        if slug not in ('SignalCultAudio', 'SignalCultVideo', 'SignalCultLink', 'SignalCult'):
            raise ValueError(slug)
        if TARGET.name != f'{slug}-{version}-{ARCH}.vcvplugin':
            raise ValueError(TARGET)
        shutil.copyfile(TARGET, PLUGINS / TARGET.name)
        result[slug] = version

    if 'SignalCult' in result:
        os.environ['SC_TEST_COMBINED'] = '1'
    else:
        for line in (HERE / 'packages.sha256').read_text().splitlines():
            digest, name = line.split()
            if not name.endswith('-' + ARCH + '.vcvplugin'):
                continue
            slug, version, *_ = name.split('-')
            if slug in result:
                continue
            repo = 'rewired/signal-cult-' + slug.removeprefix('SignalCult').lower() + '-vcv'
            tag = 'v' + version.removeprefix('2.')
            fetch(f'https://github.com/{repo}/releases/download/{tag}/{name}', digest, PLUGINS / name)
            result[slug] = version

        if 'SignalCultVideo' not in result:
            source = WORK / 'candidate'
            sp.run(['make', '-j2', 'dist', f'RACK_DIR={SDK}',
                    'MAC_SDK_FLAGS=-mmacosx-version-min=11.0'], cwd=source, check=True)
            version = json.loads((source / 'plugin.json').read_text())['version']
            name = f'SignalCultVideo-{version}-{ARCH}.vcvplugin'
            shutil.copyfile(source / 'dist' / name, PLUGINS / name)
            result['SignalCultVideo'] = version

        assert set(result) == {'SignalCultAudio', 'SignalCultVideo', 'SignalCultLink'}
    with (OUT / 'packages.sha256').open('w') as hashes:
        for slug, version in result.items():
            name = f'{slug}-{version}-{ARCH}.vcvplugin'
            digest = hashlib.sha256((PLUGINS / name).read_bytes()).hexdigest()
            print(digest, name)
            hashes.write(f'{digest}  {name}\n')
            if TARGET and name == TARGET.name:
                (OUT / 'tested.sha256').write_text(f'{digest}  {name}\n')
    return result


def launch(name, *args, user=USER):
    env = os.environ.copy()
    if name in ('A', 'B'):
        (OUT / name).mkdir()
        env['SC_TEST_LIVE'] = str(OUT / name)
    log = user / 'log.txt'
    log.unlink(missing_ok=True)
    with (OUT / (name + '-console.txt')).open('wb') as console:
        try:
            with sp.Popen([EXE, '-s', SYSTEM, '-u', user, *args], cwd=EXE.parent, env=env,
                          stdout=console, stderr=sp.STDOUT, stdin=sp.DEVNULL) as proc:
                try:
                    code = proc.wait(timeout=220 if name == "panels" else 180)
                    if code:
                        raise sp.CalledProcessError(code, proc.args)
                except sp.TimeoutExpired:
                    try:
                        if MAC:
                            sp.run(['sample', str(proc.pid), '1', '-file', OUT / (name + '-stack.txt')], timeout=15)
                    finally:
                        proc.kill()
                    raise
        finally:
            print((OUT / (name + '-console.txt')).read_text(errors='replace')[-1000:])
            if log.exists():
                shutil.copyfile(log, OUT / (name + '.log'))
                lines = log.read_text(errors='replace').splitlines()
                for line in lines:
                    if any(w in line for w in ['Loaded plugin', 'OpenGL:', 'warn ', 'fatal ', 'SC probe', 'VCV Rack Free']):
                        print(line)
                print('\n'.join(lines[-8:]))
            print('Screenshots:', list(user.rglob('*.png'))[-4:])
    text = log.read_text(errors='replace')
    assert 'VCV Rack Free 2.6.6' in text and 'OpenGL:' in text
    for slug, version in VERSIONS.items():
        assert f'Loaded plugin {slug} {version}' in text


def sdk_path():
    if TARGET and (WORK / 'Rack-SDK').is_dir():
        return WORK / 'Rack-SDK'
    sdk = ROOT / 'sdk.zip'
    digest = {
        'win-x64': '12f2043311db98592bdf73a7797e8a957c47950c3c8c17c7ff6421eb0015a05c',
        'lin-x64': '420da2452def7b195f98e3a0650c35f1e0f058a98a71840b4347d3d203618532',
        'mac-x64': '9b8b0d7582ca25fac879f8f64de40f2481df2fd903b65f3abb5d6801689060ec',
        'mac-arm64': '29414e52417992cbafa47e30f947c3c0c7a34e5c424bb83c5a0af8c24840481f',
    }
    fetch(f'https://vcvrack.com/downloads/Rack-SDK-2.6.6-{ARCH}.zip', digest[ARCH], sdk)
    sp.run(['unzip', '-q', sdk], check=True)
    return ROOT / 'Rack-SDK'


def prepare():
    sp.run(['make', '-j2', 'dist', f'RACK_DIR={SDK}',
                'MAC_SDK_FLAGS=-mmacosx-version-min=11.0'], cwd=HERE, check=True)
    shutil.copytree(HERE / 'dist/SignalCultTest', PLUGINS / 'SignalCultTest')
    if MAC:
        os.environ['SC_TEST_SOFTWARE_GL'] = '1'
    (USER / 'settings.json').write_text(json.dumps(dict(
        autoCheckUpdates=False, showTipsOnLaunch=False, autosaveInterval=1,
        skipLoadOnLaunch=True, devMode=False, windowSize=[900, 600], windowMaximized=False, frameRateLimit=30)))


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


def live():
    # Share only the temporary session settings after A starts. Never archive either profile.
    other = ROOT / 'other'
    if WIN:
        other.mkdir()
    else:
        shutil.copytree(USER, other)
    with ThreadPoolExecutor(max_workers=2) as pool:
        a = pool.submit(launch, 'A')
        key = USER / 'SignalCultLink-security.json'
        for _ in range(300):
            if key.exists() or a.done():
                break
            time.sleep(.1)
        if a.done():
            a.result()
        shutil.copyfile(key, other / key.name)
        if WIN:
            # A second Rack.exe exits before creating a profile on Windows.
            (OUT / 'B').mkdir()
            b = pool.submit(sp.run, [WORK / 'link/build/lan16.exe', '--rack-peer', OUT],
                            cwd=other, check=True, timeout=180)
        else:
            b = pool.submit(launch, 'B', user=other)
        a.result()
        b.result()
    for role in ['A', 'B']:
        print(role, (OUT / role / 'passed.txt').read_text())
    frames = []
    for name in ['rings', 'stripes']:
        raw = OUT / 'A' / (name + '.rgba')
        with raw.open('rb') as f:
            w, h = map(int, f.readline().split())
            frame = Image.frombytes('RGBA', (int(w), int(h)), f.read()).convert('RGB')
        frame = frame.transpose(Image.Transpose.FLIP_TOP_BOTTOM)
        frame.save(OUT / (name + '.png'))
        raw.unlink()
        frames.append(frame)
    diff = ImageStat.Stat(ImageChops.difference(*frames)).mean
    print('Monitor mean absolute RGB change', diff)
    assert min(diff) > 5 and all(max(ImageStat.Stat(f).stddev) > 12 for f in frames)


os.chdir(ROOT)
try:
    assert platform.machine().lower() == ('amd64' if WIN else 'arm64' if ARCH == 'mac-arm64' else 'x86_64')
    SDK = sdk_path()
    if WIN:
        SDK = sp.check_output(['cygpath', '-u', SDK], text=True).strip()
    EXE, SYSTEM = install()
    VERSIONS = packages()
    if 'SignalCult' in VERSIONS:
        # Use the verified Rack Free runtime already extracted for the integration test.
        if WIN:
            runtime = sp.check_output(['cygpath', '-u', SYSTEM], text=True).strip()
            # Native tests need the compiler's C++ runtime. Rack.exe itself
            # loads its bundled DLLs from the application directory first.
            os.environ['PATH'] += os.pathsep + str(SYSTEM)
        elif MAC:
            runtime = next(EXE.parent.parent.rglob('libRack.dylib')).parent
        else:
            runtime = EXE.parent
        sp.run(['make', '-j2', 'test-drift', 'test-filtercult', f'RACK_DIR={SDK}', f'RACK_RUNTIME={runtime}'],
               cwd=WORK / 'audio', check=True)
        sp.run(['make', '-j2', 'test-lan16', f'RACK_DIR={SDK}', f'RACK_RUNTIME={runtime}'],
               cwd=WORK / 'link', check=True)
    prepare()
    try:
        live()
    finally:
        panels()
    if TARGET:
        tested = (OUT / 'tested.sha256').read_text().split()[0]
        if hashlib.sha256(TARGET.read_bytes()).hexdigest() != tested:
            raise ValueError('Package changed during Rack tests')
finally:
    os.chdir(WORK)
    temporary.cleanup()
