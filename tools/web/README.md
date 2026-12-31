# DMK web tools

| Directory | Tool |
| --- | --- |
| [dia](dia/) | DIA keyboard configurator |
| [dle](dle/) | DLE layout editor |
| [wizard](wizard/) | DMK Config Wizard |
| [docs](docs/) | Documentation page |
| [dmk](dmk/) | Site home |
| [common](common/) | Shared theme, keycodes and toolbar styles |
| [site](site/) | Site navigation, build and server |

## Local site

From the repository root:

```sh
python3 -m pip install -r tools/web/site/requirements.txt
python3 tools/web/site/build.py build/web
node tools/web/site/serve.mjs build/web
```

Open [the local DLE](http://127.0.0.1:8080/dle/). Tools served from the same origin share the selected theme, appearance mode and imported themes. The gear menu includes Midnight, Graphite and Gruvbox and imports and exports theme files. The Gruvbox palettes use colors from the [Gruvbox project](https://github.com/morhetz/gruvbox). A theme JSON contains both palettes:

```json
{
  "name": "Ocean",
  "light": {"base": "light", "colors": {"accent": "#18559a"}},
  "dark": {"base": "midnight", "colors": {"accent": "#9dcfff"}}
}
```

Each palette inherits its base colors. Use `midnight` or `graphite` as the dark base. The tool switcher links to the published GitHub Pages site.

DLE derives keycap role colors from the active palette. Set `key-modifier`, `key-layer`, `key-dance`, or `key-macro` to override individual roles in a theme.

## Standalone HTML

Run `python3 tools/web/build_standalone.py dist` from the repository root to produce `dist/dia.html` and `dist/dle.html`. Each file embeds the CSS, scripts and data it needs. It can be opened directly from disk. DIA requires a browser with WebHID for hardware access.

On GitHub, run **Build standalone DIA and DLE** from **Actions** to download the two HTML files as separate artifacts.
