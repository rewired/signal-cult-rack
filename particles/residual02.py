"""Generate Residual Memory 02 with the tested Ringfall transport and two-way audio and image control."""
import json
from pathlib import Path

root = Path(__file__).resolve().parents[1]
name = "Residual Memory 02.vcv"
version = json.loads((root / "plugin.json").read_bytes())["version"]


def modules(path):
    return {m["id"]: m for m in json.loads((root / path).read_bytes())["modules"]}


ring = modules("particles/examples/Ringfall.vcv")
red = modules("video/Strange Pact - Red Thread.vcv")
patch = dict(version="2.6.6", zoom=-.55, gridOffset=[-2.0, -.07], modules=[], cables=[])
labels = []
audio, pitch, cv, timing, video = ring[8200]["data"]["cableColors"][:5]
cyan, yellow, peach = "#7afcff", "#ffe593", "#ffae88"


def place(source, mid, x, row, hp, role="", color=peach, params=None):
    m = dict(source, id=mid, pos=[x, row])
    if m["plugin"] == "SignalCult":
        m["version"] = version
    if params is not None:
        m["params"] = [dict(id=k, value=float(v)) for k, v in sorted(params.items())]
    patch["modules"].append(m)
    if role:
        width = 6.5 * len(role) + 7.0
        left = (hp * 15 - width) / 2
        assert left >= (36 if m["plugin"] == "SignalCult" else 14)
        labels.append(dict(moduleId=mid, text=role, x=left, y=1.0, width=width, size=10.0,
                           angle=0.0, skew=0.0, opacity=1.0, font=0, color=color, fontColor="#121216"))
    return m


def wire(src, port, dest, jack, color):
    cables = patch["cables"]
    assert all((c["inputModuleId"], c["inputId"]) != (dest, jack) for c in cables)
    cables.append(dict(id=1000 + len(cables), outputModuleId=src, outputId=port,
                       inputModuleId=dest, inputId=jack, color=color))


place(ring[8200], 8200, 0, 0, 3)
place(ring[620], 620, 4, 0, 3)["data"]["labels"] = labels
goto = place(ring[621], 621, 7, 0, 3)

targets = {1: 8, 2: 5, 3: 16, 4: 14, 5: 4, 6: 3, 7: 17, 8: 18, 9: 6, 0: 7}
goto["data"]["jumpPoints"] = [dict(moduleIds=[targets[key]], zoom=-.22)
                              for key in [*range(1, 10), 0]]

# Two slow gestures share a 16-second cycle. The actual notes are event-driven.
strange_pact = {p["id"]: p["value"] for p in red[3]["params"] if not 21 <= p["id"] <= 41}
strange_pact.update({0: .62, 7: .675, 21: .065, 30: -.19, 38: .26, 55: .26, 48: .19, 49: .46,
             64: 0, 66: 2, 67: 3, 71: 2, 72: 2})
place(red[3], 3, 10, 0, 48, "Crossing paths", peach, strange_pact)
place(ring[4], 4, 58, 0, 18, "Moving score", cyan,
      {0: .5, 1: .38, 2: .29, 3: .57, 4: .85, 5: 0, 6: 1, 7: .25,
       8: .45, 10: 1, 16: 1, 17: 0})
place(ring[10], 10, 76, 0, 9, "Slow sweep", yellow)
place(ring[12], 12, 85, 0, 6, "Cues", yellow)
place(ring[1], 1, 91, 0, 8, "Run gates", yellow)
place(ring[601], 601, 99, 0, 4)
place(ring[8], 8, 103, 0, 24, "Flicker", cyan)

# Each voice feeds a separate stereo pair. Matter is timbre, Scale is decay time.
place(ring[5], 5, 0, 1, 18, "Body", peach,
      {2: .92, 3: .69, 4: 0, 5: 0, 6: .14, 7: .39, 10: -.23, 15: .59, 16: 0})
place(ring[5], 16, 18, 1, 18, "Reply", peach,
      {2: .85, 3: .56, 4: 0, 5: 0, 6: .8, 7: .345, 11: .29, 15: -.48, 16: 0})
place(ring[5], 17, 36, 1, 18, "Traces", peach,
      {2: .8, 3: .77, 4: 0, 5: 0, 6: .62, 7: .95, 10: .32, 16: 0})
place(ring[5], 18, 54, 1, 18, "Atmosphere", peach,
      {0: .14, 1: .08, 2: .81, 3: .34, 4: .38, 5: 0, 6: .95, 7: .31,
       8: .61, 11: -.29, 15: -1, 16: 2})
place(ring[12], 14, 72, 1, 6, "Sum L R")
place(red[4], 19, 78, 1, 8, "Returns", yellow, {0: .2, 1: .32, 2: -.22})
place(ring[6], 6, 86, 1, 18, "Orbit echoes", peach,
      {0: .48, 1: .61, 2: .13, 3: .49, 4: 0, 5: .5, 6: .23, 7: .32,
       10: .85, 16: 1, 17: 1})
place(ring[7], 7, 104, 1, 18, "Memory cuts", peach,
      {0: .16, 1: .23, 4: 0, 7: 1, 16: 0})
place(ring[9], 9, 122, 1, 5, "Mute")
out = place(ring[15], 15, 127, 1, 5, "L + R")

for dest, jack in [(3, 37), (9, 1), (9, 4)]:
    wire(1, 10, dest, jack, timing)
for port in (0, 1):
    wire(1, port, 12, port, timing)
for dest, jack in [(3, 28), (4, 1), (6, 3), (10, 2)]:
    wire(12, 0, dest, jack, timing)
wire(1, 19, 4, 4, timing)
wire(1, 19, 18, 11, timing)
wire(10, 0, 4, 2, cv)
wire(10, 1, 3, 0, cv)
wire(10, 0, 18, 7, cv)
wire(10, 0, 5, 11, cv)
wire(10, 0, 16, 11, cv)
wire(10, 1, 3, 31, cv)
wire(3, 9, 4, 0, video)
wire(3, 9, 7, 2, video)
wire(7, 0, 8, 0, video)

wire(3, 15, 5, 0, timing)
wire(3, 22, 5, 1, pitch)
wire(3, 14, 5, 6, cv)
wire(3, 16, 16, 0, timing)
# Unity bank 2 adds the 8vert normal (+10 V x .2) to PITCH B.
wire(3, 23, 12, 6, pitch)
wire(19, 0, 12, 7, cv)
wire(12, 2, 16, 1, pitch)
wire(3, 13, 16, 7, cv)
for port, color in enumerate([timing, pitch, cv]):
    wire(4, port, 17, port, color)
wire(4, 3, 17, 6, cv)
wire(3, 21, 18, 4, cv)
wire(3, 20, 6, 6, cv)
wire(3, 19, 7, 3, timing)

# Read the clean picture and delayed audio. No same-frame video cycle.
wire(4, 3, 3, 17, cv)
wire(7, 1, 3, 9, timing)
for i, voice in enumerate((5, 16, 17, 18)):
    wire(12, 0, voice, 3, timing)
    for ch in range(2):
        wire(voice, 2 + ch, 14, 6 * ch + i, audio)
for ch in range(2):
    wire(14, 2 * ch, 6, ch, audio)
    wire(6, ch, 19, ch + 1, audio)
    wire(19, ch + 1, 3, 21 + ch, audio)
    wire(6, 2 + ch, 7, ch, audio)
    wire(7, 2 + ch, 9, 2 + 3 * ch, audio)
    wire(9, ch, 15, ch, audio)

for variant in ["portable", "personal"]:
    if variant == "personal":
        out["data"] = dict(dcFilter=True, audio=dict(driver=6, deviceName="Line (Steinberg UR816C)",
                           sampleRate=48000.0, blockSize=256, inputOffset=0, outputOffset=0))
    path = root / "build/residual02" / variant / name
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes((json.dumps(patch, indent=2, ensure_ascii=False) + "\n").encode())
