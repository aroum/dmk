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
        self.navigation = []
        self.in_site_nav = False

    def handle_starttag(self, tag, attrs):
        attrs = dict(attrs)
        if tag == "nav":
            self.in_site_nav = "site-nav" in attrs.get("class", "").split()
        if tag == "a" and self.in_site_nav:
            self.navigation.append((attrs["href"], attrs.get("aria-current") == "page"))
        if tag in {"script", "link", "img"}:
            url = attrs.get("href" if tag == "link" else "src")
            if url and url.startswith(("./", "../")):
                self.urls.append(url)

    def handle_endtag(self, tag):
        if tag == "nav":
            self.in_site_nav = False


class SiteTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(temp.cleanup)
        cls.site = Path(temp.name) / "dmk"
        subprocess.run([sys.executable, ROOT / "tools/web/site/build.py", cls.site], check=True)
        cls.sections = json.loads((cls.site / "docs/index.json").read_text())

    def test_shared_navigation_and_assets(self):
        pages = ("", "dia", "wizard", "dle", "docs")
        for page in pages:
            with self.subTest(page=page):
                directory = self.site / page
                html = (directory / "index.html").read_text()
                self.assertIn('<details class="site-switcher">', html)
                self.assertNotIn('<details class="site-switcher" open', html)
                assets = LocalAssets()
                assets.feed(html)
                self.assertEqual(assets.navigation, [
                    ("https://aroum.github.io/dmk/" + (route + "/" if route else ""), route == page)
                    for route in pages
                ])
                self.assertEqual(html.count('aria-current="page"'), 1)
                controls = ("siteSettings", "siteGitHub", "themeToggle", "siteLanguage")
                for control in controls:
                    self.assertEqual(html.count(f'id="{control}"'), 1)
                self.assertEqual(
                    [html.index(f'id="{control}"') for control in controls],
                    sorted(html.index(f'id="{control}"') for control in controls),
                )
                self.assertRegex(html, r'<header class="[^"]*site-header')
                if page == "wizard":
                    self.assertNotIn('id="btnDocsLink"', html)
                self.assertIn('href="https://github.com/aroum/dmk"', html)
                if page == "dia":
                    self.assertNotIn('data-tab="preferences"', html)
                    self.assertIn('<dialog id="diaPreferences"', html)
                    catalog = next(url for url in assets.urls if urlsplit(url).path == "../common/via-keycodes.js")
                    self.assertLess(html.index(f'src="{catalog}"'), html.index("const KEY_NAMES"))
                for url in assets.urls:
                    self.assertTrue((directory / urlsplit(url).path).is_file(), url)

    def test_dia_and_dle_load_shared_keycap_assets(self):
        for tool in ("dia", "dle"):
            html = (self.site / tool / "index.html").read_text()
            for asset in ("keycaps.css", "keycaps.js"):
                self.assertIn(f"../common/{asset}?", html)
                self.assertTrue((self.site / "common" / asset).is_file())

    def test_dle_snapshot_assets_survive_site_and_standalone_builds(self):
        html = (self.site / "dle" / "index.html").read_text()
        self.assertIn('id="snapshot-button"', html)
        for asset in ("theme-styles", "keycap-styles", "layout-styles"):
            self.assertIn(f'<link id="{asset}" rel="stylesheet"', html)
        with tempfile.TemporaryDirectory() as temp:
            subprocess.run([sys.executable, ROOT / "tools/web/build_standalone.py", temp], check=True)
            standalone = (Path(temp) / "dle.html").read_text()
        for asset in ("theme-styles", "keycap-styles", "layout-styles"):
            self.assertIn(f'<style id="{asset}">', standalone)
        self.assertIn('$("snapshot-button").onclick = () => saveLayerSnapshot()', standalone)
        self.assertIn('DmkKeycaps.applyView(board)', standalone)
        self.assertFalse((self.site / "dle" / "keycaps.html").exists())

    def test_home_and_docs_have_bilingual_content(self):
        home = (self.site / "index.html").read_text()
        copy = re.findall(r'<(?:h1|p) data-site-ru="([^"]+)">([^<]+)</(?:h1|p)>', home)
        self.assertGreaterEqual(len(copy), 3)
        for russian, english in copy:
            self.assertRegex(russian, r"[А-Яа-яЁё]")
            self.assertNotRegex(english, r"[А-Яа-яЁё]")
        core = {entry["id"]: entry for entry in self.sections[0]["docs"]}
        for path in ("README.md", "build.md", "vial.md"):
            self.assertEqual(core[f"docs/ru/{path}"]["lang"], "ru")
            self.assertEqual(core[f"docs/en/{path}"]["lang"], "en")
            self.assertRegex(core[f"docs/ru/{path}"]["text"], r"[А-Яа-яЁё]")

    def test_source_tools_link_to_published_pages(self):
        paths = {ROOT / path for path in ("tools/web/dia/index.html", "tools/web/wizard/index.html", "tools/web/dle/index.html")}
        for source in paths:
            with self.subTest(source=source):
                parser = LocalAssets()
                html = source.read_text()
                self.assertIn('<details class="local-site-switcher">', html)
                parser.feed(html)
                self.assertEqual({href for href, _ in parser.navigation}, {
                    "https://aroum.github.io/dmk/" + route for route in ("", "dia/", "dle/", "wizard/", "docs/")
                })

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
