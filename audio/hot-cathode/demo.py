"""Build a stereo Hot Cathode listening patch with a slow drive sweep."""
import json
import math
import sys
from pathlib import Path

root = Path(sys.argv[1]).resolve()
grid = "--grid" in sys.argv[2:]
types = grid or "--tubes" in sys.argv[2:]
compare = "--ab" in sys.argv[2:] or types
name = "Hot Cathode - Twin Sweep" + (" - 6P1 vs ECC83" if types else " AB" if compare else "")
if grid:
    name = "Hot Cathode - ECC83 Grid AB"
output = root / "build/hot-cathode"
output.mkdir(parents=True, exist_ok=True)
version = json.loads((root / "plugin.json").read_bytes())["version"]
colors = ["#f3374b", "#ffb437", "#00b56e", "#3695ef", "#e548d0", "#343438",
          "#ff8126", "#d1d1d5", "#24d9dc"]
audio, pitch, cv, timing, video = colors[:5]
cyan, yellow, peach = "#7afcff", "#ffe593", "#ffae88"
modules, cables, labels = [], [], []
versions = {"SignalCult": version, "Core": "2.6.6", "MindMeldModular": "2.5.1",
            "Fundamental": "2.6.4",
            "Stoermelder-P1": "2.7.0", "Inklen-CableColourKey": "2.0.3"}


def add(mid, plugin, model, x, y, hp, role="", color=cyan, params=None, data=None):
    if isinstance(params, list):
        params = dict(enumerate(params))
    mod = dict(id=mid, plugin=plugin, model=model, pos=[x, y], version=versions[plugin],
               params=[dict(id=k, value=float(v)) for k, v in (params or {}).items()])
    if data is not None:
        mod["data"] = data
    modules.append(mod)
    if role:
        width = 6.5 * len(role) + 7.0
        left = (hp * 15 - width) / 2
        assert left >= 14 and (plugin != "SignalCult" or left >= 36)
        labels.append(dict(moduleId=mid, text=role, x=left, y=1.0, width=width, size=10.0,
                           angle=0.0, skew=0.0, opacity=1.0, font=0, color=color, fontColor="#121216"))
    return mod


def wire(source, port, dest, jack, color):
    assert not any((c["inputModuleId"], c["inputId"]) == (dest, jack) for c in cables)
    cables.append(dict(id=1000 + len(cables), outputModuleId=source, outputId=port,
                       inputModuleId=dest, inputId=jack, color=color))


add(8200, "Inklen-CableColourKey", "CableColourKey", 0, 0, 3,
    data=dict(theme=3, keyMappings=list(range(49, 58)) + [48], cableColors=colors))
add(1, "Fundamental", "Pulses", 14, 0, 8, "Run gates", yellow, {9: 1})
maps = [dict(moduleId=-1, paramId=0, rangeMin=0.0, rangeMax=1.0) for _ in range(32)]
for slot, param in [(0, 0), (4, 1)]:
    maps[slot].update(moduleId=1, paramId=param)
maps[1].update(moduleId=1, paramId=9, rangeMin=1.0, rangeMax=0.0)
transport = add(601, "MindMeldModular", "PatchMaster", 10, 0, 4, params=[0, 0],
    data=dict(miscSettings=65793, miscSettings2=1,
              tileInfos=[197, 196, 196, 162, 162, 51, 51, 51] + [155] * 8,
              tileNames=["RUN", "RST"] + ["No name"] * 6 + ["PLAY"] + ["No name"] * 7,
              maps=maps, radioLits=[0] * 8, tileOrders=[8, 0, 1] + [-1] * 13,
              tileSettings=[6] * 8 + [0] * 8))

if compare:
    controls = transport["data"]
    controls["tileNames"][3] = "A / B"
    controls["tileOrders"][3] = 3
    for channel in range(2):
        maps[12 + channel].update(moduleId=41 + channel, paramId=0)
    transport["params"].append(dict(id=3, value=float(types)))

add(12, "Fundamental", "Unity", 22, 0, 6, "Restart", yellow)
add(30, "Fundamental", "LFO", 28, 0, 9, "Drive 11s", yellow, {0: 0, 2: -math.log2(11)})
add(33, "Fundamental", "VCA", 37, 0, 5, "Sweep", yellow, [1, 0])
add(13, "Fundamental", "VCO", 42, 0, 9, "Sin / Tri", peach)
if compare:
    if grid:
        for i, label in enumerate(["A - Original", "B - Coupled"]):
            add(16 + i, "SignalCult", "HotCathode", 51 + 30*i, 0, 30, label, peach,
                {0: .34, 1: .675, 2: 1, 3: 2/3, 6: .49, 12: 1, 13: 1, 14: i, 15: 0})
    elif types:
        add(16, "SignalCult", "HotCathode", 51, 0, 30, "A - 6P1", peach,
            {0: .34, 1: 2.244660519/3.3, 6: .49, 12: 1, 13: 0})
        add(17, "SignalCult", "HotCathode", 81, 0, 30, "B - ECC83", peach,
            {0: .34, 1: .675, 2: 1, 3: 2/3, 6: .49, 12: 1, 13: 1, 14: 0})
    else:
        add(16, "SignalCult", "HotCathode", 51, 0, 30, "A - Original", peach,
            {0: .34, 1: 2.5/3.3, 6: .49, 12: 0})
        add(17, "SignalCult", "HotCathode", 81, 0, 30, "B - Calibrated", peach,
            {0: .34, 1: 2.244660519/3.3, 6: .49, 12: 1})
    for channel in range(2):
        add(41 + channel, "Fundamental", "Fade", 111 + channel * 3, 0, 3,
            "LR"[channel], peach, [float(types), 0], dict(panLaw=0))
else:
    add(16, "SignalCult", "HotCathode", 51, 0, 30, "Twin sweep", peach, {0: .34, 6: .49})
end = 117 if compare else 81
add(9, "Fundamental", "VCA", end, 0, 5, "Mute", peach, [1, 1])
out = add(15, "Core", "AudioInterface2", end + 5, 0, 5, "L + R", peach, [.3])

wire(1, 0, 12, 0, timing)
wire(1, 1, 12, 1, timing)
wire(12, 0, 30, 2, timing)
wire(1, 10, 33, 1, timing)
wire(30, 0, 33, 2, cv)
wire(33, 0, 16, 0, cv)
if compare:
    wire(33, 0, 17, 0, cv)
for channel in range(2):
    wire(13, channel, 16, 6 + channel, audio)
    wire(1, 10, 9, 1 + channel * 3, timing)
    if compare:
        wire(13, channel, 17, 6 + channel, audio)
        wire(16, 7 - channel, 41 + channel, 1, audio)
        wire(17, 7 - channel, 41 + channel, 2, audio)
        wire(41 + channel, 0, 9, 2 + channel * 3, audio)
    else:
        wire(16, 7 - channel, 9, 2 + channel * 3, audio)
    wire(9, channel, 15, channel, audio)

add(620, "Stoermelder-P1", "Glue", 4, 0, 3, data=dict(labels=labels, cableLabels=[], skewLabels=False))
targets = {1: 601, 6: 16}
if compare:
    targets[7] = 17
add(621, "Stoermelder-P1", "Goto", 7, 0, 3,
    data=dict(panelTheme=-1, ignoreZoom=False, smoothTransition=True, triggerMode=0, centerModule=1,
              jumpPoints=[dict(moduleIds=[targets[i]] if i in targets else [], zoom=float(.55))
                          for i in [*range(1, 10), 0]]))

patch = dict(version="2.6.6", zoom=1.25, gridOffset=[-5.7, -.59], modules=modules, cables=cables)
if compare:
    patch.update(zoom=.94, gridOffset=[-4.1, -.95])
for variant in ["portable", "personal"]:
    if variant == "personal":
        out["data"] = dict(dcFilter=True, audio=dict(driver=6, deviceName="Line (Steinberg UR816C)",
                           sampleRate=48000.0, blockSize=256, inputOffset=0, outputOffset=0))
    path = output / variant / f"{name}.vcv"
    path.parent.mkdir(exist_ok=True)
    path.write_bytes((json.dumps(patch, indent=2, ensure_ascii=False) + chr(10)).encode("utf8"))
