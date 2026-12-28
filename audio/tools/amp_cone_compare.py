"""Render the neutral and personal test rigs into a fresh output directory."""
import argparse
from copy import deepcopy
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
VERSION = json.loads((ROOT / "plugin.json").read_bytes())["version"]
PROGRAM = """(score "Copper Steps"
  (tempo 108)
  (meter 4 4)
  (let bass (omn "q e2 e b2 stacc -e e e3 stacc d3 q b2
                   e c2 stacc -e q g2 e b2 stacc c3 stacc q g2
                   q a2 e e3 stacc g3 stacc -e e a2 q c3
                   e b1 stacc b2 stacc q fs2 e a2 stacc b2 stacc -q"))
  (let keys (omn "-e e g3b3fs4 stacc -q e d4g4 stacc -e q b3e4
                   -q e e3b3d4 stacc -e q g3e4 -e e d4 stacc
                   -e e c4e4b4 stacc -e e g4 stacc q e4a4 -q
                   -q e fs3a3d4 stacc -e e b3ds4 stacc -e -q"))
  (out poly A bass)
  (out poly B keys))"""
# K-weighted RMS matched over the original four-bar loop at 48 kHz.
TRIM = [.570, .562, .588, .526]
PEACH, YELLOW = "#ffae88", "#ffd788"


def build():
    template = json.loads((ROOT / "audio/examples/Drift - Stereo Canon.vcv").read_bytes())
    modules, wires = [], []

    def copy(model, x):
        m = deepcopy(next(m for m in template["modules"] if m["model"] == model))
        m["pos"] = [x, 0]
        modules.append(m)
        return m

    colors = copy("CableColourKey", 0)["data"]["cableColors"]
    goto = copy("Goto", 4)["data"]
    labels = copy("Glue", 7)["data"]["labels"]
    labels.clear()
    goto["centerModule"] = 1
    for i, point in enumerate(goto["jumpPoints"], 1):
        point.clear()
        target, zoom = {1: (601, -.45), 6: (1, -.25), 7: (11, -.70), 8: (12, -.65)}.get(i, (-1, 0.))
        point.update(moduleId=target, zoom=zoom)

    def add(i, model, x, y, hp, text, params=None, plugin="Fundamental", color=PEACH):
        versions = {"SignalCult": VERSION, "Fundamental": "2.6.4", "CountModula": "2.6.0", "Core": "2.6.6"}
        m = dict(id=i, plugin=plugin, model=model, version=versions[plugin], pos=[x, y],
                 params=[dict(id=k, value=float(v)) for k, v in (params or {}).items()])
        modules.append(m)
        width = min(float(hp*15-4), float(len(text)*6+10))
        labels.append(dict(moduleId=i, x=(hp*15-width)/2, y=350. if model == "RandomAccessSwitch81" else 1., width=width, size=10.0,
                           text=text, color=color, fontColor="#121216", angle=0., skew=0.,
                           opacity=1., font=0))
        return m

    def wire(src, jack, dest, port, color=1):
        wires.append(dict(id=len(wires)+1, outputModuleId=src, outputId=jack,
                          inputModuleId=dest, inputId=port, color=colors[color-1]))

    for x, title, buttons, target, offset in [
        (10, "PLAY", ["RUN", "RST"], 1, 0),
        (14, "HEAR", ["DRY", "AMP", "CONE", "BOTH"], 20, 1)
    ]:
        pm = copy("PatchMaster", x)
        pm["id"] = 601+offset
        data = pm["data"]
        data["tileNames"][8] = title
        data["tileOrders"] = [8, *range(len(buttons))]+[-1]*(15-len(buttons))
        for index, name in enumerate(buttons):
            data["tileNames"][index] = name
            data["tileInfos"][index] = 180 if offset else 197-index
            data["maps"][4*index].update(moduleId=target, paramId=index)

    # The gap isolates the first two processors. Only the pair on the right docks.
    for i, x, model, label in [(10, 46, "Amp", "2  Amp only"), (11, 69, "Cone", "3  Speaker only"),
                               (12, 92, "Amp", "4  Power stage"), (13, 114, "Cone", "4  Coupled speaker")]:
        add(i, model, x, 0, 22, label, plugin="SignalCult")
    switch = add(20, "RandomAccessSwitch81", 18, 0, 14, "Listen 1–4", plugin="CountModula")
    switch["data"] = dict(moduleVersion=1, selection=0, theme=0)
    add(21, "8vert", 32, 0, 8, "Match 1–4", dict(enumerate(TRIM)))
    add(8, "AudioInterface2", 40, 0, 5, "L + R", {0: .65}, "Core")
    score = add(1, "Score", 36, 1, 40, "Copper Steps   /   108 BPM", {0: 0, 1: 0}, "SignalCult", YELLOW)
    score["data"] = dict(schema=4, program=PROGRAM, settings=[0, -1, 1984, 0, -1], take=[0, 48000, []])
    add(30, "VCO", 77, 1, 9, "Low triangle")
    add(31, "ADSR", 86, 1, 9, "Bass contour", dict(enumerate([.10, .54, .58, .34])), color=YELLOW)
    add(32, "VCA-1", 95, 1, 3, "Bass", {0: .78, 1: 1})
    add(33, "VCO", 99, 1, 9, "Chord saw")
    add(34, "ADSR", 108, 1, 9, "Short pluck", dict(enumerate([.12, .53, .10, .42])), color=YELLOW)
    add(35, "VCA-1", 117, 1, 3, "Pick", {0: .45, 1: 1})
    add(36, "Sum", 120, 1, 3, "Keys")
    add(37, "Mixer", 123, 1, 3, "Dry", {0: .88})
    for lane, osc, shape in [(0, 30, 1), (8, 33, 2)]:
        wire(1, lane, osc, 0, 2)
        wire(1, lane+1, osc+1, 4, 4)
        wire(osc+1, 0, osc+2, 0, 3)
        wire(osc, shape, osc+2, 1)
    wire(35, 0, 36, 0)
    wire(32, 0, 37, 0)
    wire(36, 0, 37, 1)
    for target in [10, 11, 12]:
        wire(37, 0, target, 0)
    for row, (source, port) in enumerate([(37, 0), (10, 1), (11, 7), (13, 7)]):
        wire(source, port, 21, row)
        wire(21, row, 20, row)
    for side in [0, 1]:
        wire(20, 0, 8, side)
    return dict(version="2.6.6", zoom=-.82, gridOffset=[-2.0, -.05], modules=modules, cables=wires)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    folder = parser.parse_args().directory
    patch = build()
    for variant in ["Neutral", "Personal"]:
        path = folder / variant / "Copper Steps.vcv"
        path.parent.mkdir(parents=True, exist_ok=True)
        if variant == "Personal":
            next(m for m in patch["modules"] if m["id"] == 8)["data"] = dict(audio=dict(
                driver=6, deviceName="Line (Steinberg UR816C)", sampleRate=48000., blockSize=256,
                inputOffset=0, outputOffset=0))
        with path.open("x", encoding="utf8") as file:
            json.dump(patch, file, indent=2, ensure_ascii=False)
