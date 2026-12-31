#!/usr/bin/env python3
"""Build the Signal Cult landing page from kit/docs/products.json & kit/docs/tokens.css."""
from __future__ import annotations

import argparse
import os
import json
import re
import shutil
from pathlib import Path

from kit.docs.web_assets import write_icon_license
from kit.website import landing

ROOT = Path(__file__).resolve().parent
KIT = ROOT / "kit"


def render_index(products: dict, combined=False) -> str:
    metadata = {
        "title": "Signal Cult · Modular sound and video synthesis for VCV Rack",
        "description": "Build instruments for sound and vision in VCV Rack 2. Turn images into notes, patch audio into shaders and render 4K UHD video offline. Free and open source.",
        "image": "assets/share.jpg",
        "alt": "Signal Cult artwork from the landing page",
    }
    navigation = ('<a href="@@HOME_URL@@modules/">Modules</a><a href="@@HOME_URL@@video-synthesis/">Video</a><a href="@@HOME_URL@@specifications/">Specs</a><a href="#patches">Performances</a>'
                  '<a target="_blank" rel="noopener noreferrer" href="@@REPO_URL@@">GitHub @@ICON:open_in_new@@</a>')
    return landing.render((ROOT / "index.in.html").read_text("utf-8"), products,
                          metadata=metadata, navigation=navigation, combined=combined)


def write_guides(root: Path, products: dict) -> None:
    pages = {
        "video-synthesis": ("Modular video synthesis for VCV Rack",
                            "Explore real Rack examples of feedback, distance fields, PAL and NTSC simulation, video delay and image-to-sound synthesis."),
        "specifications": ("Technical specifications",
                           "Signal Cult for VCV Rack 2. Live canvas sizes, frame rates, offline codecs, alpha, video signals, audio and network support."),
    }
    shell = (ROOT / "guide.in.html").read_text("utf-8")
    for route, (title, description) in pages.items():
        content = (ROOT / f"{route}.in.html").read_text("utf-8")
        if route == "specifications":
            manifest = json.loads((ROOT.parent / "plugin.json").read_bytes())
            application = {
                "@context": "https://schema.org",
                "@type": "SoftwareApplication",
                "name": products["brand"],
                "softwareVersion": manifest["version"],
                "applicationCategory": "MultimediaApplication",
                "operatingSystem": ["Windows x64", "macOS Intel", "macOS Apple Silicon", "Linux x64"],
                "softwareRequirements": "VCV Rack 2",
                "description": "Modular sound and video synthesis for VCV Rack 2 with native RGBA frames, analog voltage scans and offline rendering up to 4K UHD.",
                "isAccessibleForFree": True,
                "license": "https://spdx.org/licenses/" + manifest["license"] + ".html",
                "offers": {"@type": "Offer", "price": "0", "priceCurrency": "USD"},
            }
            content += '<script type="application/ld+json">' + json.dumps(application).replace("<", r"\u003c") + '</script>'
        metadata = dict(title=f"{title} · Signal Cult", description=description,
                        path=route + "/", image="assets/share.jpg", alt="Signal Cult")
        page = landing.render(shell.replace("@@CONTENT@@", content), products,
                              metadata=metadata, navigation=(
                                  '<a href="@@HOME_URL@@modules/">Modules</a>'
                                  '<a href="@@HOME_URL@@video-synthesis/">Video</a>'
                                  '<a href="@@HOME_URL@@specifications/">Specs</a>'
                                  '<a href="@@HOME_URL@@#combined">Download</a>'))
        page = page.replace('href="#main"', f'href="{route}/#main"')
        target = root / route
        target.mkdir(exist_ok=True)
        (target / "index.html").write_text(page, encoding="utf-8")

    captures = ROOT.parent / "video/docs/captures"
    for module in ("SdfBoolean", "Feedback", "Composite", "BucketRot", "LumaProbe", "CrtSim"):
        for filename in (f"{module}-out.png", f"demo-{module}.webm"):
            shutil.copy2(captures / filename, root / "video-synthesis" / filename)


def render_css() -> str:
    return landing.stylesheet() + "\n" + (ROOT / "site.base.css").read_text("utf-8").strip() + "\n"


def copy_identity(target: Path) -> None:
    write_icon_license(target)
    shutil.copyfile(KIT / "website/tour.js", target / "tour.js")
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
        write_guides(ROOT, products)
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
        write_guides(site_dir, products)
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
