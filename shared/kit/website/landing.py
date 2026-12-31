"""Render both entry points from source templates. No generated site is an input."""
import base64
import html
import json
from pathlib import Path
import re
import sys

from kit.docs.web_assets import legal_links, render_overview, youtube_script

HERE = Path(__file__).resolve().parent
KIT = HERE.parent
ROOT = KIT.parent


def source(name):
    return (HERE / name).read_text('utf-8').strip()


def stylesheet():
    tokens = (KIT / 'docs/tokens.css').read_text('utf-8').strip()
    return tokens + "\n\n" + source('base.css') + "\n"


def video_module_slugs():
    video = json.loads((ROOT.parent / "video/plugin.json").read_text("utf-8"))
    particles = json.loads((ROOT.parent / "particles/rack.json").read_text("utf-8"))
    return {"Plate8P" if m["slug"] == "Plate" else m["slug"] for m in video["modules"] + particles["video"]}


def site_tokens(products, combined):
    p = products["products"]
    manifest = json.loads((ROOT.parent / "plugin.json").read_text("utf-8"))
    video_slugs = video_module_slugs()
    if not video_slugs or not video_slugs.issubset({m["slug"] for m in manifest["modules"]}):
        raise ValueError("Video modules do not match the combined manifest")
    link_count = len(json.loads((ROOT.parent / "link/plugin.json").read_text("utf-8"))["modules"])
    tokens = {
        "LINK_MODULE_COUNT": str(link_count),
        "AUDIO_MODULE_COUNT": str(len(manifest["modules"]) - len(video_slugs) - link_count),
        "REPO_URL": html.escape(products["repoUrl"]),
        "VIDEO_MODULE_COUNT": str(len(video_slugs)),
        "MODULE_COUNT": str(len(manifest["modules"])),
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

    return tokens


def credit_html(markdown, *, allow_licenses=True):
    """Render CommonMark at build time. Never load remote images or raw HTML."""
    from markdown_it import MarkdownIt

    parser = MarkdownIt("commonmark", {"html": False}).disable("image")

    def link_open(renderer, tokens, idx, options, env):
        url = tokens[idx].attrGet("href")
        if url.startswith("https://"):
            tokens[idx].attrSet("target", "_blank")
            tokens[idx].attrSet("rel", "noopener noreferrer")
            return renderer.renderToken(tokens, idx, options, env)
        if not allow_licenses or not re.fullmatch(r"[A-Za-z0-9_-]+[.](?:md|txt)", url):
            raise ValueError(f"Unexpected credit URL: {url}")
        source = (ROOT / "assets/3d" / url).read_text("utf-8").strip()
        env["license"] = (credit_html(source, allow_licenses=False) if url.endswith(".md")
                          else "<pre>" + html.escape(source) + "</pre>")
        return '<button type="button" data-credit-license aria-haspopup="dialog">'

    def link_close(renderer, tokens, idx, options, env):
        if "license" in env:
            return "</button><template>" + env.pop("license") + "</template>"
        return " ↗</a>"

    parser.add_render_rule("link_open", link_open)
    parser.add_render_rule("link_close", link_close)
    return parser.render(markdown)


def tour_credits():
    return credit_html((ROOT / "assets/3d/CREDITS.md").read_text("utf-8"))


def render(template, products, *, metadata, navigation, combined=False, home=False,
           project_links="", year=""):
    tokens = site_tokens(products, combined)
    base = products["brandUrl" if home else "homeUrl"]
    tokens.update(
        TITLE=html.escape(metadata["title"]),
        DESCRIPTION=html.escape(metadata["description"]),
        CANONICAL=html.escape(base + metadata.get("path", "")),
        PREVIEW=html.escape(base + metadata["image"]),
        PREVIEW_ALT=html.escape(metadata["alt"]),
        LOGO_HREF="#main" if home else "./",
        LOGO_SRC="assets/signal-cult-dark.svg",
        YEAR=str(year), IMAGE_INFO="",
        LEGAL_LINKS=legal_links(products["brandUrl"], local=home),
        TOUR_NEXT="#manuals" if home else "#patches",
        TOUR_SKIP="Skip to manuals" if home else "Skip to performances",
        TOUR_LABEL="Skip to manuals" if home else "Performances",
    )
    if "width" in metadata:
        tokens["IMAGE_INFO"] = (
            '<meta property="og:image:type" content="image/jpeg">\n'
            f'<meta property="og:image:width" content="{int(metadata["width"])}">\n'
            f'<meta property="og:image:height" content="{int(metadata["height"])}">\n')
    if home:
        logo = (KIT / 'assets/brand/signal-cult-dark.svg').read_bytes()
        tokens["LOGO_SRC"] = "data:image/svg+xml;base64," + base64.b64encode(logo).decode()
        tokens["SHARED_CSS"] = stylesheet()
        tokens["YOUTUBE_JS"] = youtube_script()
    else:
        tokens["HERO_PREVIEW"] = base64.b64encode((ROOT / "assets/grey-plate-preview.jpg").read_bytes()).decode()
    if "@@TOUR@@" in template:
        tokens["TOUR_CREDITS"] = tour_credits()
        if "@@LICENSE_READER@@" not in template:
            template = template.replace("@@TOUR@@", "@@TOUR@@\n@@LICENSE_READER@@")
        tokens["MODEL_BYTES"] = str((ROOT / "assets/3d/filtercult.glb").stat().st_size)
    if "@@DOWNLOADS@@" in template:
        tokens["DOWNLOAD_JS"] = source("downloads.js")

    components = {
        "HEADER": "header", "FOOTER": "home-footer" if home else "docs-footer",
        "FONT_HEAD": "font-head", "READOUT": "readout", "METADATA": "metadata",
        "TOUR": "tour", "DOWNLOADS": "downloads",
    }
    for key, name in components.items():
        marker = "@@" + key + "@@"
        if marker in template:
            template = template.replace(marker, source(name + ".in.html"))
    # Collect icons after inserting navigation and other page-specific slots.
    template = template.replace("@@NAVIGATION@@", navigation)
    template = template.replace("@@PROJECT_LINKS@@", project_links)
    template = render_overview(template)
    return re.sub(r"@@([A-Z0-9_]+)@@", lambda m: tokens[m[1]], template)


if __name__ == "__main__":
    # The private generator passes its own copy via stdin. Never write it into the kit.
    request = json.load(sys.stdin)
    registry = json.loads((KIT / "docs/products.json").read_text("utf-8"))
    options = dict(products=registry, home=True, metadata=request["metadata"],
                   navigation=request["navigation"], year=request["year"],
                   project_links=request["projectLinks"])
    json.dump({key: render(page, **options) for key, page in request["pages"].items()},
              sys.stdout, ensure_ascii=False)
