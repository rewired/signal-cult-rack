"""Embed the exact glyphs used by a panel. Font handles belong to one Rack run."""

from base64 import b64encode
from collections import defaultdict
from functools import lru_cache
from io import BytesIO
from pathlib import Path

from fontTools import subset
from fontTools.ttLib import TTFont

LICENSES = {
    "DejaVuSans": "DejaVuSans-LICENSE.txt",
    "DSEG7ClassicMini-Regular": "DSEG-LICENSE.txt",
    "Nunito-Bold": "Nunito-LICENSE.txt",
    "ShareTechMono-Regular": "ShareTechMono-Regular-LICENSE.txt",
    "Oxanium-SemiBold": "Oxanium-OFL.txt",
}
BRAND = Path(__file__).resolve().parents[2] / "assets/brand"


class Fonts:
    def __init__(self, folder, rack):
        self.handles = {}
        for line in (folder / "fonts.tsv").read_text().splitlines():
            handle, name = line.split("\t")
            self.handles[int(handle)] = name
        if set(self.handles.values()) != LICENSES.keys():
            raise ValueError("Missing or duplicate Rack font handles")
        self.paths = {
            name: (BRAND if name == "Oxanium-SemiBold" else rack / "res/fonts") / (name + ".ttf")
            for name in LICENSES
        }
        self.originals = {k: TTFont(p, lazy=True) for k, p in self.paths.items()}

    @lru_cache(maxsize=256)
    def woff(self, name, chars):
        path = self.paths[name]
        font = TTFont(path, recalcTimestamp=False)
        opts = subset.Options()
        opts.drop_tables += ["FFTM", "DSIG"]
        opts.name_IDs = [0, 7, 8, 9, 10, 11, 12, 14]
        opts.layout_features = []
        sub = subset.Subsetter(options=opts)
        sub.populate(text=chars)
        sub.subset(font)
        # Renamed subsets with the original copyright, attribution and complete licence.
        family = f"SCPanelFace{list(LICENSES).index(name)}"
        licence = path.with_name(LICENSES[name]).read_text(encoding="utf-8-sig")
        for key, value in {
            1: family,
            2: "Regular",
            3: family,
            4: family,
            6: family,
            13: licence,
        }.items():
            font["name"].setName(value, key, 3, 1, 0x409)
        buf = BytesIO()
        font.flavor = "woff"
        font.save(buf)
        return b64encode(buf.getvalue()).decode("ascii")


class PanelText:
    def __init__(self, fonts, model):
        self.fonts = fonts
        self.model = model
        self.used = defaultdict(set)

    def family(self, name):
        return f"SC{self.model}Face{list(LICENSES).index(name)}"

    def metrics(self, face, label, size, align):
        name = self.fonts.handles[face] if isinstance(face, (int, float)) else face
        font = self.fonts.originals[name]
        cmap = font.getBestCmap()
        family = self.family(name)
        missing = {c for c in label if ord(c) not in cmap}
        self.used[name].update(set(label) - missing)
        if missing:
            fallback = "DejaVuSans"
            if any(ord(c) not in self.fonts.originals[fallback].getBestCmap() for c in missing):
                raise ValueError(f"{self.model} has unsupported glyphs {missing}")
            self.used[fallback].update(missing)
            family += "," + self.family(fallback)
        # FontStash scales by ascender minus descender. SVG scales by units per em.
        top, bottom = font["hhea"].ascent, font["hhea"].descent
        scale = size / (top - bottom)
        offset = (
            (top + bottom) / 2 if align & 16 else top if align & 8 else bottom if align & 32 else 0
        )
        return family, scale * font["head"].unitsPerEm, scale * offset

    def style(self):
        rules = []
        for name, chars in self.used.items():
            woff = self.fonts.woff(name, "".join(sorted(chars)))
            rules.append(
                f"@font-face{{font-family:{self.family(name)};src:url(data:font/woff;base64,{woff}) format('woff')}}"
            )
        return "".join(rules)
