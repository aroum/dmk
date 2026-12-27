"""Build standalone DIA and DLE HTML files from the local web sources."""

import argparse
from pathlib import Path
import re


WEB = Path(__file__).resolve().parent
ASSET = re.compile(
    r'<link(?P<style_id> id="[^"]+")? rel="stylesheet" href="(?P<css>\.{1,2}/[^"]+)">'
    r'|<script (?P<defer>defer )?src="(?P<js>\.{1,2}/[^"]+)"></script>'
)


def bundle(tool):
    source = WEB / tool / "index.html"
    deferred = []

    def inline_asset(match):
        stylesheet = match["css"]
        path = (source.parent / (stylesheet or match["js"])).resolve()
        text = path.read_text(encoding="utf-8")
        tag = "style" if stylesheet else "script"
        if re.search(rf"</{tag}\b", text, re.IGNORECASE):
            raise ValueError(f"{path} contains an HTML closing {tag} tag")
        attributes = match["style_id"] or ""
        inline = f"<{tag}{attributes}>\n{text}\n</{tag}>"
        if match["defer"]:
            deferred.append(inline)
            return ""
        return inline

    html = ASSET.sub(inline_asset, source.read_text(encoding="utf-8"))
    return html.replace("</body>", "\n".join(deferred + ["</body>"]), 1)


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("output", type=Path)
    output = cli.parse_args().output
    output.mkdir(parents=True, exist_ok=True)
    for tool in ("dia", "dle"):
        (output / f"{tool}.html").write_text(bundle(tool), encoding="utf-8")
