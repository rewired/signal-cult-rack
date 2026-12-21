"""Build the standalone SVG study from the same data and scripts as the Listening Lab."""
import base64
import json
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
AUDIO = HERE.parents[1]
KIT = AUDIO.parent / "shared/kit"
sys.path.insert(0, str(KIT / "docs"))
from panel_svg import pack, print_rows


def preview():
    def read(path):
        return path.read_text(encoding="utf-8")

    lab = read(HERE / "chapters/lab.html")
    graph = lab[lab.index('<svg id="response"'):lab.index('</svg>') + 6]
    data = json.loads(read(HERE / "panel.json"))
    layout = pack(data, AUDIO / "res/FilterCult.svg", "filter cult", "SIGNAL CULT AUDIO")
    models = sorted((line.split("\t") for line in read(AUDIO / "build/labels.tsv").splitlines()),
                    key=lambda row: int(row[0]))
    values = [list(map(int, line.split())) for line in read(AUDIO / "build/curves.txt").splitlines()]
    labels = print_rows(AUDIO / 'build/panel-print.tsv', len(models))
    panel = read(HERE / "panel.js").replace("@@PANEL_LAYOUT@@", layout).replace("@@PANEL_PRINT@@", json.dumps(labels))
    assets = KIT / "assets/brand"
    font = base64.b64encode((assets / "Oxanium-SemiBold.ttf").read_bytes()).decode()
    notices = "\n".join(read(assets / f) for f in ("Signal-Cult.txt", "Oxanium-OFL.txt"))
    content = read(HERE / "panel-preview.in.html")
    for key, value in {
        "FONT": font, "NOTICES": notices, "RESPONSE": graph,
        "KIT": read(KIT / "docs/panel.js"), "PANEL": panel,
        "NAMES": json.dumps([row[2] for row in models]), "CURVES": json.dumps(values),
        "VERSION": json.loads(read(AUDIO.parent / "plugin.json"))["version"]
    }.items():
        content = content.replace("@@" + key + "@@", value)
    return content


if __name__ == "__main__":
    Path(sys.argv[1]).write_text(preview(), encoding="utf-8")
