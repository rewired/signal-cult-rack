#!/usr/bin/env python3
"""Signal Cult Unified Visual Manual Builder.

Builds both:
  1) Lightweight GitHub Pages site (--site <dir>) with hashed external assets
  2) Self-contained single-file offline HTML (--offline <file.html>) with zero external requests

Usage:
  python kit/docs/build_manual.py --config docs/manual.json --site _site
  python kit/docs/build_manual.py --config docs/manual.json --offline MyManual.html [--compact]
"""
from __future__ import annotations

import argparse
import copy
import runpy
import base64
import hashlib
import html
import json
import mimetypes
import re
import subprocess
import sys
from pathlib import Path

KIT_DOCS = Path(__file__).resolve().parent
KIT_ROOT = KIT_DOCS.parent
BRAND_DIR = KIT_ROOT / "assets" / "brand"

sys.path.insert(0, str(KIT_DOCS))
import web_assets  # noqa: E402
import compact as sc_compact  # noqa: E402


MIME_OVERRIDES = {
    ".png": "image/png",
    ".jpg": "image/jpeg",
    ".jpeg": "image/jpeg",
    ".webp": "image/webp",
    ".svg": "image/svg+xml",
    ".ttf": "font/ttf",
    ".wav": "audio/wav",
    ".flac": "audio/flac",
    ".ogg": "audio/ogg",
    ".webm": "video/webm",
    ".mp4": "video/mp4",
    ".mid": "audio/midi",
    ".vcv": "application/json",
}


def guess_mime(path: Path) -> str:
    ext = path.suffix.lower()
    if ext in MIME_OVERRIDES:
        return MIME_OVERRIDES[ext]
    mime, _ = mimetypes.guess_type(path.name)
    return mime or "application/octet-stream"


def hex_to_rgba(hex_color: str, alpha: float) -> str:
    h = hex_color.lstrip("#")
    if len(h) == 6:
        r, g, b = int(h[0:2], 16), int(h[2:4], 16), int(h[4:6], 16)
        return f"rgba({r}, {g}, {b}, {alpha:.2f})"
    return "rgba(32, 230, 193, 0.28)"


def to_data_uri(data: bytes, mime: str) -> str:
    return f"data:{mime};base64,{base64.b64encode(data).decode('ascii')}"


def write_site_asset(site_dir: Path, data: bytes, stem_hint: str, ext: str) -> str:
    assets_dir = site_dir / "assets"
    assets_dir.mkdir(parents=True, exist_ok=True)
    digest = hashlib.sha256(data).hexdigest()[:12]
    safe = re.sub(r"[^a-zA-Z0-9_-]+", "-", stem_hint).strip("-") or "asset"
    name = f"{safe}-{digest}.{ext.lstrip('.')}"
    target = assets_dir / name
    if not target.exists():
        target.write_bytes(data)
    return f"assets/{name}"


def load_version(project_root: Path, cfg: dict) -> str:
    if project_root.name in ("audio", "video", "link") and (project_root.parent / "plugin.json").exists():
        return json.loads((project_root.parent / "plugin.json").read_text("utf-8"))["version"]
    if "version" in cfg and cfg["version"]:
        return str(cfg["version"])
    pj = project_root / "plugin.json"
    if pj.exists():
        return str(json.loads(pj.read_text("utf-8")).get("version", "0.0.0"))
    return "0.0.0"


def collect_assets(
    cfg: dict,
    config_dir: Path,
    offline: bool,
    site_dir: Path | None,
    use_compact: bool,
    cache_dir: Path,
) -> dict[str, str]:
    result: dict[str, str] = {}
    raw_assets: list[tuple[str, Path]] = []

    if "capturesDir" in cfg:
        cap_dir = (config_dir / cfg["capturesDir"]).resolve()
        if not cap_dir.exists():
            raise FileNotFoundError(f"capturesDir not found: {cap_dir}")
        for p in sorted(cap_dir.iterdir()):
            if p.is_file() and p.suffix.lower() in (".png", ".webp", ".jpg", ".jpeg", ".svg"):
                raw_assets.append((p.stem, p))

    banks = cfg.get("cvInputBanks", {})
    if banks:
        if not all(type(count) is int and 1 <= count <= 32 for count in banks.values()):
            raise ValueError("Invalid CV bank count")
        for example, states in (("pattern", ("left", "right", "menu")),
                                ("noise", ("left", "right", "menu", "bank"))):
            if (example == "pattern" and 1 not in banks.values()) or (example == "noise" and max(banks.values()) == 1):
                continue
            for state in states:
                name = f"{example}-{state}"
                raw_assets.append(("cv-help-" + name, KIT_ROOT / "assets" / "cv-help" / (name + ".webp")))

    for key, rel in cfg.get("assets", {}).items():
        p = (config_dir / rel).resolve()
        if not p.exists():
            raise FileNotFoundError(f"Asset '{key}' not found: {p}")
        raw_assets.append((key, p))

    for key, p in raw_assets:
        ext = p.suffix.lower().lstrip(".")
        if offline and use_compact and ext in ("png", "jpg", "jpeg"):
            data, mime = sc_compact.compact_image(p, cache_dir)
            out_ext = "webp" if mime == "image/webp" else ext
        elif offline and use_compact and ext in ("wav", "flac"):
            data, mime = sc_compact.compact_audio(p, cache_dir)
            out_ext = "ogg" if mime == "audio/ogg" else ext
        else:
            data = p.read_bytes()
            mime = guess_mime(p)
            out_ext = ext

        if offline:
            result[key] = to_data_uri(data, mime)
        else:
            assert site_dir is not None
            result[key] = write_site_asset(site_dir, data, key, out_ext)

    return result


def rewrite_cross_links(text: str, cfg: dict, mode: str, version: str) -> str:
    """Rewrite @@LINK:key@@ tokens for site, offline-zip, or versioned-standalone modes."""
    links = cfg.get("crossLinks", {})
    if not links:
        return text

    def repl(match: re.Match[str]) -> str:
        key = match.group(1)
        entry = links.get(key)
        if not entry:
            return match.group(0)
        url = entry.get(mode) or entry.get("site") or ""
        return url.replace("{version}", version)

    return re.sub(r"@@LINK:([a-zA-Z0-9_-]+)@@", repl, text)


def load_pages(cfg: dict, config_dir: Path, mode: str, version: str) -> list[dict]:
    pages = []
    for raw_page in cfg.get("pages", []):
        page = dict(raw_page)
        if "bodyFile" in page:
            bf = (config_dir / page.pop("bodyFile")).resolve()
            page["body"] = bf.read_text("utf-8")
        if "bodyFiles" in page:
            bmap = {}
            for lang, rel in page.pop("bodyFiles").items():
                bmap[lang] = (config_dir / rel).resolve().read_text("utf-8")
            page["body"] = bmap
        if isinstance(page.get("body"), str):
            page["body"] = rewrite_cross_links(page["body"], cfg, mode, version)
        elif isinstance(page.get("body"), dict):
            page["body"] = {k: rewrite_cross_links(v, cfg, mode, version) for k, v in page["body"].items()}
        if isinstance(page.get("lead"), str):
            page["lead"] = rewrite_cross_links(page["lead"], cfg, mode, version)
        if isinstance(page.get("tryIt"), str):
            page["tryIt"] = rewrite_cross_links(page["tryIt"], cfg, mode, version)
        pages.append(page)
    return pages


def build_notices(cfg: dict, project_root: Path, config_dir: Path) -> str:
    parts = []
    for rel in cfg.get("notices", []):
        p = (project_root / rel).resolve()
        if not p.exists():
            p = (config_dir / rel).resolve()
        if not p.exists():
            p = (BRAND_DIR / rel).resolve()
        if not p.is_file():
            raise FileNotFoundError(f"Missing manual notice: {rel}")
        notice = p.read_text("utf-8").strip()
        if not notice:
            raise ValueError(f"Empty manual notice: {rel}")
        parts.append(notice)
    if not parts:
        for default_notice in ("Oxanium-OFL.txt", "Signal-Cult.txt"):
            p = BRAND_DIR / default_notice
            if p.exists():
                parts.append(p.read_text("utf-8").strip())
    return "\n\n".join(parts)


def render_manual(
    cfg: dict,
    config_dir: Path,
    project_root: Path,
    products: dict,
    offline: bool,
    site_dir: Path | None,
    link_mode: str,
    use_compact: bool,
    cache_dir: Path,
) -> bytes:
    # A trusted local preparer can derive chapter data without rewriting the
    # tracked configuration or leaking offline URIs into the web build.
    cfg = copy.deepcopy(cfg)
    content = {}
    if cfg.get("prepareContent"):
        prepare = runpy.run_path(str(config_dir / cfg["prepareContent"]))["prepare"]
        content = prepare(cfg, site=site_dir if not offline else None, project_root=project_root)

    if cfg.get("product") in ("audio", "video", "link"):
        content["COMBINED_INSTALL"] = (KIT_DOCS / "install.html").read_text("utf-8").strip()

    if cfg.get("introductionFile"):
        content["INTRODUCTION"] = (config_dir / cfg["introductionFile"]).read_text("utf-8").strip()

    def expand(text):
        def replace(m):
            key = m.group(1)
            if key not in content:
                raise ValueError(f"Unknown content token {key} in {config_dir}")
            return content[key]
        return re.sub(r"@@([a-zA-Z0-9_]+)@@", replace, text) if content else text

    product_id = cfg.get("product", "audio")
    if product_id == "video":
        content["YOUTUBE_JS"] = web_assets.youtube_script()
        content["YOUTUBE_PRIVACY"] = json.dumps(products["brandUrl"] + "privacy/#youtube")
    prod = products["products"].get(product_id, products["products"]["audio"])
    version = load_version(project_root, cfg)

    logo_bytes = (BRAND_DIR / "signal-cult-dark.svg").read_bytes()
    favicon_bytes = (BRAND_DIR / "signal-cult-favicon-dark.svg").read_bytes()
    if offline:
        logo_src = to_data_uri(logo_bytes, "image/svg+xml")
        favicon_src = to_data_uri(favicon_bytes, "image/svg+xml")
    else:
        assert site_dir is not None
        logo_src = write_site_asset(site_dir, logo_bytes, "signal-cult-dark", "svg")
        favicon_src = write_site_asset(site_dir, favicon_bytes, "signal-cult-favicon-dark", "svg")

    assets = collect_assets(cfg, config_dir, offline, site_dir, use_compact, cache_dir)
    # Resolve icon tokens before inserting large embedded media and JSON.
    names, expand_icons = web_assets.icon_expander()
    pages = load_pages(cfg, config_dir, link_mode, version)
    for page in pages:
        for field in ("body", "lead", "tryIt"):
            val = page.get(field)
            if isinstance(val, str):
                page[field] = expand_icons(expand(val))
            elif isinstance(val, dict):
                page[field] = {lang: expand_icons(expand(value)) for lang, value in val.items()}
    home_page = cfg.get("homePage") or (pages[0]["id"] if pages else "start")

    accent = cfg.get("accent") or prod["accent"]
    accent_text = cfg.get("accentText") or prod.get("accentText") or accent
    accent_tint = cfg.get("accentTint") or prod.get("accentTint") or "#152725"
    accent_ring = hex_to_rgba(accent, 0.28)

    custom_css = ""
    custom_js = ""
    if cfg.get("interactiveExamples"):
        custom_css = (KIT_DOCS / "examples.css").read_text("utf-8")
        custom_js = (KIT_DOCS / "examples.js").read_text("utf-8") + "\n;"
    for rel in cfg.get("hooksCss", []):
        custom_css += "\n" + (config_dir / rel).resolve().read_text("utf-8")

    if cfg.get("cvInputBanks"):
        custom_js += (KIT_DOCS / "cv-help.js").read_text("utf-8") + "\n;"
    if cfg.get("examplePatchHelp"):
        custom_js += (KIT_DOCS / "example-help.js").read_text("utf-8") + "\n;"
    for rel in cfg.get("hooksJs", []):
        custom_js += "\n" + (config_dir / rel).resolve().read_text("utf-8")

    custom_js = expand(custom_js)
    notices_text = build_notices(cfg, project_root, config_dir)
    notices_text += ("\n\nGoogle Material Symbols Sharp · Google LLC\n"
                     "Converted to static SVG outlines (FILL 0, wght 400, GRAD 0, opsz 40).\n"
                     + (web_assets.ICON_DIR / "LICENSE").read_text("utf-8"))
    credits_intro = cfg.get(
        "creditsIntro",
        "<h2>Panel captures</h2><p>Captured in VCV Rack 2 on Windows at 2× zoom. "
        "Individual panel views hide cables so every label, control and jack stays readable.</p>",
    )
    credits_html = (
        credits_intro
        + '<details><summary>Software, artwork and fonts</summary>'
        + '<pre style="white-space:pre-wrap;overflow-wrap:anywhere">'
        + html.escape(notices_text)
        + "</pre></details>"
    )

    if not offline:
        credits_html = (credits_intro + '<button type="button" data-license aria-haspopup="dialog">'
                        'Software, artwork and fonts</button>'
                        '<template id="license-text">' + html.escape(notices_text) + '</template>')

    def link_label(label):
        if label.endswith(" ↗"):
            return html.escape(label[:-2]) + " @@ICON:open_in_new@@"
        return html.escape(label)

    sibling_html = ""
    for link in cfg.get("siblingLinks", []):
        href = rewrite_cross_links(link["href"], cfg, link_mode, version)
        sibling_html += f'<br><a href="{html.escape(href)}">{link_label(link["label"])}</a>'

    header_extra = ""
    for link in cfg.get("headerLinks", []):
        href = rewrite_cross_links(link["href"], cfg, link_mode, version)
        header_extra += f'<a href="{html.escape(href)}">{link_label(link["label"])}</a>'

    identity = None
    if cfg.get("visualIdentity", True) and product_id in ("audio", "video", "link"):
        def artwork(stem: str) -> str:
            data = (BRAND_DIR / (stem + ".webp")).read_bytes()
            if offline:
                return to_data_uri(data, "image/webp")
            return write_site_asset(site_dir, data, stem, "webp")

        show_cover = cfg.get("showCover", True)
        custom_css += "\n" + (KIT_DOCS / "cover.css").read_text("utf-8").replace(
            "@@SCENE_IMAGE@@", artwork(product_id + "-grey") if show_cover else "none")
        custom_css += "\n" + (KIT_DOCS / "identity.css").read_text("utf-8").replace(
            "@@PLATE_IMAGE@@", artwork("grey-plate"))
        identity = {
            "home": home_page,
            "intro": prod["coverText"] if show_cover else None,
            "channel": products["youtubeUrl"],
            "overview": products["homeUrl"] + "#plugins",
            "products": [
                {"id": key, "name": item["name"], "url": "#" + home_page if key == product_id else item["siteUrl"]}
                for key, item in products["products"].items() if key in ("audio", "video", "link")
            ],
        }
        for script in ("illustrations.js", "identity.js", "motion.js"):
            custom_js += "\n;\n" + (KIT_DOCS / script).read_text("utf-8")

    runtime_config = {
        "identity": identity,
        "cvInputBanks": cfg.get("cvInputBanks", {}),
        "productId": product_id,
        "productLabel": cfg.get("productLabel") or prod["name"],
        "brandTitle": cfg.get("brandTitle") or prod["name"].lower(),
        "titleSuffix": cfg.get("titleSuffix") or prod["fullName"],
        "searchEmptyHint": cfg.get("searchEmptyHint") or "Try a module or control name.",
        "outsideMarkers": cfg.get("outsideMarkers", True),
        "pages": pages,
    }

    introduction = content.get("INTRODUCTION", "")
    canonical = prod["siteUrl"]
    if not offline and product_id == "audio":
        canonical += site_dir.name + "/"
    if not offline and not introduction:
        title = cfg.get("titleSuffix") or cfg.get("productLabel") or prod["fullName"]
        summary = cfg.get("description") or prod.get("summary", "")
        chapters = "".join(
            f'<li><a href="#{html.escape(page["id"])}">{html.escape(page["name"])}</a></li>'
            for page in pages if not page.get("hiddenInNav") and page.get("name"))
        introduction = (f'<h1>{html.escape(title)}</h1><p>{html.escape(summary)}</p>'
                        f'<h2>Chapters</h2><ul>{chapters}</ul>'
                        f'<p><a href="{html.escape(products["homeUrl"])}modules/#{product_id}">'
                        f'Browse the {html.escape(prod["name"])} module guides</a></p>')
    tokens = {
        "INTRODUCTION": "" if offline else introduction,
        "CANONICAL": "" if offline else f'<link rel="canonical" href="{html.escape(canonical)}">',
        "TITLE": html.escape(cfg.get("title") or f"{prod['fullName']} · Visual manual"),
        "DESCRIPTION": html.escape(cfg.get("description") or prod.get("summary", "")),
        "WEB_STYLES": web_assets.web_styles(),
        "LOGO": logo_src,
        "FAVICON": favicon_src,
        "TOKENS_CSS": (KIT_DOCS / "tokens.css").read_text("utf-8"),
        "MANUAL_CSS": (KIT_DOCS / "manual.css").read_text("utf-8"),
        "CUSTOM_CSS": custom_css,
        "ACCENT": accent,
        "ACCENT_TEXT": accent_text,
        "ACCENT_TINT": accent_tint,
        "ACCENT_RING": accent_ring,
        "HOME_PAGE": html.escape(home_page),
        "BRAND_TITLE": html.escape(cfg.get("brandTitle") or prod["name"].lower()),
        "BRAND_SUBTITLE": html.escape(cfg.get("brandSubtitle") or products.get("brand", "Signal Cult")),
        "HOME_URL": html.escape(products["homeUrl"]),
        "SIBLING_LINKS": sibling_html,
        "HEADER_EXTRA_LINKS": header_extra,
        "PRODUCT_LABEL": html.escape(cfg.get("productLabel") or prod["name"]),
        "VERSION": html.escape(version),
        "PLATFORM_LABEL": html.escape(cfg.get("platformLabel") or prod.get("platformLabel") or "VCV Rack 2 · Windows x64 · macOS (Intel and Apple silicon) · Linux x64"),
        "REPO_URL": html.escape(cfg.get("repoUrl") or prod["repoUrl"]),
        "RELEASES_URL": html.escape(cfg.get("releasesUrl") or prod["releasesUrl"]),
        "CREDITS_HTML": credits_html,
        "WEBSITE_LINKS": "" if offline else web_assets.website_links(),
        "LICENSE_READER": "" if offline else web_assets.license_reader(),
        "CONFIG_JSON": json.dumps(runtime_config, ensure_ascii=False).replace("</", "<\\/"),
        "ASSETS_JSON": json.dumps(assets, ensure_ascii=False),
        "RACK_JSON_JS": (KIT_DOCS / "rack_json.js").read_text("utf-8"),
        "MANUAL_JS": (KIT_DOCS / "manual.js").read_text("utf-8"),
        "CUSTOM_JS": custom_js,
    }

    shell = (KIT_DOCS / "shell.in.html").read_text("utf-8")
    shell = expand_icons(shell)
    for key in ("SIBLING_LINKS", "HEADER_EXTRA_LINKS", "MANUAL_JS", "CUSTOM_JS"):
        tokens[key] = expand_icons(tokens[key])
    tokens["ICON_SPRITE"] = web_assets.icon_sprite(names)
    rendered = re.sub(r"@@([A-Z0-9_]+)@@", lambda m: tokens[m.group(1)], shell)
    return rendered.encode("utf-8")


def main() -> int:
    ap = argparse.ArgumentParser(description="Build a Signal Cult visual manual (site and/or offline HTML).")
    ap.add_argument("--config", required=True, help="Path to manual.json")
    ap.add_argument("--site", help="Output directory for lightweight web site (index.html + assets/)")
    ap.add_argument("--offline", help="Output path for self-contained single-file offline HTML")
    ap.add_argument("--compact", action="store_true", help="Compact offline media via Pillow/ffmpeg if available")
    ap.add_argument(
        "--link-mode",
        choices=("auto", "site", "offline", "versioned"),
        default="auto",
        help="Cross-link rewriting mode (default: site for --site, offline for --offline)",
    )
    ap.add_argument("--project-root", help="Override project root (defaults to parent of config dir)")
    args = ap.parse_args()

    if not args.site and not args.offline:
        ap.error("Specify at least one of --site or --offline")

    config_path = Path(args.config).resolve()
    config_dir = config_path.parent
    project_root = Path(args.project_root).resolve() if args.project_root else config_dir.parent
    cfg = json.loads(config_path.read_text("utf-8"))
    if not args.project_root and cfg.get("projectRoot"):
        project_root = (config_dir / cfg["projectRoot"]).resolve()
    products = json.loads((KIT_DOCS / "products.json").read_text("utf-8"))

    if "prepare" in cfg and cfg["prepare"]:
        prep_script = (config_dir / cfg["prepare"]).resolve()
        subprocess.run([sys.executable, str(prep_script), "--config", str(config_path)], check=True)
        cfg = json.loads(config_path.read_text("utf-8"))

    cache_dir = project_root / "build" / "manual-cache"

    if args.site:
        site_dir = Path(args.site).resolve()
        site_dir.mkdir(parents=True, exist_ok=True)
        (site_dir / ".nojekyll").write_text("", encoding="utf-8")
        mode = "site" if args.link_mode == "auto" else args.link_mode
        out = render_manual(cfg, config_dir, project_root, products, False, site_dir, mode, False, cache_dir)
        index_path = site_dir / "index.html"
        index_path.write_bytes(out)
        print(f"SITE    {index_path} ({len(out):,} bytes)")

    if args.offline:
        offline_path = Path(args.offline).resolve()
        offline_path.parent.mkdir(parents=True, exist_ok=True)
        mode = "offline" if args.link_mode == "auto" else args.link_mode
        out = render_manual(cfg, config_dir, project_root, products, True, None, mode, args.compact, cache_dir)
        offline_path.write_bytes(out)
        print(f"OFFLINE {offline_path} ({len(out):,} bytes)")

    return 0


if __name__ == "__main__":
    import os
    if os.getenv("GITHUB_ACTIONS"):
        raise SystemExit("Build manuals locally with tools/local_manuals.py")
    raise SystemExit(main())
