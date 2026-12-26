"""Build the stopped stereo comparison lab. Never replace a personal patch."""
import argparse
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
VERSION = json.loads((ROOT / "plugin.json").read_bytes())["version"]
def meter(n,groups):
    return (sum(1<<g for g in groups)<<10) | (8<<5) | n


def program(mixed):
    name = "Five and Seven" if mixed else "Three against Five"
    form = "(section five 1) (section seven 1 (meter 7 8 (group 2 2 3)))" if mixed else "(section pulse 3)"
    keys = "c4 e4 g4 d4 e4 c4 e4 g4 d4 e4 g4 b4" if mixed else "c4 e4 g4"
    local = "" if mixed else " (meter 3 8 (group 3))"
    return f'''(score "{name}"
  (tempo 120)
  (meter 5 8 (group 2 3))
  {form}
  (let line (omn "e {keys}"{local}))
  (out poly A line))'''


def build(mixed, personal=False):
    base = json.loads((ROOT / "audio/examples/Drift - Stereo Canon.vcv").read_bytes())
    source = {m["id"]: m for m in base["modules"]}
    modules, cables, labels = [], [], []

    def add(i, x, y, hp=0, title="", timing=False):
        m = source[i]
        m["pos"] = [x, y]
        modules.append(m)
        if title:
            width = float(len(title)*6+12)
            assert width <= hp*15
            labels.append(dict(moduleId=i, x=(hp*15-width)/2, y=346.0 if hp == 40 else 1.0, width=width, size=11.0,
                               text=title, color="#ffd788" if timing else "#ffae88",
                               fontColor="#121216", angle=0.0, skew=0.0, opacity=1.0, font=0))
        return m

    colors = add(8200, 0, 0)["data"]["cableColors"]
    controls = add(601, 4, 0, 4, "RUN/RST", True)["data"]
    controls["tileNames"][8] = "BOTH"
    for index, param in [(1, 0), (5, 1)]:
        controls["maps"][index].update(moduleId=101, paramId=param)
    source[101] = dict(id=101, plugin="SignalCult", model="Score", version=VERSION,
                       params=[dict(id=i, value=0) for i in [0, 1]],
                       data=dict(schema=4, program=program(mixed), settings=[0, -1, 1984, 0, -1], take=[0, 48000, []]))
    add(101, 14, 0, 40, "5 + 7   /   LEFT" if mixed else "3 EIGHTHS   /   LEFT", True)
    pitches = [116,123,128,119,123,116,123,119,123,116,123,128] if mixed else [116,123,128,123,119]
    data = [meter(5,[0,2])] + [0]*16
    if mixed:
        data[2]=meter(7,[0,2,4])
    else:
        data[9]=meter(5,[0,2])
    params = {0:0,2:0,5:120,7:12,12:0,16:100,25:len(pitches),26:17,247:68,248:0}
    if mixed:
        params.update({308:1,309:1,326:1,327:5})
    source[1] = dict(id=1, plugin="SignalCult", model="Drift", version=VERSION,
                     params=[dict(id=i,value=v) for i,v in params.items()],
                     data=dict(meters=data,steps=[pitches+[0]*(128-len(pitches))+[-1]*8]))
    add(1,54,0,50,"FORM   /   5 + 7" if mixed else "5 EIGHTHS   /   RIGHT",True)
    # Keep the Drift label in the strip below its header buttons.
    labels[-1].update(y=36.0, size=10.0)

    def wire(src, out, dst, port, color):
        cables.append(dict(id=len(cables)+1, outputModuleId=src, outputId=out,
                           inputModuleId=dst, inputId=port, color=colors[color-1]))

    wire(101,4,1,0,4)
    for side, (src, start, x, tag) in enumerate([(101, 10, 14, "L"), (1, 14, 46, "R")]):
        add(start, x, 1, 9, tag+" tone")["params"][0]["value"] = 0.0
        env = add(start+1, x+9, 1, 9, tag+" shape")
        for p, v in zip(env["params"], [0.12, 0.23, 0.6, 0.23]):
            p["value"] = v
        add(start+2, x+18, 1, 3, tag+" amp")["params"][0]["value"] = 0.2
        wire(src, 0, start, 0, 2)
        wire(src, 1, start+1, 4, 4)
        wire(start+1, 0, start+2, 0, 3)
        wire(start, 0, start+2, 1, 1)
        vel = 70+side
        source[vel] = dict(id=vel,plugin="Fundamental",model="VCA-1",version="2.6.4",
                           params=[dict(id=0,value=1),dict(id=1,value=1)])
        add(vel,x+21,1,3,tag+" vel")
        wire(src,33 if side else 2,vel,0,3)
        wire(start+2,0,vel,1,1)
        wire(vel,0,8,side,1)
    audio = add(8, 39, 1, 5, "Stereo")
    if personal:
        audio["data"] = dict(audio=dict(driver=6, deviceName="Line (Steinberg UR816C)",
                                         sampleRate=48000.0, blockSize=256, inputOffset=0, outputOffset=0))
    else:
        audio.pop("data", None)
    goto = add(621, 70, 1)["data"]
    goto["centerModule"] = 1
    for i, point in enumerate(goto["jumpPoints"]):
        point.clear()
        point.update(moduleId={0: 601, 5: 101, 6: 1}.get(i, -1), zoom=-0.65)
    add(620, 73, 1)["data"]["labels"] = labels
    return dict(version="2.6.6", zoom=0.4, gridOffset=[-2.0, -0.08], modules=modules, cables=cables)


if __name__ == "__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output",type=Path)
    parser.add_argument("--personal",action="store_true")
    args=parser.parse_args()
    args.output.mkdir(exist_ok=True,parents=True)
    for mixed,name in [(True,"Five and Seven"),(False,"Three against Five")]:
        (args.output/(name+".vcv")).write_bytes(json.dumps(build(mixed,args.personal),indent=2).encode("utf8"))
        (args.output/(name+".score")).write_bytes((program(mixed)+"\n").encode("utf8"))
