import json
from html.parser import HTMLParser
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import unittest
from urllib.parse import parse_qs, urlsplit


ROOT = Path(__file__).resolve().parents[2]


class LocalAssets(HTMLParser):
    def __init__(self):
        super().__init__()
        self.urls = []

    def handle_starttag(self, tag, attrs):
        if tag in {"script", "link", "img"}:
            url = dict(attrs).get("href" if tag == "link" else "src")
            if url and url.startswith(("./", "../")):
                self.urls.append(url)


class SiteTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(temp.cleanup)
        cls.site = Path(temp.name) / "dmk"
        subprocess.run([sys.executable, ROOT / "tools/site/build.py", cls.site], check=True)
        cls.sections = json.loads((cls.site / "docs/index.json").read_text())

    def test_shared_navigation_and_assets(self):
        for page in ("", "dia", "wizard", "docs"):
            with self.subTest(page=page):
                directory = self.site / page
                html = (directory / "index.html").read_text()
                prefix = "../" if page else "./"
                for route in ("", "dia/", "wizard/", "docs/"):
                    self.assertIn(f'href="{prefix}{route}"', html)
                self.assertEqual(html.count('aria-current="page"'), 1)
                self.assertIn('id="themeToggle"', html)
                self.assertRegex(html, r'<header class="[^"]*site-header')
                if page == "wizard":
                    self.assertNotIn('id="btnDocsLink"', html)
                self.assertIn('href="https://github.com/aroum/dmk"', html)
                assets = LocalAssets()
                assets.feed(html)
                for url in assets.urls:
                    self.assertTrue((directory / urlsplit(url).path).is_file(), url)

    def test_vial_guide_preserves_nested_code_and_hides_navigation(self):
        docs = {doc["id"]: doc for doc in self.sections[0]["docs"]}
        for language in ("en", "ru"):
            guide = docs[f"docs/{language}/vial.md"]
            self.assertIn("VIA / DIA / Vial", guide["title"])
            self.assertNotIn("Language:", guide["html"])
            self.assertNotIn("Navigation:", guide["html"])
            self.assertNotIn("Documentation / Документация:", guide["html"])
            self.assertRegex(guide["html"], r'<aside[^>]*markdown-alert-important[^>]*>[\s\S]*?<pre><span></span><code><span class="cp">#define VIAL')
            self.assertNotRegex(guide["html"], r"<h[1-6][^>]*>define VIAL")
        self.assertEqual(docs["docs/en/build.md"]["title"], "Build")

    def test_core_and_every_keyboard_are_indexed(self):
        core, keyboards = self.sections
        self.assertEqual((core["title"], keyboards["title"]), ("Core", "Keyboards"))
        self.assertTrue(any(doc["lang"] == "ru" for doc in core["docs"]))
        self.assertEqual(
            {board["docs"][0]["id"].split("/")[1] for board in keyboards["groups"]},
            {config.parent.name for config in ROOT.glob("keyboards/*/config.h")},
        )
        docs = core["docs"] + [doc for board in keyboards["groups"] for doc in board["docs"]]
        ids = {doc["id"] for doc in docs}
        self.assertEqual(len(ids), len(docs))
        for doc in docs:
            self.assertTrue(doc["text"].strip(), doc["id"])
            for href in re.findall(r'href="(\?page=[^"]+)"', doc["html"]):
                self.assertIn(parse_qs(urlsplit(href).query)["page"][0], ids)
        studio = next(doc for doc in docs if doc["id"] == "keyboards/hhkb_studio/docs/en/via.md")
        self.assertIn("Hold-Tap", studio["text"])


if __name__ == "__main__":
    unittest.main()
