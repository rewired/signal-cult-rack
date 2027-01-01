"""Ember Relay. Build the portable patch or a separate, new listening copy."""
import argparse
import json
import math
from pathlib import Path

here = Path(__file__).resolve().parent
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--personal", type=Path, help="New listening file outside this repository")
args = parser.parse_args()
name = "Analog Suite - Ember Relay.vcv"
source = json.loads((here.parent / "Drift - Four Scenes.vcv").read_bytes())
base = {m["id"]: m for m in source["modules"]}
patch = dict(version="2.6.6", zoom=0.68, gridOffset=[-2.0, -0.07],
             masterModuleId=8, modules=[], cables=[])
labels = []
red, yellow, green, blue = base[8200]["data"]["cableColors"][:4]
peach, gold = "#ffae88", "#ffe593"
versions = {"Fundamental": "2.6.4", "SignalCult": "2.4.0", "Autodafe-DrumKit": "2.0.6"}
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


def voice(mid, x, row, model, title, values, cv, color=peach):
    depths = [cv.get(i, 0) for i in range(len(values))]
    add(mid, x, row, 22, title, model, values + depths, sc, color)


add(8200, 0, 0, 3)
add(620, 4, 0, 3)["data"]["labels"] = labels
jumps = [601, 1, 11, 14, 30, 20, 23, 26, 51, 60]
add(621, 7, 0, 3)["data"]["jumpPoints"] = [
    dict(moduleIds=[target], zoom=-0.15) for target in jumps]
transport = add(601, 10, 0, 4)
transport["data"]["tileNames"][8] = "EMBER"
for slot, pid in [(1, 0), (5, 1)]:
    transport["data"]["maps"][slot].update(moduleId=3, paramId=pid, rangeMin=0.0, rangeMax=1.0)


def hits(*times):
    return dict.fromkeys(times, 0)


def track(notes, length=64, gate=16, swing=0):
    cells = [128 + notes[i] - 2 if i in notes else 1 for i in range(length)]
    return ([100, 0, 0, gate, 0, 0, 0, 0, 93, length, 20, 0, 0, 0, 0, 0, 0, 10, 100, 0]
            + [100] * 8 + [swing, 1, 0, 0, 82, 0, 0, 0] + cells + [0] * (128 - length))


# D minor. The upper call leaves a gap for the fifths to return.
bass = {0:-22, 3:-10, 6:-15, 9:-22, 11:-17, 14:-12,
        16:-24, 19:-17, 22:-12, 26:-24, 29:-14, 31:-12,
        32:-26, 35:-14, 38:-19, 41:-26, 46:-17,
        48:-24, 51:-12, 54:-17, 57:-15, 59:-17, 62:-20}
bells = {2:9, 5:14, 7:17, 12:16, 15:9, 18:7, 23:12, 26:4,
         34:5, 37:10, 39:14, 44:9, 47:5, 50:7, 53:4, 58:9}
lanes = [
    track(hits(0, 7, 10, 16, 22, 26, 30, 32, 39, 42, 48, 54, 59)),
    track(hits(4, 12, 20, 28, 36, 44, 52, 60, 63)),
    track(hits(2, 6, 10, 13, 14, 18, 22, 25, 26, 30), 32, 10, 8),
    track(bass, gate=68),
    track(bells, gate=49, swing=4),
    track(hits(0, 5, 9, 14, 19, 23, 26, 32, 37, 41, 46, 50, 54, 59), gate=32),
    track(hits(3, 7, 14, 22, 26, 31, 35, 39, 47, 51, 54, 62), gate=92),
    track(hits(7, 18, 29, 42), length=48, gate=14),
]
bpm = 96
params = {0:0, 2:0, 5:bpm, 6:2, 7:3, 8:0, 12:0, 242:0, 307:0, 308:1, 309:0}
for t, line in enumerate(lanes):
    params.update({16+28*t+k:x for k,x in enumerate(line[:28])})
    params.update({243+8*t+k:x for k,x in enumerate(line[28:36])})
scene = sum(lanes, []) + [bpm, 2, 3, 0, 0, 0, 1193, 1, 0, 0]
score = add(1, 14, 0, 68, "96 BPM   /   D minor", params=params, color=gold)
score.update(version=versions[sc], data=dict(steps=[l[36:]+[-1]*8 for l in lanes], scenes=[scene]*8))
add(3, 82, 0, 8, "Start / reset", "Pulses", {0:0, 1:0}, color=gold)
add(4, 90, 0, 6, "Rephase", "Unity", {}, color=gold)
wire(3, 0, 4, 0, blue)
wire(3, 1, 4, 1, blue)
for j, (drum, title) in enumerate([("Kick","Thump"),("Snare","Crack"),("HiHatClosed","Dust")]):
    add(10+j, 96+4*j, 0, 4, title, "Drums"+drum, {0:0}, "Autodafe-DrumKit")
    wire(1, 1+4*j, 10+j, 0, blue)
    wire(10+j, 0, 14, j+1)
add(14, 108, 0, 9, "Beat bus", "VCMixer", [.98, 1, .84, .64, 0])
voice(26, 117, 0, "PitchTrace", "Bell detector", [1.2, 80, 4400, 3, 85, .38, .16, 130, .72], {}, gold)

voice(20, 0, 1, "TieglideBass", "Copper bass",
      [270, 99, .84, 36, .63, 0, .32, 132, .61, 3.02, .38], {7:.026})
voice(21, 22, 1, "SlewClip", "Burnished edge",
      [.18, .8, .36, .52, .07, 2700, .51, .38, .82, 1.65], {0:.11})
voice(23, 45, 1, "TieglideCV", "Glass contour",
      [360, 165, .86, 39, .78, 7, 2.5, 136, .27], {}, gold)
for mid, start in [(20, 12), (23, 16)]:
    wire(1, start, mid, 0, yellow)
    wire(1, start+1, mid, 1, blue)
    wire(1, 21, mid, 3, blue)
    wire(1, 25, mid, 4, blue)
wire(20, 0, 21, 0)
wire(20, 4, 21, 2, green)
wire(23, 5, 20, 13, green)
for i, title in enumerate(["Glass root", "Upper fifth"]):
    add(24+i, 67+9*i, 1, 9, title, "VCO", {2:7*i})
    wire(23, 0, 24+i, 0, yellow)
    wire(24+i, 1 if not i else 0, 27, i+1)
    wire(23, 3, 27, i+5, green)
add(27, 85, 1, 9, "Bell pair", "VCMixer", [.90, .85, .55, 0, 0])
wire(27, 0, 26, 0)
voice(28, 94, 1, "HPLPMatrix", "Hollow reed",
      [234, .28, 1800, .52, .06, 1, .06, .16, .43, 0], {2:.23})
wire(27, 0, 28, 0)
wire(23, 0, 28, 2, yellow)
wire(23, 2, 28, 5, green)
voice(30, 116, 1, "PoleMix15", "Moving glass",
      [1980, .24, .12, .09, .09, .05, .26, .79, 2, 6], {0:.14, 2:.66, 6:.14})
wire(28, 0, 30, 0)
wire(26, 0, 30, 2, green)
wire(26, 5, 30, 4, green)
wire(23, 4, 30, 8, green)

add(50, 13, 2, 26, "Silver spring", "Tension", [.17, .115, .65, .38, .42, .12, 0, 0], sc)
for i in [0,1]:
    wire(30, i, 50, 4+i)
    wire(50, i, 51, i)
wire(26, 0, 50, 0, green)
wire(23, 5, 50, 1, green)
wire(1, 29, 50, 6, blue)
wire(23, 0, 50, 7, yellow)
beat = 60000 / bpm
grain = [math.log(beat / 8, 1000), math.log(16000 / beat, 1000), .025, .01, .5, .003, .07, .67]
loop = [.28, .5, .5, .55/1.1, .81, 0, .29, .64]
evolve = [.86, (7+12)/24, 66/175, .54, .71, .76, 60/72, .46]
influence = [0]*24
influence[8] = .42
add(51, 39, 2, 42, "Fifth echoes", "Revenant",
    grain + loop + evolve + influence + [0, 0, 0, 3, 1], sc)
wire(1, 32, 51, 6, blue)
wire(4, 0, 51, 7, blue)
wire(23, 5, 51, 18, green)
for i in [0,1]:
    add(70+i, 82+9*i, 2, 9, ["Left blend","Right blend"][i], "VCMixer",
        [.96, 1, .93, .71, .45])
    for ch, (src, port) in enumerate([(14,0), (21,i), (51,7+i), (30,i)]):
        wire(src, port, 70+i, ch+1)
    wire(70+i, 0, 60, i)
    wire(60, i, 8, i)
voice(60, 100, 2, "OptoDyn", "Kick breathing",
      [.23, 1.9, .18, .19, .06, .08, .13, 1, .57], {})
wire(10, 0, 60, 2)
out = add(8, 122, 2, 5, "1 + 2")
out.pop("data", None)

target = here / name
if args.personal:
    target = args.personal.resolve()
    if target.is_relative_to(here.parents[2]) or target.exists():
        parser.error("Choose a new path outside the source tree")
    target.parent.mkdir(parents=True, exist_ok=True)
    out["data"] = dict(dcFilter=True, audio=dict(driver=6, deviceName="Line (Steinberg UR816C)",
        sampleRate=48000.0, blockSize=256, inputOffset=0, outputOffset=0))
with target.open("xb" if args.personal else "wb") as file:
    file.write((json.dumps(patch, indent=2, ensure_ascii=False) + "\n").encode())
