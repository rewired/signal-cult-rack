"""Create Still Current. Pass the plugin root and an output directory."""
import sys
import json
from pathlib import Path

root = Path(sys.argv[1]).resolve()
output = Path(sys.argv[2]).resolve()
slip = "--slip" in sys.argv[3:]
name = "Slip Current" if slip else "Still Current"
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
add(2, "ImpromptuModular", "Clocked", 22, 0, 20, "94 BPM", yellow,
    {0: 94, 1: -5, 2: 2, 8: .51, 9: .68 if slip else .82, 10: .35, 6: .055, 12: 0, 13: 0},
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

add(12, "Fundamental", "Unity", 42, 0, 6, "Reset", yellow)

# Each column is a bar. Keep common tones through the change of bass.
chords = [
    (53, 57, 60), (53, 57, 62), (53, 60, 64), (52, 60, 62),
    (53, 58, 62), (53, 57, 62), (55, 58, 62), (55, 58, 61),
]
bass = [38, 34, 33, 31, 31, 34, 40, 33]
answer = [76, 77, 72, 74, 69, 72, 70, 67]
motion = [1, 4, 3, 5, 2, 3, 6, 8]
for dest, jack in [(2, 5), (9, 1), (9, 4)]:
    wire(1, 10, dest, jack, timing)
wire(1, 1, 2, 4, timing)
wire(1, 0, 12, 0, timing)
wire(1, 1, 12, 1, timing)


def sequence(mid, x, y, label, rows, clock, pattern="11111111"):
    values = {3: 8}
    for i, row in enumerate(rows):
        for j, v in enumerate(row):
            values[4 + i * 8 + j] = v
    add(mid, "Fundamental", "SEQ3", x, y, 22, label, yellow, values,
        dict(running=True, gates=list(map(int, pattern)), clockPassthrough=True))
    wire(2, clock, mid, 1, timing)
    wire(12, 0, mid, 2, timing)


def volts(notes):
    return [(v - 60) / 12 for v in notes]


sequence(20, 48, 0, "Close voicings", [volts(row) for row in zip(*chords)], 1)
sequence(21, 70, 0, "Root / answer", [volts(bass), volts(answer), motion], 1)
if slip:
    # Brake pressure, not pitch bends. The last row reverses the answering motor.
    sequence(22, 92, 0, "Brake / clutch / REV", [
        [0, 0, 0, 1.2, 0, 0, 0, 7.5],
        [0, 0, 5, 0, 0, 3, 0, 0],
        [0, 0, 0, 0, 10, 10, 10, 0],
    ], 2, "01001010")
else:
    sequence(22, 92, 0, "Afterbeat", [[0, 0, -1, 0, 0, 0, -1, 0],
         [8, 1, 2, 5, 3, 1, 6, 1]], 2, "01010010")
add(23, "Fundamental", "Merge", 114, 0, 5, "Pad", yellow)
for i in range(3):
    wire(20, 1+i, 23, i, pitch)
for i, (role, env, src, port) in enumerate([
    ("Pulse", [.16, .32, .42, .29], 2, 2),
    ("Swell", [.46, .52, .78, .54], 2, 1),
    ("Reply", [.22, .39, .13, .45], 22, 0),
]):
    if slip:
        role, env, src, port = [
            ("Drive", [.20, .35, .59, .38], 2, 2),
            ("Lift", [.33, .61, .83, .67], 2, 1),
            ("128 rev", [.25, .6, .05, .56], 40, 8),
        ][i]
    add(31+i, "Fundamental", "ADSR", 119+9*i, 0, 9, role, cyan, env)
    wire(src, port, 31+i, 4, timing)

# Four motor banks, eight shafts. Match magnetic and optical periods.
for i, (text, fine, inertia, flux, shape, blend, width, body) in enumerate([
    ("Low pulse", 0, 9, 52, 56, 24, 39, 3),
    ("Velvet left", -4, 29, 32, 39, 16, 44, 2),
    ("Velvet right", 4, 32, 29, 44, 21, 52, 2),
    ("Glass reply", 1, 13, 61, 58, 39, 27, 4),
]):
    mid = 40 + i
    params = {0: 0, 1: fine, 2: 92, 3: inertia, 4: 0, 7: 88, 8: 0 if i==0 else 2,
              9: 2, 10: flux, 11: shape, 12: blend, 13: body, 28: 3, 30: 0,
              31: 0, 32: 2.8, 34: 16, 36: width, 38: 0}
    if slip:
        text = ["Brake drum", "Freewheel", "Fixed fifth", "Backspin"][i]
        if i == 0:
            # 2 periods, so at D2 the shaft itself turns 36.7 times per second.
            params.update({2: 77, 3: 26, 7: 67, 8: 3, 9: 15, 12: 27, 13: 19,
                           17: .56, 20: .91, 28: 0, 30: 5, 34: 4, 36: 33})
            wire(22, 1, mid, 6, cv)
            wire(22, 2, mid, 3, cv)
        elif i == 1:
            # The winding is disconnected during the last 32% of each bar.
            params.update({2: 52, 3: 46, 4: 5, 7: 33, 8: 5, 9: 21, 12: 38, 13: 12,
                           28: 2, 30: 3, 31: 2, 34: 8, 39: .18})
            wire(40, 6, mid, 21, cv)
        elif i == 2:
            # Keep the magnetic chord tuned. The 12-bar optical track adds a fifth.
            params.update({3: 23, 8: 4, 9: 12, 12: 8, 13: 6, 26: .32, 28: 2,
                           32: 1.2, 34: 12, 36: 42, 37: -.27})
            wire(41, 7, mid, 12, cv)
            wire(43, 5, mid, 20, cv)
        else:
            # Pulse the brushes and leave the shaft free to coast between impulses.
            params.update({2: 33, 3: 47, 4: 10, 7: 54, 8: 8, 9: 39, 12: 23,
                           13: 29, 26: .49, 28: 2, 30: 1, 31: 2, 32: 1.7, 34: 16,
                           36: 32, 39: .09})
            wire(22, 3, mid, 17, timing)
            wire(33, 0, mid, 12, cv)
            wire(40, 5, mid, 21, cv)
    elif i in (1, 2):
        params[37] = .21 if i == 1 else -.18
        wire(21, 3, mid, 20, cv)
    if not slip and i == 3:
        params[14] = 1
        wire(22, 1, mid, 0, pitch)
    if not slip and i == 0:
        params[26] = .27
        wire(22, 2, mid, 12, cv)
    add(mid, "SignalCult", "Rotor", 30*i, 1, 30, text, peach, params)
    wire(23 if i in (1, 2) else 21, [1, 0, 0, 2][i], mid, 14, pitch)
    run = {1: (2, 1), 3: (22, 0)}.get(i, (1, 10)) if slip else (1, 10)
    wire(*run, mid, 15, timing)
    wire(12, 0, mid, 16, timing)
for i in range(2):
    add(51+i, "Fundamental", "Sum", 120+3*i, 1, 3, "LR"[i], peach)
    wire(41+i, 4, 51+i, 0, audio)
    add(61+i, "Fundamental", "VCMixer", 126+9*i, 1, 9, ["Left", "Right"][i], peach,
        [.83, .82, .54, .22, .43 if i == 0 else .51] if slip else
        [.86, .86, .53, .24, .38 if i == 0 else .44])
    for j, source in enumerate([40, 51+i, 52-i, 43]):
        wire(source, 4 if j in (0, 3) else 0, 61+i, 1+j, audio)
        if slip and j == 3:
            wire(43, 7, 61+i, 5+j, cv)
        else:
            wire([31, 32, 32, 33][j], 0, 61+i, 5+j, cv)
    wire(61+i, 0, 9, 2+3*i, audio)
    wire(9, i, 15, i, audio)
add(9, "Fundamental", "VCA", 146, 0, 5, "Mute", peach, [1, 1])
out = add(15, "Core", "AudioInterface2", 151, 0, 5, "L + R", peach, [.36])
add(620, "Stoermelder-P1", "Glue", 4, 0, 3, data=dict(labels=labels, cableLabels=[], skewLabels=False))
targets = {1: 601, 2: 20, 3: 22, 6: 40, 7: 41, 8: 43, 9: 61}
add(621, "Stoermelder-P1", "Goto", 7, 0, 3,
    data=dict(panelTheme=-1, ignoreZoom=False, smoothTransition=True, triggerMode=0, centerModule=1,
              jumpPoints=[dict(moduleIds=[targets[i]] if i in targets else [], zoom=float(-.05 if i == 2 else .35))
                          for i in [*range(1, 10), 0]]))

patch = dict(version="2.6.6", zoom=.61, gridOffset=[-5., -4.], modules=modules, cables=cables)
for variant in ["portable", "personal"]:
    if variant == "personal":
        out["data"] = dict(dcFilter=True, audio=dict(driver=6, deviceName="Line (Steinberg UR816C)",
                           sampleRate=48000.0, blockSize=256, inputOffset=0, outputOffset=0))
    path = output / variant / f"{name}.vcv"
    path.parent.mkdir(exist_ok=True)
    path.write_bytes((json.dumps(patch, indent=2, ensure_ascii=False) + chr(10)).encode("utf8"))
