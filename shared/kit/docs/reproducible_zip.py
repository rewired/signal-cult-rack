"""Stable ZIP metadata for public files, including in-memory manual downloads."""
from pathlib import Path
import zipfile


class ReleaseZip(zipfile.ZipFile):
    """Write regular files in caller order without inheriting checkout metadata."""

    def __init__(self, target, *, compresslevel=6):
        super().__init__(target, 'w', compression=zipfile.ZIP_DEFLATED, compresslevel=compresslevel)

    def write(self, filename, arcname):
        # The earliest DOS date is timezone independent and works with older extractors.
        name = Path(arcname).as_posix()
        info = zipfile.ZipInfo(name, (1980, 1, 1, 0, 0, 0))
        info.create_system = 3
        info.external_attr = 0o100644 << 16
        self.writestr(info, Path(filename).read_bytes(), compress_type=self.compression,
                      compresslevel=self.compresslevel)
