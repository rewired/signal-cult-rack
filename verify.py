"""Verify the shipped archive, source examples and optional manual ZIP downloads."""
import argparse
import io
import json
from pathlib import Path
import subprocess
import tarfile
import zipfile

from assemble import ROOT, PARTS, manifest


def require(condition, message):
    if not condition:
        raise ValueError(message)


expected = json.loads(manifest())
models = {m['slug'] for m in expected['modules']}
require({'Plate4P', 'Plate8P', 'Plate2P'} <= models, 'Plate IDs')
require(json.loads((ROOT / 'plugin.json').read_text('utf8')) == expected, 'Stale manifest')


def patch(raw, name, *, allowed=models):
    data = json.loads(raw)
    modules = data['modules']
    ids = {m['id'] for m in modules}
    require(len(ids) == len(modules), f'{name} has duplicate module IDs')
    for cable in data['cables']:
        require(cable['inputModuleId'] in ids and cable['outputModuleId'] in ids,
                f'{name} has a missing cable endpoint')
    for module in modules:
        if module['plugin'] != 'Stoermelder-P1':
            continue
        if module['model'] == 'Glue':
            for label in module['data']['labels']:
                require(label['moduleId'] in ids, f'{name} has a missing GLUE target')
        if module['model'] == 'Goto':
            for point in module['data']['jumpPoints']:
                # PackOne saves either one destination or a group of modules.
                if 'moduleIds' in point:
                    targets = point['moduleIds']
                    require(isinstance(targets, list) and all(type(t) is int and t in ids for t in targets),
                            f'{name} has a missing GOTO group target')
                if 'moduleId' in point or 'moduleIds' not in point:
                    target = point.get('moduleId')
                    require(type(target) is int and (target == -1 or target in ids),
                            f'{name} has a missing GOTO target')
    count = 0
    for m in modules:
        slug = m['plugin']
        require(slug not in {'SignalCultRack', 'DriftLab', 'SignalCultAudio', 'SignalCultVideo', 'SignalCultLink'},
                f'{name} has retired plugin {slug}')
        if slug == expected['slug']:
            require(m['model'] in allowed, f'{name} has unknown model {m["model"]}')
            count += 1
    return count


def package(path):
    require(path.name.startswith(f"{expected['slug']}-{expected['version']}-"), 'Wrong package name')
    data = subprocess.check_output(['zstd', '-dc', str(path)])
    with tarfile.open(fileobj=io.BytesIO(data)) as tar:
        require(all(f.name.startswith('SignalCult/') for f in tar if f.isfile()), 'Foreign package root')
        require(not any('patchport' in f.name.lower() or 'vst-worker' in f.name.lower() or 'vst3sdk' in f.name.lower() for f in tar), 'Patchport files in SignalCult')
        files = {f.name.removeprefix('SignalCult/'): f for f in tar if f.isfile()}
        def required(name):
            require(name in files and files[name].size > 0, f'Missing {name}')
            return tar.extractfile(files[name]).read()
        require(json.loads(required('plugin.json')) == expected, 'Incorrect package metadata')
        arch = path.stem.split(expected['version'] + '-')[-1]
        required('plugin.' + {'win': 'dll', 'mac': 'dylib', 'lin': 'so'}[arch.split('-')[0]])
        for name in ['LICENSE', 'NOTICES.md', 'licenses/Oxanium-OFL.txt',
                     'shared/kit/assets/brand/Signal-Cult.txt', 'res/brand/Oxanium-SemiBold.ttf']:
            required(name)
        for part in PARTS:
            required(f'licenses/{part}/NOTICES.md')
            for license_file in (ROOT / part / 'licenses').glob('*.txt'):
                required(f'licenses/{part}/{license_file.name}')
        for name in ['LICENSE.md', 'GNU-GPL-v2.0.md', 'COPYING', 'LICENSE_1_0.txt']:
            required('licenses/link/' + name)
        if not arch.startswith('win'):
            required('licenses/link/OpenSSL-license.txt')
        for graphic in (ROOT / 'video/res/brand').glob('*.svg'):
            require(required('res/brand/' + graphic.name) == graphic.read_bytes(), graphic.name)
        for prefix in ['Audio', '', 'Link']:
            for suffix in ['', '-dark']:
                required(f'res/{prefix}Plate{suffix}.svg')
        require(not any(f.lower().endswith('spoutlibrary.dll') for f in files), 'Unexpected Spout DLL')
        for sample in (ROOT / 'audio/examples/filtercult').glob('*.vcv'):
            name = 'examples/filtercult/' + sample.name
            require(required(name) == sample.read_bytes(), name)
        print(path.name, len(models), 'models,', len(files), 'files')


parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('archives', type=Path, nargs='*')
args = parser.parse_args()
samples = [*ROOT.glob('particles/examples/**/*.vcv'), *ROOT.glob('audio/examples/**/*.vcv'), *ROOT.glob('audio/docs/**/*.vcv'), ROOT / 'audio/tests/wired.vcv',
           *ROOT.glob('video/*.vcv'), *ROOT.glob('video/examples/**/*.vcv'), *ROOT.glob('video/docs/**/*.vcv'), *ROOT.glob('docs/**/*.vcv'),
           *ROOT.glob('link/patches/**/*.vcv')]
print(len(samples), 'source patches,', sum(patch(p.read_bytes(), p) for p in samples), 'references')
lab = ROOT / 'video/tests/Take Lab.vcv'
require(patch(lab.read_bytes(), lab, allowed=models | {'TakeLab'}) == 4, 'Take Lab fixture')
for archive in args.archives:
    if archive.suffix == '.zip':
        with zipfile.ZipFile(archive) as z:
            preset = json.loads(z.read('signal cult.vcvm'))
            require(preset['plugin'] == 'Inklen-CableColourKey' and preset['model'] == 'CableColourKey'
                    and preset['data']['cableColors'] == ['#f3374b', '#ffb437', '#00b56e', '#3695ef',
                    '#e548d0', '#343438', '#ff8126', '#d1d1d5', '#24d9dc'], f'Invalid palette in {archive}')
            names = [name for name in z.namelist() if name.endswith('.vcv')]
            require(names, f'No examples in {archive}')
            print(archive.name, len(names), 'patches,', sum(patch(z.read(n), n) for n in names), 'references')
    else:
        package(archive)
