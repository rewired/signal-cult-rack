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


# Each pattern uses one bit pair per cell, least significant pair first.
def rhythm(base, form, pattern):
    cells = sum("xXo-".index(c) << (2*i) for i,c in enumerate(pattern))
    return (cells << 16) | (len(pattern) << 8) | (base << 4) | form


LESSONS = {
    "Five - Moving Weight": [2,3],
    "Seven - Long Ending": [2,2,3],
    "Nine - Three Pulses": [3,3,3],
    "Eleven - Short Ending": [3,3,3,2],
    "Thirteen - Mirror": [3,2,3,2,3],
    "Three over Five in Seven": [2,2,3],
    "Dotted and Triplet": [3,3],
}


def workshop(name, personal=False):
    p = build(False,personal)
    modules = {m["id"]:m for m in p["modules"]}
    groups = LESSONS[name]
    n = sum(groups)
    starts = [sum(groups[:i]) for i in range(len(groups))]
    mask = "".join("X" if i in starts else "x" for i in range(n))
    seq = ["c4","d4","g4","a4","e4","b3","d4","e4","g4","e4","a3","e4","d4"]
    notes = ["c4" if i in starts else seq[i] for i in range(n)]
    left = "@e:"+mask+" e "+" ".join(notes)
    right = rhythm(3,1,mask)
    count = n
    if name=="Three over Five in Seven":
        left = "(tuplet 3 7 e c4 g4 d4)"
        right = rhythm(6,1,"Xxxxx")
        count = 5
    elif name=="Dotted and Triplet":
        left = "q. c4 g4"
        right = rhythm(3,4,"XxxXxxXxx")
        count = 9
    grouping = " ".join(map(str,groups))
    program_text = (f'(score "{name}"\n  (tempo 120)\n  (meter {n} 8 (group {grouping}))\n'
                    f'  (let line (omn "{left}"))\n  (out poly A line))')
    modules[101]["data"]["program"] = program_text
    d = modules[1]
    for param in d["params"]:
        if param["id"]==25:
            param["value"]=count
    pitches = [116 if i==0 or (count==n and i in starts) else [119,123,128,123][i%4] for i in range(count)]
    d["data"].update(meters=[meter(n,starts)]+[0]*16, rhythms=[right]+[0]*7,
                     steps=[pitches+[0]*(128-count)+[-1]*8])
    for label in modules[620]["data"]["labels"]:
        if label["moduleId"] not in (1,101):
            continue
        is_left=label["moduleId"]==101
        role = grouping.replace(" ","+")
        if count!=n:
            role = ("3 in 7" if is_left else "5 in 7") if count==5 else ("Dotted q" if is_left else "Triplet e")
        text=role+("  /  LEFT" if is_left else "  /  RIGHT")
        width=float(len(text)*6+12)
        label.update(text=text,width=width,x=((600 if is_left else 750)-width)/2)
    return p


LONG_GRIDS = ("Sixty Four - Last Light", "Thirteen - Twenty Six")


def long_grid(name, personal=False):
    """Two playback lengths beyond the compact editor. The first uses all four rows."""
    patch = build(False, personal)
    modules = {m["id"]: m for m in patch["modules"]}
    full = name == LONG_GRIDS[0]
    n = 64 if full else 26
    signature = "(meter 4 4)" if full else "(meter 13 8 (group 3 2 3 2 3))"
    code = (15 << 10) | (4 << 5) | 4 if full else meter(13, [0, 3, 5, 8, 10])
    starts = [0, 16, 32, 48, 63] if full else [0, 6, 10, 16, 20]
    notes = ["c4", "e4", "g4", "d4", "a3", "d4", "g4", "e4"]
    seq = [notes[(i + 2*(i//16)) % 8] for i in range(n)]
    seq[-1] = "c5"
    left = "".join("X" if i in starts else "-" if i%4==3 else "o" if i%2 else "x" for i in range(n))
    if full:
        right = ("X--x--x---x-x---"*3) + "X--x--x---x-x--X"
    else:
        right = "".join("x" if i*7 % n < 7 else "-" for i in range(n))
    assert len(right) == n
    modules[101]["data"]["program"] = (
        f'(score "{name}"\n  (tempo 120)\n  {signature}\n'
        f'  (let line (omn "@s+:{left} s {" ".join(seq)}"))\n  (out poly A line))')
    d = modules[1]
    for param in d["params"]:
        if param["id"] in (25, 26):
            param["value"] = n if param["id"]==25 else 20
    pitches = [[116,119,123,128][(i//2+i//16)%4] for i in range(n)]
    pitches[-1] = 135
    d["data"].update(meters=[code]+[0]*16, rhythms=["@s+:"+right]+[""]*7,
                     steps=[pitches+[0]*(128-n)+[-1]*8])
    for label in modules[620]["data"]["labels"]:
        if label["moduleId"] not in (101,1):
            continue
        left_side = label["moduleId"]==101
        text = (("64th accent" if full else "3+2+3+2+3") + " / LEFT" if left_side
                else ("Four bars" if full else "7 in 26") + " / RIGHT")
        width = float(len(text)*6+12)
        label.update(text=text,width=width,x=((600 if left_side else 750)-width)/2)
    return patch


if __name__ == "__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output",type=Path)
    parser.add_argument("--personal",action="store_true")
    args=parser.parse_args()
    args.output.mkdir(exist_ok=True,parents=True)
    for mixed,name in [(True,"Five and Seven"),(False,"Three against Five")]:
        (args.output/(name+".vcv")).write_bytes(json.dumps(build(mixed,args.personal),indent=2).encode("utf8"))
        (args.output/(name+".score")).write_bytes((program(mixed)+"\n").encode("utf8"))

    for name in [*LESSONS, *LONG_GRIDS]:
        patch = (long_grid if name in LONG_GRIDS else workshop)(name,args.personal)
        code = next(m for m in patch["modules"] if m["id"]==101)["data"]["program"]
        (args.output/(name+".vcv")).write_bytes(json.dumps(patch,indent=2).encode("utf8"))
        (args.output/(name+".score")).write_bytes((code+"\n").encode("utf8"))
