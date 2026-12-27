from html.parser import HTMLParser
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]


class Resources(HTMLParser):
    def __init__(self):
        super().__init__()
        self.external = []
        self.links = []

    def handle_starttag(self, tag, attrs):
        attrs = dict(attrs)
        if tag == "a":
            self.links.append(attrs.get("href", ""))
        url = attrs.get("href" if tag == "link" else "src")
        if url and tag != "a" and not url.startswith("data:"):
            self.external.append(url)


class StandaloneTests(unittest.TestCase):
    def test_build_embeds_styles_scripts_and_keeps_navigation(self):
        with tempfile.TemporaryDirectory() as output:
            subprocess.run([sys.executable, ROOT / "tools/web/build_standalone.py", output], check=True)
            for name in ("dia", "dle"):
                with self.subTest(tool=name):
                    html = (Path(output) / f"{name}.html").read_text(encoding="utf-8")
                    resources = Resources()
                    resources.feed(html)
                    self.assertEqual(resources.external, [])
                    self.assertFalse(any(href.startswith(".") for href in resources.links))
                    self.assertIn(f'href="https://aroum.github.io/dmk/{name}/" aria-current="page"', html)
                    self.assertIn("https://aroum.github.io/dmk/wizard/", resources.links)
                    self.assertEqual(html.count("const DmkTheme ="), 1)
                    self.assertIn("--site-control-height: 34px", html)

            dia = (Path(output) / "dia.html").read_text(encoding="utf-8")
            self.assertIn('id="lzmaDecoderScript"', dia)
            self.assertIn('id="xzDecoderScript"', dia)
            self.assertLess(dia.index("const DmkTheme ="), dia.index("DmkTheme.connect("))

            dle = (Path(output) / "dle.html").read_text(encoding="utf-8")
            self.assertIn('<style id="layout-styles">', dle)
            self.assertIn("--zoom-control-size: 32px", dle)
            for filename in ("i18n.js", "model.js", "templates.js", "studio.js"):
                script = (ROOT / "tools/web/dle" / filename).read_text(encoding="utf-8")
                self.assertGreater(dle.index(script), dle.index('id="app"'))
