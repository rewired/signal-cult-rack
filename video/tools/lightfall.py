"""Build Lightfall from original Drift cells and the standard transport and mixer templates."""
import argparse
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
VERSION = json.loads((ROOT / "plugin.json").read_bytes())["version"]
CYAN, GOLD, PEACH = "#7afcff", "#ffe593", "#ffae88"


def score():
    # Bass, fifth, third, seventh, ninth, answer, high bell. MIDI notes.
    harmony = [
        (33, 52, 60, 67, 71, 76, 84), (29, 48, 57, 64, 67, 72, 81),
        (36, 55, 59, 64, 74, 79, 83), (31, 50, 59, 65, 69, 74, 79),
        (38, 57, 60, 65, 76, 81, 84), (29, 48, 57, 67, 71, 76, 81),
        (33, 52, 60, 67, 71, 76, 83), (28, 47, 55, 62, 69, 74, 79),
    ]
    lines = [[] for _ in range(8)]
    def cell(note, velocity):
        return note + 68 + (velocity << 12) if note else 1

    for bar, (bass, fifth, third, seventh, ninth, answer, bell) in enumerate(harmony):
        lines[0].append(cell(bass, 96))
        lines[1].extend([cell(fifth, 74), cell(fifth + 12 if bar % 2 else fifth, 49)])
        lines[2].extend([cell(third, 79), cell(third + 12 if bar in (2, 6) else third, 65)])
        lines[3].extend([cell(seventh, 62), 1, cell(seventh, 47), 1])
        lines[4].extend([1, cell(ninth, 73), 1, cell(ninth - 12, 42)])
        lines[5].extend([1, 1, cell(answer, 81), cell(answer - 12, 58) if bar % 2 else 1])
        turn = [fifth, 0, ninth, third, 0, seventh, answer, 0] if bar % 2 == 0 else [
            0, third, seventh, 0, answer, ninth, 0, fifth + 12]
        lines[6].extend(cell(note, vel) for note, vel in zip(turn, [67, 45, 70, 50, 63, 55, 72, 41]))
        lines[7].extend([1, cell(bell, 56) if bar % 2 else 1, 1, cell(bell - 12, 51) if bar % 2 == 0 else 1])
    params = {0: 0, 2: 0, 5: 88, 6: 0, 7: 12, 12: 3, 14: 0}
    steps = []
    for track, notes in enumerate(lines):
        base = 16 + 28 * track
        for offset, value in [(0, 100), (3, [89, 73, 94, 82, 61, 71, 54, 39][track]),
                              (8, 3201 + track * 97), (9, len(notes)),
                              (10, {8: 8, 16: 11, 32: 13, 64: 17}[len(notes)])]:
            params[base + offset] = value
        steps.append(notes + [0] * (128 - len(notes)) + [-1] * 8)
    return params, dict(steps=steps)


def build(personal):
    source = json.loads((ROOT / "audio/examples/Drift - Stereo Canon.vcv").read_bytes())
    templates = {m["id"]: m for m in source["modules"]}
    modules, cables, labels = [], [], []

    def add(mid, x, row, hp, name="", color=PEACH, model=None, params=None, data=None):
        if model:
            sc = model in ("Drift", "Ascend", "Monitor", "VectorRender")
            m = dict(id=mid, model=model, plugin="SignalCult" if sc else "Fundamental",
                     version=VERSION if sc else "2.6.4", params=[])
        else:
            m = templates[mid]
        m["pos"] = [x, row]
        if params is not None:
            m["params"] = [dict(id=i, value=v) for i, v in params.items()]
        if data is not None:
            m["data"] = data
        modules.append(m)
        if name:
            width = float(min(15*hp-4, 6*len(name)+12))
            labels.append(dict(moduleId=mid, x=(hp*15-width)/2, y=36.0 if mid == 1 else 1.0,
                               width=width, size=10.0, text=name, color=color, fontColor="#121216",
                               angle=0.0, skew=0.0, opacity=1.0, font=0))
        return m

    colors = add(8200, 0, 0, 3)["data"]["cableColors"]
    panel = add(601, 4, 0, 4)["data"]
    panel["tileNames"][8] = "LIGHTFALL"
    panel["maps"][5].update(moduleId=7, paramId=0)
    add(3, 8, 0, 24, "Full light", CYAN, "Monitor")
    # Pitch Halo keeps its original Rack model ID for saved patches.
    add(2, 32, 0, 27, "Eight trails", CYAN, "Ascend", {
        0: .05, 1: .44, 2: .31, 3: .265, 4: .26, 5: .02, 6: 0, 7: 0, 8: .11,
        9: 0, 10: 24, 11: 65, 12: .95, 13: .29, 14: .37, 15: .10, 16: .66, 17: .56,
        18: .055, 19: .035, 24: 2, 25: 2, 26: 2, 27: 1, 28: 1, 29: 0})
    add(4, 59, 0, 16, "Clean shapes", CYAN, "VectorRender")
    add(5, 75, 0, 24, "Notes only", CYAN, "Monitor")
    add(621, 99, 0, 3)
    add(620, 102, 0, 3)
    add(7, 50, 1, 8, "Clear", GOLD, "Pulses")
    add(1, 0, 1, 50, "Eight bars", GOLD, "Drift", *score())
    add(6, 58, 1, 9, "Sway", GOLD, "LFO", {0: 0, 1: 0, 2: -.35, 3: .62})
    add(11, 67, 1, 9, "Bloom", GOLD, params={0: .235, 1: .55, 2: .38, 3: .50})
    add(10, 76, 1, 9, "Glass", params={2: 0.0})
    add(13, 85, 1, 7, "Soft edge", params={0: .58, 2: .09, 3: .24})
    add(12, 92, 1, 3, "Amp", params={0: .64, 1: 1})
    add(16, 95, 1, 3, "Vel", params={0: .72, 1: 1})
    add(9, 98, 1, 5, "Pan", model="Split")
    add(40, 50, 2, 9, "Odd left")
    add(41, 59, 2, 9, "Even right")
    add(42, 68, 2, 9, "Echo L", params={0: .708, 1: .29, 2: .38, 3: .18})
    add(43, 77, 2, 9, "Echo R", params={0: .764, 1: .32, 2: .41, 3: .21})
    add(44, 86, 2, 12, "Night air")
    audio = add(8, 98, 2, 5, "Out 1/2")
    audio.pop("data", None)
    if personal:
        audio["data"] = dict(audio=dict(driver=6, deviceName="Line (Steinberg UR816C)",
                                         sampleRate=48000.0, blockSize=256, inputOffset=0, outputOffset=0))
    targets = {1: 3, 5: 1, 6: 2, 7: 6, 8: 5, 9: 44}
    for key, jump in enumerate(templates[621]["data"]["jumpPoints"], 1):
        jump.update(moduleId=targets.get(key, -1), zoom=-.28 if key == 1 else -.12)
    templates[620]["data"].update(labels=labels, cableLabels=[], skewLabels=False)

    def wire(src, port, dest, inlet, k):
        cables.append(dict(id=len(cables)+1, outputModuleId=src, outputId=port,
                           inputModuleId=dest, inputId=inlet, color=colors[k-1]))

    for src, port, inlet, color in [(1,28,12,2),(1,29,13,4),(7,10,14,4),(1,40,0,3),
                                     (1,30,1,3),(11,0,2,3),(1,28,3,2),(11,0,4,3),
                                     (1,40,5,3),(6,0,6,3),(6,1,7,3)]:
        wire(src, port, 2, inlet, color)
    wire(2,0,3,0,5)
    wire(2,3,4,5,9)
    wire(4,0,5,0,5)
    wire(1,28,6,0,2)
    wire(1,29,6,2,4)
    wire(1,28,10,0,2)
    wire(1,29,11,4,4)
    wire(10,1,13,3,1)
    wire(11,0,13,0,3)
    wire(11,0,12,0,3)
    wire(13,0,12,1,1)
    wire(1,40,16,0,3)
    wire(12,0,16,1,1)
    wire(16,0,9,0,1)
    for i in range(8):
        wire(9,i,40+i%2,1+i//2,1)
    for side in range(2):
        wire(40+side,0,42+side,4,1)
        wire(42+side,0,44,side,1)
        wire(44,side,8,side,1)
    return dict(version="2.6.6", zoom=.76, gridOffset=[0,0], modules=modules, cables=cables)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--personal", action="store_true")
    args = parser.parse_args()
    with args.output.open("x", encoding="utf8", newline="\n") as file:
        json.dump(build(args.personal), file, indent=2)
        file.write("\n")
