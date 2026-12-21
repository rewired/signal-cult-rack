"""Assemble a local source snapshot. No Git operations or network access."""
from pathlib import Path
import argparse
import hashlib
import json
import re
import shutil

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser()
parser.add_argument("destination", type=Path, help="New directory outside the project")
dest = parser.parse_args().destination.resolve()
if dest.exists() or dest == root or root in dest.parents:
    parser.error("Choose a new directory outside the project")

patterns = [
    ".gitignore", ".gitattributes", "Makefile", "plugin.json", "README.md", "README.de.md", "HANDBUCH.de.md", "CHANGELOG.md", "LICENSE",
    "NOTICES.md", "licenses/*.txt", "vendor/spout/*.h", "vendor/spout/gl/*", "res/SC-Live.png", "docs/Tape Loop.vcv", "docs/live/*.png", "docs/live/Plate-*.webm", "docs/live/*.txt", "docs/media/*.txt", "docs/media/*.png", "tests/media*.inc", "tests/media_reverse.cpp", "tests/run_spout.ps1", "tests/spout_host.cpp", "src/*.hpp", "src/*.cpp", "src/*.mm", "tools/build_syphon.sh", "tools/pipewire_headers.sh", "tests/pipewire_smoke.cpp", "tests/run_pipewire.sh", "tests/syphon_smoke.mm", "tests/VideoSharing.md", "res/**/*.svg",
    "shared/kit/LICENSE", "shared/kit/mk/*.mk", "shared/kit/cpp/include/**/*.hpp", "shared/kit/assets/brand/*", "shared/kit/assets/manual-icons/*",
    "shared/kit/docs/*.css", "shared/kit/docs/*.js", "shared/kit/docs/*.py", "shared/kit/docs/products.json", "shared/kit/docs/shell.in.html", "shared/kit/docs/check_manual.cjs", "shared/kit/docs/check_content.cjs", "shared/kit/docs/migration.html", "shared/kit/docs/signal cult.vcvm",
    "tests/relief.inc", "tests/islands.inc", "tests/island_labels.cpp", "res/**/*.json", "res/**/*.frag", "*.vcv",
    "docs/build.py", "docs/navigation.py", "docs/video_compact.py", "docs/START HERE.txt", "docs/check-extra.cjs", "docs/Molten Tide.md", "docs/Cellular Current.md",
    "docs/labyrinth/*.vcv", "docs/labyrinth/*.jpg", "docs/labyrinth/score.webm",
    "docs/labyrinth/tutorial.js", "docs/labyrinth/trace.json", "docs/chapters.txt", "docs/manual.json", "docs/guides/*.html", "docs/prepare.py", "docs/hooks.js", "docs/hooks.css", "docs/captures/*",
    "docs/tutorials/guides.json", "docs/tutorials/*.png", "docs/cables/*.png", "docs/Drum Visuals-Audio.vcv",
    "docs/volume/*.vcv", "docs/volume/*.png", "docs/volume/*.jpg", "docs/volume/*.txt", "docs/volume/*.webm",
    "docs/sdf/*", "docs/scope/*", "docs/druckkammer/*", "docs/vespers/*",
    "tools/stage.py", "tools/Renderers.md", "tools/Graph-Renderer.md", "tools/*.cpp", "tools/*.ps1", "tests/Performance.md", "tests/performance.cpp", "tests/run_performance.ps1", "tests/build_take.ps1", "tests/run_take.ps1", "tests/take_host.cpp", "tests/run_tiles.ps1", "tests/tile_sampler.cpp", "tests/fields.inc", "docs/Quarter Turn.md", "docs/Tidal Memory.md", "tests/take_patch.py", "tests/check_take.py", "tests/Take Lab.*", "tests/check_export.py", "tests/check_graph.py", "tests/resolution.cpp", "tests/recorder.cpp", "tests/check_audio.py",
]
patterns.extend(["vendor/libtess2/**/*.*", "vendor/SheenBidi/**/*.*", "vendor/harfbuzz/**/*.*", "res/fonts/*.ttf"] if (root / "src/typography.cpp").exists() else [])
if (root / "vector").is_dir():
    patterns.extend(["vector/include/scv/*.hpp", "vector/Makefile", "vector/tests/*.cpp"])
files = {root.parent / "plugin.json"}
for pattern in patterns:
    base = root.parent if pattern.startswith("shared/") else root
    matches = list(base.glob(pattern))
    if not matches:
        raise ValueError(f"Missing input: {pattern}")
    for path in matches:
        if path.parent.name in {"sdf","scope","druckkammer","vespers"} and path.suffix not in {
                ".jpg", ".svg", ".webm", ".png", ".vcv"}:
            continue
        if not path.is_file() or path.resolve() != path or path.stat().st_size >= 100 * 1024**2:
            raise ValueError(f"Check file: {path.name}")
        files.add(path)

def check_patch(patch):
    for m in patch["modules"]:
        data = m.get("data") or {}
        if m["plugin"] == "Core" and "audio" in data:
            raise ValueError("Remove local audio settings from " + m["model"])
        if m["model"] == "Media" and data.get("path"):
            raise ValueError("Media file path in patch")

for file in files:
    if file.suffix == ".vcv":
        check_patch(json.loads(file.read_text(encoding="utf-8")))
    if file.suffix in {".vcv", ".vcvm", ".js", ".hpp", ".cpp", ".mm", ".sh", ".py", ".md", ".txt", ".json", ".html", ".svg"}:
        text = file.read_bytes().decode('utf-8', errors='surrogateescape')
        if re.search(r'(?i)(?:[A-Z]:[\\/](?:Users|WorkData|__DEV|msys64)[\\/]|file:/{3}|/(?:home|Users)/|-----BEGIN [A-Z ]*PRIVATE KEY-----|github_pat_\w{36,}|gh[pousr]_\w{32,})',text):
            raise ValueError("Review local path or credential in " + str(file.relative_to(root.parent)))
captures = root / "docs/captures"
for path in captures.iterdir():
    if path.suffix not in {".txt", ".png", ".webm", ".webp", ".tsv", ".json"}:
        raise ValueError("Review capture: " + path.name)
    with path.open("rb") as stream:
        if stream.read(80).startswith(b"version https://git-lfs.github.com/spec/"):
            raise ValueError(f"Run git lfs pull before staging {path.name}")
for patch in json.loads((captures / "examples.json").read_bytes()).values():
    check_patch(patch)

dest.mkdir(parents=True)
for path in sorted(files):
    out = dest / path.relative_to(root.parent)
    out.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(path, out)
    if hashlib.sha256(path.read_bytes()).digest() != hashlib.sha256(out.read_bytes()).digest():
        raise OSError("Copy failed for " + str(path))
print(f"Verified {len(files)} source files in {dest}")
