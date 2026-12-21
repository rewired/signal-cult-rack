"""Pack trusted in-tree vector assets and Rack2Mesh widget geometry for panel.js."""
import json
from pathlib import Path
from xml.etree import ElementTree

BRAND = Path(__file__).resolve().parents[1] / "assets/brand"


def vector(path):
    source = path.read_text(encoding="utf-8")
    root = ElementTree.fromstring(source)
    if not root.get("viewBox"):
        raise ValueError(f"{path} requires a viewBox")
    for item in root.iter():
        if item.tag.split("}")[-1] in {"image", "script", "foreignObject"}:
            raise ValueError(f"Expected vector paths in {path}")
        for key, value in item.attrib.items():
            if key.endswith("href") and not value.startswith("#"):
                raise ValueError(f"External reference in {path}")
    return source


def rack_layout(export):
    """Retain native control IDs and dimensions. Skip hidden widgets and non-knob parameters."""
    result = {key: export[key] for key in ("plugin", "model", "width", "height")}
    result["ports"] = []
    result["knobs"] = []
    for item in export["components"]:
        if not item["visible"]:
            continue
        if item["type"] in ("input", "output"):
            result["ports"].append({k: item[k] for k in ("type", "id", "name", "x", "y", "width")})
        elif item["kind"] == "knob":
            result["knobs"].append({k: item[k] for k in ("id", "name", "x", "y", "min", "max", "default")})
    result["screws"] = [
        [node["left"] + node["width"] / 2, node["top"] + node["height"] / 2]
        for node in export["widgetTree"]["children"]
        if node["shown"] and node["class"] == "sc::ui::PanelScrew"
    ]
    return result


def pack(layout, face, title, footer):
    data = dict(layout, title=title, footer=footer)
    for theme in ("light", "dark"):
        path = face if theme == "light" else face.with_name(face.stem + "-dark.svg")
        data[theme] = dict(face=vector(path), logo=vector(BRAND / f"signal-cult-{theme}.svg"),
                           mark=vector(BRAND / f"signal-cult-favicon-{theme}.svg"))
        bounds = list(map(float, ElementTree.fromstring(data[theme]["face"]).get("viewBox").split()))
        if bounds != [0, 0, layout["width"], layout["height"]]:
            raise ValueError(f"Panel geometry mismatch in {path}")
    return json.dumps(data, separators=(",", ":")).replace("</", "<\\/")


def print_rows(path, count):
    labels = [[] for _ in range(count)]
    for line in path.read_text(encoding='utf8').splitlines():
        mode, x, y, size, ink, alpha, text = line.split('\t')
        labels[int(mode)].append([float(x), float(y), float(size), ink, float(alpha), text])
    if not all(labels):
        raise ValueError(f"Missing panel labels in {path}")
    return labels
