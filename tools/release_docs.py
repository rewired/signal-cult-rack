"""Build the combined site and the actual release downloads from one Git export."""
import hashlib
import json
import os
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import shutil
import subprocess
import sys
import time
import zipfile

import pages


def require(ok, message):
    if not ok:
        raise ValueError(message)


def write(path, data):
    tmp = path.with_suffix('.tmp')
    pages.save(tmp, data)
    tmp.replace(path)


def run(src, *args):
    subprocess.run([sys.executable, '-X', 'utf8', *args], cwd=src, check=True)


def build_products(src):
    # Each worker owns a product's _site, temporary files and media cache.
    def product(name):
        run(src, 'tools/local_manuals.py', '--combined', '--web-only', name)
        if name in ('audio', 'video'):
            # No --preview here. Packaging also renders the offline copy.
            run(src/name, 'docs/build.py')
        elif name in ('link', 'patchport'):
            run(src, 'tools/local_manuals.py', '--offline-only', name)
            if name == 'link':
                run(src, 'link/patches/LAN16/package.py')

    run(src, 'assemble.py', 'check')
    with ThreadPoolExecutor(max_workers=int(os.getenv('SC_BUILD_JOBS', '3'))) as pool:
        list(pool.map(product, ['video', 'audio', 'link', 'patchport', 'shared']))
    # The per-product calls cannot build the cross-product module index.
    run(src, 'shared/module_pages.py')


def examples(job, dest):
    src = job/'src'
    version = pages.read(src/'plugin.json')['version']
    zips = []
    for product, names in [('audio', ['Drift', 'Score', 'FilterRite', 'Overchoir', 'AmpCone', 'Strange Pact', 'Tape', 'Tension', 'Revenant', 'Cold Cathode', 'Hot Cathode', 'rotor', 'Particles']), ('video', ['Signal Cult - Visual Manual']),
                           ('link', ['Signal Cult Link'])]:
        prefix = f'SignalCult{product.title()}-{version}-'
        base = src/product
        folder = base/('build' if product == 'link' else 'release/v'+version)
        archive = dest/(prefix+('LAN16' if product == 'link' else 'Patches')+'.zip')
        shutil.copyfile(folder/archive.name, archive)
        zips.append(archive)
        with zipfile.ZipFile(archive) as z:
            require(len(z.namelist()) == len(set(z.namelist())) and not z.testzip(), archive.name)
            require(not any(Path(n).name == 'Plate.html' for n in z.namelist()), 'Unexpected Plate.html')
            require(z.read('signal cult.vcvm') == (src/'shared/kit/docs/signal cult.vcvm').read_bytes(),
                    'Wrong root preset')
            if product == 'audio':
                examples = base/'examples'
                for item in [*examples.rglob('*.vcv'), *examples.glob('*/Guide.md'), examples/'rotor/Iron Return.wav']:
                    require(z.read(item.relative_to(examples).as_posix()) == item.read_bytes(), item.name)
            if product == 'video':
                for patch in (src/'docs/scenes').glob('*.vcv'):
                    require(z.read('Scenes/'+patch.name) == patch.read_bytes(), patch.name)
            for name in names:
                file = name+'.html'
                data = z.read(file)
                require(data == (base/file).read_bytes(), file)
                standalone = prefix+(name.replace(' ', '')+'-' if product == 'audio' else '')+'Manual.html'
                if product == 'audio':
                    for other in names:
                        if other != name:
                            link = f'href="{other}.html#'.encode()
                            require(link in data, f'Missing link to {other} in {file}')
                            filename = other.replace(' ', '')
                            data = data.replace(link, f'href="{prefix}{filename}-Manual.html#'.encode())
                origin = base/file if product == 'link' else folder/standalone
                require(origin.read_bytes() == data, standalone)
                shutil.copyfile(origin, dest/standalone)
    run(src, 'verify.py', *zips)


def hashes(folder):
    return {n: pages.digest(p) for n, p in pages.files(folder)}


def driver_key():
    files = [Path(__file__), Path(pages.__file__), pages.ROOT/'tools/check_pages.cjs',
             *sorted((pages.ROOT/'shared/kit/docs').glob('check*.cjs')), pages.ROOT/'audio/docs/check-site.cjs']
    return hashlib.sha256(''.join(map(pages.digest, files)).encode()).hexdigest()


def build(sha, folder):
    """Resume QA independently of expensive rendering. Never replace the active preview."""
    folder.mkdir(exist_ok=True, parents=True)
    state = folder/'docs.json'
    key = driver_key()
    info = pages.read(state) if state.exists() else {}
    target = folder/'downloads'
    job = pages.OUT/info.get('job', 'missing')
    if (info.get('source') != sha or info.get('driver') != key or not job.is_dir()
            or not target.is_dir() or info.get('files') != hashes(target)
            or info.get('inputs') != pages.fingerprints(job)
            or pages.inventory(job/'site') != pages.read(job/'manifest.json')):
        start = time.monotonic()
        job = pages.generate(sha, 'both', builder=build_products)
        pages.assemble(job, activate=False)
        target.mkdir(exist_ok=True)
        examples(job, target)
        info = dict(source=sha, driver=key, job=job.name, files=hashes(target),
                    inputs=pages.fingerprints(job), build_seconds=round(time.monotonic()-start, 2))
        require(len(info['files']) == len(pages.MANUALS) - 1 + 3, 'Unexpected documentation downloads')
        write(state, info)
    if not info.get('checked') or not (job/'qa.json').exists() or pages.digest(job/'qa.json') != info['checked']:
        start = time.monotonic()
        pages.check(job, full_offline=True)
        pages.simulate(job, None)
        info.update(checked=pages.digest(job/'qa.json'), check_seconds=round(time.monotonic()-start, 2))
        write(state, info)
    print('Local release documentation verified', job, flush=True)
    return job
