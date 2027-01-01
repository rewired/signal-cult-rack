"""Assemble a combined release and compare a rehearsal with published downloads."""
import base64
import hashlib
import io
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tarfile
import zipfile

from release_docs import hashes, require, run
from pages import ROOT

sys.path.insert(0, str(ROOT/'shared/kit/docs'))
from reproducible_zip import ReleaseZip

TARGETS = {'win-x64': 'windows-x64', 'lin-x64': 'linux-x64',
           'mac-x64': 'macos-x64', 'mac-arm64': 'macos-arm64'}
WORKFLOWS = {'plugin.yml': {'SignalCult-'+x: x for x in TARGETS},
             'link-internet.yml': {'Signal-Cult-Link-'+x: x for x in TARGETS.values()}}


def desktop(folder, target, cpu):
    if cpu == 'windows-x64':
        names = {'SignalCultLink.exe', 'sc-link.exe', 'README.md', 'LICENSE', 'Oxanium-OFL.txt', 'Signal-Cult.txt'}
        require({f.name for f in folder.iterdir()} == names, 'Unexpected Windows bridge files')
        with ReleaseZip(str(target)+'.zip') as z:
            for file in sorted(folder.iterdir(), key=Path.as_posix):
                require(file.stat().st_size, str(file))
                z.write(file, file.name)
        return
    file = folder/f'Link-{cpu}.tar.gz'
    with tarfile.open(file) as t:
        require(all(not m.issym() and not m.islnk() and not Path(m.name).is_absolute()
                    and '..' not in Path(m.name).parts for m in t), 'Unsafe desktop archive')
        files = {m.name.removeprefix('./'): m for m in t if m.isfile()}
        app = 'Signal Cult Link.app/Contents/MacOS/SignalCultLink' if cpu.startswith('mac') else 'SignalCultLink'
        for name in ['README.md', 'LICENSE', 'sc-link', app]:
            require(files[name].size and (name in ('README.md', 'LICENSE') or files[name].mode & 0o111), name)
    shutil.copyfile(file, str(target)+'.tar.gz')


def assemble(job, folder, version):
    src = job/'src'
    assets = folder/'assets'
    assets.mkdir(exist_ok=True)
    downloads = list((folder/'downloads').iterdir())
    expected = {f'SignalCultAudio-{version}-Patches.zip', f'SignalCultVideo-{version}-Patches.zip',
                f'SignalCultLink-{version}-LAN16.zip'}
    require({p.name for p in downloads} == expected, 'Expected only the three example ZIPs')
    for file in downloads:
        shutil.copyfile(file, assets/file.name)
    packages = []
    for arch, cpu in TARGETS.items():
        name = f'SignalCult-{version}-{arch}.vcvplugin'
        package = assets/name
        shutil.copyfile(folder/'ci'/('SignalCult-'+arch)/name, package)
        packages.append(package)
        desktop(folder/'ci'/('Signal-Cult-Link-'+cpu), assets/f'SignalCultLink-{version}-Desktop-{arch}', cpu)
    run(src, 'verify.py', *packages, *sorted((folder/'downloads').glob('*.zip')))
    for package in packages:
        run(src, 'shared/kit/check_licenses.py', package)
    paths = sorted(p for p in assets.iterdir() if p.name != 'SHA256SUMS.txt')
    require(len(paths) == 2 * len(TARGETS) + len(expected), 'Unexpected release contents')
    from pages import digest
    (assets/'SHA256SUMS.txt').write_bytes(''.join(f'{digest(p)}  {p.name}\n' for p in paths).encode())
    return hashes(assets)


def checksums(path):
    actual = hashes(path)
    actual.pop('SHA256SUMS.txt')
    lines = (path/'SHA256SUMS.txt').read_text('ascii').splitlines()
    require(len(lines) == len(actual) and {n: h for h, n in (line.split('  ', 1) for line in lines)} == actual,
            'Invalid SHA256SUMS.txt')
    return actual


def compare(reference, assets, published):
    """Report exact matches separately. Never silently accept changed executable bytes."""
    before, after = checksums(reference), checksums(assets)
    require(before.keys() == after.keys(), 'Asset name mismatch')
    require(hashes(reference) == published, 'Reference differs from GitHub')
    equivalent = []
    media = re.compile(rb'data:(application/zip|video/webm);base64,([a-zA-Z0-9+/=]+)')
    seen = set()

    def compare_bytes(name, a, b):
        if a == b:
            return
        pair = (hashlib.sha256(a).digest(), hashlib.sha256(b).digest())
        if pair in seen:
            return
        if name.endswith('.zip'):
            with zipfile.ZipFile(io.BytesIO(a)) as x, zipfile.ZipFile(io.BytesIO(b)) as y:
                require(len(set(x.namelist())) == len(x.namelist()) and
                        sorted(x.namelist()) == sorted(y.namelist()), name)
                for entry in x.namelist():
                    compare_bytes(entry, x.read(entry), y.read(entry))
        elif name.endswith('.html'):
            require(media.sub(rb'\1', a) == media.sub(rb'\1', b), 'HTML changed: '+name)
            for x, y in zip(media.finditer(a), media.finditer(b), strict=True):
                if x[0] != y[0]:
                    kind = 'inline.zip' if x[1] == b'application/zip' else 'inline.webm'
                    compare_bytes(kind, base64.b64decode(x[2]), base64.b64decode(y[2]))
        elif name.endswith('.webm'):
            def packets(data):
                out = subprocess.check_output(['ffprobe', '-v', 'error', '-show_packets', '-show_data_hash',
                                               'sha256', '-of', 'compact', '-i', 'pipe:0'], input=data)
                require(b'SHA256' in out, 'No media packets')
                return out
            require(packets(a) == packets(b), 'Changed WebM packets')
        else:
            raise ValueError('Changed content: '+name)
        seen.add(pair)

    for name in before:
        if before[name] != after[name]:
            compare_bytes(name, (reference/name).read_bytes(), (assets/name).read_bytes())
            equivalent.append(name)
    return dict(identical=sorted(before.keys()-set(equivalent)), equivalent=equivalent,
                sums_identical=published['SHA256SUMS.txt'] == hashes(assets)['SHA256SUMS.txt'])
