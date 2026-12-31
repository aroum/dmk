"use strict";

const DmkKeycaps = (() => {
    function wireModifiers(mask) {
        const side = mask & 16 ? "R" : "L";
        return ["CTL", "SFT", "ALT", "GUI"].filter((_, bit) => mask & (1 << bit)).map((name) => side + name);
    }

    function splitModifiedKeycode(value) {
        const modifiers = new Set();
        let code = value;
        let match;
        while ((match = /^([LR](?:CTL|SFT|ALT|GUI))\((.+)\)$/.exec(code))) {
            modifiers.add(match[1]);
            code = match[2];
        }
        const wire = /^0x[\da-f]{1,4}$/i.test(code) ? Number(code) : 0;
        if (wire >= 0x100 && wire < 0x2000) {
            const decoded = wireModifiers(wire >> 8);
            if (decoded.length) {
                decoded.forEach((modifier) => modifiers.add(modifier));
                code = "0x" + (wire & 255).toString(16).toUpperCase().padStart(4, "0");
            }
        }
        return {code, modifiers};
    }

    function keyRole(binding, marks = []) {
        const {code: value, modifiers} = splitModifiedKeycode(binding?.value || "");
        const numeric = /^0x[\da-f]{4}$/i.test(value) ? Number(value) : 0;
        if (numeric >= 0x2000 && numeric < 0x4000) return {role: "modifier"};
        if (numeric >= 0x4000 && numeric < 0x5000) return {role: "layer"};
        if ((numeric & 0xFFE0) === 0x52A0) {
            return {role: "modifier", badge: "1×", glyph: wireModifiers(numeric & 31).map((name) => name.slice(0, 2)).join("+")};
        }
        if ((numeric >= 0xE0 && numeric <= 0xE7) || (numeric >= 0x100 && numeric < 0x2000)) return {role: "modifier"};
        if (binding?.kind === "mt") return {role: "modifier"};
        if (binding?.kind === "lt") return {role: "layer"};
        if (numeric >= 0x5700 && numeric < 0x5800) return {role: "dance", glyph: "T" + (numeric - 0x5700 + 1)};
        if (marks.some(({kind}) => kind === "dance") || /^TD\(/i.test(value)) return {role: "dance"};
        const layerAction = /^(MO|TO|DF|TG|OSL|OS_LAYER)\(/i.exec(value)?.[1]?.toUpperCase()
            || ({0x5200: "TO", 0x5220: "MO", 0x5240: "DF", 0x5260: "TG", 0x5280: "OSL"})[numeric & 0xFFE0];
        if (layerAction) return {role: "layer", badge: layerAction === "OSL" || layerAction === "OS_LAYER" ? "1×" : layerAction};
        if (/^K_LYR(?:UP|DWN)$/i.test(value)) return {role: "layer", badge: "↑"};
        if (/^(?:OSM|OS_MOD)\(/i.test(value)) return {role: "modifier", badge: "1×"};
        if (/^(?:M(?:ACRO)?\(|0x77[01][0-9a-f]$)/i.test(value)) return {role: "macro", badge: "M"};
        if (/^(?:(?:KC|K)_TRNS|_______|0x0*1)$/i.test(value)) return {role: "transparent", glyph: "▽"};
        const notes = ["C", "C♯", "D", "D♯", "E", "F", "F♯", "G", "G♯", "A", "A♯", "B"];
        const note = /^MIDI_NOTE_([A-G])(_SHARP)?_([0-5])$/i.exec(value);
        if (note) return {role: "midi", glyph: note[1].toUpperCase() + (note[2] ? "♯" : "") + note[3]};
        if (numeric >= 0x7103 && numeric <= 0x714A) {
            const pitch = numeric - 0x7103;
            return {role: "midi", glyph: notes[pitch % 12] + Math.floor(pitch / 12)};
        }
        if (/^(?:MIDI_|MI_)/i.test(value) || (numeric >= 0x7100 && numeric <= 0x71FF)) return {role: "midi"};
        if (/^(?:(?:KC|K)_[LR](?:CTRL|CTL|SHIFT|SFT|ALT|GUI)|OSM\(.+\))$/i.test(value) ||
            modifiers.size) return {role: "modifier"};
        return {};
    }

    function layerTarget(code) {
        if (code >= 0x4000 && code < 0x5000) return (code >> 8) & 15;
        if (code >= 0x5200 && code < 0x52A0) return code & 31;
        return null;
    }

    // USB HID usages, with unshifted and shifted legends for the US layout.
    const shiftedPairs = new Map([
        ...[..."1234567890"].map((key, index) => [0x1E + index, [key, "!@#$%^&*()"[index], key]]),
        [0x2D, ["-", "_", "MINS", "MINUS"]],
        [0x2E, ["=", "+", "EQL", "EQUAL"]],
        [0x2F, ["[", "{", "LBRC", "LEFT_BRACKET"]],
        [0x30, ["]", "}", "RBRC", "RIGHT_BRACKET"]],
        [0x31, ["\\", "|", "BSLS", "BACKSLASH"]],
        [0x32, ["#", "~", "NUHS", "NONUS_HASH"]],
        [0x33, [";", ":", "SCLN", "SEMICOLON"]],
        [0x34, ["'", '"', "QUOT", "QUOTE"]],
        [0x35, ["`", "~", "GRV", "GRAVE"]],
        [0x36, [",", "<", "COMM", "COMMA"]],
        [0x37, [".", ">", "DOT", "PERIOD"]],
        [0x38, ["/", "?", "SLSH", "SLASH"]],
        [0x64, ["\\", "|", "NUBS", "NONUS_BACKSLASH"]],
    ]);

    const shiftedUsages = new Map([...shiftedPairs].flatMap(([usage, [, , ...names]]) =>
        names.map((name) => [name, usage])));

    const ukShiftedPairs = new Map([[0x1F, ["2", '"']], [0x20, ["3", "£"]],
        [0x31, ["#", "~"]], [0x34, ["'", "@"]]]);

    function shiftedPair(value, layout = "en-us") {
        const symbol = typeof value === "string" ? /^(?:KC|K)_([A-Z0-9_]+)$/i.exec(value)?.[1] : null;
        const usage = symbol ? shiftedUsages.get(symbol.toUpperCase()) :
            typeof value === "number" || /^0x[\da-f]+$/i.test(value) ? Number(value) : null;
        const pair = (layout === "en-uk" ? ukShiftedPairs.get(usage) : null) || shiftedPairs.get(usage);
        return pair ? [pair[0], pair[1]] : null;
    }

    function applyShiftedLegend(label, shifted) {
        label.classList.add("keycap-shift-pair");
        label.dataset.shifted = shifted;
    }

    function showTooltip(tooltip, target) {
        const {left, bottom, top} = target.getBoundingClientRect();
        tooltip.hidden = false;
        const x = Math.max(8, Math.min(left, window.innerWidth - tooltip.offsetWidth - 8));
        const y = bottom + 6 + tooltip.offsetHeight <= window.innerHeight - 8 ?
            bottom + 6 : Math.max(8, top - tooltip.offsetHeight - 6);
        tooltip.style.left = x + "px";
        tooltip.style.top = y + "px";
    }

    const styleStorage = "dmk.keycap-style";
    const shiftedStorage = "dmk.keycap-shifted";
    const styles = [
        ["fill", "Color fills", "Цветная заливка"],
        ["outline", "Color outlines", "Цветной контур"],
        ["mono", "Monochrome", "Монохром"],
    ];
    function readPreference(key) {
        try { return localStorage.getItem(key); } catch { return null; }
    }
    function writePreference(key, value) {
        try { localStorage.setItem(key, value); } catch {}
    }
    function readStyle(fallback = "fill") {
        const style = readPreference(styleStorage);
        return styles.some(([value]) => value === style) ? style : fallback;
    }
    function migrateStyle(style) {
        if (styles.some(([value]) => value === style) && !readPreference(styleStorage)) {
            writePreference(styleStorage, style);
        }
    }
    const showShifted = () => readPreference(shiftedStorage) === "true";

    function applyView(target, style = readStyle()) {
        if (style) target.dataset.keycapStyle = style;
        target.dataset.shiftedSymbols = String(showShifted());
    }

    function preferences(onChange, {includeStyle = true} = {}) {
        const element = document.createElement("div");
        element.className = "keycap-preferences";
        const field = (control) => {
            const row = document.createElement("label");
            const label = document.createElement("span");
            row.className = "site-preference-row";
            row.append(label, control);
            element.append(row);
            return label;
        };
        const style = includeStyle ? document.createElement("select") : null;
        const styleLabel = style && field(style);
        const shifted = document.createElement("input");
        shifted.type = "checkbox";
        const shiftedLabel = field(shifted);
        function refresh() {
            const ru = document.documentElement.lang === "ru";
            if (style) {
                styleLabel.textContent = ru ? "Стиль кейкапов" : "Keycap style";
                style.replaceChildren(...styles.map(([value, en, russian]) => {
                    const option = document.createElement("option");
                    option.value = value;
                    option.textContent = ru ? russian : en;
                    return option;
                }));
                style.value = readStyle();
            }
            shiftedLabel.textContent = ru ? "Показывать символы с Shift" : "Show shifted symbols";
            shifted.checked = showShifted();
        }
        const update = () => {
            refresh();
            onChange();
        };
        if (style) style.onchange = () => {
            writePreference(styleStorage, style.value);
            update();
        };
        shifted.onchange = () => {
            writePreference(shiftedStorage, String(shifted.checked));
            update();
        };
        window.addEventListener?.("storage", (event) => {
            if (event.key === styleStorage || event.key === shiftedStorage || event.key == null) update();
        });
        return {element, refresh};
    }

    return {keyRole, splitModifiedKeycode, wireModifiers, layerTarget, shiftedPair, applyShiftedLegend,
        styles, readStyle, migrateStyle, showShifted, applyView, preferences, showTooltip};
})();

if (typeof module !== "undefined") module.exports = DmkKeycaps;
