"""Build the standalone Tape listening test, with a separate local audio profile."""
import json
from pathlib import Path

root = Path(__file__).resolve().parents[2]
source = json.loads((root / "particles/examples/Residual Memory 02 - Tape.vcv").read_bytes())
parts = {m["id"]: m for m in source["modules"]}
patch = dict(version=source["version"], zoom=-.18, gridOffset=[-2.0, -.07], modules=[], cables=[])
audio, pitch, cv, timing = parts[8200]["data"]["cableColors"][:4]
peach, yellow = "#ffae88", "#ffe593"
labels = []


def place(mid, x, hp, role="", color=peach, model=None, params=None):
    if model:
        m = dict(plugin="Fundamental", model=model, version=parts[1]["version"])
    else:
        m = parts[mid]
    m.update(id=mid, pos=[x, 0])
    if params is not None:
        m["params"] = [dict(id=k, value=float(v)) for k, v in sorted(params.items())]
    patch["modules"].append(m)
    if role:
        width = 6.5 * len(role) + 7.0
        left = (hp * 15 - width) / 2
        assert left >= 14
        labels.append(dict(moduleId=mid, text=role, x=left, y=1.0, width=width, size=10.0,
                           angle=0.0, skew=0.0, opacity=1.0, font=0, color=color, fontColor="#121216"))
    return m


def wire(src, port, dest, jack, color):
    patch["cables"].append(dict(id=1000 + len(patch["cables"]), outputModuleId=src,
        outputId=port, inputModuleId=dest, inputId=jack, color=color))


place(8200, 0, 3)
place(620, 4, 3)["data"]["labels"] = labels
goto = place(621, 7, 3)
targets = {1: 601, 2: 2, 3: 9, 9: 20}
goto["data"]["jumpPoints"] = [dict(moduleIds=[targets[k]] if k in targets else [], zoom=0.0)
                              for k in [*range(1, 10), 0]]
# The sequencer toggles on a rising edge. Start from the button and
# send the inverted gate's rising trigger to stop on release.
controls = place(601, 10, 4)["data"]
controls["maps"][2].update(moduleId=2, paramId=1)
controls["maps"][5].update(moduleId=2, paramId=2)
place(1, 14, 8, "Run gates", yellow)
seq = place(2, 22, 22, "120 BPM", yellow, "SEQ3", {0: 1, 3: 4, 4: 0, 5: 0, 6: 7/12, 7: 7/12})
seq["data"] = dict(running=False, gates=[1, 0, 1, 0, 0, 0, 0, 0], clockPassthrough=False)
place(9, 44, 9, "Saw", peach, "VCO", {2: 0})
place(19, 53, 9, "Short notes", yellow, "ADSR", {0: .05, 1: .35, 2: 0, 3: .39})
place(12, 62, 5, "Level", peach, "VCA", {0: .45, 1: 1})
# One bar, zero wow, no repeat feedback. Separate the dry note from the three taps.
place(20, 67, 36, "Three echoes", params={0: 4/7, 1: .5, 2: .5, 3: 0, 4: .83, 5: .58, 6: .40,
      7: 0, 8: 0, 9: .1, 10: 0, 11: .5, 24: 1, 25: 1, 36: 1, 37: 5, 38: 8, 39: 11, 40: 0, 41: 0, 42: 0})
out = place(15, 103, 5, "L + R")
wire(1, 9, 2, 4, timing)
wire(1, 0, 2, 2, timing)
wire(1, 10, 20, 2, timing)
wire(1, 1, 20, 5, timing)
wire(2, 13, 20, 20, timing)
wire(2, 1, 9, 0, pitch)
wire(2, 0, 19, 4, timing)
wire(19, 0, 12, 1, cv)
wire(9, 2, 12, 2, audio)
# Suppress any reset transient from the sequencer when stopped.
wire(12, 0, 12, 5, audio)
wire(1, 10, 12, 4, timing)
wire(12, 1, 20, 0, audio)
wire(20, 0, 15, 0, audio)
wire(20, 1, 15, 1, audio)

for variant in ["portable", "personal"]:
    if variant == "personal":
        out["data"] = dict(dcFilter=True, audio=dict(driver=6, deviceName="Line (Steinberg UR816C)",
            sampleRate=48000.0, blockSize=256, inputOffset=0, outputOffset=0))
    path = root / "build/saw" / variant / "Tape - Saw Test.vcv"
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes((json.dumps(patch, indent=2, ensure_ascii=False) + chr(10)).encode())
