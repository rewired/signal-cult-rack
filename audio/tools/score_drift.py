"""Build the stopped stereo comparison lab. Never replace a personal patch."""
import argparse
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
VERSION = json.loads((ROOT / "plugin.json").read_bytes())["version"]
PROGRAM = """(score "Crossing"
  (tempo 120)
  (let line (omn "e c4 f stacc e4 stacc g4 stacc b4 stacc a4 stacc g4 stacc d4 stacc e4 stacc"))
  (out poly A line))"""


def build(personal=False):
    base = json.loads((ROOT / "audio/examples/Drift - Stereo Canon.vcv").read_bytes())
    source = {m["id"]: m for m in base["modules"]}
    modules, cables, labels = [], [], []

    def add(i, x, y, hp=0, title="", timing=False):
        m = source[i]
        m["pos"] = [x, y]
        modules.append(m)
        if title:
            width = float(len(title)*6+12)
            assert width <= hp*15
            labels.append(dict(moduleId=i, x=(hp*15-width)/2, y=346.0 if hp == 40 else 1.0, width=width, size=11.0,
                               text=title, color="#ffd788" if timing else "#ffae88",
                               fontColor="#121216", angle=0.0, skew=0.0, opacity=1.0, font=0))
        return m

    colors = add(8200, 0, 0)["data"]["cableColors"]
    controls = add(601, 4, 0, 4, "RUN/RST", True)["data"]
    controls["tileNames"][8] = "BOTH"
    for index, param in [(1, 0), (5, 1)]:
        controls["maps"][index].update(moduleId=101, paramId=param)
    source[101] = dict(id=101, plugin="SignalCult", model="Score", version=VERSION,
                       params=[dict(id=i, value=0) for i in [0, 1]],
                       data=dict(schema=4, program=PROGRAM, settings=[0, -1, 1984, 0, -1], take=[0, 48000, []]))
    add(101, 14, 0, 40, "1   Phrase / left", True)
    source[1] = dict(id=1, plugin="SignalCult", model="Drift", version=VERSION,
                     params=[dict(id=i, value=v) for i, v in [(0, 0), (2, 0), (5, 120), (7, 12),
                                                              (12, 0), (25, 8), (26, 17)]],
                     data=dict(steps=[[1]*8 + [0]*120 + [-1]*8]))
    add(1, 54, 0, 50, "2   DRIFT / RIGHT   -   TRACK 1", True)
    # Keep the Drift label in the strip below its header buttons.
    labels[-1].update(y=36.0, size=10.0)

    def wire(src, out, dst, port, color):
        cables.append(dict(id=len(cables)+1, outputModuleId=src, outputId=out,
                           inputModuleId=dst, inputId=port, color=colors[color-1]))

    for side, (src, start, x, tag) in enumerate([(101, 10, 14, "L"), (1, 14, 46, "R")]):
        add(start, x, 1, 9, tag+" tone")["params"][0]["value"] = 0.0
        env = add(start+1, x+9, 1, 9, tag+" shape")
        for p, v in zip(env["params"], [0.12, 0.23, 0.6, 0.23]):
            p["value"] = v
        add(start+2, x+18, 1, 3, tag+" amp")["params"][0]["value"] = 0.2
        wire(src, 0, start, 0, 2)
        wire(src, 1, start+1, 4, 4)
        wire(start+1, 0, start+2, 0, 3)
        wire(start, 0, start+2, 1, 1)
        wire(start+2, 0, 8, side, 1)
    audio = add(8, 36, 1, 5, "Stereo")
    if personal:
        audio["data"] = dict(audio=dict(driver=6, deviceName="Line (Steinberg UR816C)",
                                         sampleRate=48000.0, blockSize=256, inputOffset=0, outputOffset=0))
    else:
        audio.pop("data", None)
    goto = add(621, 70, 1)["data"]
    goto["centerModule"] = 1
    for i, point in enumerate(goto["jumpPoints"]):
        point.clear()
        point.update(moduleId={0: 601, 5: 101, 6: 1}.get(i, -1), zoom=-0.65)
    add(620, 73, 1)["data"]["labels"] = labels
    return dict(version="2.6.6", zoom=0.45, gridOffset=[0, 0], modules=modules, cables=cables)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--personal", action="store_true")
    args = parser.parse_args()
    patch = build(args.personal)
    with args.output.open("x", encoding="utf-8") as file:
        json.dump(patch, file, indent=2)
