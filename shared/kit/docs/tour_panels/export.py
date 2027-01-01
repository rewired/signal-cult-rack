"""Build local manual tour assets from Rack widget trees and NanoVG command logs."""

import json
import re
import subprocess
import sys
from pathlib import Path
from xml.etree import ElementTree as ET

from drawing import drawing, n
from fonts import Fonts, PanelText

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
sys.path.insert(0, str(HERE.parent))
from panel_svg import vector, rack_layout, BRAND  # noqa: E402

CUSTOM = dict(BrokenFM="broken-fm", CrtSim="crt-sim", RasterRupture="raster-rupture")
DRIFT = "all edit play bank key form".split()
RATIOS = dict(wide=9 / 16, classic=3 / 4, square=1, tall=4 / 3, portrait=16 / 9, label=0)


def plate(lines, mode, text, dark):
    h = 104 * RATIOS[mode]
    top = 56 + h if h else 46
    for i, line in enumerate(lines):
        if line.startswith("RoundedRect 1 0 0 1 0 0 6 46 "):
            lines[i] = f"RoundedRect 1 0 0 1 0 0 6 {top} 108 {301 - top} 5"
        if line.startswith("RoundedRect 1 0 0 1 0 0 48 54.5 "):
            lines[i] = f"RoundedRect 1 0 0 1 0 0 48 {top + 8.5} 24 3 0"
    rotation = "" if 301 - top < 120 else " rotate(-90)"
    family, size, offset = text.metrics("Oxanium-SemiBold", "RINGS", 14 if not rotation else 21, 16)
    ink = "#252525" if dark else "#efefed"
    return (
        f'<text transform="translate(60 {n((top + 301) / 2)}){rotation}" text-anchor="middle" '
        f'y="{n(offset)}" fill="{ink}" font-size="{n(size)}" font-family="{family}" letter-spacing="1">RINGS</text>'
    )


def link_labels(offline):
    sources = iter(["Filter envelope", "Arpeggio", "Velocity"])
    types = ["CV", "TRIG", "CV ×16"]
    channels = [
        "Phase",
        "Kick accent",
        "Fill gate",
        "Bass pitch",
        "Long modulation",
        "Snare",
        "Open hi-hat",
        "Lead pitch",
    ]
    levels = iter(["+8.71 V", "READY", "--", "--", "POLY 16"])

    def label(s):
        if s.startswith("Artist "):
            return "Drum Artist"
        if s.startswith("Send "):
            return "Rhythm"
        if s.startswith("Channel "):
            return channels[int(s[-1]) - 1]
        if s == "--":
            return next(levels, s)
        if s == "Select source":
            return next(sources, s)
        if s in ("OUT 1", "OUT 2", "OUT 3"):
            return ("OFFLINE" if offline else types[int(s[-1]) - 1]) + " Keys/Chords"
        return {
            "LOC OFF": "LOC ON",
            "STOP": "PLAY",
            "LINK OFF RX 0": "LINK OFF RX " + str(int(not offline)),
        }.get(s, s)

    return label


# Scenes draws its pads through Rack's SVG renderer, outside NanoVG. Show a playable example.
SCENES = {
    0: ("INTRO", None),
    1: ("VERSE", 0xFF8126),
    2: ("DROP", 0xE548D0),
    3: ("BREAK", 0x3695EF),
    8: ("INTRO 2", None),
    9: ("VERSE 2", 0xFF8126),
    11: ("RISER", 0xFFB437),
    14: ("FINALE", 0xF3374B),
}


def mix(a, b, amount):
    return sum(
        round((a >> k & 255) + ((b >> k & 255) - (a >> k & 255)) * amount) << k for k in (16, 8, 0)
    )


def docked_expander(content):
    """The recorder loads the expander alone, but the tour shows it next to Scenes."""
    # Remove the display glass (fill and outline) together with both lines.
    content, count = re.subn(
        r'(?:<rect\b[^>]*?/\s*>\s*){2}'
        r'<text\b[^>]*>PLACE ME RIGHT</text>\s*<text\b[^>]*>OF SCENES</text>',
        "", content,
    )
    if count != 1:
        raise ValueError("Unexpected Scenes expander docking display. Check the Rack trace.")
    return content


def scene_pads(export, dark, text):
    """Match PadArt in scenes_panel.hpp."""
    first = 0 if export["model"] == "Scenes" else 8
    pads = [c for c in export["widgetTree"]["children"] if c["class"] == "video::ScenePad"]
    gray = 0xC4C6C8
    tones = (0x5C5C5E, 0x434345, 0x707072) if dark else (0xA9A9A8, 0x8E8E8D, 0xBCBCBB)
    out = []
    for pad in pads:
        scene = first + pad["paramId"]
        name, tint = SCENES.get(scene, ("", None))
        lit = scene == 2
        tint = tint or gray
        if lit:
            swaps = {
                0xFFC21A: tint,
                0xFFD35C: mix(tint, 0xFFFFFF, 0.45),
                0xFFF2C6: mix(tint, 0xFFFFFF, 0.85),
                0xA87B05: mix(tint, 0, 0.5),
            }
        elif name:
            swaps = {tone: mix(tone, tint, 0.3) for tone in tones}
        else:
            swaps = {tone: mix(tone, 0x1C1C1D if dark else 0xC4C4C3, 0.55) for tone in tones}
        file = "PadLit" if lit else "Pad-dark" if dark else "Pad"
        art = vector(ROOT / f"video/res/scenes/{file}.svg")
        art = re.sub(r"<!--.*?-->", "", art, flags=re.S)
        for old, new in swaps.items():
            art = art.replace(f"#{old:06x}", f"#@{new:06x}")
        art = art.replace("#@", "#")
        for name_id in re.findall(r'id="([^"]+)"', art):
            art = art.replace(f'"{name_id}"', f'"s{scene}{name_id}"')
            art = art.replace(f"#{name_id})", f"#s{scene}{name_id})")
        x, y = pad["left"], pad["top"]
        if lit:
            for reach, alpha in ((13, 0.1), (9, 0.14), (5, 0.2), (2, 0.3)):
                out.append(
                    f'<rect x="{n(x - reach)}" y="{n(y - reach)}" width="{63 + 2 * reach}" '
                    f'height="{56 + 2 * reach}" rx="{5 + reach}" fill="#{tint:06x}" fill-opacity="{alpha}"/>'
                )
        out.append(art.replace("<svg ", f'<svg x="{n(x)}" y="{n(y)}" ', 1))
        if lit:
            ink = "#000000"
        elif dark:
            ink = "#ffffff" if name else "#aaaaac"
        else:
            ink = "#19191b" if name else "#505052"
        family, size, offset = text.metrics("Nunito-Bold", str(scene + 1), 12.5, 16)
        out.append(
            f'<text x="{n(x + 6)}" y="{n(y + 11 + offset)}" font-size="{n(size)}" '
            f'font-family="{family}" fill="{ink}">{scene + 1}</text>'
        )
        if name:
            family, size, offset = text.metrics("Nunito-Bold", name, 8.8, 16)
            out.append(
                f'<text x="{n(x + 31.5)}" y="{n(y + 63 + offset)}" font-size="{n(size)}" text-anchor="middle" '
                f'font-family="{family}" fill="{"#eeeeec" if dark else "#2b2b2d"}">{name}</text>'
            )
    return "".join(out)


def svg_preview(widget):
    # The OpenGL texture is absent from NanoVG logs. Reuse the actual first
    # preset and the captured canvas bounds for the default manual view.
    source = (ROOT / "video/src/svg_document.hpp").read_text("utf8")
    preset = source.split("presets{", 1)[1].split("</svg>", 1)[0]
    if '"Signal Emblem"' not in preset:
        raise ValueError("Check the default VectorSvg preset before exporting")
    svg = "".join(re.findall(r'"(<[^"]+>)"', preset)) + "</svg>"
    ET.fromstring(svg)
    x, y, w, h = [widget[k] for k in ("left", "top", "width", "height")]
    size = min(w, h) * .86
    return (
        f'<rect x="{n(x)}" y="{n(y)}" width="{n(w)}" height="{n(h)}" fill="#000"/>'
        + svg.replace("<svg ", f'<svg x="{n(x + (w-size)/2)}" y="{n(y + (h-size)/2)}" '
                      f'width="{n(size)}" height="{n(size)}" ', 1)
    )


def extras(model, offline, dark, text):
    if model == "VectorText":
        # Rack draws ui::TextField outside the recorded panel commands.
        family, size, _ = text.metrics("DejaVuSans", "SIGNAL CULT", 13, 16)
        return (
            '<rect x="12" y="46" width="258" height="49" rx="3" fill="#10100e" stroke="#525254"/>'
            f'<text x="19" y="62" font-family="{family}" font-size="{n(size)}" fill="#efefed">SIGNAL CULT</text>'
        )
    if model == "Receive":
        family, size, offset = text.metrics("Nunito-Bold", "MUTE", 7.5, 16)
        ink = "#151515" if dark else "#eee"
        return (
            '<rect x="106" y="104" width="24" height="14" rx="3" fill="#20e6c1"/>'
            f'<text x="118" y="{n(111 + offset)}" font-size="{n(size)}" font-family="{family}" text-anchor="middle" fill="#151515">MUTE</text>'
            + "".join(
                f'<circle cx="118" cy="{y}" r="2.6" fill="{ink if offline else "#20e6c1"}"/>'
                for y in (59, 135)
            )
        )
    if model == "Session":
        return '<circle cx="102" cy="142" r="2.6" fill="#20e6c1"/>'
    if model == "Send":
        return '<circle cx="164" cy="59" r="2.6" fill="#20e6c1"/><circle cx="164" cy="211" r="2.6" fill="#20e6c1"/>'
    return ""


def job(folder, file, theme, mode, fonts):
    export = json.loads(file.read_text("utf8"))
    model = export["model"]
    layout = rack_layout(export)
    layout.update(screws=[], title="Pitch Halo" if model == "Ascend" else model)
    name = model
    if model == "Drift":
        name = DRIFT[int(file.stem[5])]
        dest = "audio/docs/drift"
    elif model in ("DriftInPoly", "DriftOutPoly"):
        dest = "audio/docs/drift"
    elif model in ("FilterRite", "FilterRiteCV"):
        dest = "audio/docs/filtercult"
        name = "control" if model == "FilterRiteCV" else "filter"
    elif model in ("PoleMix15", "HPLPMatrix", "SlewClip", "OptoDyn", "TieglideBass", "TieglideCV", "PitchTrace"):
        dest = "audio/docs/analog"
    elif model in ("DVKick", "DVSnare", "DVHats"):
        dest = "audio/docs/drums"
    elif model in ("Plate4P", "Score"):
        dest = "audio/docs"
    elif model in ("Session", "Send", "Receive", "Plate2P"):
        name = ("plate" if model == "Plate2P" else model.lower()) + mode
        dest = "link/docs"
    else:
        dest = "video/docs"
        if model == "Plate8P":
            name = "Plate" + ("" if mode == "wide" else "-" + mode)
    component = dest.split("/")[0]
    face = (
        "Plate"
        if model.startswith("Plate")
        else "Panel" + str(int(layout["width"]))
        if component == "video"
        else model
    )
    if dest == "audio/docs/analog":
        face = "AmpCone"
    elif dest == "audio/docs/drums":
        face = "Drums"
    dark = theme == "dark"
    path = ROOT / component / "res" / (face + ("-dark" if dark else "") + ".svg")
    base = vector(path)
    assert list(map(float, ET.fromstring(base).get("viewBox").split())) == [
        0,
        0,
        layout["width"],
        380,
    ], path

    def artwork(key, x, y, a):
        if key == "custom":
            source = ROOT / "video/res/brand" / f"{CUSTOM[model]}-{theme}.svg"
        else:
            if model == "Plate8P" and key != "mark":
                y = 6  # Centre the full signet on the 42-unit header.
            source = BRAND / (
                "signal-cult-" + ("favicon-" if key == "mark" else "") + theme + ".svg"
            )
        svg = vector(source)
        node = ET.fromstring(svg)
        w, h = [float(node.get(k)) * a for k in ("width", "height")]
        return re.sub(
            r"<svg[^>]*>",
            f'<svg x="{n(x)}" y="{n(y)}" width="{n(w)}" height="{n(h)}" viewBox="{node.get("viewBox")}">',
            svg,
            1,
        )

    lines = (folder / (file.stem[:-4] + theme + ".draw")).read_text().splitlines()
    text = PanelText(fonts, model)
    extra = (
        plate(lines, mode, text, dark)
        if model == "Plate8P"
        else scene_pads(export, dark, text)
        if model in ("Scenes", "ScenesPlus", "ScenesPlus16")
        else extras(model, bool(mode), dark, text)
    )
    label = link_labels(bool(mode)) if component == "link" else lambda s: s
    if model == "VectorSvg":
        # The first capture can precede completion of the Signal Emblem import.
        label = lambda s: "5 shapes" if s == "0 shapes" else s
    elif model in ("Scenes", "ScenesPlus", "ScenesPlus16"):
        # scene_pads supplies the numbers for the illustrated state.
        label = lambda s: "" if s.isdecimal() else s
    content = drawing(lines, model, artwork, text, label)
    if model in ("ScenesPlus", "ScenesPlus16"):
        content = docked_expander(content)
    for child in export["widgetTree"]["children"]:
        if model == "VectorSvg" and child["shown"] and child["class"] == "video::Preview":
            extra += svg_preview(child)
        if child["shown"] and "rack::componentlibrary::" in child["class"] and "paramId" in child:
            x, y = [
                round(child[k] + child[s] / 2) for k, s in [("left", "width"), ("top", "height")]
            ]
            if child["class"].endswith("CKSSThree"):
                extra += f'<rect x="{x - 6}" y="{y - 14}" width="12" height="28" fill="#111" stroke="#000"/><rect x="{x - 5}" y="{y - 4}" width="10" height="8" fill="#555"/>'
            else:
                extra += f'<circle cx="{x}" cy="{y}" r="8.5" fill="#333" stroke="#090909"/>'
    layout[theme] = dict(face=base, drawing=content + extra, fontFace=text.style())
    return dict(layout=layout, theme=theme, path=f"{dest}/panels/{name}-{theme}.svg")


def main(folder, rack):
    fonts = Fonts(folder, rack)
    files = sorted(folder.glob("*-dark.json"))
    models = {json.loads(f.read_text("utf8"))["model"] for f in files}
    assert models == {
        m["slug"] for m in json.loads((ROOT / "plugin.json").read_text("utf8"))["modules"]
    }
    jobs = []
    for f in files:
        slug = f.stem[:-5]
        modes = (
            RATIOS
            if slug == "Plate8P"
            else ("", "-offline")
            if slug in ("Receive", "Send", "Session")
            else ("",)
        )
        for theme in ("light", "dark"):
            for mode in modes:
                jobs.append(job(folder, f, theme, mode, fonts))
    subprocess.run(
        ["node", HERE / "render.cjs"], cwd=ROOT, input=json.dumps(jobs).encode(), check=True
    )
    expected = {j["path"] for j in jobs}
    if len(jobs) != len(expected):
        raise ValueError("Duplicate output filename")
    for theme in ("light", "dark"):
        for state in ("", "-offline"):
            expected.add(f"link/docs/panels/overview{state}-{theme}.svg")
    for path in sorted(expected):
        svg = vector(ROOT / path)
        root = ET.fromstring(svg)
        ids = [e.get("id") for e in root.iter() if e.get("id")]
        # Failing to wrap Rack SVG draws would silently substitute brand marks.
        if Path(path).name in ("VectorSvg-dark.svg", "VectorSvg-light.svg"):
            if not any(node.get("class") == "panel-icon" for node in root.iter()):
                raise ValueError(f"Missing Shared Kit panel icons in {path}")
        targets = set(re.findall(r'(?:url\(#|href="#)([^")]+)', svg))
        for label in root.iter("{http://www.w3.org/2000/svg}text"):
            for face in label.attrib["font-family"].split(","):
                if not face or f"@font-face{{font-family:{face};" not in svg:
                    raise ValueError(f"Missing embedded font {face} in {path}")
        if (
            len(set(ids)) != len(ids)
            or targets - set(ids)
            or "data:image" in svg
            or "NaN" in re.sub(r"data:font/woff;base64,[A-Za-z0-9+/=]+", "", svg)
        ):
            raise ValueError(f"Invalid SVG references in {path}")
    print(f"{len(models)} modules, {len(expected)} SVG files")


if __name__ == "__main__":
    main(Path(sys.argv[1]), Path(sys.argv[2]))
