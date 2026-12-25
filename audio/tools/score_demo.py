"""Generate a P3 or Studio lab patch in a separate test directory."""
import argparse
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
VERSION = json.loads((ROOT / "plugin.json").read_bytes())["version"]


def build(personal=False, studio=False):
    audio = json.loads((ROOT / "audio/examples/Drift - Stereo Canon.vcv").read_bytes())
    video = json.loads((ROOT / "video/Blend Plus.vcv").read_bytes())
    modules, cables = [], []

    def add(module, x, y):
        module["pos"] = [x, y]
        if module["plugin"] == "SignalCult":
            module["version"] = VERSION
        modules.append(module)
        return module

    def template(patch, name):
        return next(m for m in patch["modules"] if m["model"] == name)

    key = add(template(video, "CableColourKey"), 0, 0)
    colors = key["data"]["cableColors"]
    goto = add(template(video, "Goto"), 4, 0)
    glue = add(template(video, "Glue"), 7, 0)
    labels = glue["data"]["labels"] = []
    goto["data"]["centerModule"] = 1
    for i, point in enumerate(goto["data"]["jumpPoints"]):
        point.clear()
        point.update(moduleId={0: 101, 2: 10, 4: 3, 5: 102, 6: 103}.get(i, -1), zoom=-0.65)

    for i, x, y in [(101, 10, 0), (102, 10, 1), (103, 10, 2)]:
        graph = [[0, 0, 0], [3, 1, 0], [4, 2, 3], [5, 3, 0], [1, 1, -12 if i == 102 else 0], [6, 4, 0]]
        data = dict(schema=1, graph=graph, settings=[5, 4, 1984, 1 if i == 101 else 3,
                    -1 if i == 101 else 101], take=[0, 48000, []])
        if studio and i == 101:
            program = (ROOT / "audio/tools/score_trio.score").read_text(encoding="utf-8").strip()
            data = dict(schema=4, program=program, settings=[0, -1, 1984, 0, -1], take=[0, 48000, []])
        if studio and i == 103:
            program = '(score "Image"\n  (let opacity (clamp bus))\n  (out poly A in)\n  (out cv 1 opacity))'
            data = dict(schema=4, program=program, settings=[0, -1, 1984, 3, 101], take=[0, 48000, []])
        add(dict(plugin="SignalCult", model="Score", id=i, data=data,
                 params=[dict(id=0, value=0), dict(id=1, value=0)]), x, y)

    add(template(video, "Monitor"), 50, 0)
    add(template(video, "Pattern"), 78, 0)
    blend = add(template(video, "BlendPlus"), 50, 2)
    blend["params"] = [dict(id=0, value=0)]
    for model, x in [("VCO", 50), ("ADSR", 59), ("VCA-1", 68), ("AudioInterface2", 78)]:
        m = add(template(audio, model), x, 1)
        if model == "VCA-1":
            m["params"][0]["value"] = 0.16
        if model == "ADSR":
            for p, v in zip(m["params"], [0.15, 0.22, 0.7, 0.26]):
                p["value"] = v
        if personal and model == "AudioInterface2":
            m["data"] = dict(audio=dict(driver=6, deviceName="Line (Steinberg UR816C)",
                                         sampleRate=48000.0, blockSize=256, inputOffset=0, outputOffset=0))
    add(dict(id=90, plugin="Fundamental", model="Sum", version="2.6.4"), 73, 1)

    def wire(src, out, dst, port, color):
        cables.append(dict(id=len(cables)+1, outputModuleId=src, outputId=out,
                           inputModuleId=dst, inputId=port, color=colors[color-1]))

    wire(102, 0, 10, 0, 2)
    wire(102, 1, 11, 4, 4)
    wire(11, 0, 12, 0, 3)
    wire(10, 0, 12, 1, 1)
    wire(12, 0, 90, 0, 1)
    for port in [0, 1]:
        wire(90, 0, 8, port, 1)
    wire(103, 3, 3, 17, 3)
    wire(1, 0, 3, 0, 5)
    wire(3, 0, 4, 0, 5)

    for target, hp, text, color in [(101, 40, "Director  RUN / RST", "#ffd788"),
                                    (102, 40, "Music  Down one octave", "#ffae88"),
                                    (103, 40, "Image  Light CV" if studio else "Image  Held notes", "#88eaff"),
                                    (10, 9, "Sine voices", "#ffae88"),
                                    (3, 72, "Chord opacity", "#88eaff"),
                                    (4, 24, "Result", "#88eaff")]:
        width = float(len(text)*6+14)
        labels.append(dict(moduleId=target, x=(hp*15-width)/2, y=346.0 if hp == 40 else 1.0, width=width, size=11.0,
                           text=text, color=color, fontColor="#121216", angle=0.0, skew=0.0,
                           opacity=1.0, font=0))
    return dict(version="2.6.6", zoom=-0.7, gridOffset=[0, 0], modules=modules, cables=cables)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--personal", action="store_true")
    parser.add_argument("--studio", action="store_true")
    args = parser.parse_args()
    with args.output.open("x", encoding="utf-8") as file:
        json.dump(build(args.personal, args.studio), file, indent=2)

