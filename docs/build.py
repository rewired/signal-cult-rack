"""Generate the static Pages manual and a self-contained offline copy."""
from pathlib import Path
import base64
import html
import json
import re

docs = Path(__file__).resolve().parent
root = docs.parent
version = json.loads((root / "plugin.json").read_text("utf8"))["version"]
notices = ["NOTICE.md", "licenses/Oxanium-OFL.txt", "licenses/Signal-Cult.txt",
           "LICENSE-vst3-sdk.txt", "LICENSE"]
template = (docs / "guide.in.html").read_text("utf8")


def embed(path, mime):
    return "data:" + mime + ";base64," + base64.b64encode(path.read_bytes()).decode()


for target, offline in [(docs / "index.html", False), (root / "Patchport.html", True)]:
    images = {p.stem: embed(p, "image/png") if offline else "captures/" + p.name
              for p in sorted((docs / "captures").glob("*.png"))}
    assert len(images) == 12
    data = {
        "ASSETS": json.dumps(images),
        "VERSION": version,
        "FONT": embed(root / "res/brand/Oxanium-SemiBold.ttf", "font/ttf"),
        "LOGO": embed(root / "res/brand/signal-cult-dark.svg", "image/svg+xml"),
        "NOTICES": html.escape("\n\n".join((root / f).read_text("utf8") for f in notices)),
    }
    page = re.sub(r"@@([A-Z]+)@@", lambda m: data[m[1]], template)
    target.write_bytes(page.encode())
    print(target.name, target.stat().st_size)
