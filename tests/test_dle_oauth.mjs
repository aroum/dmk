import assert from "node:assert/strict";
import {createHash} from "node:crypto";
import {Readable} from "node:stream";
import test from "node:test";
import {createOAuthHandler} from "../tools/web/dle/oauth.mjs";

test("DLE signs in with GitHub using state and PKCE, then proxies Gist writes within the session", async (t) => {
    const upstream = [];
    const site = new URL("http://127.0.0.1:8080/dmk/");
    const url = (path) => new URL("dle/auth/" + path, site);
    const handler = createOAuthHandler({site, clientId: "test-client", clientSecret: "test-secret", fetchGitHub: async (target, options) => {
        upstream.push({target, options});
        if (target.endsWith("/access_token")) {
            return Response.json({scope: "gist", access_token: "mock-access"});
        }
        if (target.endsWith("/user")) return Response.json({login: "test-user"});
        return Response.json({id: "abcdef012345"});
    }});
    const call = async (path, options = {}) => {
        const request = Readable.from(options.body ? [Buffer.from(options.body)] : []);
        request.method = options.method || "GET";
        request.headers = Object.fromEntries(Object.entries(options.headers || {}).map(([name, value]) => [name.toLowerCase(), value]));
        const headers = new Headers();
        let response;
        const output = {
            setHeader(name, value) { headers.set(name, value); },
            writeHead(code, values) {
                this.code = code;
                for (const [name, value] of Object.entries(values)) {
                    for (const part of [value].flat()) headers.append(name, part);
                }
            },
            end(data) { response = new Response(data, {status: this.code, headers}); },
        };
        assert.equal(await handler(request, output, url(path)), true);
        return response;
    };
    assert.deepEqual(await (await call("status")).json(), {available: true, user: null});
    const start = await call("login?mode=save");
    assert.equal(start.status, 303);
    const form = new URL(start.headers.get("location"));
    const state = form.searchParams.get("state");
    const pending = start.headers.get("set-cookie").split(";")[0];
    assert.equal(form.origin, "https://github.com");
    assert.equal(form.searchParams.get("scope"), "gist");
    assert.equal(form.searchParams.get("redirect_uri"), url("callback").href);
    assert.equal(form.searchParams.get("code_challenge_method"), "S256");

    const mismatch = await call("callback?code=example&state=bad", {headers: {Cookie: pending}});
    assert.equal(mismatch.status, 400);
    assert.deepEqual(upstream, []);
    const completed = await call("callback?code=example&state=" + state, {headers: {Cookie: pending}});
    assert.equal(completed.status, 303);
    assert.equal(completed.headers.get("location"), new URL("dle/?gist=save", site).href);
    const [expired, access] = completed.headers.getSetCookie();
    assert.match(expired, /Max-Age=0/);
    assert.match(access, /HttpOnly; SameSite=Lax/);
    assert.ok(!access.includes("mock-access"));
    const verifier = upstream[0].options.body.get("code_verifier");
    assert.equal(createHash("sha256").update(verifier).digest("base64url"), form.searchParams.get("code_challenge"));

    const cookie = access.split(";")[0];
    assert.deepEqual(await (await call("status", {headers: {Cookie: cookie}})).json(), {available: true, user: "test-user"});
    const body = JSON.stringify({description: "layout", public: true, files: {
        "layout.dmk.json": {content: "{}"}, "unrelated.txt": {content: "discard"},
    }});
    const headers = {Cookie: cookie, "Content-Type": "application/json"};
    assert.equal((await call("gists", {method: "POST", headers: {...headers, Origin: "https://example.test"}, body})).status, 403);
    const created = await call("gists", {method: "POST", headers: {...headers, Origin: site.origin}, body});
    assert.deepEqual(await created.json(), {id: "abcdef012345"});
    assert.equal(upstream[2].options.headers.Authorization, "Bearer mock-access");
    assert.deepEqual(JSON.parse(upstream[2].options.body), {
        description: "layout", public: false, files: {"layout.dmk.json": {content: "{}"}},
    });
    const end = await call("logout", {method: "POST", headers: {...headers, Origin: site.origin}});
    assert.equal(end.status, 200);
    assert.equal((await call("gists", {headers})).status, 401);
});
