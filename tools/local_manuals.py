"""Build and check manuals locally from the monorepo. Never deploy."""
import argparse
import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
KIT = ROOT / "shared/kit/docs"


def run(cwd, *args):
    print(cwd.name, *args, flush=True)
    subprocess.run(args, cwd=cwd, check=True)


def build(name, check, web=True, offline=True, combined=False, full_check=False):
    path = ROOT / name
    python = [sys.executable, "-X", "utf8"]
    full = ["--full"] if full_check else []
    if name == "shared":
        if web:
            run(path, *python, "build_site.py", "--site", "_site", "--sync-root",
                *(["--combined"] if combined else []))
        return
    if name == "audio":
        if web:
            run(path, *python, "docs/build.py", "--site", "_site")
        if offline:
            run(path, *python, "docs/build.py", "--manuals-only")
        if check:
            run(path, "node", "docs/check-site.cjs")
            for chapter, file in [("drift", "Drift.html"), ("filtercult", "FilterCult.html")]:
                run(path, "node", KIT / "check_manual.cjs", "--site", "_site/" + chapter, "--offline", file, *full)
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
    parser.add_argument("products", nargs="*", default=["shared", "audio", "video", "link", "patchport"])
    args = parser.parse_args()
    if args.check and (args.web_only or args.offline_only):
        parser.error("--check requires both formats")
    for product in args.products:
        if product not in ("shared", "audio", "video", "link", "patchport"):
            parser.error("Unknown product " + product)
        build(product, args.check, not args.offline_only, not args.web_only, args.combined, args.full)
