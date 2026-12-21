"""Optional media compaction helper for Signal Cult offline HTML manuals.

Transcodes large PNGs to WebP (via Pillow when installed) and heavy videos/audio
to compact VP9/Opus (via ffmpeg when installed), with content-hash caching.
Falls back cleanly to the original bytes if Pillow/ffmpeg are unavailable.
"""
from __future__ import annotations

import hashlib
import shutil
import subprocess
from pathlib import Path

try:
    from PIL import Image
except Exception:
    Image = None


def _cache_path(cache_dir: Path, src: Path, tag: str, ext: str) -> Path:
    digest = hashlib.sha256(src.read_bytes() + tag.encode("utf-8")).hexdigest()[:20]
    cache_dir.mkdir(parents=True, exist_ok=True)
    return cache_dir / f"{digest}.{ext}"


def compact_image(src: Path, cache_dir: Path, quality: int = 86, min_bytes: int = 48_000) -> tuple[bytes, str]:
    raw = src.read_bytes()
    ext = src.suffix.lower().lstrip(".")
    mime = {"png": "image/png", "jpg": "image/jpeg", "jpeg": "image/jpeg", "webp": "image/webp", "svg": "image/svg+xml"}.get(
        ext, "application/octet-stream"
    )
    if Image is None or ext not in ("png", "jpg", "jpeg") or len(raw) < min_bytes:
        return raw, mime

    out = _cache_path(cache_dir, src, f"webp-q{quality}", "webp")
    if not out.exists():
        with Image.open(src) as im:
            im.save(out, format="WEBP", quality=quality, method=6)
    compacted = out.read_bytes()
    if len(compacted) < len(raw):
        return compacted, "image/webp"
    return raw, mime


def compact_audio(src: Path, cache_dir: Path, bitrate: str = "96k") -> tuple[bytes, str]:
    raw = src.read_bytes()
    ext = src.suffix.lower().lstrip(".")
    mime = {"wav": "audio/wav", "flac": "audio/flac", "ogg": "audio/ogg", "mp3": "audio/mpeg"}.get(
        ext, "application/octet-stream"
    )
    ffmpeg = shutil.which("ffmpeg")
    if not ffmpeg or ext not in ("wav", "flac"):
        return raw, mime

    out = _cache_path(cache_dir, src, f"opus-{bitrate}", "ogg")
    if not out.exists():
        subprocess.run(
            [ffmpeg, "-y", "-v", "error", "-i", str(src), "-c:a", "libopus", "-b:a", bitrate, str(out)],
            check=True,
        )
    compacted = out.read_bytes()
    if len(compacted) < len(raw):
        return compacted, "audio/ogg"
    return raw, mime
