#!/usr/bin/env python3
"""Build the Signal Cult landing page from kit/docs/products.json & kit/docs/tokens.css."""
from __future__ import annotations

import argparse
import base64
import os
import html
import json
import re
import shutil
from pathlib import Path

from kit.docs.web_assets import render_overview, write_icon_license

ROOT = Path(__file__).resolve().parent
KIT = ROOT / "kit"


def render_index(products: dict, combined=False) -> str:
    p = products["products"]
    manifest = json.loads((ROOT.parent / "plugin.json").read_text("utf-8"))
    video = json.loads((ROOT.parent / "video/plugin.json").read_text("utf-8"))
    video_slugs = {"Plate8P" if m["slug"] == "Plate" else m["slug"] for m in video["modules"]}
    if not video_slugs or not video_slugs.issubset({m["slug"] for m in manifest["modules"]}):
        raise ValueError("Video modules do not match the combined manifest")
    tokens = {
        "VIDEO_MODULE_COUNT": str(len(video_slugs)),
        "MODULE_COUNT": str(len(manifest["modules"])),
        "MODEL_BYTES": str((ROOT / "assets/3d/filtercult.glb").stat().st_size),
        "HERO_PREVIEW": base64.b64encode((ROOT / "assets/grey-plate-preview.jpg").read_bytes()).decode("ascii"),
        "RACK_VERSION": html.escape(manifest["version"]),
        "HOME_URL": html.escape(products["homeUrl"]),
        "BRAND_URL": html.escape(products["brandUrl"]),
        "VCV_RACK_URL": html.escape(products["vcvRackUrl"]),
        "YOUTUBE_URL": html.escape(products["youtubeUrl"]),
    }
    for key, prod in p.items():
        prefix = key.upper()
        tokens[f"{prefix}_NAME"] = html.escape(prod["name"])
        tokens[f"{prefix}_STATUS"] = html.escape(prod["status"])
        tokens[f"{prefix}_SUMMARY"] = html.escape(prod["summary"])
        site = products["homeUrl"] + key + "/" if combined else prod["siteUrl"]
        tokens[f"{prefix}_SITE"] = html.escape(site)
        tokens[f"{prefix}_PLATE"] = html.escape(prod.get("plateUrl", prod["siteUrl"]))
        tokens[f"{prefix}_REPO"] = html.escape(prod["repoUrl"])
        tokens[f"{prefix}_RELEASES"] = html.escape(prod["releasesUrl"])

    template = (ROOT / "index.in.html").read_text("utf-8")
    template = render_overview(template)
    return re.sub(r"@@([A-Z0-9_]+)@@", lambda m: tokens[m.group(1)], template)


def render_css() -> str:
    tokens_css = (KIT / "docs" / "tokens.css").read_text("utf-8").strip()
    site_css = (ROOT / "site.base.css").read_text("utf-8").strip()
    return f"{tokens_css}\n\n{site_css}\n"


def copy_identity(target: Path) -> None:
    write_icon_license(target)
    for name in ("illustrations.js", "motion.js"):
        shutil.copy2(KIT / "docs" / name, target / name)
    shutil.copy2(KIT / "LICENSE", target / "GPL-3.0.txt")
    shutil.copy2(KIT / "assets/brand/grey-plate.webp", target / "grey-plate.webp")


def build(site_dir: Path | None, sync_root: bool, combined=False) -> None:
    products = json.loads((KIT / "docs" / "products.json").read_text("utf-8"))
    index_html = render_index(products, combined)
    combined_css = render_css()

    if sync_root:
        copy_identity(ROOT / "assets")
        (ROOT / "index.html").write_text(index_html, encoding="utf-8")
        (ROOT / "site.css").write_text(combined_css, encoding="utf-8")
        for brand_file in ("Oxanium-SemiBold.ttf", "Oxanium-OFL.txt", "Signal-Cult.txt", "signal-cult-dark.svg", "signal-cult-favicon-dark.svg"):
            shutil.copy2(KIT / "assets" / "brand" / brand_file, ROOT / "assets" / brand_file)
        print("Synced root index.html, site.css, and brand assets.")

    if site_dir:
        if site_dir.exists():
            shutil.rmtree(site_dir)
        site_dir.mkdir(parents=True, exist_ok=True)
        (site_dir / ".nojekyll").write_text("", encoding="utf-8")
        (site_dir / "index.html").write_text(index_html, encoding="utf-8")
        (site_dir / "site.css").write_text(combined_css, encoding="utf-8")
        shutil.copy2(ROOT / "site.js", site_dir / "site.js")
        shutil.copytree(ROOT / "assets", site_dir / "assets", ignore=shutil.ignore_patterns("*-dark.png", "illustrations.js", "*.ttf"))
        for brand_file in ("Oxanium-OFL.txt", "Signal-Cult.txt", "signal-cult-dark.svg", "signal-cult-favicon-dark.svg"):
            shutil.copy2(KIT / "assets" / "brand" / brand_file, site_dir / "assets" / brand_file)
        copy_identity(site_dir / "assets")
        if combined:
            release = products["products"]["patchport"]["releasesUrl"]
            match = re.fullmatch(r"https://github[.]com/rewired/signal-cult-rack/releases/tag/patchport-v([0-9]+[.][0-9]+[.][0-9]+)", release)
            if not match:
                raise ValueError("Expected a versioned Patchport release")
            download = site_dir / "patchport/download"
            download.mkdir(parents=True)
            template = (ROOT / "patchport-download.in.html").read_text("utf-8")
            page = (template.replace("@@VERSION@@", match[1]).replace("@@RELEASE@@", release)
                    .replace("@@FILES@@", release.replace("/tag/", "/download/")))
            (download / "index.html").write_bytes(page.encode())
        if not combined and (ROOT / "link").exists():
            shutil.copytree(ROOT / "link", site_dir / "link")
        print(f"Built landing page site -> {site_dir}")


def main() -> int:
    if os.getenv("GITHUB_ACTIONS"):
        raise SystemExit("Local builds only")
    ap = argparse.ArgumentParser()
    ap.add_argument("--site", help="Build clean Pages artifact directory (excludes kit/)")
    ap.add_argument("--sync-root", action="store_true", help="Also refresh root index.html and site.css")
    ap.add_argument("--combined", action="store_true", help="Reserve link/ for the Link manual")
    args = ap.parse_args()
    if not args.site and not args.sync_root:
        args.sync_root = True
    build(Path(args.site).resolve() if args.site else None, args.sync_root, args.combined)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
