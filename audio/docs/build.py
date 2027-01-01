"""Build the portable Audio manuals from local SVG panels and shared/kit."""
import os
if os.getenv("GITHUB_ACTIONS"):
    raise SystemExit("Build manuals locally with tools/local_manuals.py")
from pathlib import Path
import argparse, hashlib, json, shutil, subprocess, sys, tempfile

args = argparse.ArgumentParser()
args.add_argument('--site', type=Path, help='Build the online manual here, with separate media')
args.add_argument('--manuals-only', action='store_true', help='Skip release packaging')
args.add_argument('--kit', type=Path, help='Use a local shared kit for preview builds')
args = args.parse_args()
site = args.site
if site:
    site.mkdir(exist_ok=True, parents=True)

root = Path(__file__).resolve().parents[1]
kit = args.kit.resolve() if args.kit else root / '../shared' / 'kit'
docs = root / 'docs' / 'drift'
examples = root / 'examples'


def read(path):
    return path.read_text(encoding='utf8')


manifest = json.loads(read(root.parent / 'plugin.json'))


def with_intro(page):
    return page.replace('@@ENTRY_CSS@@', read(root / 'docs/entry.css')).replace('@@INSTALL@@', read(root / 'docs/install.html') + read(root.parent / 'shared/kit/docs/install.html'))


manual_names = {'drift': 'Drift', 'score': 'Score', 'filtercult': 'FilterRite', 'overchoir': 'Overchoir', 'ampcone': 'AmpCone', 'strange-pact': 'Strange Pact', 'tape': 'Tape', 'tension': 'Tension', 'revenant': 'Revenant', 'nixie': 'Cold Cathode', 'hot-cathode': 'Hot Cathode', 'rotor': 'rotor', 'analog': 'Analog Suite', 'drums': 'Drums', 'particles': 'Particles'}
for key, name in manual_names.items():
    config = root.parent / "particles/docs" if key == "particles" else root / "docs" / key
    cmd = [sys.executable, '-X', 'utf8', str(kit / 'docs/build_manual.py'),
           '--config', str(config / 'manual.json'), '--project-root', str(root)]
    if site:
        cmd.extend(['--site', str(site.resolve() / key)])
    else:
        cmd.extend(['--offline', str(root / f'{name}.html')])
    subprocess.run(cmd, check=True)

if site:
    sys.path.insert(0, str(kit / 'docs'))
    from web_assets import render_overview, write_icon_license

    assets = site / 'assets'
    assets.mkdir(exist_ok=True)
    for filename in ['signal-cult-favicon-dark.svg', 'signal-cult-dark.svg', 'Oxanium-SemiBold.ttf', 'Oxanium-OFL.txt', 'Signal-Cult.txt']:
        shutil.copyfile(kit / 'assets/brand' / filename, assets / filename)
    shutil.copyfile(root / 'docs/overchoir/Overchoir-dark.webp', assets / 'Overchoir-dark.webp')
    shutil.copyfile(root / 'LICENSE', assets / 'GPL-3.0.txt')
    shutil.copyfile(docs / 'panels/all-dark.svg', assets / 'all-dark.svg')
    shutil.copyfile(root / 'docs/filtercult/media/panel.png', assets / 'filter-dark.png')
    shutil.copyfile(root / 'docs/score/media/Score-dark.webp', assets / 'Score-dark.webp')
    for panel in [
        docs / 'panels/DriftInPoly-dark.svg', docs / 'panels/DriftOutPoly-dark.svg',
        root / 'docs/filtercult/media/control-dark.png',
        root / 'docs/score/media/ScoreIn-dark.webp', root / 'docs/score/media/ScoreOut-dark.webp',
        root / 'docs/ampcone/media/Amp-dark.webp', root / 'docs/ampcone/media/Cone-dark.webp',
        root / 'docs/strange-pact/media/StrangePact-dark.webp', root / 'docs/tape/media/Tape-dark.webp',
        root / 'docs/tension/media/Tension-dark.webp',
        root / 'docs/revenant/media/Revenant-dark.webp',
        root / 'docs/nixie/media/Nixie-dark.webp',
        root / 'docs/hot-cathode/media/HotCathode-dark.webp',
        root / 'docs/rotor/media/Rotor-dark.png',
        root / 'docs/rotor/media/Gearbox-dark.png',
        root / 'docs/nixie/media/NixieOverdrive-dark.webp',
        *sorted((root / 'docs/analog/media').glob('*-dark.webp')),
        *sorted((root / 'docs/drums/media').glob('*-dark.webp')),
        *(root.parent / f'particles/docs/captures/{name}-dark.png'
          for name in ('Imprint', 'Dust', 'Decay', 'Corrupt')),
    ]:
        shutil.copyfile(panel, assets / panel.name)
    for theme in ('light', 'dark'):
        filename = f'Plate4P-{theme}.svg'
        shutil.copyfile(root / 'docs/panels' / filename, assets / filename)
    landing = with_intro(read(root / 'docs/index.html'))
    landing = landing.replace('@@VERSION@@', manifest['version'])
    landing = landing.replace('@@TOKENS_CSS@@', read(kit / 'docs/tokens.css'))
    for script in ('illustrations.js', 'motion.js'):
        shutil.copyfile(kit / 'docs' / script, assets / script)
    shutil.copyfile(kit / 'assets/brand/audio-grey.webp', assets / 'audio-grey.webp')
    audio = json.loads(read(kit / 'docs/products.json'))['products']['audio']
    landing = landing.replace('@@AUDIO_CANONICAL@@', audio['siteUrl'])
    landing = landing.replace('@@DOWNLOAD_URL@@', audio['releasesUrl'])
    landing = landing.replace('@@COVER_CSS@@', read(kit / 'docs/cover.css').replace(
        '@@SCENE_IMAGE@@', 'assets/audio-grey.webp'))
    landing = landing.replace('@@AUDIO_ART@@', read(root / 'docs/audio-hero.html')).replace(
        '@@COVER_TEXT@@', audio['coverText'])
    # Preserve bookmarks to the retired standalone manual.
    (site / 'plate').mkdir(exist_ok=True)
    (site / 'plate/index.html').write_text(
        '<!doctype html><meta charset="utf-8"><meta http-equiv="refresh" content="0;url=../#plate">'
        '<a href="../#plate">Plate 4P</a>', encoding='utf-8')
    shutil.copyfile(root / 'NOTICES.md', assets / 'NOTICES.txt')
    write_icon_license(assets)
    (site / 'index.html').write_text(render_overview(landing), encoding='utf-8')


def sha256(path):
    digest = hashlib.sha256()
    with path.open('rb') as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b''):
            digest.update(chunk)
    return digest.hexdigest()


if not site:
    for name in manual_names.values():
        page = (root / f'{name}.html').read_bytes()
        for other in manual_names.values():
            if name != other and f'href="{other}.html#'.encode() not in page:
                raise ValueError(f'Missing offline link to {other} in {name}')

if not site and not args.manuals_only:
    sys.path.insert(0, str(kit / 'docs'))
    from reproducible_zip import ReleaseZip

    version = manifest['version']
    release = root / 'release' / f'v{version}'
    release.mkdir(parents=True, exist_ok=True)
    prefix = f'SignalCultAudio-{version}'
    manuals = {name: f'{prefix}-{name.replace(" ", "")}-Manual.html' for name in manual_names.values()}
    patches = sorted(examples.rglob('*.vcv'), key=Path.as_posix)
    with tempfile.TemporaryDirectory(dir=release) as folder:
        stage = Path(folder)
        archive = stage / f'{prefix}-Patches.zip'
        with ReleaseZip(archive, compresslevel=2) as z:
            for path in [*patches, examples / 'README.md', *sorted(examples.glob('*/Guide.md')), examples / 'drums/README.md', examples / 'analog/README.md', examples / 'rotor/Iron Return.wav']:
                z.write(path, path.relative_to(examples))
            for path in [root / 'LICENSE', root / 'NOTICES.md', *sorted((root / 'licenses').glob('*.txt'), key=Path.as_posix)]:
                z.write(path, path.relative_to(root))
            z.write(kit / 'assets/brand/Signal-Cult.txt', 'licenses/Signal-Cult.txt')
            z.write(root / 'docs' / 'START HERE.txt', 'START HERE.txt')
            z.write(kit / 'docs' / 'signal cult.vcvm', 'signal cult.vcvm')
            z.write(kit / 'docs' / 'classic' / 'signal cult.vcvm', 'classic/signal cult.vcvm')
            z.write(root / 'FilterRite.html', 'FilterCult.html')
            for name in manuals:
                z.write(root / f'{name}.html', f'{name}.html')

        subprocess.run([sys.executable, str(kit / "check_licenses.py"), str(archive)], cwd=root, check=True)
        # Standalone downloads use versioned names. Inside the ZIP the links stay relative.
        for name, filename in manuals.items():
            page = (root / f'{name}.html').read_bytes()
            for other, target in manuals.items():
                if other == name:
                    continue
                link = f'href="{other}.html#'.encode()
                if link not in page:
                    raise ValueError(f'Missing offline link to {other} in {name}')
                page = page.replace(link, f'href="{target}#'.encode())
            (stage / filename).write_bytes(page)
        outputs = [archive, *(stage / f for f in manuals.values())]
        files = outputs + list(release.glob('*.vcvplugin'))
        sums = stage / 'SHA256SUMS.txt'
        sums.write_text(''.join(f'{sha256(f)}  {f.name}\n' for f in sorted(files, key=lambda p: p.name)), encoding='ascii')
        for path in [*outputs, sums]:
            path.replace(release / path.name)
    print(f'{len(patches)} example patches · {release / archive.name}')
