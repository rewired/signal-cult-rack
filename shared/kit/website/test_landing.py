"""Run from shared with python -m unittest kit.website.test_landing."""
import json
import re
import unittest

from build_site import render_index
from kit.website import landing


class LandingTests(unittest.TestCase):
    def test_markdown(self):
        rendered = landing.credit_html("# Title\n\n- **Credit**\n- <script>test</script>")
        self.assertIn("<h1>Title</h1>", rendered)
        self.assertIn("<ul>", rendered)
        self.assertIn("<strong>Credit</strong>", rendered)
        self.assertNotIn("<script>", rendered)
        with self.assertRaises(ValueError):
            landing.credit_html("[outside](../private.md)")

    def test_dialogs_and_assets(self):
        registry = json.loads((landing.KIT / "docs/products.json").read_text("utf-8"))
        standalone = landing.render(
            "@@HEADER@@@@DOWNLOADS@@@@FOOTER@@", registry, home=True,
            navigation="", metadata=dict(title="", description="", image="", alt=""))
        self.assertNotIn("engine.js", standalone)
        self.assertNotIn('id="tour"', standalone)
        for combined in (True, False):
            docs = render_index(registry, combined=combined)
            self.assertEqual(docs.count("data-legal aria-haspopup"), 2)
            self.assertIn('id="license-reader"', docs)
            self.assertIn('id="tour"', docs)
            self.assertIn('data-content="tour-credits"', docs)
            self.assertIn('id="tour-credits"', docs)
            self.assertEqual(docs.count('data-credit-license aria-haspopup="dialog"'), 3)
            for page in [standalone, docs]:
                self.assertNotRegex(page, r"@@[A-Z_]+@@")
                self.assertEqual(page.count('id="combined"'), 1)
                self.assertEqual(page.count('id="detect-platform"'), 1)
                self.assertIn("downloads.showModal()", page)
                self.assertEqual(page.count("<a data-build="), 4)
            self.assertEqual(re.findall('href="([^"]+.vcvplugin)"', docs),
                             re.findall('href="([^"]+.vcvplugin)"', standalone))
