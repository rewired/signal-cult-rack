import unittest
from pathlib import Path

from check_licenses import check_plugin_licenses


class PluginLicenseTests(unittest.TestCase):
    def test_license_paths(self):
        kit = Path(__file__).resolve().parent
        icons = kit / "assets/manual-icons"
        for slug in ("SignalCult", "Patchport"):
            root = kit.parents[1]
            # Both packages use the same GPL text. Test the actual host copy when assembled.
            if slug == "Patchport" and (root / "patchport").is_dir():
                root = root / "patchport"
            gpl = f"{slug}/LICENSE"
            apache = f"{slug}/res/panel-icons/LICENSE"
            notice = f"{slug}/res/panel-icons/NOTICE"
            files = {
                gpl: (root / "LICENSE").read_bytes(),
                apache: (icons / "LICENSE").read_bytes(),
                notice: (icons / "NOTICE").read_bytes(),
            }
            check_plugin_licenses("package", files, slug)
            for name in files:
                with self.subTest(missing=name), self.assertRaisesRegex(ValueError, name):
                    incomplete = files.copy()
                    incomplete["elsewhere/LICENSE"] = incomplete.pop(name)
                    check_plugin_licenses("package", incomplete, slug)
            for name, other in ((gpl, apache), (apache, gpl)):
                with self.subTest(replaced=name), self.assertRaisesRegex(ValueError, name):
                    check_plugin_licenses("package", {**files, name: files[other]}, slug)


if __name__ == "__main__":
    unittest.main()
