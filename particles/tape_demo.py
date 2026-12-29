"""Build the Tape variation without modifying the two source studies."""
import json
from pathlib import Path

root = Path(__file__).resolve().parents[1]
patch = json.loads((root / "particles/examples/Residual Memory 02.vcv").read_bytes())
modules = {m["id"]: m for m in patch["modules"]}
patch["zoom"] = -.66
for m in modules.values():
    x, row = m["pos"]
    m["pos"][0] += 15 if row else 45 if x >= 91 else 0
# A separate 2 Hz square clock leaves the slow modulation untouched.
patch["modules"].append(dict(id=21, plugin="Fundamental", model="LFO", pos=[91, 0],
    version=modules[10]["version"], params=[dict(id=0, value=0.0), dict(id=2, value=1.0)]))
modules[620]["data"]["labels"].append(dict(moduleId=21, text="120 BPM", x=38.5,
    y=1.0, width=58.0, size=10.0, angle=0.0, skew=0.0, opacity=1.0,
    font=0, color="#ffe593", fontColor="#121216"))
# Two 4/4 bars at one pulse per quarter. REC is armed for a single pass.
settings = {0: 5/7, 1: .5, 2: .275, 3: .11, 4: .77, 5: .36, 6: .5, 7: .23,
            8: .05, 9: .28, 10: .58, 11: .44, 15: .16, 24: 1.0, 25: 1.0, 36: 1.0}
patch["modules"].append(dict(id=20, plugin="SignalCult", model="Tape", pos=[100, 0],
                             version=modules[3]["version"],
                             params=[dict(id=k, value=float(v)) for k, v in settings.items()]))
modules[620]["data"]["labels"].append(dict(moduleId=20, text="Four-second memory", x=208.0,
    y=1.0, width=124.0, size=10.0, angle=0.0, skew=0.0, opacity=1.0,
    font=0, color="#ffae88", fontColor="#121216"))
modules[621]["data"]["jumpPoints"][8] = dict(moduleIds=[20], zoom=0.0)
cables = patch["cables"]
for c in cables:
    if c["outputModuleId"] == 6:
        if c["inputModuleId"] == 7:
            c["inputModuleId"] = 20
        elif c["inputModuleId"] == 19:
            c["outputModuleId"] = 20
            c["outputId"] += 4
audio, _, cv, timing = modules[8200]["data"]["cableColors"][:4]
for src, jack, dst, port, color in [(20, 0, 7, 0, audio), (20, 1, 7, 1, audio),
        (1, 10, 20, 2, timing), (12, 0, 20, 5, timing), (10, 0, 20, 9, cv),
        (12, 0, 21, 2, timing), (21, 3, 20, 20, timing)]:
    assert not any(c["inputModuleId"] == dst and c["inputId"] == port for c in cables)
    cables.append(dict(id=1000+len(cables), outputModuleId=src, outputId=jack,
                       inputModuleId=dst, inputId=port, color=color))

for variant in ["portable", "personal"]:
    if variant == "personal":
        modules[15]["data"] = dict(dcFilter=True, audio=dict(driver=6, deviceName="Line (Steinberg UR816C)",
            sampleRate=48000.0, blockSize=256, inputOffset=0, outputOffset=0))
    path = root / "build/tape-demo" / variant / "Residual Memory 02 - Tape.vcv"
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes((json.dumps(patch, indent=2, ensure_ascii=False) + chr(10)).encode())
