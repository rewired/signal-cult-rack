"""Build the Cold Cathode 147 listening test. Pass the plugin checkout as the first argument."""
import math
import sys
import json
from pathlib import Path

root = Path(sys.argv[1]).resolve()
stereo = "--stereo" in sys.argv[2:]
sweep = stereo or "--glow" in sys.argv[2:]
name = "Cold Cathode 147 - Slow Glow" if sweep else "Cold Cathode 147"
output = root / "build" / ("nixie147-glow" if sweep else "nixie147")
if stereo:
    name += " Stereo"
    output = root / "build/nixie147-stereo"
output.mkdir(parents=True, exist_ok=True)
version = json.loads((root / "plugin.json").read_bytes())["version"]
colors = ["#f3374b", "#ffb437", "#00b56e", "#3695ef", "#e548d0", "#343438",
          "#ff8126", "#d1d1d5", "#24d9dc"]
audio, pitch, cv, timing, video = colors[:5]
cyan, yellow, peach = "#7afcff", "#ffe593", "#ffae88"
modules, cables, labels = [], [], []
versions = {"SignalCult": version, "Core": "2.6.6", "MindMeldModular": "2.5.1",
            "ImpromptuModular": "2.5.0", "Fundamental": "2.6.4",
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
add(2, "ImpromptuModular", "Clocked", 22, 0, 20, "96 BPM", yellow,
    {0: 96, 1: 2, 2: 5, 8: .56, 9: .48, 10: .42, 12: 0, 13: 0},
    dict(panelTheme=2, panelContrast=220.0, running=False, displayDelayNoteMode=True,
         bpmDetectionMode=False, resetOnStartStop=3, ppqn=4, resetClockOutputsHigh=False,
         momentaryRunInput=False, forceCvOnBpmOut=False, bpmInputScale=1.0, bpmInputOffset=0.0,
         clockMaster=False))
maps = [dict(moduleId=-1, paramId=0, rangeMin=0.0, rangeMax=1.0) for _ in range(32)]
for slot, param in [(0, 0), (4, 1)]:
    maps[slot].update(moduleId=1, paramId=param)
maps[1].update(moduleId=1, paramId=9, rangeMin=1.0, rangeMax=0.0)
add(601, "MindMeldModular", "PatchMaster", 10, 0, 4, params=[0, 0],
    data=dict(miscSettings=65793, miscSettings2=1,
              tileInfos=[197, 196, 196, 162, 162, 51, 51, 51] + [155] * 8,
              tileNames=["RUN", "RST"] + ["No name"] * 6 + ["PLAY"] + ["No name"] * 7,
              maps=maps, radioLits=[0] * 8, tileOrders=[8, 0, 1] + [-1] * 13,
              tileSettings=[6] * 8 + [0] * 8))

add(12, "Fundamental", "Unity", 14, 1, 6, "Restart", yellow)
shift = 27 if sweep else 0
tube = {23: 1}
if sweep:
    # Bipolar sine outputs are +/-5 V against a +/-10 V influence range.
    tube.update({1: .55, 6: .78, 11: .26, 13: .39, 19: .56, 15: .50, 21: .88})
    add(33, "Fundamental", "VCA", 86, 1, 5, "I + R", yellow, [1, 1])
    add(34, "Fundamental", "VCA", 91, 1, 5, "Mem", yellow, [1, 0])
    for lane, (role, period, jack) in enumerate([
        ("Current 7s", 7, 1), ("Ballast 13s", 13, 7), ("Memory 23s", 23, 9)
    ]):
        mid = 30 + lane
        gate, channel = 33 + lane // 2, lane % 2
        add(mid, "Fundamental", "LFO", 42 + lane * 9, 0, 9, role, yellow,
            {0: 0, 2: -math.log2(period)})
        wire(12, 0, mid, 2, timing)
        wire(1, 10, gate, 1 + 3 * channel, timing)
        wire(mid, 0, gate, 2 + 3 * channel, cv)
        wire(gate, channel, 16, jack, cv)
add(13, "Fundamental", "VCO", 42 + shift, 0, 9, "Sine", peach)
add(14, "SignalCult", "NixieOverdrive", 51 + shift, 0, 10, "1 / 4 / 7", yellow)
add(16, "SignalCult", "Nixie", 61 + shift, 0, 34, "Full character", peach, tube)
add(9, "Fundamental", "VCA", 86 + shift, 1, 5, "Mute", peach, [1, 1])
out = add(15, "Core", "AudioInterface2", 91 + shift, 1, 5, "L + R", peach, [.3])

for dest, jack in [(2, 5), (9, 1), (9, 4)]:
    wire(1, 10, dest, jack, timing)
wire(1, 1, 2, 4, timing)
wire(1, 0, 12, 0, timing)
wire(1, 1, 12, 1, timing)
for lane, (digit, mask) in enumerate([(1, "10110100"), (4, "11001010"), (7, "10100111")]):
    mid = 20 + lane
    add(mid, "Fundamental", "SEQ3", 20 + lane * 22, 1, 22,
        f"Gate {digit} x{2**lane}", yellow, {3: 8},
        dict(running=True, gates=list(map(int, mask)), clockPassthrough=True))
    wire(2, lane, mid, 1, timing)
    wire(12, 0, mid, 2, timing)
    wire(mid, 0, 14, digit, timing)
wire(13, 0, 16, 11, audio)
if stereo:
    # Stack the two tube/expander pairs. All signals branch at their
    # original source jacks, keeping both paths sample-aligned.
    by_id = {m["id"]: m for m in modules}
    for mid in (12, 20, 21, 22, 33, 34):
        by_id[mid]["pos"][0] -= 14
    for mid, x in [(14, 82), (16, 92), (9, 126), (15, 131)]:
        by_id[mid]["pos"][0] = x
    by_id[16]["data"] = dict(tubeSeed=0x7D13AC91)
    next(label for label in labels if label["moduleId"] == 16)["text"] = "Left discharge"
    add(40, "SignalCult", "NixieOverdrive", 82, 1, 10, "1 / 4 / 7", yellow)
    add(41, "SignalCult", "Nixie", 92, 1, 34, "Right discharge", peach, tube,
        dict(tubeSeed=0x1B4B264A))
    for cable in cables.copy():
        target = {14: 40, 16: 41}.get(cable["inputModuleId"])
        if target:
            wire(cable["outputModuleId"], cable["outputId"], target, cable["inputId"], cable["color"])
for channel in range(2):
    wire(41 if stereo and channel else 16, 0, 9, 2 + 3 * channel, audio)
    wire(9, channel, 15, channel, audio)

add(620, "Stoermelder-P1", "Glue", 4, 0, 3, data=dict(labels=labels, cableLabels=[], skewLabels=False))
targets = {1: 601, 2: 21, 6: 16}
if sweep:
    targets[3] = 31
if stereo:
    targets[7] = 41
add(621, "Stoermelder-P1", "Goto", 7, 0, 3,
    data=dict(panelTheme=-1, ignoreZoom=False, smoothTransition=True, triggerMode=0, centerModule=1,
              jumpPoints=[dict(moduleIds=[targets[i]] if i in targets else [], zoom=float(-.05 if i == 2 else .35))
                          for i in [*range(1, 10), 0]]))

patch = dict(version="2.6.6", zoom=.63 if sweep else .78, gridOffset=[-3.4, -.60 if sweep else -.27], modules=modules, cables=cables)
if stereo:
    patch.update(zoom=.89, gridOffset=[-3.0, -.48])
for variant in ["portable", "personal"]:
    if variant == "personal":
        out["data"] = dict(dcFilter=True, audio=dict(driver=6, deviceName="Line (Steinberg UR816C)",
                           sampleRate=48000.0, blockSize=256, inputOffset=0, outputOffset=0))
    path = output / variant / f"{name}.vcv"
    path.parent.mkdir(exist_ok=True)
    path.write_bytes((json.dumps(patch, indent=2, ensure_ascii=False) + chr(10)).encode("utf8"))
