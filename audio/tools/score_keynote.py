"""Generate the Keynote rigs. One Score reads a keyboard, three others play in its harmony."""
import argparse
import json
import re
from score_drift import ROOT, VERSION, build as crossing

HEADER = (ROOT / "audio/src/score/examples.hpp").read_text(encoding="utf-8")
EXAMPLES = {name: code.replace("\r\n", "\n") for name, code in
            re.findall(r'\{"([^"]+)", "[^"]+", \{[^}]*\}, R"\((.*?)\n?\)"\}', HEADER, re.S)}
OUTPUTS = re.compile(r"\n  \(out (?:poly A|cv 1) .*")


def part(name, tail, sections=""):
    """Reuse a Studio example as a follower. Its harmony arrives as `in`."""
    code = re.sub(r'\(latch in \(omn "[^"]*"\)\)', "(held in)", EXAMPLES[name])
    code = re.sub(r"\n  //.*", "", OUTPUTS.split(code)[0])
    return re.sub(r"(\n  \(tempo \d+\))", lambda m: m[1] + sections, code) + "\n" + tail


def score(title, tempo, body, sections="", swing=50):
    swing = f"\n  (swing {swing})" if swing != 50 else ""
    return f'(score "{title}"\n  (tempo {tempo}){swing}{sections}\n{body}'


def form(**bars):
    return "".join(f"\n  (section {name} {length})" for name, length in bars.items())


def arranged(line, quiet, tail=""):
    return f"  (let rest (omn \"-w\"))\n  (out poly A (during {quiet} rest {line}))\n{tail})"


DARK = form(Dark=8, Drop=16, Air=8)
SCENES = form(Distance=8, Closer=8, Flood=8)
STYLES = {
    # Tempo, harmony, drums, bass, lead. Then tone settings and starting knob positions.
    "Voltage": dict(
        hint="172 BPM / neurofunk", tempo=172, cutoff=(0.5, 0.6), knobs=[1, 0.18, 0.15, 0.2],
        harmony="w f4gs4c5 f4gs4c5 f4gs4c5 gs4c5ds5 ds4g4as4 cs4f4gs4 f4gs4c5 c4ds4g4",
        drums=part("Night Break", """  (let low (during Air (omn "-w") kick))
  (let top (during Dark (omn "-w") cut))
  (out poly A (mix (mix low top) (chance hat 90)))
  (out cv 1 (invert (flash low 6))))""", DARK),
        bass=part("Voltage Bass", """  (out poly A (during Air (omn "-w") line))
  (out cv 1 (level (omn "e c4 ff c4 p s c4 f c4 mp e c4 ff c4 mp s c4 f c4 ff e c4 p c4 ff"))))""", DARK),
        lead=score("Signals", 172, """  (let hand (omn "q. c4d4e4 mp stacc e c5 p stacc -h -q s e4 p stacc f4 stacc g4 mp stacc -s h c4d4e4 pp trem"))
  (let Loose (macro 1))
  (out poly A (arp (mutate hand Loose 4) in))
  (out cv 1 (curve (0 0.2) (8 0.5) (24 0.35) (31 0.9) (32 0.2))))""", DARK)),
    "Body": dict(
        hint="126 BPM / EBM", tempo=126, cutoff=(0.52, 0.58), knobs=[1, 0.1, 0.15, 0.1],
        harmony="w d4f4a4 d4f4a4 f4a4c5 c4e4g4",
        drums=score("Iron Floor", 126, """  (let kick (during Air (omn "-w") (omn "q c2 ff stacc")))
  (let snare (during Dark (omn "-w") (omn "-q e c3 ff stacc marc -e -q e c3 ff stacc marc -s s c3 p stacc")))
  (let hat (omn "s c5 p stacc c5 pp stacc c5 f stacc c5 p stacc"))
  (let Break (macro 1))
  (out poly A (mix (mix kick (stutter snare Break)) hat))
  (out cv 1 (invert (flash kick 5))))""", DARK),
        bass=part("Body Machine", "  (out poly A line)\n  (out cv 1 (accents line)))", DARK),
        lead=part("Black Chords", """  (out poly A (during Dark (omn "-w") (mix line pad)))
  (out cv 1 (curve (0 0.2) (8 0.35) (24 0.75) (32 0.3))))""", DARK).replace("(tempo 108)", "(tempo 126)")
            .replace("\n  (section Question 4)\n  (section Answer 4)", "").replace("during Question", "during Drop")),
    "Horizon": dict(
        hint="96 BPM / film score", tempo=96, cutoff=(0.42, 0.6), knobs=[1, 0.1, 1, 1],
        harmony="w d4f4a4 mp d4f4a4 as3d4f4 as3d4f4 f3a3c4 f3a3c4 c4e4g4 c4e4g4",
        drums=score("Distant Drums", 96, """  (let kick (during Distance (omn "-w") (omn "q. c2 ff stacc marc q. c2 mf stacc q c2 f stacc")))
  (let snare (during Flood (omn "-h -q e c3 f stacc s c3 mp stacc c3 mf stacc") (omn "-w")))
  (let hat (omn "e c5 pp stacc"))
  (out poly A (mix (mix kick snare) hat))
  (out cv 1 (invert (flash kick 6))))""", SCENES),
        bass=score("Ground", 96, """  (let ground (arp (omn "w c2 f leg c2 leg") in))
  (out poly A (during Distance (omn "-w") ground))
  (out cv 1 (curve (0 0) (8 0.1) (16 0.4) (23 0.8) (24 0))))""", SCENES),
        lead=part("Long Horizon", """  (out poly A (during Flood (mix clock choir) clock))
  (out cv 1 (curve (0 0.1) (8 0.35) (16 0.6) (23 1) (24 0.1))))""")),
    "Smoke": dict(
        hint="82 BPM / trip-hop", tempo=82, cutoff=(0.4, 0.52), knobs=[1, 0.12, 1, 0.15],
        harmony="w d4f4a4c5 d4f4a4c5 as3d4f4a4 a3c4e4g4",
        drums=part("Broken Toy", """  (out poly A drums)
  (out cv 1 (invert (flash kick 5))))""").replace("(tempo 94)", "(tempo 82)").replace("(swing 64)", "(swing 60)"),
        bass=score("Low Lamp", 82, """  (let walk (omn "q. c2 f e c2 p stacc -q e ds2 mf leg f2 mf q. c2 f s g2 p stacc as1 mp stacc q c2 mf -q"))
  (let line (key walk in))
  (out poly A line)
  (out cv 1 (flash line 12)))""", swing=60),
        lead=part("Smoke Room", "  (out poly A keys)\n  (out cv 1 (level keys)))")),
}


def build(style, personal=False):
    tune = STYLES[style]
    patch = crossing(personal)
    base = {m["id"]: m for m in patch["modules"]}
    palette = base[8200]["data"]["cableColors"]
    modules, cables, labels = {}, [], base[620]["data"]["labels"]
    labels.clear()
    peach, yellow = "#ffae88", "#ffd788"

    def label(i, hp, text, color):
        width = float(len(text)*6+10)
        assert width <= hp*15, text
        labels.append(dict(moduleId=i, x=(hp*15-width)/2, y=346.0 if hp == 40 else 1.0, width=width, size=11.0, text=text, color=color,
                           fontColor="#121216", angle=0.0, skew=0.0, opacity=1.0, font=0))

    def keep(i, x, y):
        modules[i] = base[i]
        modules[i]["pos"] = [x, y]
        return modules[i]

    def add(i, model, x, y, hp, text="", params=(), color=peach, plugin="Fundamental"):
        modules[i] = dict(id=i, plugin=plugin, model=model, pos=[x, y],
                          version={"SignalCult": VERSION, "Core": "2.6.6"}.get(plugin, "2.6.4"),
                          params=[dict(id=k, value=v) for k, v in dict(params).items()])
        if text:
            label(i, hp, text, color)
        return modules[i]

    def wire(src, out, dst, port, color):
        cables.append(dict(id=len(cables)+1, outputModuleId=src, outputId=out, inputModuleId=dst, inputId=port,
                           color=palette[color-1]))

    keep(8200, 0, 0)
    controls = keep(601, 4, 0)["data"]
    controls["tileNames"][8] = "PLAY"
    label(601, 4, "RUN/RST", yellow)
    keys = add(600, "MIDIToCVInterface", 14, 0, 8, "YOUR KEYBOARD", color=yellow, plugin="Core")
    keys["data"] = dict(channels=8, polyMode=0)
    programs = [f"""(score "Keynote"
  (tempo {tune['tempo']})
  (let harmony (latch in (omn "{tune['harmony']}")))
  (out poly A harmony)
  (out cv 1 none))""", tune["drums"], tune["bass"], tune["lead"]]
    for i, (program, knob) in enumerate(zip(programs, tune["knobs"])):
        name = ["1   KEYNOTE / HARMONY", "2   DRUMS", "3   BASS", "4   LEAD"][i]
        if "(macro 1)" in program:
            name += "   M1"
        m = add(101+i, "Score", 24+40*i, 0, 40, name, {0: 0, 1: 0, 2: knob, 3: 0.12}, yellow, "SignalCult")
        m["data"] = dict(schema=4, program=program, settings=[-1, -1, 1984+i, 3 if i else 0, 101 if i else -1],
                         take=[0, 48000, []])
    for port in range(3):
        wire(600, port, 101, port, [2, 4, 3][port])

    # Drums. Three trigger lanes with velocity from one Score.
    add(20, "Split", 0, 1, 5, "", plugin="Fundamental")
    add(21, "Split", 5, 1, 5, "", plugin="Fundamental")
    wire(102, 1, 20, 0, 4)
    wire(102, 2, 21, 0, 3)
    add(22, "ADSR", 10, 1, 9, "Kick bend", {0: 0, 1: 0.38, 2: 0, 3: 0.38})
    add(23, "VCO", 19, 1, 9, "Kick tone", {2: -27, 4: 0.3, 5: 0.5})
    add(24, "ADSR", 28, 1, 9, "Kick length", {0: 0, 1: 0.62, 2: 0, 3: 0.62})
    add(25, "VCA-1", 37, 1, 3, "", {0: 1, 1: 1})
    add(26, "Noise", 40, 1, 3)
    add(27, "VCF", 43, 1, 7, "Snare colour", {0: 0.62, 2: 0.2, 3: 0, 4: 0.1})
    add(28, "ADSR", 50, 1, 9, "Snare length", {0: 0, 1: 0.56, 2: 0, 3: 0.56})
    add(29, "VCA-1", 59, 1, 3, "", {0: 1, 1: 1})
    add(30, "VCO", 62, 1, 9, "Snare body", {2: -5, 4: 0.12, 5: 0.5})
    add(31, "VCA-1", 71, 1, 3, "", {0: 0.8, 1: 1})
    add(32, "VCF", 74, 1, 7, "Hat colour", {0: 0.9, 2: 0.1, 3: 0, 4: 0})
    add(33, "ADSR", 81, 1, 9, "Hat length", {0: 0, 1: 0.42, 2: 0, 3: 0.42})
    add(34, "VCA-1", 90, 1, 3, "", {0: 1, 1: 1})
    add(35, "VCMixer", 93, 1, 9, "DRUM BUS", {0: 0.8, 1: 0.9, 2: 0.9, 3: 0.55, 4: 0.7})
    for lane, targets in enumerate([(22, 24), (28,), (33,)]):
        for target in targets:
            wire(20, lane, target, 4, 4)
    wire(22, 0, 23, 1, 3)
    wire(23, 0, 25, 1, 1)
    wire(24, 0, 25, 0, 3)
    wire(26, 0, 27, 3, 1)
    wire(27, 1, 29, 1, 1)
    wire(28, 0, 29, 0, 3)
    wire(28, 0, 30, 1, 3)
    wire(30, 1, 31, 1, 1)
    wire(28, 0, 31, 0, 3)
    wire(26, 0, 32, 3, 1)
    wire(32, 1, 34, 1, 1)
    wire(33, 0, 34, 0, 3)
    for channel, (source, lane) in enumerate([(25, 0), (29, 1), (34, 2), (31, 1)]):
        wire(source, 0, 35, 1+channel, 1)
        wire(21, lane, 35, 5+channel, 3)

    # Bass. leg in the score keeps the envelope open while the pitch moves.
    low, high = tune["cutoff"]
    add(40, "VCO", 0, 2, 9, "Bass saw", {2: 0, 5: 0.5})
    add(41, "VCO", 9, 2, 9, "Bass detune", {2: 0.14, 5: 0.5})
    add(42, "Mixer", 18, 2, 3, "", {0: 0.6})
    add(46, "VCF", 21, 2, 7, "Low cut", {0: 0, 2: 0, 3: 0, 4: 0})
    add(43, "VCF", 28, 2, 7, "Bass filter", {0: low, 2: 0.4, 3: 0.28, 4: 0.6})
    add(44, "ADSR", 35, 2, 9, "Bass shape", {0: 0.05, 1: 0.6, 2: 0.7, 3: 0.32})
    add(45, "VCA-1", 44, 2, 3, "", {0: 1, 1: 1})
    wire(103, 0, 40, 0, 2)
    wire(103, 0, 41, 0, 2)
    wire(40, 2, 42, 0, 1)
    wire(41, 3, 42, 1, 1)
    # The saw carries an offset. Remove it before anything can gate it.
    wire(42, 0, 46, 3, 1)
    wire(46, 1, 43, 3, 1)
    wire(103, 3, 43, 0, 3)
    wire(43, 0, 45, 1, 1)
    wire(103, 1, 44, 4, 4)
    wire(44, 0, 45, 0, 3)

    # Lead. Every cable up to Sum is polyphonic.
    add(50, "VCO", 47, 2, 9, "Lead voices", {2: 0.05, 5: 0.35})
    add(56, "VCF", 56, 2, 7, "Low cut", {0: 0, 2: 0, 3: 0, 4: 0})
    add(51, "VCF", 63, 2, 7, "Lead filter", {0: high, 2: 0.18, 3: 0.3, 4: 0.1})
    slow = style in ("Horizon", "Smoke")
    add(52, "ADSR", 70, 2, 9, "Lead shape", {0: 0.12 if slow else 0.05, 1: 0.6, 2: 0.45, 3: 0.6 if slow else 0.45})
    add(53, "VCA-1", 79, 2, 3, "", {0: 0.5, 1: 1})
    add(54, "Sum", 82, 2, 3, "", {0: 1})
    add(55, "Delay", 85, 2, 9, "Echo right", {0: 0.62, 1: 0.45, 2: 0.45, 3: 0.55})
    wire(104, 0, 50, 0, 2)
    wire(50, 2 if style != "Smoke" else 1, 56, 3, 1)
    wire(56, 1, 51, 3, 1)
    wire(104, 3, 51, 0, 3)
    wire(51, 0, 53, 1, 1)
    wire(104, 1, 52, 4, 4)
    wire(52, 0, 53, 0, 3)
    wire(53, 0, 54, 0, 1)
    wire(54, 0, 55, 4, 1)
    for side, (i, lead) in enumerate([(60, 54), (61, 55)]):
        add(i, "VCMixer", 94+9*side, 2, 9, ["MIX LEFT", "MIX RIGHT"][side], {0: 0.7, 1: 1, 2: 0.42, 3: 1, 4: 0})
        wire(35, 0, i, 1, 1)
        wire(45, 0, i, 2, 1)
        wire(lead, 0, i, 3, 1)
        # The kick ducks bass and lead.
        wire(102, 3, i, 6, 3)
        wire(102, 3, i, 7, 3)
        wire(i, 0, 8, side, 1)
    keep(8, 112, 2)
    label(8, 5, "Stereo", peach)
    goto = keep(621, 102, 1)["data"]
    keep(620, 105, 1)
    goto["centerModule"] = 1
    for i, point in enumerate(goto["jumpPoints"]):
        point.clear()
        point.update(moduleId={0: 601, 2: 23, 3: 35, 5: 101, 6: 102, 7: 103, 8: 104, 9: 60}.get(i, -1), zoom=-0.65)
    patch.update(modules=list(modules.values()), cables=cables, zoom=-0.6)
    return patch


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("style", choices=STYLES)
    parser.add_argument("output", type=argparse.FileType("x", encoding="utf-8"))
    parser.add_argument("--personal", action="store_true")
    args = parser.parse_args()
    with args.output as output:
        json.dump(build(args.style, args.personal), output, indent=2)
