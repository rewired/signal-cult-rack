"""Build three silent Scenes lessons. Personal files go to a separate staging directory."""
import argparse
from copy import deepcopy
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def read(path):
    return json.loads((ROOT / path).read_bytes())


VERSION = read("plugin.json")["version"]
KEY = read("shared/kit/docs/signal cult.vcvm")
LAB = {m["model"]: m for m in read("audio/docs/drift/lab-template.vcv")["modules"]}
DRIFT = next(m for m in read("audio/examples/Drift - Four Scenes.vcv")["modules"] if m["model"] == "Drift")
TITLES = ["Track to Picture", "Picture to Track", "Blend Plus"]
YELLOW, CYAN, PEACH = "#ffe096", "#7afcff", "#ffc9ae"


def lesson(title):
    mix = title == TITLES[2]
    modules, cables, labels = [], [], []

    def add(mid, model, x, row=0, params=None, data=None, plugin="SignalCult", version=VERSION):
        m = dict(id=mid, model=model, plugin=plugin, version=version, pos=[x, row])
        if params is not None:
            m["params"] = [dict(id=k, value=float(v)) for k, v in params.items()]
        if data is not None:
            m["data"] = deepcopy(data)
        modules.append(m)
        return m

    def label(mid, text, hp, width, color=CYAN):
        labels.append(dict(moduleId=mid, text=text, x=(hp*15.-width)/2, y=1., width=float(width),
                           size=10., angle=0., skew=0., color=color, fontColor="#121216", opacity=1., font=0))

    def wire(src, out, dst, port, key):
        cables.append(dict(id=9000+len(cables), outputModuleId=src, outputId=out,
                           inputModuleId=dst, inputId=port, color=KEY["data"]["cableColors"][key-1]))

    add(8200, KEY["model"], 0, data=KEY["data"], plugin=KEY["plugin"], version=KEY["version"])
    go = deepcopy(LAB["Goto"]["data"])
    jumps = [31, 1, -1, -1, 101, 105 if mix else 102, -1, -1, -1, -1]
    go.update(smoothTransition=True, jumpPoints=[dict(moduleId=i, zoom=-.18 if i == 105 else 0.) for i in jumps])
    add(621, "Goto", 4, data=go, plugin="Stoermelder-P1", version="2.7.0")
    add(620, "Glue", 7, plugin="Stoermelder-P1", version="2.7.0")["data"] = dict(
        labels=labels, cableLabels=[], skewLabels=False)

    # Reuse the shipped bank intact. Only gates and clock leave Drift.
    params = {p["id"]: p["value"] for p in DRIFT["params"]}
    params.update({0: 0, 1: 0, 2: 0, 12: 3, 242: 1, 308: 0, 580: 4 if title == TITLES[1] else 0})
    add(1, "Drift", 11, 1, params, DRIFT["data"])
    label(1, ["Pad gates", "Linked bank", "Beat clock"][TITLES.index(title)], 50, 82, YELLOW)
    pm = deepcopy(LAB["PatchMaster"])
    pm.update(id=601, pos=[55, 0])
    pm["data"]["tileNames"][8] = "CLOCK"
    pm["data"]["maps"][5].update(moduleId=32, paramId=0)
    modules.append(pm)
    add(32, "Push", 59, params={0: 0}, plugin="Fundamental", version="2.6.4")
    add(31, "Monitor", 31)
    label(31, "Result", 24, 50)
    wire(1, 32, 101, 2, 4)
    wire(32, 0, 101, 3, 4)
    if title == TITLES[0]:
        wire(1, 29, 101, 6, 4)
    elif title == TITLES[1]:
        wire(101, 0, 1, 14, 3)

    add(102, "Pattern", 62, params={0: 0, 1: 5, 2: 0, 3: .58})
    label(102, "Rings" if mix else "Geometry", 10, 68)
    if mix:
        add(103, "Pattern", 72, params={0: 1, 1: 11, 2: 0, 3: .06})
        label(103, "Stripes", 10, 52)
        add(105, "BlendPlus", 61, 1, {0: 1, 1: 0, 10: 0, 18: 1, 26: 1, 35: 0})
        label(105, "Layer mix", 72, 72)
        wire(102, 0, 105, 0, 5)
        wire(103, 0, 105, 2, 5)
        wire(105, 0, 31, 0, 5)
        targets = [(105, i) for i in (0, 1, 10, 18, 26, 35)]
        looks = [("Rings", "Solo the first layer", 0, [1, 0, 0, 1, 1, 0]),
                 ("Screen", "Bring in stripes through group A", 2, [1, 1, 3, 0, 0, 1]),
                 ("Difference", "Send stripes straight to the master", 0, [1, 1, 8, 0, 0, 0]),
                 ("Multiply", "Reduce stripe opacity", 2, [1, .6, 2, 0, 0, 0])]
    else:
        wire(102, 0, 31, 0, 5)
        targets = [(102, i) for i in (0, 1, 3)]
        looks = [("Rings", "Wide rings", 0, [0, 5, .58]),
                 ("Stripes", "Parallel lines", 0, [1, 9, .07]),
                 ("Grid", "Fine grid", 0, [2, 22, .86]),
                 ("Pulse", "Two broad rings", 0, [0, 2, .62])]
    pads = [dict(name=name, note=note, fade=float(fade), react=[1., 1.],
                 color=color, values=list(map(float, values)))
            for (name, note, fade, values), color in zip(looks, ["#3695ef", "#ff8126", "#e548d0", "#00b56e"])]
    add(101, "Scenes", 11, params={10: 2 if title == TITLES[1] else 1},
        data=dict(version=1, active=0, steps=8, sections=0,
                  targets=[dict(module=i, param=p) for i, p in targets], scenes=pads+[{}]*4))
    label(101, "Mix cues" if mix else "Look cues", 20, 72)
    add(40, "VCA", 83 if mix else 73, plugin="Fundamental", version="2.6.4")
    label(40, "Silent L/R", 5, 64, PEACH)
    add(41, "AudioInterface2", 88 if mix else 78, params={0: 1}, data=dict(dcFilter=True), plugin="Core", version="2.6.6")
    label(41, "Out 1+2", 5, 50, PEACH)
    for channel in (0, 1):
        wire(40, channel, 41, channel, 1)
    return dict(version="2.6.6", zoom=-.55, gridOffset=[-2., -.12], modules=modules, cables=cables)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--personal-stage", type=Path)
    args = parser.parse_args()
    for title in TITLES:
        patch = lesson(title)
        target = ROOT / "docs/scenes"
        if args.personal_stage:
            target = args.personal_stage.resolve()
            if target == (ROOT / "docs/scenes").resolve():
                parser.error("Choose a separate personal staging folder")
            target.mkdir(parents=True, exist_ok=True)
            patch["modules"][-1]["data"]["audio"] = dict(driver=6, deviceName="Line (Steinberg UR816C)",
                sampleRate=48000., blockSize=256, inputOffset=0, outputOffset=0)
        (target / f"Scenes - {title}.vcv").write_bytes((json.dumps(patch, indent=2)+"\n").encode())
