import {createHash, randomBytes} from "node:crypto";

const github = "https://github.com/login/oauth/";
const api = "https://api.github.com";
const fileNames = ["layout.dmk.json", "layout.kbd.json"];
const fileLimit = 4 * 1024 * 1024;
const stateSeconds = 600;
const sessionSeconds = 8 * 60 * 60;
const idPattern = /^[\da-f]{5,64}$/i;
const random = () => randomBytes(32).toString("base64url");

class RequestError extends Error {
    constructor(status) {
        super(String(status));
        this.status = status;
    }
}

function json(response, status, data, headers = {}) {
    response.writeHead(status, {"Content-Type": "application/json; charset=utf-8", ...headers});
    response.end(JSON.stringify(data));
}

function redirect(response, location, headers = {}) {
    response.writeHead(303, {Location: location, ...headers});
    response.end();
}

async function body(request) {
    if (!/^application\/json(?:;|$)/i.test(request.headers["content-type"] || "")) {
        throw new RequestError(415);
    }
    const chunks = [];
    let size = 0;
    for await (const chunk of request.iterator({destroyOnReturn: false})) {
        size += chunk.length;
        if (size > 10 * 1024 * 1024) {
            request.resume();
            throw new RequestError(413);
        }
        chunks.push(chunk);
    }
    try { return JSON.parse(Buffer.concat(chunks).toString("utf8")); } catch {
        throw new RequestError(400);
    }
}

function gistBody(value, creating) {
    if (!value?.files) throw new RequestError(400);
    const files = {};
    for (const name of fileNames) {
        const input = value.files[name];
        if (!input) continue;
        if (typeof input.content !== "string" || Buffer.byteLength(input.content) > fileLimit) {
            throw new RequestError(413);
        }
        files[name] = {content: input.content};
    }
    if (!files[fileNames[0]]) throw new RequestError(400);
    return {description: String(value.description || "").slice(0, 160), files, ...(creating ? {public: false} : {})};
}

export function createOAuthHandler({site, clientId, clientSecret, fetchGitHub = fetch}) {
    const enabled = Boolean(clientId && clientSecret);
    const dle = new URL("dle/", site);
    const auth = new URL("auth/", dle);
    const callback = new URL("callback", auth).href;
    const pending = new Map();
    const sessions = new Map();
    const pendingCookie = "dmk_oauth_state";
    const sessionCookie = "dmk_oauth_session";

    function cookie(name, value, maxAge) {
        return `${name}=${value}; Path=${auth.pathname}; HttpOnly; SameSite=Lax; Max-Age=${maxAge}` +
            (auth.protocol === "https:" ? "; Secure" : "");
    }

    function readCookie(request, name) {
        return request.headers.cookie?.split(/;\s*/).find((item) => item.startsWith(name + "="))?.slice(name.length + 1);
    }

    function purge(map, now) {
        for (const [id, entry] of map) {
            if (entry.expires <= now) map.delete(id);
        }
    }

    async function githubApi(path, token, options = {}) {
        const headers = {Authorization: "Bearer " + token, Accept: "application/vnd.github+json",
            "X-GitHub-Api-Version": "2022-11-28", "User-Agent": "DMK-DLE"};
        if (options.body) headers["Content-Type"] = "application/json";
        const response = await fetchGitHub(api + path, {...options, headers, redirect: "error", signal: AbortSignal.timeout(15000)});
        if (!response.ok) throw new RequestError(response.status);
        return response.json();
    }

    return async function handleOAuth(request, response, url) {
        if (!url.pathname.startsWith(auth.pathname)) return false;
        response.setHeader("Cache-Control", "no-store");
        response.setHeader("Referrer-Policy", "no-referrer");
        const path = url.pathname.slice(auth.pathname.length);
        const method = request.method;
        const now = Date.now();
        purge(pending, now);
        purge(sessions, now);
        const sessionId = readCookie(request, sessionCookie);
        const session = sessions.get(sessionId);
        if (method === "GET" && path === "status") {
            json(response, 200, {available: enabled, user: session?.login ?? null});
            return true;
        }
        if (!enabled) {
            json(response, 503, {error: "oauth_unavailable"});
            return true;
        }
        try {
            if (method === "GET" && path === "login") {
                if (pending.size >= 1000) throw new RequestError(503);
                pending.delete(readCookie(request, pendingCookie));
                const state = random();
                const verifier = random();
                const mode = url.searchParams.get("mode") === "save" ? "save" : "load";
                pending.set(state, {verifier, mode, expires: now + stateSeconds * 1000});
                const authorize = new URL("authorize", github);
                authorize.search = new URLSearchParams({client_id: clientId, redirect_uri: callback, scope: "gist",
                    state, code_challenge: createHash("sha256").update(verifier).digest("base64url"), code_challenge_method: "S256"});
                redirect(response, authorize.href, {"Set-Cookie": cookie(pendingCookie, state, stateSeconds)});
            } else if (method === "GET" && path === "callback") {
                const state = url.searchParams.get("state");
                const code = url.searchParams.get("code");
                const transaction = pending.get(state);
                if (!transaction || state !== readCookie(request, pendingCookie)) throw new RequestError(400);
                pending.delete(state);
                const back = new URL(dle);
                back.searchParams.set("gist", transaction.mode);
                const expired = cookie(pendingCookie, "", 0);
                if (!code || url.searchParams.has("error")) {
                    back.searchParams.set("github", "cancelled");
                    redirect(response, back.href, {"Set-Cookie": expired});
                    return true;
                }
                try {
                    const exchange = await fetchGitHub(github + "access_token", {
                        method: "POST", headers: {Accept: "application/json"},
                        body: new URLSearchParams({client_id: clientId, client_secret: clientSecret, code,
                            redirect_uri: callback, code_verifier: transaction.verifier}),
                        redirect: "error", signal: AbortSignal.timeout(15000),
                    });
                    const details = exchange.ok ? await exchange.json() : {};
                    if (!details.access_token || !String(details.scope).split(/[\s,]+/).includes("gist")) {
                        throw new RequestError(403);
                    }
                    const user = await githubApi("/user", details.access_token);
                    if (typeof user.login !== "string" || sessions.size >= 1000) throw new RequestError(503);
                    const id = random();
                    const ttl = Math.min(Number(details.expires_in) || sessionSeconds, sessionSeconds);
                    sessions.delete(sessionId);
                    sessions.set(id, {login: user.login, token: details.access_token, expires: now + ttl * 1000});
                    redirect(response, back.href, {"Set-Cookie": [expired, cookie(sessionCookie, id, ttl)]});
                } catch {
                    back.searchParams.set("github", "failed");
                    redirect(response, back.href, {"Set-Cookie": expired});
                }
            } else {
                if (!session) throw new RequestError(401);
                if (method !== "GET" && request.headers.origin !== site.origin) throw new RequestError(403);
                const [route, id, extra] = path.split("/");
                if (method === "POST" && path === "logout") {
                    sessions.delete(sessionId);
                    json(response, 200, {user: null}, {"Set-Cookie": cookie(sessionCookie, "", 0)});
                } else if (route === "gists" && !extra && (id === undefined || idPattern.test(id))) {
                    if (method === "GET") {
                        json(response, 200, await githubApi(id ? "/gists/" + id : "/gists?per_page=100", session.token));
                    } else if (method === (id ? "PATCH" : "POST")) {
                        const payload = gistBody(await body(request), !id);
                        const saved = await githubApi(id ? "/gists/" + id : "/gists", session.token,
                            {method, body: JSON.stringify(payload)});
                        json(response, 200, {id: saved.id});
                    } else throw new RequestError(405);
                } else throw new RequestError(404);
            }
        } catch (error) {
            const status = error instanceof RequestError ? error.status : 502;
            if (status === 401) sessions.delete(sessionId);
            json(response, status, {error: "github_request_failed"});
        }
        return true;
    };
}
