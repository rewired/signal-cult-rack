"""Load a public Drift composition without rewriting PackOne's JSON real tokens."""
import json
import math


def load_composition(path):
    patch = json.loads(path.read_bytes())
    modules = patch['modules']
    targets = {m['id']: m['model'] for m in modules
               if m['plugin'] == 'SignalCultRack' and m['model'] in ('Drift', 'Recorder')}
    glue, = [m for m in modules if m['plugin'] == 'Stoermelder-P1' and m['model'] == 'Glue']
    for label in glue['data']['labels']:
        model = targets.pop(label['moduleId'], None)
        if not model:
            continue
        if any(type(label[k]) is not float or not math.isfinite(label[k])
               for k in ('x', 'y', 'width', 'size', 'angle', 'skew', 'opacity')):
            raise ValueError(f'{path}: {model} needs real GLUE coordinates')
        x, y, width, size = (label[k] for k in ('x', 'y', 'width', 'size'))
        panel = 750 if model == 'Drift' else 180
        if (min(x, y) < 0 or min(width, size, label['opacity']) <= 0
                or abs(x - (panel - width) / 2) > 0.0001):
            raise ValueError(f'{path}: invalid or off-center {model} label')
        # Drift has a narrow gap between FILL and ALL and a second strip
        # between the button legends and the display for longer labels.
        if model == 'Drift' and not ((width <= 48 and y + size <= 35)
                                    or (y >= 36 and y + size <= 46)):
            raise ValueError(f'{path}: Drift label overlaps the control area')
    if targets:
        raise ValueError(f'{path}: missing GLUE labels for {targets}')
    return patch
