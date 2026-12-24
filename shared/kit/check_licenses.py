"""Check the license inventory in a built Rack package or patch ZIP."""
import io
import json
from pathlib import Path
import subprocess
import sys
import tarfile
import zipfile


def check_plugin_licenses(path, files, slug):
    def require_at(relative, *markers):
        name = f"{slug}/{relative}"
        data = files.get(name, b"")
        if not all(marker.encode() in data for marker in markers):
            raise ValueError(f"{path}: missing or incomplete {name}")

    require_at("LICENSE", "GNU GENERAL PUBLIC LICENSE", "END OF TERMS AND CONDITIONS")
    require_at("res/panel-icons/LICENSE", "Apache License", "Version 2.0", "END OF TERMS AND CONDITIONS")
    require_at("res/panel-icons/NOTICE", "Google Material Symbols", "Apache License")


def check(path):
    plugin = path.suffix == ".vcvplugin"
    if plugin:
        data = subprocess.check_output(["zstd", "-dc", str(path)])
        with tarfile.open(fileobj=io.BytesIO(data)) as archive:
            files = {m.name: archive.extractfile(m).read() for m in archive if m.isfile()}
    else:
        with zipfile.ZipFile(path) as archive:
            files = {n: archive.read(n) for n in archive.namelist()}

    def require(name, *markers):
        values = [b for n, b in files.items() if Path(n).name == name]
        if not values or not all(b and all(s.encode() in b for s in markers) for b in values):
            raise ValueError(f"{path}: missing or incomplete {name} ({markers})")

    slug = json.loads(Path("plugin.json").read_text("utf8"))["slug"]
    if plugin:
        check_plugin_licenses(path, files, slug)
    else:
        require("LICENSE", "GNU GENERAL PUBLIC LICENSE", "END OF TERMS AND CONDITIONS")
    require("NOTICE.md" if slug == "Patchport" else "NOTICES.md", "GPL")
    if plugin or slug != "SignalCultLink":
        require("Oxanium-OFL.txt", "The Oxanium Project Authors", "SIL OPEN FONT LICENSE")
        require("Signal-Cult.txt", "GPL-3.0-or-later", "signal-cult-favicon-light.svg")
    if slug == "SignalCultAudio" or (plugin and slug == "SignalCult"):
        require("OxoSynth2.txt", "Francois Chabloz", "Permission is hereby granted")
        require("hash-prospector.txt", "public domain")
        require("GCC-Runtime-Exception.txt", "GCC RUNTIME LIBRARY EXCEPTION")
    if slug == "SignalCultVideo" or (plugin and slug == "SignalCult"):
        for name in ("Spout", "SpoutGL", "ANGLE", "Coin3D", "openFrameworks", "NanoSVG"):
            require(name + ".txt")
        require("ANGLE.txt", "2002-2010", "Redistributions in binary form")
    if slug in ("SignalCultLink", "SignalCult") and plugin:
        require("LICENSE.md", "Ableton AG")
        require("GNU-GPL-v2.0.md", "GNU General Public License", "Version 2, June 1991")
        require("COPYING", "Kohlhoff")
        require("LICENSE_1_0.txt", "Boost Software License")
        if any(n.endswith(("plugin.so", "plugin.dylib")) for n in files):
            require("OpenSSL-license.txt", "Apache License", "END OF TERMS AND CONDITIONS")
    elif slug == "Patchport":
        require("LICENSE-vst3-sdk.txt", "Steinberg", "Permission is hereby granted")
    print(f"{path}: {slug} license inventory OK")


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit("Supply a .vcvplugin or patch ZIP")
    for arg in sys.argv[1:]:
        check(Path(arg))
