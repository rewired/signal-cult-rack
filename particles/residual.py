"""Generate Residual Memory 01 with the tested Ringfall transport and Red Thread dynamics."""
import json
from pathlib import Path

root = Path(__file__).resolve().parents[1]
name = "Residual Memory 01.vcv"
version = json.loads((root / "plugin.json").read_bytes())["version"]


def modules(path):
    return {m["id"]: m for m in json.loads((root / path).read_bytes())["modules"]}


ring = modules("particles/examples/Ringfall.vcv")
red = modules("video/Strange Pact - Red Thread.vcv")
patch = dict(version="2.6.6", zoom=-.35, gridOffset=[-2.0, -.07], modules=[], cables=[])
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
targets = {1: 8, 2: 11, 3: 5, 4: 14, 5: 4, 6: 3, 7: 6, 8: 7, 9: 12, 0: 15}
goto["data"]["jumpPoints"] = [dict(moduleIds=[targets[key]], zoom=-.18)
                              for key in [*range(1, 10), 0]]
# Preserve the Red Thread attractors but remove dormant CV influences.
strange_pact = {p["id"]: p["value"] for p in red[3]["params"] if not 21 <= p["id"] <= 41}
strange_pact.update({6: .055, 13: .05, 48: .19, 49: .46, 71: 2, 72: 2})
place(red[3], 3, 10, 0, 48, "Entangled pair", peach, strange_pact)
place(ring[1], 1, 58, 0, 8, "Run gates", yellow)
place(ring[12], 12, 66, 0, 6, "Restart", yellow)
place(ring[601], 601, 72, 0, 4)
place(ring[8], 8, 76, 0, 24, "Broken trails", cyan)

place(ring[4], 4, 0, 1, 18, "Edge position", cyan,
      {0: .49, 1: .32, 2: .09, 3: .65, 4: .5, 5: .1, 6: 1, 7: .25})
place(ring[5], 5, 18, 1, 18, "Contact bells", peach,
      {2: .68, 3: .45, 4: 0, 5: 0, 6: .56, 7: .9, 10: .58, 16: 0})
place(red[11], 11, 36, 1, 9, "Recall hold", yellow, {0: 0, 1: .1, 2: 1, 3: .39})
place(ring[6], 6, 45, 1, 18, "Worn echoes", peach,
      {0: .43, 1: .65, 2: .16, 3: .38, 4: 0, 5: .5, 6: .23, 7: .46, 10: .85, 16: 1, 17: 1})
place(ring[7], 7, 63, 1, 18, "Exit cuts", peach,
      {0: 1, 1: .345, 4: 0, 7: 1, 16: 0})
place(ring[12], 14, 81, 1, 6, "Dry + FX")
place(ring[9], 9, 87, 1, 5, "Mute")
out = place(ring[15], 15, 92, 1, 5, "L + R")

for dest, jack in [(3, 37), (9, 1), (9, 4)]:
    wire(1, 10, dest, jack, timing)
for port in (0, 1):
    wire(1, port, 12, port, timing)
for dest, jack in [(3, 28), (4, 1), (5, 3), (6, 3)]:
    wire(12, 0, dest, jack, timing)
wire(3, 9, 4, 0, video)
wire(3, 9, 7, 2, video)
wire(7, 0, 8, 0, video)
wire(3, 15, 5, 0, timing)
wire(3, 22, 5, 1, pitch)
wire(4, 3, 5, 6, cv)
wire(3, 18, 11, 4, timing)
wire(11, 0, 6, 2, cv)
wire(3, 20, 6, 6, cv)
wire(3, 16, 7, 3, timing)
for ch in range(2):
    wire(5, 2 + ch, 6, ch, audio)
    wire(6, 2 + ch, 7, ch, audio)
    wire(7, 2 + ch, 14, 6 * ch, audio)
    wire(3, 2 + ch, 14, 6 * ch + 1, audio)
    wire(14, 2 * ch, 9, 2 + 3 * ch, audio)
    wire(9, ch, 15, ch, audio)

for variant in ["portable", "personal"]:
    if variant == "personal":
        out["data"] = dict(dcFilter=True, audio=dict(driver=6, deviceName="Line (Steinberg UR816C)",
                           sampleRate=48000.0, blockSize=256, inputOffset=0, outputOffset=0))
    path = root / "build/residual" / variant / name
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes((json.dumps(patch, indent=2, ensure_ascii=False) + "\n").encode())
