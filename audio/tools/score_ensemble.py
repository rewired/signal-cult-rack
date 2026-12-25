"""Generate the P6 audiovisual ensemble in a fresh file."""
import argparse
import json
from score_drift import ROOT, VERSION, build as crossing

# Semitones above middle C. The first lane doubles as the Drift bass.
CHORDS = [(-10, -7, -3), (-3,), (-5, -2, 2), (-10,),
          (-14, -10, -7), (-7,), (-12, -5, 4), (-8, -5, -1)]
NAMES = "c cs d ds e f fs g gs a as b".split()


def programs():
    def note(n):
        return NAMES[n % 12] + str(4 + n // 12)

    line = " stacc ".join("".join(map(note, chord)) for chord in CHORDS)
    return [
        f"""(score "Director"
  (tempo 120)
  (section Dawn 2)
  (section Tide 2)
  (section Dusk 2)
  (let keys (omn "e {line} stacc"))
  (let swell (curve (0 0.32) (2 0.85) (3 1) (4 0.85) (6 0.32)))
  (let Energy (macro 1))
  (let strength (multiply swell Energy))
  (out poly A keys)
  (out cv 1 strength))""",
        """(score "Music"
  (tempo 120)
  (let voice (transpose 12 in))
  (let Volume (macro 1))
  (let gain (multiply bus Volume))
  (out poly A voice)
  (out cv 1 gain))""",
        """(score "Image"
  (tempo 120)
  (let attack (divide (count in) 10))
  (let wash (divide bus 2))
  (let Light (macro 1))
  (let opacity (multiply (add attack wash) Light))
  (out poly A in)
  (out cv 1 opacity))"""]


def build(personal=False):
    patch = crossing(personal)
    modules = {m["id"]: m for m in patch["modules"]}
    labels = modules[620]["data"]["labels"]
    palette = modules[8200]["data"]["cableColors"]
    cables = patch["cables"]
    cyan, peach, yellow = "#88eaff", "#ffae88", "#ffd788"

    def add(i, model, x, y, hp, text, params=None, color=cyan, plugin="SignalCult"):
        m = modules[i] = dict(id=i, plugin=plugin, model=model, pos=[x, y],
                              version=VERSION if plugin == "SignalCult" else "2.6.4",
                              params=[dict(id=k, value=v) for k, v in (params or {}).items()])
        width = float(len(text)*6+10)
        assert width <= hp*15
        labels.append(dict(moduleId=i, x=(hp*15-width)/2, y=346.0 if hp == 40 else 1.0, width=width, size=11.0,
                           text=text, color=color, fontColor="#121216", angle=0.0, skew=0.0,
                           opacity=1.0, font=0))
        return m

    def wire(src, out, dst, port, color):
        cables.append(dict(id=len(cables)+1, outputModuleId=src, outputId=out,
                           inputModuleId=dst, inputId=port, color=palette[color-1]))

    modules[601]["data"]["tileNames"][8] = "PLAY"
    labels[:] = [label for label in labels if label["moduleId"] != 101]
    for i, program in enumerate(programs()):
        name = ["Director / Energy", "Music / Chords", "Image / Light"][i]
        m = add(101+i, "Score", 32+40*i, 0, 40, f"{i+1}   {name}   M1",
                {0: 0, 1: 0, 2: 1.0}, [yellow, peach, cyan][i])
        m["data"] = dict(schema=4, program=program, settings=[0, -1, 1984, 3 if i else 0,
                         101 if i else -1], take=[0, 48000, []])
    # Mirror strict Send for the starter. Later transfers are explicit.
    def track(lane):
        def cell(chord):
            pitch = 128 + chord[lane] if lane < len(chord) else 1
            return pitch | 1 << 8 | 65 << 12 | 15 << 19 | 9 << 23
        return [cell(chord) for chord in CHORDS] + [0]*120 + [-1]*8

    drift = modules[1]
    drift["data"]["steps"] = [track(i) for i in range(3)]
    for i in (1, 2):
        drift["params"].extend([dict(id=25+28*i, value=8), dict(id=26+28*i, value=17)])
    for label in labels:
        if label["moduleId"] == 1:
            label["text"] = "Bass sequence"
            label["width"] = 88.0
            label["x"] = 331.0

    for i, x, y in [(1, 0, 1), (10, 50, 1), (11, 59, 1), (12, 68, 1),
                    (14, 88, 1), (15, 97, 1), (16, 106, 1), (8, 77, 1),
                    (621, 82, 1), (620, 85, 1)]:
        modules[i]["pos"] = [x, y]
    # Put the two synth voices next to one another above the video graph.
    add(90, "Sum", 71, 1, 3, "Mix", color=peach, plugin="Fundamental")
    add(91, "VCA-1", 74, 1, 3, "Level", {0: 1.0, 1: 1}, peach, "Fundamental")
    for c in cables:
        if c["outputModuleId"] == 101:
            c["outputModuleId"] = 102
        if c["outputModuleId"] == 12:
            c["inputModuleId"] = 90
    wire(90, 0, 91, 1, 1)
    wire(102, 3, 91, 0, 3)
    wire(91, 0, 8, 0, 1)
    add(200, "Monitor", 8, 0, 24, "Picture")
    add(201, "Recorder", 152, 0, 12, "AV take")
    add(202, "FormatMaster", 164, 0, 18, "Project", {3: 3, 6: 3})
    add(203, "Pattern", 0, 2, 10, "Blue rings", {0: 0, 1: 4, 2: 0, 3: 0.055})
    add(204, "Pattern", 10, 2, 10, "Gold stripes", {0: 1, 1: 3, 2: 0, 3: 0.58})
    modules[204]["data"] = dict(cvDepth=[1.0, 0.26, 1.0, 1.0], cvAdditive=[False, True, False, False])
    add(205, "BlendPlus", 20, 2, 72, "Rings + stripes / opacity", {1: 0.0})
    wire(103, 3, 205, 18, 3)
    wire(101, 3, 204, 0, 3)
    wire(203, 0, 205, 0, 5)
    wire(204, 0, 205, 2, 5)
    wire(205, 0, 200, 0, 5)
    wire(205, 0, 201, 0, 5)
    wire(91, 0, 201, 2, 1)
    wire(16, 0, 201, 3, 1)
    for i, point in enumerate(modules[621]["data"]["jumpPoints"]):
        point.update(moduleId={0: 200, 4: 205, 5: 101, 6: 102, 7: 103, 8: 1, 9: 201}.get(i, -1),
                     zoom=-0.65)
    patch.update(modules=list(modules.values()), zoom=0.32)
    return patch


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=argparse.FileType("x", encoding="utf-8"))
    parser.add_argument("--personal", action="store_true")
    args = parser.parse_args()
    with args.output as output:
        json.dump(build(args.personal), output, indent=2)
