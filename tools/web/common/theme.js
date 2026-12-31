"use strict";

const DmkTheme = (() => {
    const storageKey = "dmk-web-theme";
    const libraryKey = "dmk-web-theme-library";
    const maxThemeSize = 16384;
    const bases = ["midnight", "graphite", "light"];
    const properties = [
        "bg", "panel", "panel-2", "border", "text", "muted", "accent", "accent-text", "accent-2",
        "warn", "danger", "ok", "stage", "dot", "key", "key-line", "key-shadow",
        "key-modifier", "key-layer", "key-dance", "key-macro",
    ];
    const presetNames = {midnight: "Midnight", graphite: "Graphite", gruvbox: "Gruvbox"};
    const modes = ["light", "dark", "system"];
    let active;
    let library;
    let refreshUI;
    let refreshPreferences;
    let mode = "system";
    const system = typeof matchMedia === "function" ? matchMedia("(prefers-color-scheme: dark)") : null;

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

    function parse(value, defaultName) {
        if (!value || typeof value !== "object" || Array.isArray(value)) return null;
        const isPalette = (palette) => palette && typeof palette === "object" && !Array.isArray(palette)
            && palette.colors && typeof palette.colors === "object" && !Array.isArray(palette.colors);
        if (!isPalette(value.light) || !isPalette(value.dark)) return null;
        const light = normalize({base: value.light.base ?? "light", colors: value.light.colors});
        const dark = normalize({base: value.dark.base ?? "midnight", colors: value.dark.colors});
        const name = value.name ?? defaultName;
        if (light?.base !== "light" || !dark || dark.base === "light" ||
            typeof name !== "string" || !name.trim() || name.trim().length > 64) return null;
        return {name: name.trim(), light, dark};
    }

    const gruvbox = {
        light: {
            "bg": "#fbf1c7", "panel": "#f9f5d7", "panel-2": "#ebdbb2", "border": "#bdae93",
            "text": "#3c3836", "muted": "#665c54", "accent": "#076678", "accent-text": "#f9f5d7",
            "accent-2": "#427b58", "warn": "#b57614", "danger": "#9d0006", "ok": "#79740e",
            "stage": "#f2e5bc", "dot": "#bdae93", "key": "#f9f5d7", "key-line": "#a89984",
            "key-shadow": "#d5c4a1",
        },
        dark: {
            "bg": "#282828", "panel": "#32302f", "panel-2": "#3c3836", "border": "#665c54",
            "text": "#ebdbb2", "muted": "#bdae93", "accent": "#83a598", "accent-text": "#282828",
            "accent-2": "#8ec07c", "warn": "#fabd2f", "danger": "#fb4934", "ok": "#b8bb26",
            "stage": "#282828", "dot": "#504945", "key": "#3c3836", "key-line": "#7c6f64",
            "key-shadow": "#282828",
        },
    };
    const preset = (base) => ({
        base,
        light: {base: "light", colors: base === "gruvbox" ? gruvbox.light : {}},
        dark: {base: base === "gruvbox" ? "midnight" : base, colors: base === "gruvbox" ? gruvbox.dark : {}},
    });
    const fallback = preset("midnight");

    const id = (theme) => theme.name ? `custom:${theme.name}` : theme.base;

    function write(theme) {
        store(storageKey, {...theme, mode});
    }

    function read() {
        const saved = json(stored(storageKey));
        mode = modes.includes(saved?.mode) ? saved.mode : "system";
        if (Object.hasOwn(presetNames, saved?.base)) return preset(saved.base);
        return parse(saved) || fallback;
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
        return Array.isArray(saved) ? saved.map((theme) => parse(theme)).filter(Boolean) : [];
    }

    function list() {
        library ??= loadLibrary();
        return library.slice();
    }

    function saveLibrary(themes) {
        library = themes;
        store(libraryKey, library);
    }

    function appearance() {
        return mode === "system" ? (system?.matches === false ? "light" : "dark") : mode;
    }

    function setMode(next) {
        mode = next;
        write(active);
        refresh(active);
    }

    function refresh(theme) {
        active = theme;
        const palette = active[appearance()];
        paint(palette);
        refreshUI(palette);
        refreshPreferences?.();
    }

    function select(value) {
        const theme = list().find((item) => id(item) === value) || (Object.hasOwn(presetNames, value) ? preset(value) : null);
        if (!theme) return;
        write(theme);
        refresh(theme);
    }

    function toggle() {
        setMode(appearance() === "light" ? "dark" : "light");
    }

    function add(theme) {
        if (stored(libraryKey)) library = loadLibrary();
        const existing = list().find((item) => item.name === theme.name);
        if (existing && JSON.stringify(existing) !== JSON.stringify(theme)) {
            const name = theme.name;
            for (let index = 2; list().some((item) => item.name === theme.name); index++) {
                const suffix = ` (${index})`;
                theme = {...theme, name: name.slice(0, 64 - suffix.length) + suffix};
            }
        }
        saveLibrary([...list().filter((item) => item.name !== theme.name), theme]);
        select(id(theme));
    }

    function remove() {
        if (!active.name) return;
        if (stored(libraryKey)) library = loadLibrary();
        saveLibrary(list().filter((item) => item.name !== active.name));
        select(active.dark.base);
    }

    function parseText(text, defaultName = "Custom theme") {
        return text.length > maxThemeSize ? null : parse(json(text.replace(/^\uFEFF/, "")), defaultName);
    }

    async function readFile(file, defaultName) {
        return file.size > maxThemeSize ? null : parseText(await file.text(), defaultName);
    }

    function connect(apply) {
        refreshUI = apply;
        const initial = read();
        system?.addEventListener("change", () => { if (mode === "system") refresh(active); });
        if (initial.name && !list().some((theme) => id(theme) === id(initial))) {
            saveLibrary([...list(), initial]);
        }
        refresh(initial);
        if (typeof window === "undefined" || !window.addEventListener) return;
        window.addEventListener("storage", (event) => {
            if (event.key === libraryKey) library = loadLibrary();
            if (event.key === storageKey || event.key === libraryKey) refresh(read());
        });
        window.addEventListener("pageshow", (event) => {
            if (!event.persisted) return;
            library = loadLibrary();
            refresh(read());
        });
    }

    function preferences(extra, refreshExtra) {
        const trigger = document.getElementById("siteSettings");
        trigger.onclick = () => {
            const local = (en, ru) => document.documentElement.lang === "ru" ? ru : en;
            const node = (tag, text) => Object.assign(document.createElement(tag), {textContent: text || ""});
            let dialog = extra?.parentElement || document.getElementById("sitePreferences");
            if (!dialog) {
                dialog = node("dialog");
                dialog.id = "sitePreferences";
                document.body.append(dialog);
            }
            dialog.className = "site-preferences";
            dialog.setAttribute("aria-labelledby", "sitePreferencesTitle");
            dialog.onclick = (event) => {
                if (event.target !== dialog) return;
                const bounds = dialog.getBoundingClientRect();
                if (event.clientX < bounds.left || event.clientX >= bounds.right ||
                    event.clientY < bounds.top || event.clientY >= bounds.bottom) dialog.close();
            };
            const title = node("h2", local("Settings", "Настройки"));
            title.id = "sitePreferencesTitle";
            const icon = (label, path, action) => {
                const button = node("button");
                button.type = "button";
                button.className = "icon-button";
                button.title = label;
                button.setAttribute("aria-label", label);
                button.innerHTML = '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.7" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="' + path + '"/></svg>';
                button.onclick = action;
                return button;
            };
            const row = (...children) => {
                const div = node("div");
                div.className = "site-preference-row";
                div.append(...children);
                return div;
            };
            const field = (text, control) => {
                const label = node("label");
                label.className = "site-preference-row";
                label.append(node("span", text), control);
                return label;
            };
            const themes = node("select");
            themes.onchange = () => select(themes.value);
            const appearanceSelect = node("select");
            appearanceSelect.append(new Option(local("Light", "Светлый"), "light"),
                new Option(local("Dark", "Тёмный"), "dark"), new Option(local("System", "Системный"), "system"));
            appearanceSelect.onchange = () => setMode(appearanceSelect.value);
            const input = node("input");
            Object.assign(input, {type: "file", accept: ".json,application/json", hidden: true, multiple: true});
            const status = node("output");
            status.setAttribute("role", "status");
            input.onchange = async () => {
                const files = [...input.files];
                input.value = "";
                const results = await Promise.allSettled(files.map((file) => readFile(file, file.name.replace(/\.json$/i, ""))));
                for (const result of results) if (result.status === "fulfilled" && result.value) add(result.value);
                status.textContent = results.some((result) => result.status === "rejected" || !result.value)
                    ? local("Some theme files could not be imported.", "Не удалось импортировать часть файлов тем.") : "";
            };
            const exportButton = icon(local("Export theme", "Экспорт темы"), "M12 3v12m-4-4 4 4 4-4M4 16v5h16v-5", () => {
                const theme = {
                    name: active.name || presetNames[active.base],
                    light: active.light, dark: active.dark,
                };
                const url = URL.createObjectURL(new Blob([JSON.stringify(theme, null, 2)], {type: "application/json"}));
                const link = node("a");
                link.href = url;
                link.download = "dmk-theme.json";
                link.click();
                setTimeout(() => URL.revokeObjectURL(url), 1000);
            });
            const removeButton = icon(local("Remove theme", "Удалить тему"), "M4 6h16M9 6V3h6v3M6 6l1 15h10l1-15M10 10v7m4-7v7", remove);
            refreshPreferences = () => {
                const presets = Object.entries(presetNames).map(([base, name]) => new Option(name, base));
                themes.replaceChildren(...presets, ...list().map((theme) => new Option(theme.name, id(theme))));
                themes.value = id(active);
                appearanceSelect.value = mode;
                removeButton.hidden = !active.name;
            };
            refreshPreferences();
            const actions = row(
                icon(local("Import theme", "Импорт темы"), "M12 16V4m-4 4 4-4 4 4M4 16v5h16v-5", () => input.click()),
                exportButton, removeButton);
            actions.classList.add("site-preference-actions");
            dialog.replaceChildren(row(title, icon(local("Close", "Закрыть"), "m6 6 12 12M18 6 6 18", () => dialog.close())),
                field(local("Theme", "Тема"), themes),
                field(local("Appearance", "Режим"), appearanceSelect),
                actions, input, status, ...(extra ? [extra] : []));
            if (extra) extra.hidden = false;
            refreshExtra?.();
            if (!dialog.open) dialog.showModal();
        };
    }

    return {bases, properties, normalize, parseText, id, list, select, toggle, add, remove, readFile, connect, preferences};
})();

if (typeof module !== "undefined") module.exports = DmkTheme;
