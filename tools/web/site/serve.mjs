import {createServer} from "node:http";
import {createReadStream} from "node:fs";
import {realpath, stat} from "node:fs/promises";
import {extname, resolve, sep} from "node:path";
import {pipeline} from "node:stream/promises";
import {createOAuthHandler} from "../dle/oauth.mjs";

const source = resolve(process.argv[2] || "_site");
const root = await realpath(source);
const site = new URL(process.env.DMK_WEB_URL || "http://127.0.0.1:8080/");
if (!["http:", "https:"].includes(site.protocol) || site.search || site.hash || site.username || site.password) {
    throw Error("DMK_WEB_URL must be an HTTP(S) URL with a path and no credentials, query, or fragment.");
}
if (site.protocol === "http:" && !["localhost", "127.0.0.1", "[::1]"].includes(site.hostname)) {
    throw Error("Use HTTPS for OAuth on non-loopback origins.");
}
if (!site.pathname.endsWith("/")) site.pathname += "/";
const port = Number(process.env.DMK_WEB_PORT || site.port || (site.protocol === "https:" ? 443 : 80));
const host = process.env.DMK_WEB_HOST || "127.0.0.1";
const handleOAuth = createOAuthHandler({site, clientId: process.env.DMK_GITHUB_CLIENT_ID,
    clientSecret: process.env.DMK_GITHUB_CLIENT_SECRET});
const types = {".html": "text/html; charset=utf-8", ".css": "text/css; charset=utf-8",
    ".js": "text/javascript; charset=utf-8", ".json": "application/json; charset=utf-8",
    ".png": "image/png", ".jpg": "image/jpeg", ".jpeg": "image/jpeg", ".svg": "image/svg+xml",
    ".webp": "image/webp", ".gif": "image/gif"};

const server = createServer(async (request, response) => {
    response.setHeader("X-Content-Type-Options", "nosniff");
    try {
        const url = new URL(request.url, site);
        if (await handleOAuth(request, response, url)) return;
        if (!["GET", "HEAD"].includes(request.method)) {
            response.writeHead(405, {Allow: "GET, HEAD"}).end();
            return;
        }
        if (!url.pathname.startsWith(site.pathname)) {
            response.writeHead(302, {Location: site.pathname}).end();
            return;
        }
        const relative = decodeURIComponent(url.pathname.slice(site.pathname.length));
        let path = await realpath(resolve(root, relative));
        if (path !== root && !path.startsWith(root + sep)) {
            response.writeHead(404).end();
            return;
        }
        let info = await stat(path);
        if (info.isDirectory()) {
            if (!url.pathname.endsWith("/")) {
                response.writeHead(308, {Location: url.pathname + "/" + url.search}).end();
                return;
            }
            path = await realpath(resolve(path, "index.html"));
            info = await stat(path);
        }
        if (!info.isFile() || !path.startsWith(root + sep)) {
            response.writeHead(404).end();
            return;
        }
        response.writeHead(200, {"Content-Type": types[extname(path)] || "application/octet-stream",
            "Content-Length": info.size, "Cache-Control": "no-cache"});
        if (request.method === "HEAD") response.end();
        else await pipeline(createReadStream(path), response);
    } catch (error) {
        if (!response.headersSent) response.writeHead(error.code === "ENOENT" ? 404 : 400).end();
        else response.destroy();
    }
});
server.listen(port, host, () => process.stdout.write("DMK Web: " + site.href + "\n"));
