"""Windows only. Build a disposable Rack test host from the combined build's object files."""

import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]


def record(rack, build, directory):
    sdk = Path(os.environ["RACK_DIR"]).resolve()
    profile = directory / "profile"
    plugin = profile / "plugins/SignalCult"
    plugin.mkdir(parents=True)
    palette = json.loads((ROOT / "shared/kit/docs/signal cult.vcvm").read_text("utf8"))["data"]
    (profile / "settings.json").write_text(json.dumps({"cableColors": palette["cableColors"]}))
    (directory / "draw").mkdir()
    manifest = json.loads((build / "plugin.json").read_text("utf8"))
    assert manifest == json.loads((ROOT / "plugin.json").read_text("utf8"))
    shutil.copy(build / "plugin.json", plugin)
    for product in ("audio", "link", "video"):
        for src in (ROOT / product / "res").rglob("*"):
            if not src.is_file():
                continue
            dst = plugin / "res" / src.relative_to(ROOT / product / "res")
            if product != "video" and src.name in ("Plate.svg", "Plate-dark.svg"):
                dst = dst.with_name(product.title() + src.name)
            dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(src, dst)
    shutil.copytree(ROOT / "shared/kit/assets/brand", plugin / "res/brand", dirs_exist_ok=True)
    # The component trees need not contain the staged root icon directory.
    shutil.copytree(build / "res/panel-icons", plugin / "res/panel-icons", dirs_exist_ok=True)
    modules = [
        dict(id=i + 1, pos=[0, i], model=m["slug"], plugin=manifest["slug"])
        for i, m in enumerate(manifest["modules"])
    ]
    fixture = directory / "panels.vcv"
    fixture.write_text(json.dumps(dict(version="2.6.6", modules=modules, cables=[])))
    subprocess.run([sys.executable, HERE / "wrap.py"], cwd=directory, check=True)
    flags = [
        "g++",
        "-std=c++17",
        "-I" + str(sdk / "dep/include"),
        "-I" + str(sdk / "include"),
        "-L" + str(sdk),
    ]
    subprocess.run([*flags, "-O1", "-c", "rec.cpp", "-o", "rec.o"], cwd=directory, check=True)
    subprocess.run(
        [
            *flags,
            "-s",
            "-shared",
            "-o",
            plugin / "plugin.dll",
            directory / "rec.o",
            "build/src/plugin.cpp.o",
            "@audio/build/component.rsp",
            "@video/build/component.rsp",
            "@link/build/component.rsp",
            "@" + str(directory / "args.txt"),
            "-lRack",
            "-static-libstdc++",
        ],
        cwd=build,
        check=True,
    )
    subprocess.run(
        [
            *flags,
            "-D_USE_MATH_DEFINES",
            "-march=nehalem",
            HERE / "trace.cpp",
            "-lRack",
            "-lopengl32",
            "-o",
            "trace.exe",
        ],
        cwd=directory,
        check=True,
    )
    env = dict(os.environ, PATH=str(rack) + os.pathsep + os.environ["PATH"])
    subprocess.run(
        [directory / "trace.exe", rack, profile, fixture],
        cwd=directory,
        env=env,
        check=True,
        timeout=240,
    )


if __name__ == "__main__":
    build = Path(sys.argv[2]).resolve() if len(sys.argv) > 2 else ROOT
    workspace = ROOT / "build"
    workspace.mkdir(exist_ok=True)
    out = Path(tempfile.mkdtemp(prefix="tour-", dir=workspace))
    print(out, flush=True)
    record(Path(sys.argv[1]).resolve(), build, out)
    subprocess.run(
        [sys.executable, HERE / "export.py", out / "draw", Path(sys.argv[1]).resolve()], check=True
    )
