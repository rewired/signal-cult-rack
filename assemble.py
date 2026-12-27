"""Build the combined Rack manifest and deterministic package inventory."""
import json
from pathlib import Path
import shutil
import sys

ROOT = Path(__file__).resolve().parent
PARTS = ('audio', 'video', 'link')
MANIFEST = ROOT / 'plugin.json'


def manifest():
    result = json.loads(MANIFEST.read_text('utf8'))
    result.update(slug='SignalCult', name='Signal Cult', brand='Signal Cult',
                  author='Signal Cult', license='GPL-3.0-or-later', modules=[])
    seen = set()
    # Particles uses the combined Audio + Video adapter, so its models
    # cannot be advertised by either standalone component build.
    particles = json.loads((ROOT / 'particles/rack.json').read_text('utf8'))
    for part in PARTS:
        src = json.loads((ROOT / part / 'plugin.json').read_text('utf8'))
        for mod in src['modules'] + particles.get(part, []):
            if mod['slug'] == 'Plate':
                size = {'link': '2P', 'audio': '4P', 'video': '8P'}[part]
                mod.update(slug='Plate' + size, name='Plate ' + size)
            key = mod['slug'].lower()
            if key in seen or not mod.get('manualUrl'):
                raise ValueError(f"Duplicate ID or missing manual in {part}: {mod}")
            seen.add(key)
            result['modules'].append(mod)
    return json.dumps(result, indent=2, ensure_ascii=False) + '\n'


def stage(arch):
    files = {}

    def add(src, dst):
        key = str(dst).lower()
        if key in files:
            raise ValueError(f"Resource collision: {dst}")
        files[key] = (src, Path(dst))

    for part in PARTS:
        base = ROOT / part
        for src in (base / 'res').rglob('*'):
            rel = src.relative_to(base)
            if not src.is_file():
                continue
            if rel.parts[1] == 'panel-icons':
                continue  # The root Shared Kit target stages the canonical icons.
            if rel.parts[1] == 'brand' and (ROOT / 'shared/kit/assets/brand' / src.name).exists():
                continue
            if part != 'video' and src.name in ('Plate.svg', 'Plate-dark.svg'):
                rel = rel.with_name(part.title() + src.name)
            add(src, rel)
        for src in (base / 'licenses').glob('*.txt'):
            add(src, Path('licenses') / part / src.name)
        add(base / 'NOTICES.md', Path('licenses') / part / 'NOTICES.md')
    for src in (ROOT / 'audio/examples/filtercult').glob('*.vcv'):
        add(src, Path('examples/filtercult') / src.name)
    add(ROOT / 'shared/kit/assets/brand/Oxanium-OFL.txt', 'licenses/Oxanium-OFL.txt')
    for rel in ['LICENSE.md', 'GNU-GPL-v2.0.md', 'modules/asio-standalone/COPYING',
                'modules/asio-standalone/LICENSE_1_0.txt']:
        add(ROOT / 'link/dep/link' / rel, 'licenses/link/' + Path(rel).name)
    if not arch.startswith('win'):
        add(ROOT / 'link/OpenSSL-license.txt', 'licenses/link/OpenSSL-license.txt')
    # Only remove obsolete files created by the previous staging pass.
    index = ROOT / '.staged.json'
    if index.exists():
        for name in json.loads(index.read_text('utf8')):
            old = (ROOT / name).resolve()
            if old.is_relative_to(ROOT) and old.relative_to(ROOT).parts[0] in ('licenses','examples','res') and name.lower() not in files:
                old.unlink(missing_ok=True)
    for src, dst in files.values():
        (ROOT / dst).parent.mkdir(exist_ok=True, parents=True)
        shutil.copyfile(src, ROOT / dst)
    index.write_text(json.dumps([str(dst) for _, dst in files.values()]), 'utf8')


if __name__ == '__main__':
    data = manifest()
    if sys.argv[1] == 'manifest':
        MANIFEST.write_bytes(data.encode('utf8'))
    elif MANIFEST.read_text('utf8') != data:
        raise SystemExit('Manifest differs from sources. Run python assemble.py manifest')
    elif sys.argv[1] == 'stage':
        stage(sys.argv[2])
    elif sys.argv[1] == 'check':
        from tools.check_panel_controls import check
        check()
    else:
        raise SystemExit('Expected manifest, check or stage <architecture>')
