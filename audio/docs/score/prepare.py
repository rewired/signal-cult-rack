"""Prepare the Score listening examples and Rack downloads."""
import base64
import json
from build_manual import write_site_asset
from composition_patch import load_composition


def prepare(config, *, site, project_root):
    root = project_root
    config['version'] = json.loads((root.parent / 'plugin.json').read_text('utf8'))['version']
    media = root / 'docs/score/media'
    assets = {}

    def uri(path):
        data = path.read_bytes()
        if site:
            return write_site_asset(site, data, path.stem, 'mp3')
        return 'data:audio/mpeg;base64,' + base64.b64encode(data).decode('ascii')

    def js(value):
        return json.dumps(value, ensure_ascii=False, separators=(',', ':')).replace('</', '<\\/')

    names = ['Voltage', 'Body', 'Horizon', 'Smoke']
    scores = root.parent / 'docs/score'
    assets['THREELINES'] = js(load_composition(scores / 'Three Lines.vcv'))
    assets['THREEINPUTS'] = js((scores / 'Three Inputs.score').read_text('utf8'))
    assets['KEYNOTEPATCHES'] = js([load_composition(scores / f'Keynote - {name}.vcv') for name in names])
    assets['KEYNOTEAUDIO'] = js([uri(media / f'keynote-{name.lower()}.mp3') for name in names])
    assets['CROSSINGPATCH'] = js(load_composition(scores / 'Crossing.vcv'))
    assets['TIDEPATCH'] = js(load_composition(scores / 'Tide.vcv'))
    assets['METERPATCHES'] = js([load_composition(root.parent / 'docs/score' / (name+'.vcv'))
                                    for name in ['Five and Seven','Three against Five']])
    return assets
