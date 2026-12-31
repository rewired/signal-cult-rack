"""Create Counterturn. Pass the plugin root and an output directory."""
import sys
from math import log2
import json
from pathlib import Path

root = Path(sys.argv[1]).resolve()
output = Path(sys.argv[2]).resolve()
show = "--show" in sys.argv[3:]
visual = show or "--visual" in sys.argv[3:]
master = visual or "--master" in sys.argv[3:]
name = "Countershaft" if show else "Night Drive VIS" if visual else "Handwheel" if master else "Counterturn"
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
add(1, "Fundamental", "Pulses", 18 if master else 14, 0, 8, "Run gates", yellow, {9: 1})
maps = [dict(moduleId=-1, paramId=0, rangeMin=0.0, rangeMax=1.0) for _ in range(32)]
for slot, param in [(0, 0), (4, 1)]:
    maps[slot].update(moduleId=1, paramId=param)
maps[1].update(moduleId=1, paramId=9, rangeMin=1.0, rangeMax=0.0)
panel = add(601, "MindMeldModular", "PatchMaster", 10, 0, 4, params=[0, 0],
    data=dict(miscSettings=65793, miscSettings2=1,
              tileInfos=[197, 196, 196, 162, 162, 51, 51, 51] + [155] * 8,
              tileNames=["RUN", "RST"] + ["No name"] * 6 + ["PLAY"] + ["No name"] * 7,
              maps=maps, radioLits=[0] * 8, tileOrders=[8, 0, 1] + [-1] * 13,
              tileSettings=[6] * 8 + [0] * 8))

# Each column is a bar. Keep common tones through the change of bass.
chords = [
    (53, 57, 60), (53, 57, 62), (53, 60, 64), (52, 60, 62),
    (53, 58, 62), (53, 57, 62), (55, 58, 62), (55, 58, 61),
]
bass = [38, 34, 33, 31, 31, 34, 40, 33]
answer = [76, 77, 72, 74, 69, 72, 70, 67]

if show:
    chords = [(53, 60, 64), (53, 57, 64), (55, 60, 63), (55, 58, 62),
              (53, 57, 60), (52, 55, 60), (53, 58, 62), (52, 55, 61)]
    bass = [38, 34, 36, 31, 33, 36, 34, 33]
    answer = [69, 72, 70, 67, 65, 64, 62, 61]

# PatchMaster controls the summed housings independently of both pickup mixes.
for slot, title, value, targets in [
    (2, "BODY", .10, [(72, 0, 1.)]),
    (3, "DRY", .83, [(61, 0, .5), (62, 0, .5)]),
]:
    data = panel["data"]
    data["tileInfos"][slot] = 162
    data["tileNames"][slot] = title
    data["tileOrders"][slot+1] = slot
    panel["params"].append(dict(id=slot, value=value))
    for j, (mid, param, scale) in enumerate(targets):
        maps[4*slot+j].update(moduleId=mid, paramId=param, rangeMax=scale)

if master:
    # Two INDEX events per beat. Compensate only for unloaded bearing
    # friction. The FREE motor still responds to shaft load and braking.
    def tempo_pitch(bpm):
        speed = 16 * bpm / 30
        force = 700 * .60 * (1 - .18 * speed / 125)
        return log2((speed + 125 / force) * 2 / 261.625565)

    lo, initial, hi = map(tempo_pitch, [48, 108 if show else 94, 180])
    controls = [
        ("TEMPO", 0, (initial-lo)/(hi-lo), (lo+5)/10, (hi+5)/10),
        ("INERTIA", 3, .26 if show else .56, 0., 1.),
        ("BRAKE", 6, 0., 0., .45),
        ("LOAD", 5, 0., 0., .45),
    ]
    import copy
    knobs = copy.deepcopy(panel["data"])
    knobs["tileNames"][8] = "DRIVE"
    knobs["maps"] = [dict(moduleId=-1, paramId=0, rangeMin=0., rangeMax=1.) for _ in range(32)]
    for i, (title, param, value, low, high) in enumerate(controls):
        knobs["tileNames"][i] = title
        knobs["tileInfos"][i] = 162
        knobs["maps"][4*i].update(moduleId=2, paramId=param, rangeMin=low, rangeMax=high)
    add(602, "MindMeldModular", "PatchMaster", 14, 0, 4,
        params=[v[2] for v in controls], data=knobs)
    add(2, "SignalCult", "Rotor", 26, 0, 30, "Master shaft", peach,
        {0: initial, 2: 60, 3: 26 if show else 56, 4: 0, 5: 0, 6: 0, 8: 0, 9: 12, 13: 0,
         28: 0, 30: 0, 31: 1, 34: 2, 41: 16, 42: 1})
    wire(1, 10, 2, 15, timing)
    wire(12, 0, 2, 16, timing)
    # A FREE shaft can coast after stop. Block its clock until the next reset.
    add(4, "Fundamental", "VCA", 56, 0, 5, "Tick", yellow, [1, 0])
    wire(1, 10, 4, 1, timing)
    wire(2, 8, 4, 2, timing)
else:
    # Held RUN only supplies power. Each drive starts at a positive speed setting
    # even if the other drive is stalled. Neither one resets the other.
    for mid, role, x, inertia, model in [(2, "A - impulse", 22, 38, 0),
                                         (3, "B - harmony", 52, 48, 3)]:
        add(mid, "SignalCult", "Rotor", x, 0, 30, role, peach,
            {0: 0, 2: 80, 3: inertia, 4: 0, 7: 43, 8: 2, 9: 15,
             13: 0, 28: 0, 30: model, 31: 0, 34: 2})
        wire(1, 10, mid, 15, timing)
        wire(12, 0, mid, 16, timing)

add(12, "Fundamental", "Unity", 61 if master else 82, 0, 6, "Reset", yellow)
wire(1, 0, 12, 0, timing)
wire(1, 1, 12, 1, timing)
# Channel 2 combines shaft crossings. Only the falling/rising shapes
# depend on gate duration. No rate generator is in the signal path.
for j, mid in enumerate([] if master else [2, 3, 40]):
    wire(mid, 8, 12, 6+j, timing)


def sequence(mid, x, label, rows, driver):
    values = {3: 8}
    for i, row in enumerate(rows):
        for j, v in enumerate(row):
            values[4 + i * 8 + j] = v
    add(mid, "Fundamental", "SEQ3", x, 0, 22, label, yellow, values,
        dict(running=True, gates=([1, 0, 0, 0, 0, 0, 0, 0] if master and mid == 22 else [1]*8), clockPassthrough=True))
    wire(driver, {4: 0, 22: 0}.get(driver, 8), mid, 1, timing)
    wire(12, 0, mid, 2, timing)


def volts(notes):
    return [(v - 60) / 12 for v in notes]


def shaft(rps):
    return [log2(2 * v / 261.625565) for v in rps]


if master:
    # The first step pulse repeats once per eight incoming INDEX edges.
    sequence(22, 67, "Kick / clutch / REV", [
        [0, 10, 0, 10, 0, 0, 10, 0],
        [0, 0, 3, 0, 0, 2, 0, 0],
        [0, 0, 0, 0, 10, 10, 10, 0]], 4)
    sequence(20, 89, "Close voicings", [volts(row) for row in zip(*chords)], 22)
    sequence(21, 111, "Bass / reply / glint", [
        volts(bass), volts(answer), [0, 0, 0, 10, 0, 0, 10, 10] if show else [1, 4, 3, 5, 2, 3, 6, 8]], 22)
else:
    sequence(20, 88, "B - voicings", [volts(row) for row in zip(*chords)], 3)
    sequence(21, 110, "B - bass / reply / A", [
        volts(bass), volts(answer), shaft([103, 116, 87, 109, 93, 120, 98, 111])], 3)
    sequence(22, 132, "A - B / clutch / REV", [
        shaft([52, 66, 49, 56, 70, 47, 62, 51]),
        [0, 0, 4, 0, 0, 3, 0, 0],
        [0, 10, 10, 0, 10, 0, 0, 10]], 2)
    wire(21, 3, 2, 14, pitch)
    wire(22, 1, 3, 14, pitch)

add(23, "Fundamental", "Merge", 154, 0, 5, "Pad", yellow)
for i in range(3):
    wire(20, i+1, 23, i, pitch)

# A 1 ms INDEX pulse alone cannot spin up the brush rotor.
add(24, "Fundamental", "Gates", 159, 0, 5, "Kick", yellow, {0: log2(.095)})
if visual:
    # Step eight of the slow sequence opens the clutch once per phrase.
    wire(21, 11, 24, 1, timing)
else:
    wire(*((22, 1) if master else (12, 2)), 24, 1, timing)
add(25, "Fundamental", "Gates", 164, 0, 5, "Hold", yellow, {0: log2(1.52)})
add(26, "Fundamental", "Unity", 169, 0, 6, "Lift", yellow)
wire(12, 0, 26, 0, timing)
wire(*((22, 0) if master else (3, 8)), 26, 1, timing)
wire(26, 0, 25, 1, timing)
wire(12, 0, 26, 6, timing)
wire(*((4, 0) if master else (12, 2)), 26, 7, timing)
for i, (role, env, src, port) in enumerate([
    ("Throb", [.19, .45, .53, .58], 26, 2),
    ("Swell", [.37, .62, .77, .70], 25, 4),
    ("Glint", [.25, .6, .05, .56], 40, 8),
]):
    if master and i == 2:
        src, port = 22, 0
    add(31+i, "Fundamental", "ADSR", 144+9*i, 1, 9, role, cyan, env)
    wire(src, port, 31+i, 4, timing)

# Tuple fields are label, model, drive, pole selector, bars, torque, inertia,
# drag, load, servo, wobble, wear, flux, shape, blend, width and fine.
voices = [
    ("Brake drum", 5, 0, 0, 4, 77, 26, 0, 0, 67, 3, 15, 52, 56, 27, 33, 0),
    ("Freewheel", 3, 2, 2, 8, 52, 46, 5, 0, 33, 5, 21, 32, 39, 38, 44, -4),
    ("Fixed fifth", 0, 0, 2, 12, 92, 23, 0, 0, 88, 4, 12, 29, 44, 8, 42, 4),
    ("Backspin", 1, 2, 2, 16, 33, 47, 10, 27.5, 54, 8, 39, 61, 58, 23, 32, 1),
]
for i, voice in enumerate(voices):
    (text, model, drive, poles, bars, torque, inertia, drag, load, servo,
     wobble, wear, flux, shape, blend, width, fine) = voice
    mid = 40+i
    params = {0: 0, 1: fine, 2: torque, 3: inertia, 4: drag, 5: load, 7: servo,
              8: wobble, 9: wear, 10: flux, 11: shape, 12: blend, 13: 0, 28: poles,
              30: model, 31: drive, 32: [2.8, 2.8, 1.2, 1.7][i], 34: bars, 36: width}
    params.update([{17: .56}, {39: .18}, {26: .32, 37: -.27}, {26: .49, 39: .09}][i])
    if master and i == 3:
        params[37] = .32
    add(mid, "SignalCult", "Rotor", 30*i, 1, 30, text, peach, params)
    wire(23 if i in (1, 2) else 21, [1, 0, 0, 2][i], mid, 14, pitch)
    wire(*[(1, 10), (25, 4), (1, 10), (24, 4)][i], mid, 15, timing)
    wire(12, 0, mid, 16, timing)
wire(22, 2, 40, 3, cv)
if master:
    if show:
        for motor in [2, 40, 41, 42]:
            wire(21, 3, motor, 17, timing)
    else:
        wire(21, 3, 43, 20, cv)
    wire(2, 6, 41, 21, cv)
else:
    wire(40, 6, 41, 21, cv)
wire(41, 7, 42, 12, cv)
wire(43, 5, 42, 20, cv)
wire(22, 3, 43, 17, timing)
wire(33, 0, 43, 12, cv)
wire(40, 5, 43, 21, cv)

# Fold the two polyphonic bodies before summing all six housings.
for i in range(2):
    add(70+i, "Fundamental", "Sum", 175+3*i, 0, 3, ["L", "R"][i], peach)
    wire(41+i, 3, 70+i, 0, audio)
add(72, "Fundamental", "Mixer", 181, 0, 3, "M", peach, [.10])
for j, (source, port) in enumerate([(2, 3), (3, 3), (40, 3), (70, 0), (71, 0), (43, 3)]):
    if not master or source != 3:
        wire(source, port, 72, j, audio)
for i in range(2):
    add(51+i, "Fundamental", "Sum", 120+3*i, 1, 3, "LR"[i], peach)
    wire(41+i, 4, 51+i, 0, audio)
    add(61+i, "Fundamental", "VCMixer", 126+9*i, 1, 9, ["Left", "Right"][i], peach,
        [.83, .91, .54, .22, .58 if i == 0 else .67])
    for j, source in enumerate([40, 51+i, 52-i, 43]):
        wire(source, 4 if j in (0, 3) else 0, 61+i, j+1, audio)
        wire(*[(31, 0), (32, 0), (32, 0), (43, 7)][j], 61+i, j+5, cv)
    add(73+i, "Fundamental", "Mixer", 171+3*i, 1, 3, ["L", "R"][i], peach)
    wire(61+i, 0, 73+i, 0, audio)
    wire(72, 0, 73+i, 1, audio)
    wire(73+i, 0, 9, 2+3*i, audio)
    wire(1, 10, 9, 1+3*i, timing)
    wire(9, i, 15, i, audio)
add(9, "Fundamental", "VCA", 177, 1, 5, "Mute", peach, [1, 1])
out = add(15, "Core", "AudioInterface2", 182, 1, 5, "L + R", peach, [.33])
add(620, "Stoermelder-P1", "Glue", 4, 0, 3, data=dict(labels=labels, cableLabels=[], skewLabels=False))
targets = {1: 601, 2: 2, 3: 3, 4: 22, 5: 72, 6: 40, 7: 41, 8: 43, 9: 61}
if master:
    targets.update({2: 2, 3: 20})
    for module in modules:
        if module["id"] in (23, 24, 25, 26):
            module["pos"][0] -= 21
        if module["id"] in (70, 71, 72):
            module["pos"][0] -= 21
if visual:
    targets.update({1: 80, 5: 81, 0: 72})
    for module in modules:
        x, y = module["pos"]
        if y == 0 and x >= 10:
            module["pos"][0] += 24 + (10 if x >= 56 else 0)
        if module["id"] in (61, 62):
            module["params"][4]["value"] = .21 if module["id"] == 61 else .24
    data = panel["data"]
    data["tileInfos"][4] = 162
    data["tileNames"][4] = "SCRATCH"
    data["tileOrders"][5] = 4
    panel["params"].append(dict(id=4, value=.35))
    for j in range(2):
        maps[16+j].update(moduleId=61+j, paramId=4, rangeMax=(.21+.03*j)/(.35*2**.5))
    add(79, "SignalCult", "RotorGearbox", 80, 0, 10, "Clock gear", yellow, [16, 1])
    add(80, "SignalCult", "Monitor", 10, 0, 24, "Five shafts")
    add(83, "SignalCult", "FormatMaster", 0, 2, 18, "Frame format")
    shader = Path(__file__).with_name("night-drive.glsl").read_text("utf8")
    # Keep the original /128 motion of the four audio motors.
    for module in modules:
        x, y = module["pos"]
        if y == 1:
            module["pos"][0] += 10 * min(4, x // 30)
    for n, role in enumerate(["Bass", "Float", "Fifth", "Brush"]):
        add(90+n, "SignalCult", "RotorGearbox", 30+40*n, 1, 10,
            role+" gear", yellow, [128, 1])
    add(81, "SignalCult", "ShaderRite", 18, 2, 24, "Night Drive", cyan,
        [0.]*8 + [1.] + [1.]*8, dict(name=name, imageCode=shader))
    for n, role in enumerate(["Master", "Bass", "Float", "Fifth", "Brush"]):
        bank = [81, 82, 84, 85, 86][n]
        if n:
            add(bank, "SignalCult", "ShaderRiteCV", 26+16*n, 2, 16,
                role+" disc", cyan, [0.]*8 + [1.]*8)
        wire(79 if not n else 89+n, 0, bank, 0 if n else 4, cv)
    wire(12, 0, 81, 13, timing)
    wire(81, 0, 80, 0, video)
if show:
    versions.update({"CountModula": "2.6.0", "Bogaudio": "2.6.47"})
    targets.update({2: 110, 3: 115, 4: 120, 6: 2, 7: 20, 8: 40})
    # Two bars per revolution of the drum sequence. Actual shaft sign
    # determines the direction of the next clock step, including coast.
    hits = [[0, 3, 4, 7, 8, 11, 13], [2, 6, 10, 14],
            [1, 3, 5, 7, 9, 10, 11, 13, 15], [5, 12, 15]]
    add(110, "CountModula", "GateSequencer16b", 106, 2, 50, "Two bars / shaft direction", yellow,
        {16*i+step: 1 for i, row in enumerate(hits) for step in row})
    add(111, "Bogaudio", "Bogaudio-Cmp", 156, 2, 6, "RPM sign", yellow, {3: 0})
    add(112, "Fundamental", "8vert", 162, 2, 8, "Reverse CV", yellow, [.20, .24])
    wire(2, 5, 111, 0, cv)
    wire(111, 1, 112, 0, timing)
    wire(112, 0, 110, 4, cv)
    wire(1, 10, 110, 0, timing)
    wire(4, 0, 110, 1, timing)
    wire(12, 0, 110, 2, timing)
    # Independent percussive envelopes. Clock edges open the attack,
    # then the release time shapes the tail.
    for j, (role, release) in enumerate([("Kick decay", .54), ("Snare tail", .48),
                                          ("Hat decay", .36), ("Rim decay", .42)]):
        add(115+j, "Fundamental", "ADSR", 170+j*9, 2, 9, role, yellow,
            [0., .3, .8, release])
        wire(110, j+12, 115+j, 4, timing)
    add(113, "Fundamental", "VCO", 106, 3, 9, "Sub punch", peach, {2: -29, 4: .26})
    wire(115, 0, 113, 1, cv)
    add(114, "Fundamental", "Noise", 115, 3, 3, "N", peach)
    add(119, "Fundamental", "VCF", 118, 3, 7, "Snare", peach, {0: .71, 2: .4, 4: .26})
    wire(114, 0, 119, 3, audio)
    add(120, "Fundamental", "VCMixer", 125, 3, 9, "Iron kit", peach, [.85, .89, .64, .37, .43])
    for j, (src, port) in enumerate([(113, 0), (119, 0), (114, 3), (2, 2)]):
        wire(src, port, 120, j+1, audio)
        wire(115+j, 0, 120, j+5, cv)
    for j in range(2):
        add(121+j, "Fundamental", "Delay", 134+9*j, 3, 9, ["Steel left", "Steel right"][j],
            peach, [.61 if not j else .65, .34, .39, .14])
        wire(120, 0, 121+j, 4, audio)
        wire(121+j, 0, 73+j, 2, audio)
    # Make the rhythm bus directly playable alongside the drive.
    knobs["tileInfos"][4] = 162
    knobs["tileNames"][4] = "DRUMS"
    knobs["tileOrders"][5] = 4
    knobs["maps"][16].update(moduleId=120, paramId=0, rangeMax=.65)
    next(m for m in modules if m["id"] == 602)["params"].append(dict(id=4, value=.85/1.3))
add(621, "Stoermelder-P1", "Goto", 7, 0, 3,
    data=dict(panelTheme=-1, ignoreZoom=False, smoothTransition=True, triggerMode=0, centerModule=1,
              jumpPoints=[dict(moduleIds=[targets[i]] if i in targets else [], zoom=float(-.05 if i == 2 else .35))
                          for i in [*range(1, 10), 0]]))

patch = dict(version="2.6.6", zoom=.51, gridOffset=[-5., -4.], modules=modules, cables=cables)
for variant in ["portable", "personal"]:
    if variant == "personal":
        out["data"] = dict(dcFilter=True, audio=dict(driver=6, deviceName="Line (Steinberg UR816C)",
                           sampleRate=48000.0, blockSize=256, inputOffset=0, outputOffset=0))
    path = output / variant / f"{name}.vcv"
    path.parent.mkdir(exist_ok=True)
    path.write_bytes((json.dumps(patch, indent=2, ensure_ascii=False) + chr(10)).encode("utf8"))
