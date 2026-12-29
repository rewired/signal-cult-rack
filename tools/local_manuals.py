"""Build and check manuals locally from the monorepo. Never deploy."""
import argparse
import os
from pathlib import Path
import subprocess
import sys
from xml.etree import ElementTree

ROOT = Path(__file__).resolve().parents[1]
KIT = ROOT / "shared/kit/docs"


def check_video_panel(path, panel, labels, name, theme):
    """Verify illustrated states that differ from the standalone Rack capture."""
    texts = [label.text for label in labels if label.text]
    output_ink = "#252525" if theme == "dark" else "#efefed"
    if name.startswith("Plate"):
        logos = [svg for svg in panel.iter("{http://www.w3.org/2000/svg}svg")
                 if svg.get("viewBox") == "0 0 70 108"]
        if len(logos) != 1 or not 0 <= float(logos[0].get("y")) <= 12:
            raise ValueError(f"Clipped or missing Plate signet in {path}")
        expected = ["RINGS"]
    elif name == "TextCue":
        expected = ["TRIG", "PROG", "ACTV"]
    else:
        expected = []
    for text in expected:
        if [label.get("fill") for label in labels if label.text == text] != [output_ink]:
            raise ValueError(f"Missing or low-contrast {text} in {path}")
    if name in ("Scenes", "ScenesPlus", "ScenesPlus16"):
        first = 1 if name == "Scenes" else 9
        count = 16 if name == "ScenesPlus16" else 8
        if ({"PLACE ME RIGHT", "OF SCENES"}.intersection(texts)
                or sorted(int(t) for t in texts if t.isdecimal()) != list(range(first, first + count))):
            raise ValueError(f"Conflicting Scenes pad layers in {path}")
    for model, required in (("VectorText", "SIGNAL CULT"), ("VectorSvg", "5 shapes")):
        if name == model and required not in texts:
            raise ValueError(f"Missing default {model} content in {path}")


def check_panel_titles(product):
    """Catch stale panel exports before embedding them in either manual."""
    if product not in ("audio", "video"):
        return
    folder = ROOT / product / ("docs/drift/panels" if product == "audio" else "docs/panels")
    # Plates have no horizontal title. These three effects use dedicated wordmarks.
    exceptions = {"BrokenFM", "CrtSim", "RasterRupture", "Plate"}
    names = {path.stem.rsplit("-", 1)[0] for path in folder.glob("*.svg")}
    for name in sorted(names):
        for theme, ink in (("light", "#141414"), ("dark", "#f4f4f4")):
            path = folder / f"{name}-{theme}.svg"
            panel = ElementTree.parse(path)
            labels = list(panel.iter("{http://www.w3.org/2000/svg}text"))
            if product == "video":
                check_video_panel(path, panel, labels, name, theme)
            if name.split("-")[0] in exceptions:
                continue
            titles = [label for label in labels if label.get("y") == "25.3"
                      and label.get("font-size") == "12.2" and label.text]
            if len(titles) != 1 or titles[0].get("fill") != ink:
                raise ValueError(f"Expected a PanelBrand title in {ink} in {path}. Refresh the Rack tour panels.")


def run(cwd, *args):
    print(cwd.name, *args, flush=True)
    subprocess.run(args, cwd=cwd, check=True)


def build(name, check, web=True, offline=True, combined=False, full_check=False):
    if check:
        check_panel_titles(name)
    path = ROOT / name
    python = [sys.executable, "-X", "utf8"]
    full = ["--full"] if full_check else []
    if name == "shared":
        if web:
            run(path, *python, "build_site.py", "--site", "_site", "--sync-root",
                *(["--combined"] if combined else []))
        return
    if name == "particles":
        site = ROOT / "build/particles-site"
        guide = ROOT / "build/Particles.html"
        run(path, *python, KIT / "build_manual.py", "--config", "docs/manual.json",
            *(["--site", site] if web else []), *(["--offline", guide] if offline else []))
        if check:
            run(ROOT, "node", KIT / "check_manual.cjs", "--site", site, "--offline", guide, *full)
        return
    if name == "audio":
        if web:
            run(path, *python, "docs/build.py", "--site", "_site")
        if offline:
            run(path, *python, "docs/build.py", "--manuals-only")
        if check:
            run(path, "node", "docs/check-site.cjs")
            for chapter, file in [("drift", "Drift.html"), ("score", "Score.html"), ("rift", "Strange Pact.html"), ("tape", "Tape.html"), ("filtercult", "FilterRite.html"), ("overchoir", "Overchoir.html"), ("ampcone", "AmpCone.html")]:
                extra = ["--extra", "docs/score/check-extra.cjs"] if chapter == "score" else []
                run(path, "node", KIT / "check_manual.cjs", "--site", "_site/" + chapter, "--offline", file, *extra, *full)
        return
    file = {"link": "Signal Cult Link.html", "video": "Signal Cult - Visual Manual.html",
            "patchport": "Patchport.html"}[name]
    if name == "video":
        if web:
            run(path, *python, "docs/build.py", "--site", "_site")
        if offline:
            run(path, *python, "docs/build.py", "--preview", file)
    else:
        run(path, *python, KIT / "build_manual.py", "--config", "docs/manual.json",
            *(["--site", "_site"] if web else []), *(["--offline", file] if offline else []))
    if check:
        extra = ["--min-img-height", "760"] if name == "patchport" else []
        run(path, "node", KIT / "check_manual.cjs", "--site", "_site", "--offline", file,
            "--extra", "docs/check-extra.cjs", *extra, *full)


if __name__ == "__main__":
    if os.environ.get("GITHUB_ACTIONS"):
        sys.exit("Manuals are local-only.")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="Run local Playwright QA after building")
    parser.add_argument("--full", action="store_true", help="Click every marker in all viewports/targets (pass --full to check_manual.cjs)")
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument("--web-only", action="store_true")
    modes.add_argument("--offline-only", action="store_true")
    parser.add_argument("--combined", action="store_true", help="Omit the separate Link redirect")
    parser.add_argument("products", nargs="*", default=["shared", "audio", "video", "link", "patchport", "particles"])
    args = parser.parse_args()
    if args.check and (args.web_only or args.offline_only):
        parser.error("--check requires both formats")
    for product in args.products:
        if product not in ("shared", "audio", "video", "link", "patchport", "particles"):
            parser.error("Unknown product " + product)
        build(product, args.check, not args.offline_only, not args.web_only, args.combined, args.full)
