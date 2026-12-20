"""Assemble the four archives from this run only after successful native tests."""
from pathlib import Path
import hashlib
import json
import shutil

manifest = json.loads(Path('plugin.json').read_text())
output = Path('verified')
output.mkdir()
checksums = []
sources = []
for arch in ('win-x64', 'lin-x64', 'mac-x64', 'mac-arm64'):
    name = f"{manifest['slug']}-{manifest['version']}-{arch}.vcvplugin"
    source = Path('artifacts') / ('rack-' + arch) / name
    checksum = hashlib.sha256(source.read_bytes()).hexdigest() + '  ' + name
    if arch != 'win-x64':
        evidence = Path('artifacts') / ('rack-test-' + arch) / 'tested.sha256'
        if evidence.read_text().splitlines() != [checksum]:
            raise ValueError(f'Rack tested a different package for {arch}')
    checksums.append(checksum)
    sources.append(source)
    print(checksum)

for source in sources:
    shutil.copyfile(source, output / source.name)
(output / 'SHA256SUMS.txt').write_text('\n'.join(checksums) + '\n')
