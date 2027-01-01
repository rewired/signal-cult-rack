"""Build the seven Listening Lab stations for Rack."""
import argparse
import json
import math
from pathlib import Path

here = Path(__file__).resolve().parent
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--personal", type=Path, help="New directory outside the repository")
args = parser.parse_args()
target = here
if args.personal:
    target = args.personal.resolve()
    if target.is_relative_to(here.parents[3]) or target.exists():
        parser.error("Choose a new directory outside the source tree")
    target.mkdir(parents=True)

# Model, rail legend, base controls, switched parameter, B value, lower and upper limit.
stations = [
    ("SlewClip", "A dry   /   B clipped", [.35,.7,.36,.52,.07,3600,.51,0,.53,1.65], 7,1,0,1),
    ("HPLPMatrix", "A soft   /   B resonant", [50,.1,890,.1,.04,1,0,.1,0,0], 3,.76,0,1),
    ("PoleMix15", "A low pass   /   B band pass", [640,.09,0,0,.05,0,0,1,0,4], 2,1,0,1),
    ("OptoDyn", "A dry   /   B compressed", [.8,10.8,.12,.15,.02,0,0,1,0], 8,1,0,1),
    ("TieglideBass", "A fixed   /   B filter sweep", [215,99,.8,0,.5,0,.1,340,.57,0,.17], 9,3.8,-4,6),
    ("TieglideCV", "A short   /   B long decay", [55,165,.86,39,.78,7,2.5,136,.27], 0,510,10,1800),
    ("PitchTrace", "A fast   /   B slow release", [1.4,50,4400,2,18,.38,.16,70,.72], 4,310,1,800),
]


def track(notes, length=16, gate=70, swing=0):
    cells = [128 + notes[i] - 2 if i in notes else 1 for i in range(length)]
    return ([100, 0, 0, gate, 0, 0, 0, 0, 93, length, 17, 0, 0, 0, 0, 0, 0, 10, 100, 0]
            + [100] * 8 + [swing, 1, 0, 0, 82, 0, 0, 0] + cells + [0] * (128 - length))


for number, (model, title, values, pid, b, low, high) in enumerate(stations, 1):
    source = json.loads((here.parents[1] / "Drift - Four Scenes.vcv").read_bytes())
    base = {m["id"]: m for m in source["modules"]}
    patch = dict(version="2.6.6", zoom=1.0, gridOffset=[-2.0, -0.07],
                 masterModuleId=8, modules=[], cables=[])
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


    def voice(mid, x, row, model, title, values, cv, color=peach):
        depths = [cv.get(i, 0) for i in range(len(values))]
        add(mid, x, row, 22, title, model, values + depths, sc, color)


    add(8200, 0, 0, 3)
    add(620, 4, 0, 3)["data"]["labels"] = labels
    add(621, 7, 0, 3)["data"]["jumpPoints"] = [
        dict(moduleIds=[i] if i else [], zoom=0.15)
        for i in [601,0,0,0,0,20,0,0,0,0]]
    panel = add(601, 10, 0, 4)["data"]
    panel["tileNames"][8] = "LAB"
    panel["tileOrders"][3] = 2
    panel["tileNames"][2] = "B"
    panel["tileInfos"][2] = 197
    panel["maps"][8].update(moduleId=20, paramId=pid,
                            rangeMin=(values[pid]-low)/(high-low), rangeMax=(b-low)/(high-low))
    lanes = [track({0:-10, 3:-10, 5:-5, 8:-3, 11:-10, 12:-10})] + [track({}) for _ in range(7)]
    bpm = 80
    params = {0:0, 2:0, 5:bpm, 6:2, 7:3, 8:0, 12:0, 242:0, 307:0, 308:1, 309:0}
    for t, line in enumerate(lanes):
        params.update({16+28*t+k:x for k,x in enumerate(line[:28])})
        params.update({243+8*t+k:x for k,x in enumerate(line[28:36])})
    scene = sum(lanes, []) + [bpm, 2, 3, 0, 0, 0, 1193, 1, 0, 0]
    score = add(1, 0, 1, 68, "Same six notes   /   80 BPM", params=params, color=gold)
    score.update(version=versions[sc], data=dict(steps=[l[36:]+[-1]*8 for l in lanes], scenes=[scene]*8))
    cv_only = model in ("TieglideCV", "PitchTrace")
    voice(20, 14, 0, model, title, values, {}, gold if cv_only else peach)
    if model in ("TieglideBass", "TieglideCV"):
        wire(1, 0, 20, 0, yellow)
        wire(1, 1, 20, 1, blue)
    if model != "TieglideBass":
        add(21, 36, 0, 9, "Test saw", "VCO", {2:0})
        wire(1, 0, 21, 0, yellow)
        add(23, 54, 0, 9, "Note amp", "VCMixer", [.85,1,0,0,0])
        wire(21, 2, 23, 1)
        if model == "TieglideCV":
            wire(20, 2, 23, 5, green)
        else:
            add(22, 45, 0, 9, "Pluck", "ADSR", [.07,.48,.23,.35])
            wire(1, 1, 22, 4, blue)
            wire(22, 0, 23, 5, green)
            wire(23, 0, 20, 0)
    if model == "PitchTrace":
        add(24, 63, 0, 9, "Follower", "VCMixer", [.84,1,0,0,0])
        wire(21, 0, 24, 1)
        wire(20, 0, 24, 5, green)
    final = {"TieglideCV":23, "PitchTrace":24}.get(model, 20)
    out = add(8, {"TieglideBass":36,"PitchTrace":72}.get(model,63), 0, 5, "1 + 2")
    out.pop("data", None)
    for channel in (0, 1):
        wire(final, 0, 8, channel)
    if args.personal:
        out["data"] = dict(dcFilter=True, audio=dict(driver=6, deviceName="Line (Steinberg UR816C)",
            sampleRate=48000.0, blockSize=256, inputOffset=0, outputOffset=0))
    path = target / f"{number:02} - {model}.vcv"
    with path.open("xb" if args.personal else "wb") as file:
        file.write((json.dumps(patch, indent=2, ensure_ascii=False) + "\n").encode())
