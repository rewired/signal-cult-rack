"""Inline the same local font and Material Symbols in manuals and overview pages."""
from __future__ import annotations

import base64
import html
import json
import re
from pathlib import Path

KIT_ROOT = Path(__file__).resolve().parents[1]
ICON_DIR = KIT_ROOT / "assets" / "manual-icons"


def icon_sprite(names):
    symbols = []
    for name in sorted(names):
        if not re.fullmatch(r"[a-z0-9_]+", name):
            raise ValueError(f"Invalid manual icon: {name}")
        svg = (ICON_DIR / f"{name}.svg").read_text("utf-8")
        path = svg.split(">", 1)[1].split("</svg>")[0]
        symbols.append(f'<symbol id="sc-{name}" viewBox="0 0 960 960">{path}</symbol>')
    return '<svg aria-hidden="true" width="0" height="0" style="position:absolute">' + "".join(symbols) + "</svg>"


def icon_expander():
    """Collect referenced icons across all fragments of one document."""
    names: set[str] = set()

    def icon(match):
        name = match.group(1)
        names.add(name)
        return (f'<svg class="sc-icon" aria-hidden="true" focusable="false">'
                f'<use href="#sc-{name}"></use></svg>')

    def expand_icons(source: str) -> str:
        return re.sub(r"@@ICON:([a-z0-9_]+)@@", icon, source)

    return names, expand_icons


def web_styles() -> str:
    font = (KIT_ROOT / "assets/brand/Oxanium-SemiBold.ttf").read_bytes()
    encoded = base64.b64encode(font).decode("ascii")
    icons = (KIT_ROOT / "docs/icons.css").read_text("utf-8")
    return ('@font-face{font-family:Ox;src:url("data:font/ttf;base64,' + encoded
            + '");font-display:block}\n' + icons)


def write_icon_license(assets: Path) -> None:
    license_text = (ICON_DIR / "LICENSE").read_text("utf-8")
    (assets / "Material-Symbols.txt").write_text(
        "Google Material Symbols Sharp · Google LLC\n"
        "Converted to static SVG outlines (FILL 0, wght 400, GRAD 0, opsz 40).\n\n"
        + license_text, encoding="utf-8")


def legal_links(base, *, local=False):
    links = []
    for path, label in (("imprint", "Legal Notice / Impressum"), ("privacy", "Privacy / Datenschutz")):
        if local:
            links.append(f'<a href="{path}/index.html" class="legal-link">{label}</a>')
        else:
            links.append(f'<a data-legal aria-haspopup="dialog" href="{html.escape(base)}{path}/">{label}</a>')
    return "".join(links)


def youtube_script():
    notice = (KIT_ROOT / "docs/youtube-notice.txt").read_text("utf-8").strip()
    return (KIT_ROOT / "website/youtube.js").read_text("utf-8").replace(
        "@@YOUTUBE_NOTICE@@", json.dumps(notice, ensure_ascii=False))


def website_links() -> str:
    products = json.loads((KIT_ROOT / "docs/products.json").read_text("utf-8"))
    base = products["brandUrl"]
    return ('<div class="sc-website" role="navigation" aria-label="Signal Cult website and legal information">'
            f'<a href="{html.escape(base)}">Signal Cult</a>{legal_links(base)}</div>')


def license_reader() -> str:
    return (KIT_ROOT / "docs/license-reader.in.html").read_text("utf-8")


def render_overview(template: str) -> str:
    template = template.replace("@@WEBSITE_LINKS@@", website_links())
    template = template.replace("@@LICENSE_READER@@", license_reader())
    names, expand = icon_expander()
    page = expand(template)
    return page.replace("@@ICON_SPRITE@@", icon_sprite(names)).replace("@@WEB_STYLES@@", web_styles())
