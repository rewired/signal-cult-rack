"""Build the device-neutral Ringfall demo and a separate local monitoring copy."""
import json
from pathlib import Path

root = Path(__file__).resolve().parents[1]
output = root / "build/demo"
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
add(1, "Fundamental", "Pulses", 10, 0, 8, "Run gates", yellow, {9: 1})
add(2, "ImpromptuModular", "Clocked", 18, 0, 20, "96 BPM", yellow,
    {0: 96, 8: .04, 12: 0, 13: 0},
    dict(panelTheme=2, panelContrast=220.0, running=False, displayDelayNoteMode=True,
         bpmDetectionMode=False, resetOnStartStop=3, ppqn=4, resetClockOutputsHigh=False,
         momentaryRunInput=False, forceCvOnBpmOut=False, bpmInputScale=1.0, bpmInputOffset=0.0,
         clockMaster=False))
add(10, "Fundamental", "LFO", 38, 0, 9, "Slow sweep", yellow, {0: 0, 2: -4})
add(11, "Fundamental", "VCA", 47, 0, 5, "Gates", yellow, [1, 1])
add(3, "SignalCult", "Pattern", 52, 0, 10, "Rings", cyan, {0: 0, 1: 4.2, 2: 0, 3: .68},
    dict(cvDepth=[0.0, .059, 0.0, .2], cvAdditive=[True] * 4))
maps = [dict(moduleId=-1, paramId=0, rangeMin=0.0, rangeMax=1.0) for _ in range(32)]
for slot, param in [(0, 0), (4, 1)]:
    maps[slot].update(moduleId=1, paramId=param)
maps[1].update(moduleId=1, paramId=9, rangeMin=1.0, rangeMax=0.0)
add(601, "MindMeldModular", "PatchMaster", 62, 0, 4, params=[0, 0],
    data=dict(miscSettings=65793, miscSettings2=1,
              tileInfos=[197, 196, 196, 162, 162, 51, 51, 51] + [155] * 8,
              tileNames=["RUN", "RST"] + ["No name"] * 6 + ["PLAY"] + ["No name"] * 7,
              maps=maps, radioLits=[0] * 8, tileOrders=[8, 0, 1] + [-1] * 13,
              tileSettings=[6] * 8 + [0] * 8))
add(8, "SignalCult", "Monitor", 66, 0, 24, "Interrupted rings")

add(12, "Fundamental", "Unity", 0, 1, 6, "Restart", yellow)
add(4, "SignalCult", "Imprint", 6, 1, 18, "Edge melody", cyan,
    {0: .46, 1: .148, 2: .105, 3: .64, 4: .61, 5: 0, 6: .95, 7: .25, 8: .44, 10: 1})
add(5, "SignalCult", "Dust", 24, 1, 18, "Glass ticks", peach,
    {2: .76, 3: .39, 4: 0, 5: .5, 6: .74, 7: .86, 10: .23, 11: .2})
add(6, "SignalCult", "Decay", 42, 1, 18, "Fading copies", peach,
    {0: (.3125 - .025) / .48, 1: .68, 2: .24, 3: .38, 4: 0, 5: .5, 6: .33, 7: .43, 16: 1, 17: 1})
add(7, "SignalCult", "Corrupt", 60, 1, 18, "Missing beats", peach,
    {0: .37, 1: .16, 2: .52, 3: .22, 4: .23, 5: .18, 6: .05, 7: 1, 16: 0})
add(9, "Fundamental", "VCA", 78, 1, 5, "Mute", peach, [1, 1])
out = add(15, "Core", "AudioInterface2", 83, 1, 5, "L + R", peach, [0.65])
add(620, "Stoermelder-P1", "Glue", 4, 0, 3, data=dict(labels=labels, cableLabels=[], skewLabels=False))
targets = {1: 8, 5: 3, 6: 4, 7: 5, 8: 6, 9: 7, 0: 15}
add(621, "Stoermelder-P1", "Goto", 7, 0, 3,
    data=dict(panelTheme=-1, ignoreZoom=False, smoothTransition=True, triggerMode=0, centerModule=1,
              jumpPoints=[dict(moduleIds=[targets[i]] if i in targets else [], zoom=-.15)
                          for i in [*range(1, 10), 0]]))

# Start/stop, reset, and two gates for motion and event flow.
for dest, jack in [(2, 5), (11, 1), (11, 4), (9, 1), (9, 4)]:
    wire(1, 10, dest, jack, timing)
wire(1, 1, 2, 4, timing)
wire(1, 19, 4, 4, timing)
wire(1, 0, 12, 0, timing)
wire(1, 1, 12, 1, timing)
for dest, jack in [(4, 1), (5, 3), (6, 3), (10, 2)]:
    wire(12, 0, dest, jack, timing)
wire(2, 0, 7, 3, timing)
wire(2, 0, 10, 4, timing)
wire(10, 0, 11, 2, cv)
for dest, jack in [(3, 0), (3, 1), (4, 2), (5, 7)]:
    wire(11, 0, dest, jack, cv)
wire(3, 0, 4, 0, video)
wire(3, 0, 7, 2, video)
wire(7, 0, 8, 0, video)
wire(4, 0, 11, 5, timing)
wire(11, 1, 5, 0, timing)
wire(4, 1, 5, 1, pitch)
wire(4, 3, 5, 6, cv)
for channel in range(2):
    wire(5, 2 + channel, 6, channel, audio)
    wire(6, 2 + channel, 7, channel, audio)
    wire(7, 2 + channel, 9, 2 + 3 * channel, audio)
    wire(9, channel, 15, channel, audio)

patch = dict(version="2.6.6", zoom=-.32, gridOffset=[-2.0, -.07], modules=modules, cables=cables)
for variant in ["portable", "personal"]:
    if variant == "personal":
        out["data"] = dict(dcFilter=True, audio=dict(driver=6, deviceName="Line (Steinberg UR816C)",
                           sampleRate=48000.0, blockSize=256, inputOffset=0, outputOffset=0))
    path = output / variant / "Ringfall.vcv"
    path.parent.mkdir(exist_ok=True)
    path.write_bytes((json.dumps(patch, indent=2, ensure_ascii=False) + chr(10)).encode("utf8"))
