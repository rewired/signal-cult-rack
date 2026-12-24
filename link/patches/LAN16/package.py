"""Package only the public LAN16 files and their notices."""
from pathlib import Path
import json
import subprocess
import sys

here = Path(__file__).resolve().parent
root = here.parents[1]
sys.path.insert(0, str(root.parent / "shared/kit/docs"))
from reproducible_zip import ReleaseZip
version = json.loads((root.parent / "plugin.json").read_text("utf8"))["version"]
out = root / "build" / f"SignalCultLink-{version}-LAN16.zip"
out.parent.mkdir(exist_ok=True)
with ReleaseZip(out) as archive:
    archive.write(root.parent / "shared/kit/docs/signal cult.vcvm", "signal cult.vcvm")
    archive.write(root.parent / "shared/kit/docs/classic/signal cult.vcvm", "classic/signal cult.vcvm")
    for name in ("LAN16 - PC A.vcv", "LAN16 - PC B.vcv", "README.md", "Anleitung.md"):
        archive.write(here / name, name)
    for name in ("LICENSE", "NOTICES.md", "Signal Cult Link.html"):
        archive.write(root / name, name)
subprocess.run([sys.executable, "../shared/kit/check_licenses.py", str(out)], cwd=root, check=True)
