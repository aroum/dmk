"""Build the GitHub Pages artifact from DMK's tools and Markdown sources."""

import argparse
from hashlib import sha256
from html import escape
from html.parser import HTMLParser
import json
from pathlib import Path
import re
from xml.etree.ElementTree import Element
from shutil import copy2, copytree
from urllib.parse import quote, unquote, urlencode, urlsplit

import markdown
from markdown.extensions import Extension
from markdown.extensions.toc import slugify_unicode
from markdown.treeprocessors import Treeprocessor


ROOT = Path(__file__).resolve().parents[2]
TEMPLATES = Path(__file__).resolve().parent
REPO = "https://github.com/aroum/dmk"
PAGES = ("DMK", "DIA", "Wizard", "Docs")
BOARD_NAMES = {"hhkb_pro": "HHKB Pro", "hhkb_studio": "HHKB Studio",
               "le_capybara": "Le Capybara", "promicro_test": "Pro Micro Test"}
IMAGE_EXTENSIONS = {".gif", ".jpg", ".jpeg", ".png", ".svg", ".webp"}


def inject_shell(html, page):
    prefix = "./" if page == "DMK" else "../"
    items = []
    for label in PAGES:
        path = "" if label == "DMK" else f"{label.lower()}/"
        current = ' aria-current="page"' if label == page else ""
        items.append(f'<li><a href="{prefix}{path}"{current}>{label}</a></li>')
    nav = (
        '<details class="site-switcher"><summary aria-label="Switch DMK page">'
        f'{page}<svg viewBox="0 0 16 16" fill="none" stroke="currentColor" '
        'stroke-width="1.7" aria-hidden="true"><path d="m4 6 4 4 4-4"/></svg>'
        '</summary><nav aria-label="DMK pages"><ul>'
        + "".join(items) + '</ul></nav></details>'
    )
    head = (f'<link rel="stylesheet" href="{prefix}site/site.css">\n'
            f'<script src="{prefix}site/site.js" defer></script>')
    actions = (TEMPLATES / "actions.html").read_text()
    if page in {"Docs", "Wizard"}:
        icon = re.search(r"globe: `([^`]+)`", (ROOT / "tools/editor/js/i18n.js").read_text())[1]
        control = ('id="docsLanguage"' if page == "Docs" else
                   'id="btnLangToggle" onclick="toggleLanguage()"')
        button = (f'<button class="site-icon site-language" {control} type="button" '
                  'aria-label="Switch language">' + icon + '<span>EN</span></button>')
        actions = actions.replace('<div class="site-actions">', '<div class="site-actions">' + button, 1)
    html = html.replace("<!-- site-head -->", head)
    for key, markup in (("nav", nav), ("actions", actions)):
        html = html.replace(f"<!-- site-{key} -->", markup)
        html = re.sub(f"<!-- site-{key}-start -->.*?<!-- site-{key}-end -->",
                      lambda _: markup, html, flags=re.DOTALL)
    scripts = {
        "Docs": {"../site/docs.js": TEMPLATES / "docs.js"},
        "Wizard": {f"./js/{name}": ROOT / "tools/editor/js" / name
                   for name in ("i18n.js", "wizard_app.js")},
    }
    assets = {f"{prefix}site/{name}": TEMPLATES / name for name in ("site.css", "site.js")}
    assets.update(scripts.get(page, {}))
    for url, source in assets.items():
        version = sha256(source.read_bytes()).hexdigest()[:12]
        html = html.replace(f'"{url}"', f'"{url}?v={version}"')
    return html


def markdown_paths():
    core = sorted(ROOT.glob("docs/*/*.md"))
    boards = {}
    for config in sorted(ROOT.glob("keyboards/*/config.h")):
        directory = config.parent
        docs = list(directory.glob("README*.md")) + list(directory.glob("docs/**/*.md"))
        boards[directory] = sorted(docs, key=lambda path: (
            "_ru" in path.stem or "ru" in path.relative_to(directory).parts,
            not path.stem.startswith("README"), path,
        ))
    return core, boards


class Links(Treeprocessor):
    def __init__(self, parser, source, document_paths, output):
        super().__init__(parser)
        self.source, self.document_paths, self.output = source, document_paths, output

    def run(self, tree):
        header_labels = {"Language / Язык:", "Язык / Language:", "Language:", "Язык:",
                         "Documentation / Документация:", "Documentation:", "Документация:",
                         "Навигация / Navigation:"}
        removed_header = False
        for block in list(tree):
            if block.tag == "h2":
                break
            label = block.find("strong") if block.tag == "p" else None
            if label is not None and label.text in header_labels:
                tree.remove(block)
                removed_header = True
            elif removed_header:
                if block.tag == "hr":
                    tree.remove(block)
                removed_header = False
        heading = tree.find("h1")
        self.title = "".join(heading.itertext()).strip() if heading is not None else None
        for quote_block in list(tree.iter("blockquote")):
            paragraph = quote_block.find("p")
            if paragraph is None:
                continue
            alert = re.match(r"^\[!(NOTE|TIP|IMPORTANT|WARNING|CAUTION)\]\s*", paragraph.text or "")
            if alert is None:
                continue
            kind = alert[1].lower()
            paragraph.text = paragraph.text[alert.end():]
            quote_block.tag = "aside"
            quote_block.set("class", f"markdown-alert markdown-alert-{kind}")
            title = Element("p", {"class": "markdown-alert-title"})
            title.text = kind.title()
            quote_block.insert(0, title)
        for element in tree.iter():
            if element.tag not in {"a", "img"}:
                continue
            attr = "href" if element.tag == "a" else "src"
            url = element.get(attr, "")
            for tool, source in (("dia", "dia.html"), ("wizard", "editor/wizard.html")):
                if url == f"https://htmlpreview.github.io/?{REPO}/blob/main/tools/{source}":
                    element.set(attr, f"../{tool}/")
                    break
            parts = urlsplit(url)
            if parts.scheme and parts.scheme not in {"http", "https", "mailto"}:
                element.attrib.pop(attr, None)
            if parts.scheme or parts.netloc or not parts.path or parts.path.startswith("/"):
                continue
            target = (self.source.parent / unquote(parts.path)).resolve()
            if not target.is_relative_to(ROOT):
                continue
            relative = quote(target.relative_to(ROOT).as_posix())
            fragment = "#" + parts.fragment if parts.fragment else ""
            if target in self.document_paths:
                url = "?" + urlencode({"page": target.relative_to(ROOT).as_posix()})
            elif target.name == "dia.html" and target.parent == ROOT / "tools":
                url = "../dia/"
            elif target == ROOT / "tools/editor/wizard.html":
                url = "../wizard/"
            elif target.suffix.lower() in IMAGE_EXTENSIONS and target.is_file():
                destination = self.output / "assets" / target.relative_to(ROOT)
                destination.parent.mkdir(parents=True, exist_ok=True)
                copy2(target, destination)
                url = "../assets/" + relative
            else:
                branch_path = "tree" if target.is_dir() else "blob"
                url = f"{REPO}/{branch_path}/main/{relative}"
            element.set(attr, url + fragment)


class SiteLinks(Extension):
    def __init__(self, source, paths, output):
        super().__init__()
        self.source, self.paths, self.output = source, paths, output

    def extendMarkdown(self, parser):
        parser.treeprocessors.register(Links(parser, self.source, self.paths, self.output), "site-links", 0)


class PlainText(HTMLParser):
    def __init__(self):
        super().__init__()
        self.chunks = []

    def handle_data(self, data):
        self.chunks.append(data.strip())


def entry(source, output, paths):
    relative = source.relative_to(ROOT).as_posix()
    language = "ru" if "ru" in source.parts or source.stem.endswith("_ru") else "en"
    text = source.read_text()
    parser = markdown.Markdown(extensions=["extra", "pymdownx.highlight", "pymdownx.superfences", "toc",
                                           SiteLinks(source, paths, output)],
                               extension_configs={"toc": {"slugify": slugify_unicode},
                                                  "pymdownx.highlight": {"guess_lang": False}})
    html = parser.convert(text)
    title = parser.treeprocessors["site-links"].title or source.stem.replace("-", " ").title()
    plain = PlainText()
    plain.feed(html)
    return {"id": relative, "title": title, "lang": language, "html": html,
            "text": " ".join(filter(None, plain.chunks))}


def build(output):
    output.mkdir(parents=True, exist_ok=True)
    site = output / "site"
    site.mkdir(exist_ok=True)
    for name in ("site.css", "site.js", "docs.js"):
        copy2(TEMPLATES / name, site / name)
    copy2(ROOT / "logo.png", site / "logo.png")
    for page, source in zip(PAGES, (TEMPLATES / "home.html", ROOT / "tools/dia.html",
                                    ROOT / "tools/editor/wizard.html", TEMPLATES / "docs.html")):
        directory = output if page == "DMK" else output / page.lower()
        directory.mkdir(exist_ok=True)
        (directory / "index.html").write_text(inject_shell(source.read_text(), page))
    for asset_dir in ("css", "js"):
        copytree(ROOT / "tools/editor" / asset_dir, output / "wizard" / asset_dir, dirs_exist_ok=True)

    core, boards = markdown_paths()
    paths = set(core).union(*boards.values())
    core.sort(key=lambda path: ("ru" in path.parts, path.name != "README.md", path))
    sections = [{"title": "Core", "docs": [entry(path, output, paths) for path in core]}]
    keyboards = []
    for directory, docs in boards.items():
        name = BOARD_NAMES.get(directory.name, directory.name.replace("_", " ").title())
        entries = [entry(path, output, paths) for path in docs]
        if not entries:
            config = directory.relative_to(ROOT).as_posix() + "/config.h"
            entries.append({"id": config, "title": "Configuration", "lang": "en",
                            "text": f"{name} firmware configuration",
                            "html": (f"<h1>{escape(name)}</h1>"
                                     f'<p><a href="{REPO}/blob/main/{quote(config)}">View config.h on GitHub</a></p>')})
        keyboards.append({"title": name, "docs": entries})
    sections.append({"title": "Keyboards", "groups": keyboards})
    (output / "docs/index.json").write_text(json.dumps(sections, ensure_ascii=False))


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("output", type=Path)
    build(cli.parse_args().output.resolve())
