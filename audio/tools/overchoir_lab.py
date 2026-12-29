"""Generate the Overchoir polyphonic lab without replacing saved patches."""
import argparse
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SCORE = """(score "Four currents"
  (tempo 88)
  (section Motion 4)
  (let keys (omn "q d3a3c4f4 f stacc d3a3c4f4 mp stacc h d3a3c4f4 mf stacc
                  q as2f3a3d4 f stacc as2f3a3d4 p stacc h as2f3a3d4 mf stacc
                  q f3c4e4a4 f stacc f3c4e4a4 mp stacc h f3c4e4a4 mf stacc
                  q c3g3d4e4 f stacc c3g3d4e4 p stacc h c3g3d4e4 mf stacc"))
  (out poly A keys)
  (out cv 1 (curve (0 0) (2 1) (4 0)))
  (out cv 2 (curve (0 0.35) (1 1) (3 0) (4 0.35)))
  (out cv 3 (curve (0 1) (2 0) (4 1)))
  (out cv 4 (curve (0 0.65) (1 0) (3 1) (4 0.65))))"""


def build(personal=False):
    version = json.loads((ROOT / "plugin.json").read_bytes())["version"]
    base = json.loads((ROOT / "audio/examples/Drift - Stereo Canon.vcv").read_bytes())
    templates = {m["id"]: m for m in base["modules"]}
    modules, cables, labels = [], [], []
    peach, yellow = "#ffae88", "#ffd788"

    def add(i, x, hp, text="", color=yellow, model=None, params=None, data=None):
        if model:
            sc = model in ("Overchoir", "Score")
            m = dict(id=i, model=model, plugin="SignalCult" if sc else "Fundamental",
                     version=version if sc else "2.6.4")
        else:
            m = templates[i]
        m["pos"] = [x, int(i in (2, 10, 13, 30))]
        if params is not None:
            m["params"] = [dict(id=k, value=float(v)) for k, v in enumerate(params)]
        if data is not None:
            m["data"] = data
        modules.append(m)
        if text:
            width = float(min(hp * 15 - 2, 6 * len(text) + 10))
            labels.append(dict(moduleId=i, x=(hp * 15 - width) / 2, y=1.0, width=width,
                               size=10.0, text=text, color=color, fontColor="#121216",
                               angle=0.0, skew=0.0, opacity=1.0, font=0))
        return m["data"] if "data" in m else None

    colors = add(8200, 0, 3)["cableColors"]
    panel = add(601, 4, 4)
    panel["tileNames"][8] = "PLAY"
    panel["maps"][4]["paramId"] = 1
    add(1, 8, 40, "Four chords + four curves", model="Score", params=[0, 0],
        data=dict(schema=4, program=SCORE, settings=[0, -1, 1984, 0, -1], take=[0, 48000, []]))
    add(10, 34, 9, "External source", peach, "VCO", [0, 1, -12])
    add(13, 46, 3, "Oct", yellow, "Octave")
    add(11, 67, 3, "Hit", yellow, "VCA-1", [1, 1])
    add(12, 48, 5, "4 curves", yellow, "Merge")
    for i, name in enumerate(["Wave", "Body", "Time"]):
        add(20+i, [53, 63, 71][i], 3, name, yellow, "VCA-1", [.7, 1])
    for i, name in enumerate(["Hold", "Cap A", "Cap B"]):
        add(30+i, [50, 79, 82][i], 3, name, yellow, "Push", [0])
    # Base / Influence banks in Rack parameter order.
    add(2, 55, 40, "Dm7", peach, "Overchoir",
        [.5, .08, .5, .04, .25, 0, .68, -.3, .15, .32,
         .35, .02, .38, .72, .36, .65,
         .65, .35, .72, .04, .73, .22, .6, .22, 1, -.55])
    for side, name in enumerate(["L", "R"]):
        add(40+side, 96+6*side, 3, "Sum "+name, peach, "Sum")
        add(42+side, 99+6*side, 3, "Out "+name, peach, "VCA-1", [.26, 1])
    device = dict(audio=dict(driver=6, deviceName="Line (Steinberg UR816C)", sampleRate=48000.0,
                             blockSize=256, inputOffset=0, outputOffset=0)) if personal else None
    add(8, 108, 5, "Stereo", peach, data=device)
    goto = add(621, 87, 3)
    goto["centerModule"] = 1
    for i, jump in enumerate(goto["jumpPoints"]):
        jump.clear()
        jump.update(moduleId={0: 601, 5: 2, 6: 21, 7: 1, 8: 8}.get(i, -1), zoom=-0.65 if i == 0 else -0.15 if i == 5 else 0.0)
    add(620, 90, 3)["labels"] = labels

    def wire(src, out, dst, port, color):
        cables.append(dict(id=len(cables)+1, outputModuleId=src, outputId=out,
                           inputModuleId=dst, inputId=port, color=colors[color-1]))

    wire(1, 0, 10, 0, 2)
    wire(1, 0, 13, 0, 2)
    wire(13, 0, 2, 5, 2)
    wire(1, 1, 11, 1, 4)
    wire(1, 2, 11, 0, 3)
    wire(11, 0, 2, 16, 4)
    for i, port in enumerate([3, 17, 18, 19]):
        wire(1, port, 12, i, 3)
    for i, ports in enumerate([[0, 1, 2, 3, 4], [8, 9, 10], [11, 12, 13, 14, 15]]):
        wire(12, 0, 20+i, 1, 3)
        for port in ports:
            wire(20+i, 0, 2, port, 3)
    for i, port in enumerate([7, 17, 18]):
        wire(30+i, 1 if i == 0 else 0, 2, port, 4)
    for i in [0, 1]:
        wire(2, i, 40+i, 0, 1)
        wire(40+i, 0, 42+i, 1, 1)
        wire(1, 24, 42+i, 0, 4)
        wire(42+i, 0, 8, i, 1)
    return dict(version="2.6.6", zoom=-0.55, gridOffset=[-2, -0.3], modules=modules, cables=cables)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--personal", action="store_true")
    args = parser.parse_args()
    with args.output.open("x", encoding="utf-8") as file:
        json.dump(build(args.personal), file, indent=2)
        file.write("\n")
