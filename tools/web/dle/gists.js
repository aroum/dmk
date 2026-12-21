"use strict";

const LayoutGists = (() => {
    const {t, tr} = typeof module === "undefined" ? LayoutI18n : require("./i18n.js");
    const api = "https://api.github.com/gists";
    const projectFile = "layout.dmk.json";
    const kleFile = "layout.kbd.json";
    const maxBytes = 4 * 1024 * 1024;
    const validId = (id) => typeof id === "string" && /^[\da-f]{5,64}$/i.test(id);

    function gistId(reference) {
        const input = reference.trim();
        if (validId(input)) return input;
        try {
            const url = new URL(input);
            if (url.protocol === "https:") {
                const parts = url.pathname.split("/").filter(Boolean);
                if (url.hostname === "gist.github.com" && parts.length <= 2 && validId(parts.at(-1))) return parts.at(-1);
                const fromKle = url.hash.match(/^#\/(?:gists|layouts)\/([\da-f]+)\/?$/i)?.[1];
                if (["www.keyboard-layout-editor.com", "keyboard-layout-editor.com"].includes(url.hostname) &&
                    validId(fromKle)) return fromKle;
            }
        } catch { /* Invalid URL, handled below. */ }
        throw Error(t("Введите ссылку или идентификатор GitHub Gist."));
    }

    function authUrl(path) {
        return new URL("auth/" + path, location.href);
    }

    async function request(url, options = {}) {
        const {method = "GET", data, signal} = options;
        const headers = {Accept: "application/json"};
        if (data) headers["Content-Type"] = "application/json";
        const response = await fetch(url, {method, headers, body: data ? JSON.stringify(data) : undefined,
            credentials: "same-origin", redirect: "error", signal});
        if (response.status === 401) throw Object.assign(Error(t("Войдите через GitHub, чтобы продолжить.")), {status: 401});
        if (!response.ok) throw Error(tr`Запрос к GitHub завершился ошибкой HTTP ${response.status}.`);
        return response.json();
    }

    async function status(signal) {
        if (location.protocol === "file:") return {available: false, user: null};
        try {
            const result = await request(authUrl("status"), {signal});
            return {available: result.available === true, user: typeof result.user === "string" ? result.user : null};
        } catch (error) {
            if (signal?.aborted) throw error;
            return {available: false, user: null};
        }
    }

    function login(mode) {
        const url = authUrl("login");
        url.searchParams.set("mode", mode);
        location.assign(url);
    }

    function logout(signal) {
        return request(authUrl("logout"), {method: "POST", signal});
    }

    function candidates(files) {
        return Object.keys(files || {}).filter((name) => /\.json$/i.test(name)).sort((a, b) => {
            const rank = (name) => name === projectFile ? 0 : name.endsWith(".kbd.json") ? 1 : 2;
            return rank(a) - rank(b);
        });
    }

    async function read(reference, authenticated, signal) {
        const id = gistId(reference);
        const gist = await request(authenticated ? authUrl("gists/" + id) : api + "/" + id, {signal});
        for (const name of candidates(gist.files)) {
            const file = gist.files[name];
            if (file.size > maxBytes) continue;
            let source = file.content;
            if (file.truncated) {
                const url = new URL(file.raw_url);
                if (url.origin !== "https://gist.githubusercontent.com") continue;
                const response = await fetch(url, {credentials: "omit", redirect: "error", signal});
                if (!response.ok || Number(response.headers.get("content-length")) > maxBytes) continue;
                source = await response.text();
                if (new TextEncoder().encode(source).length > maxBytes) continue;
            }
            if (typeof source !== "string") continue;
            try {
                const data = JSON.parse(source.replace(/^\uFEFF/, ""));
                if (data?.format === "dmk-layout" || Array.isArray(data) || data?.layouts) return source;
            } catch { /* Try the next JSON file. */ }
        }
        throw Error(t("В Gist нет поддерживаемого файла раскладки."));
    }

    async function recent(signal) {
        const items = await request(authUrl("gists"), {signal});
        return items.filter((item) => validId(item.id) &&
            candidates(item.files).some((name) => name.endsWith(".dmk.json") || name.endsWith(".kbd.json")))
            .map(({id, description}) => ({id, description}));
    }

    async function save({reference, name, project, kle, signal}) {
        const id = reference.trim() ? gistId(reference) : null;
        const files = {[projectFile]: {content: JSON.stringify(project, null, 2) + "\n"}};
        if (kle) files[kleFile] = {content: JSON.stringify(kle, null, 2) + "\n"};
        if (Object.values(files).some(({content}) => new TextEncoder().encode(content).length > maxBytes)) {
            throw Error(t("Размер файла раскладки превышает 4 МБ."));
        }
        const data = {description: name, files, ...(id ? {} : {public: false})};
        const saved = await request(authUrl(id ? "gists/" + id : "gists"), {method: id ? "PATCH" : "POST", data, signal});
        if (!validId(saved.id)) throw Error(t("GitHub не вернул идентификатор Gist."));
        return "https://gist.github.com/" + saved.id;
    }

    return {read, recent, save, status, login, logout};
})();

if (typeof module !== "undefined") module.exports = LayoutGists;
