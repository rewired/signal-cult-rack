"""Compare extracted packages with the original submitted build on each platform."""
import argparse
import hashlib
import io
from pathlib import Path
import subprocess
import tarfile


def inventory(path):
    data = subprocess.check_output(["zstd", "-dc", str(path)])
    files = {}
    with tarfile.open(fileobj=io.BytesIO(data)) as archive:
        for member in archive:
            if member.isfile():
                if member.name in files:
                    raise ValueError(f"Duplicate {member.name}")
                files[member.name] = hashlib.sha256(archive.extractfile(member).read()).hexdigest()
    return files


def packages(folder):
    result = {}
    for file in folder.rglob("SignalCultRack-*.vcvplugin"):
        if file.name in result:
            raise ValueError(f"Multiple packages named {file.name}")
        result[file.name] = file
    return result


def compare(original, candidate):
    old, new = packages(original), packages(candidate)
    if not old or old.keys() != new.keys():
        raise ValueError(f"Package mismatch {old.keys() ^ new.keys()}")
    for name in sorted(old):
        a, b = inventory(old[name]), inventory(new[name])
        if a.keys() != b.keys():
            raise ValueError(f"{name} changed files {a.keys() ^ b.keys()}")
        changed = sorted(key for key in a if a[key] != b[key])
        print(name, len(a), "files, different hashes", changed)
        binaries = {"SignalCultRack/plugin." + ext for ext in ("dll", "dylib", "so")}
        for arch in ("arm64", "x86_64"):
            binaries.add(f"SignalCultRack/video/dep/syphon-{arch}/Syphon.framework/Versions/A/Syphon")
        if set(changed) - binaries:
            raise ValueError(f"{name} differs outside the compiled binaries")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("original", type=Path)
    parser.add_argument("candidate", type=Path)
    args = parser.parse_args()
    compare(args.original, args.candidate)
