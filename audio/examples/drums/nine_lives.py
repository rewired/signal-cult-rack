"""Build Nine Lives, a four-bar Drift study for the three DV voices."""
import argparse
import json
import math
from pathlib import Path

here = Path(__file__).resolve().parent
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--personal", type=Path, help="New personal file outside the repository")
args = parser.parse_args()
name = "Drum Voices - Nine Lives.vcv"
source = json.loads((here.parent / "Drift - Four Scenes.vcv").read_bytes())
base = {m["id"]: m for m in source["modules"]}
patch = dict(version="2.6.6", zoom=0.86, gridOffset=[-2.0, -.14], modules=[], cables=[])
labels = []
red, yellow, green, blue = base[8200]["data"]["cableColors"][:4]
peach, gold = "#ffae88", "#ffe593"
versions = {"Fundamental": "2.6.4", "SignalCult": "2.4.0"}
sc = "SignalCult"
occupied = set()

def add(mid, x, row, hp, role="", model="", params=None, plugin="Fundamental", color=peach):
    m = (dict(id=mid, plugin=plugin, version=versions[plugin], model=model)
         if model else base[mid])
    m["pos"] = [x, row]
    if params is not None:
        items = params.items() if isinstance(params, dict) else enumerate(params)
        m["params"] = [dict(id=i, value=float(value)) for i, value in items]
    patch["modules"].append(m)
    for col in range(x, x + hp):
        assert (col, row) not in occupied
        occupied.add((col, row))
    if role:
        size = 8.0 if hp <= 6 else 9.0
        width = float(math.ceil(.62 * size * len(role)) + 6)
        left = (15 * hp - width) / 2
        assert left >= 8, role
        labels.append(dict(moduleId=mid, text=role, x=left, y=1.0, width=width,
                           size=size, angle=0.0, skew=0.0, opacity=1.0, font=0,
                           color=color, fontColor="#121216"))
    return m


def wire(src, out, dst, jack, color=red):
    assert not any(c["inputModuleId"] == dst and c["inputId"] == jack for c in patch["cables"])
    patch["cables"].append(dict(id=3000 + len(patch["cables"]), outputModuleId=src,
                                outputId=out, inputModuleId=dst, inputId=jack, color=color))




add(8200, 0, 0, 3)
add(620, 4, 0, 3)["data"]["labels"] = labels
jumps = [601, 1, 21, 41, -1, 20, 22, 30, -1, -1]
add(621, 7, 0, 3)["data"]["jumpPoints"] = [
    dict(moduleIds=[target] if target > 0 else [], zoom=-.12 if target in (601, 1) else .28)
    for target in jumps]
transport = add(601, 10, 0, 4)
transport["data"]["tileNames"][8] = "NINE"

# Each token gives a sixteenth, a model slot and a velocity percentage.
# The same three pitch codes work for all voices. Leave room around the +/-2.5 V boundaries.
kick = [
    [(0,1,100), (3,0,49), (6,2,86), (10,1,92)],
    [(0,1,100), (6,2,80), (9,0,53), (11,2,81), (14,0,58)],
    [(0,2,99), (3,0,55), (6,1,94), (10,2,84), (15,0,45)],
    [(0,1,100), (5,0,46), (7,2,84), (10,1,87)],
]
snare = [
    [(4,1,90), (11,0,27), (12,2,85)],
    [(4,1,92), (7,0,30), (12,2,90), (15,0,30)],
    [(2,0,25), (4,2,91), (9,0,33), (12,1,96)],
    [(4,1,92), (8,0,33), (11,0,45), (12,2,97), (14,1,57), (15,2,71)],
]
hats = [
    [(0,0,46),(2,1,88),(3,0,30),(5,0,36),(6,2,62),(8,0,45),(10,1,85),(11,0,33),(13,0,32),(14,1,79)],
    [(0,0,45),(2,2,68),(4,0,41),(6,1,84),(7,0,38),(9,0,39),(10,2,69),(12,0,40),(14,1,81),(15,0,38)],
    [(0,1,62),(2,0,80),(3,0,30),(6,2,72),(8,0,48),(10,1,82),(11,0,37),(12,0,45),(14,2,66)],
    [(0,0,50),(2,1,81),(3,0,35),(5,0,36),(6,2,68),(7,0,33),(9,0,36),(10,1,89),(12,0,44)],
]
opens = {14, 16+6, 32+2, 32+14, 48+10}


def events(bars):
    return {bar*16+step: (model, velocity)
            for bar, hits in enumerate(bars) for step, model, velocity in hits}


def track(pattern, swing=0):
    cells = [1] * 64
    for step, (model, velocity) in pattern.items():
        cells[step] = (128 - 2 + (model - 1)*48) | (velocity << 12)
    return ([100, 0, 0, 14, 0, 0, 0, 0, 93, 64, 20, 0, 0, 0, 0, 0, 0, 10, 100, 0]
            + [100]*8 + [swing, 1, 0, 0, 82, 0, 0, 0] + cells + [0]*64)


# Keep the hats' model and velocity in one lane. Two matching gate lanes articulate the same voice.
hat = events(hats)
assert opens <= hat.keys()
lanes = [track(events(kick)), track(events(snare)), track(hat, 9),
         track({i:(1,80) for i in hat.keys()-opens}, 9),
         track({i:(1,80) for i in opens}, 9)] + [track({}) for _ in range(3)]
bpm = 112
params = {0:0, 2:0, 5:bpm, 6:2, 7:3, 8:0, 12:0, 242:0, 307:0, 308:1, 309:0}
for t, line in enumerate(lanes):
    params.update({16+28*t+k:x for k,x in enumerate(line[:28])})
    params.update({243+8*t+k:x for k,x in enumerate(line[28:36])})
scene = sum(lanes, []) + [bpm, 2, 3, 0, 0, 0, 1193, 1, 0, 0]
score = add(1, 14, 0, 68, "112 BPM   /   4 bars", params=params, color=gold)
score.update(version=versions[sc], data=dict(steps=[l[36:]+[-1]*8 for l in lanes], scenes=[scene]*8))

for t, (model, role, controls) in enumerate([
    ("DVKick", "Low skips", [.44,.40,.34,.47,.83]),
    ("DVSnare", "Backbeat", [.49,.39,.45,.44,.82]),
    ("DVHats", "Swing + air", [.47,.28,.59,.39,.81]),
]):
    mid = 20 + t
    add(mid, 2+12*t, 1, 12, role, model, [1]+controls+[1,0,0,0,0,0], sc)
    wire(1, 4*t, mid, 0, yellow)
    wire(1, 33+t, mid, 7, green)
    wire(1, 1+4*t if t<2 else 13, mid, 6, blue)
wire(1, 17, 22, 8, blue)

# A short stereo spring return for shell and metal. The low end stays dry.
add(30, 38, 1, 26, "Room tail", "Tension", [.14,.058,.51,1.0,0,0,0,0], sc)
wire(21, 0, 30, 4)
wire(22, 0, 30, 5)
for side, mix in enumerate([[.66,.85,.86,.88,.34],[.66,.85,.80,.98,.34]]):
    add(40+side, 64+9*side, 1, 9, ["Dry + room L","Dry + room R"][side], "VCMixer", mix)
    for ch in range(3):
        wire(20+ch, 0, 40+side, ch+1)
    wire(30, side, 40+side, 4)
    wire(40+side, 0, 8, side)
out = add(8, 82, 1, 5, "1 + 2")
out.pop("data", None)

target = here / name
if args.personal:
    target = args.personal.resolve()
    if here.parents[2] in target.parents or target.exists():
        parser.error("Choose a new path outside the source tree")
    target.parent.mkdir(parents=True, exist_ok=True)
    out["data"] = dict(dcFilter=True, audio=dict(driver=6, deviceName="Line (Steinberg UR816C)",
        sampleRate=48000.0, blockSize=256, inputOffset=0, outputOffset=0))
with target.open("xb" if args.personal else "wb") as file:
    file.write((json.dumps(patch, indent=2, ensure_ascii=False) + "\n").encode())
