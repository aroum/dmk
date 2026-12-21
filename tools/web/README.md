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

Open [the local DLE](http://127.0.0.1:8080/dle/). The selected theme and the imported palette library are shared by all tools on that origin. Import a JSON palette from the gear menu on any page. When browsing the source pages over `file:`, their local navigation links carry the selected palette.

## Standalone HTML

Run `python3 tools/web/build_standalone.py dist` from the repository root to produce `dist/dia.html` and `dist/dle.html`. Each file embeds the CSS, scripts and data it needs. It can be opened directly from disk. DIA requires a browser with WebHID for hardware access. Importing Gists by URL requires internet access, and signing in to GitHub for Gist access requires the server described below.

On GitHub, run **Build standalone DIA and DLE** from **Actions** to download the two HTML files as separate artifacts.

## GitHub Gist sign-in

Register a dedicated [GitHub OAuth App](https://github.com/settings/applications/new). Use `http://127.0.0.1:8080/` as its homepage URL and `http://127.0.0.1:8080/dle/auth/callback` as its authorization callback. Configure `DMK_GITHUB_CLIENT_ID` and `DMK_GITHUB_CLIENT_SECRET` in the server environment and restart the local server. DLE requests the `gist` scope. GitHub handles sign-in and consent, and the server keeps the resulting access token in the session.

For a different address or deployment path, set `DMK_WEB_URL` to the site URL, including its path, and register the corresponding `dle/auth/callback` URL. The server binds to loopback by default. When running behind a reverse proxy, use the public HTTPS address for `DMK_WEB_URL` and set `DMK_WEB_PORT` to the local listener port. Serve the tools and the OAuth endpoints on the same origin. Static GitHub Pages supports opening Gists by link. Saving and listing your Gists require the OAuth server.
