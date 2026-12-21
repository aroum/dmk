"use strict";

const DmkTheme = (() => {
    const storageKey = "dmk-web-theme";
    const libraryKey = "dmk-web-theme-library";
    const parameter = "dmk-theme";
    const maxThemeSize = 16384;
    const bases = ["midnight", "graphite", "light"];
    const properties = [
        "bg", "panel", "panel-2", "border", "text", "muted", "accent", "accent-text", "accent-2",
        "warn", "danger", "ok", "stage", "dot", "key", "key-line", "key-shadow",
    ];
    const fallback = {base: "midnight", colors: {}};
    const aliases = {page: "bg", line: "border", soft: "panel-2"};
    let active;
    let library;
    let refreshUI;

    function stored(key) {
        try { return localStorage.getItem(key); } catch { return null; }
    }

    function store(key, value) {
        try { localStorage.setItem(key, JSON.stringify(value)); } catch {}
    }

    function json(text) {
        try { return JSON.parse(text); } catch { return null; }
    }

    function normalize(value) {
        if (!bases.includes(value?.base)) return null;
        const colors = {};
        for (const name of properties) {
            const color = value.colors?.[name];
            if (typeof color === "string" && /^#(?:[\da-f]{3}|[\da-f]{6})$/i.test(color)) colors[name] = color;
        }
        const name = typeof value.name === "string" ? value.name.trim().slice(0, 64) : "";
        return {base: value.base, colors, ...(name ? {name} : {})};
    }

    function parse(value, defaultName = "Custom theme") {
        if (!value || typeof value !== "object" || Array.isArray(value)) return null;
        const base = value.base === "paper" ? "light" : value.base ?? "midnight";
        const name = typeof value.name === "string" ? value.name.trim() : defaultName;
        const colors = Object.fromEntries(Object.entries(value.colors ?? value).map(([key, color]) => {
            const property = key.replace(/^--/, "");
            return [Object.hasOwn(aliases, property) ? aliases[property] : property, color];
        }));
        const theme = normalize({base, name, colors});
        if (!theme || !name || name.length > 64 || !Object.keys(theme.colors).length) return null;
        return theme;
    }

    const id = (theme) => theme.name ? `custom:${theme.name}` : theme.base;

    // Some browsers isolate file:// localStorage by document, so carry the
    // validated palette on links between standalone files.
    function fileLinks(theme) {
        if (typeof location === "undefined" || location.protocol !== "file:" || !theme) return;
        for (const link of document.querySelectorAll(".site-nav a")) {
            const url = new URL(link.href);
            if (url.protocol !== "file:") continue;
            url.searchParams.set(parameter, JSON.stringify(theme));
            link.href = url.href;
        }
    }

    function write(value) {
        const theme = normalize(value);
        if (!theme) return;
        store(storageKey, theme);
        fileLinks(theme);
    }

    function read() {
        if (typeof location !== "undefined" && location.protocol === "file:") {
            const url = new URL(location.href);
            const incoming = normalize(json(url.searchParams.get(parameter)));
            if (incoming && !read.consumed) {
                read.consumed = true;
                url.searchParams.delete(parameter);
                try { history.replaceState(history.state, "", url); } catch {}
                write(incoming);
                return incoming;
            }
        }
        return normalize(json(stored(storageKey)));
    }

    function paint(value, root = document.documentElement) {
        const theme = normalize(value);
        if (!theme) return;
        root.dataset.theme = theme.base;
        for (const name of properties) {
            if (Object.hasOwn(theme.colors, name)) root.style.setProperty("--" + name, theme.colors[name]);
            else root.style.removeProperty("--" + name);
        }
    }

    function loadLibrary() {
        const saved = json(stored(libraryKey));
        if (Array.isArray(saved)) return saved.map(normalize).filter((theme) => theme?.name);
        const layout = json(stored("dmk-layout-studio-v1"));
        const diaThemes = json(stored("dia-themes"));
        const previous = [...(Array.isArray(diaThemes) ? diaThemes : []),
            ...(Array.isArray(layout?.customThemes) ? layout.customThemes : [])];
        const migrated = previous.map((item) => parse(item)).filter(Boolean);
        const themes = [...new Map(migrated.map((item) => [item.name, item])).values()];
        store(libraryKey, themes);
        return themes;
    }

    function legacyTheme() {
        const dia = stored("dia-theme");
        const old = json(stored("dmk-layout-studio-v1"))?.theme;
        const site = stored("dmk-site-theme") || stored("dmk_theme");
        if (bases.includes(dia)) return {base: dia, colors: {}};
        return list().find((item) => id(item) === dia) ||
            normalize(old) || parse(old) ||
            (site === "light" || site === "dark" ? {base: site === "light" ? "light" : "midnight", colors: {}} : null);
    }

    function list() {
        library ??= loadLibrary();
        return library.slice();
    }

    function saveLibrary(themes) {
        library = themes;
        store(libraryKey, library);
    }

    function refresh(theme) {
        active = theme;
        paint(active);
        fileLinks(active);
        refreshUI(active);
    }

    function select(value) {
        const theme = list().find((item) => id(item) === value) || normalize({base: value});
        if (!theme) return;
        write(theme);
        refresh(theme);
    }

    function toggle() {
        select(active.base === "light" ? "midnight" : "light");
    }

    function add(theme) {
        if (stored(libraryKey)) library = loadLibrary();
        saveLibrary([...list().filter((item) => item.name !== theme.name), theme]);
        select(id(theme));
    }

    function remove() {
        if (!active.name) return;
        if (stored(libraryKey)) library = loadLibrary();
        saveLibrary(list().filter((item) => item.name !== active.name));
        select(active.base);
    }

    function parseText(text, defaultName) {
        return text.length > maxThemeSize ? null : parse(json(text.replace(/^\uFEFF/, "")), defaultName);
    }

    async function readFile(file, defaultName) {
        return file.size > maxThemeSize ? null : parseText(await file.text(), defaultName);
    }

    function connect(apply) {
        refreshUI = apply;
        const saved = read();
        const initial = saved || legacyTheme() || fallback;
        if (initial.name && !list().some((theme) => id(theme) === id(initial))) {
            saveLibrary([...list(), initial]);
        }
        if (!saved && initial !== fallback) write(initial);
        refresh(initial);
        if (typeof window === "undefined" || !window.addEventListener) return;
        window.addEventListener("storage", (event) => {
            if (event.key === libraryKey) library = loadLibrary();
            if (event.key === storageKey || event.key === libraryKey) refresh(read() || fallback);
        });
        window.addEventListener("pageshow", (event) => {
            if (!event.persisted) return;
            library = loadLibrary();
            refresh(read() || active);
        });
    }

    return {bases, properties, normalize, parseText, id, list, select, toggle, add, remove, readFile, connect};
})();

if (typeof module !== "undefined") module.exports = DmkTheme;
