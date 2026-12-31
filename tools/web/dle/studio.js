"use strict";

const M = LayoutModel;
const {t, tr, apply: applyLocale} = LayoutI18n;
const $ = (name) => document.getElementById(name);
const store = "dmk-layout-studio-v1";
const viewport = $("viewport");
const boardElement = $("board");
const legendMeasure = document.createElement("canvas").getContext("2d");
const dialog = $("dialog");
const fileInput = $("file-input");
const undo = [], redo = [];
const selected = new Set();
const isMac = /mac/i.test(navigator.userAgentData?.platform || navigator.platform);
let selectionAnchor = null;
let clipboardKeys = null;

let project;
let activeId;
let mode = "geometry";
let choices = {};
let zoom = 1;
let snap = true;
let snapStep = 0.25;
const snapSteps = [1, 0.5, 0.25];
let drag = null;
let suppressClick = false;
let handledControlClick = null;
let theme;
let language = "ru";
let noticeTimer;
let submitDialog;
let receiveFile;
let boardMetrics;
let chordDraft;

const displayCodes = window.DISPLAY_MAP;
const dmkViaCodes = new Map(VIA_KEY_CATALOG.filter(([code]) =>
    (code <= 0x3FFF && !(code >= 0xC0 && code <= 0xCC) && !(code >= 0xD6 && code <= 0xD8)) ||
    (code >= 0x7200 && code <= 0x722D) || (code >= 0x7820 && code <= 0x782B) || code === 0x7C00)
    .map(([code, title, names]) => [code, {title, names}]));

for (const [code, title, names] of [
    [0x7F, "Keyboard Mute", "HID_KEY_MUTE"],
    [0x80, "Keyboard Volume Up", "HID_KEY_VOLUME_UP"],
    [0x81, "Keyboard Volume Down", "HID_KEY_VOLUME_DOWN"],
    [0x9E, "Return", "HID_KEY_RETURN"],
    [0x9F, "Separator", "HID_KEY_SEPARATOR"],
]) dmkViaCodes.set(code, {title, names});

// DMK consumes native MIDI values on the VIA wire (see keys.h).
const midiNotes = ["C", "C_SHARP", "D", "D_SHARP", "E", "F", "F_SHARP", "G", "G_SHARP", "A", "A_SHARP", "B"];
const midiCodes = [
    ...["ON", "OFF", "TOGGLE"],
    ...Array.from({length: 6}, (_, octave) => midiNotes.map((note) => `NOTE_${note}_${octave}`)).flat(),
    ...Array.from({length: 10}, (_, index) => `OCTAVE_${index < 2 ? "N" + (2 - index) : index - 2}`),
    "OCTAVE_DOWN", "OCTAVE_UP",
    ...Array.from({length: 13}, (_, index) => `TRANSPOSE_${index < 6 ? "N" + (6 - index) : index - 6}`),
    "TRANSPOSE_DOWN", "TRANSPOSE_UP",
    ...Array.from({length: 11}, (_, index) => `VELOCITY_${index}`),
    "VELOCITY_DOWN", "VELOCITY_UP",
    ...Array.from({length: 16}, (_, index) => `CHANNEL_${index + 1}`),
    "CHANNEL_DOWN", "CHANNEL_UP", "ALL_NOTES_OFF", "SUSTAIN", "PORTAMENTO", "SOSTENUTO", "SOFT",
    "LEGATO", "MODULATION", "MODULATION_SPEED_DOWN", "MODULATION_SPEED_UP", "PITCH_BEND_DOWN", "PITCH_BEND_UP",
];
midiCodes.forEach((name, index) => {
    dmkViaCodes.set(0x7100 + index, {title: "MIDI " + name.replaceAll("_", " "), names: "MIDI_" + name});
});
for (let index = 0; index < 32; index++) {
    dmkViaCodes.set(0x7700 + index, {title: `Macro ${index}`, names: `M${index}`});
}
for (const [group, action] of ["INC", "DEC", "VAL_127", "TOGGLE"].entries()) {
    for (let controller = 0; controller < 16; controller++) {
        dmkViaCodes.set(0x7E00 + group * 16 + controller, {
            title: `MIDI CC ${controller} · ${action.replaceAll("_", " ")}`, names: `MIDI_CC_${action}(${controller})`,
        });
    }
}

const aliases = {ENTER: "ENT", ESCAPE: "ESC", SPACE: "SPC", BACKSPACE: "BSPC", BSPACE: "BSPC", DELETE: "DEL", RGHT: "RIGHT",
    TRANSPARENT: "TRNS", SCOLON: "SCLN", QUOTE: "QUOT", SLASH: "SLSH", COMMA: "COMM",
    LBRACKET: "LBRC", RBRACKET: "RBRC", MINUS: "MINS", EQUAL: "EQL", PGDOWN: "PGDN"};
Object.assign(aliases, {LCTL: "LCTRL", LSFT: "LSHIFT", RCTL: "RCTRL", RSFT: "RSHIFT",
    NUHS: "NONUS_HASH", NUBS: "NONUS_BSLASH"});

function element(tag, className = "", content) {
    const node = document.createElement(tag);
    if (className) node.className = className;
    if (typeof content === "string") node.textContent = content;
    else if (content) node.append(...content);
    return node;
}

function button(label, event, className) {
    const node = element("button", className, label);
    node.type = "button";
    node.onclick = event;
    return node;
}

function iconButton(label, path, action, className = "") {
    const control = button("", action, "icon-button " + className);
    control.title = label;
    control.setAttribute("aria-label", label);
    control.innerHTML = '<svg viewBox="0 0 24 24" width="18" height="18" fill="none" stroke="currentColor" stroke-width="1.7" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="' + path + '"/></svg>';
    return control;
}

function field(label, control, wide = false) {
    return element("label", "field" + (wide ? " field-wide" : ""), [element("span", "", label), control]);
}

function input(value = "", options = {}) {
    const node = element("input");
    Object.assign(node, {type: "text", maxLength: 160, spellcheck: false, ...options});
    if (node.type === "number") node.lang = "en-US";
    node.value = value;
    return node;
}

function select(options, value) {
    const node = element("select");
    for (const [id, label] of options) {
        const option = element("option", "", label);
        option.value = id;
        node.append(option);
    }
    node.value = value;
    return node;
}

function activeLayer() {
    return project.layers.find((layer) => layer.id === activeId) || project.layers[0];
}

function visibleKeys() {
    return M.visibleKeys(project, choices);
}

function selectedKeys() {
    return visibleKeys().filter((item) => selected.has(item.id));
}

function showNotice(message) {
    clearTimeout(noticeTimer);
    $("notice").textContent = message;
    $("notice").hidden = false;
    noticeTimer = setTimeout(() => { $("notice").hidden = true; }, 4800);
}

function persist() {
    const status = $("save-status");
    try {
        localStorage.setItem(store, JSON.stringify({project, language, activeId, choices, mode, snap, snapStep}));
        status.textContent = t("Сохранено в браузере");
        delete status.dataset.error;
    } catch {
        status.textContent = t("Автосохранение недоступно");
        status.dataset.error = "true";
    }
}

function snapshot() {
    return {project: structuredClone(project), activeId, choices: {...choices}, selection: [...selected], selectionAnchor};
}

function record(before) {
    undo.push(before);
    if (undo.length > 50) undo.shift();
    redo.length = 0;
    persist();
    updateUndo();
}

function edit(change, redraw = render) {
    const before = snapshot();
    change();
    record(before);
    redraw();
}

function restore(from, to) {
    if (!from.length) return;
    to.push(snapshot());
    const previous = from.pop();
    ({project, activeId, choices} = previous);
    setSelection(previous.selection, previous.selectionAnchor);
    persist();
    render();
}

function updateUndo() {
    $("undo").disabled = !undo.length;
    $("redo").disabled = !redo.length;
}

function caption(value) {
    if (!value) return "";
    const {code: base, modifiers} = M.splitModifiedKeycode(value);
    if (modifiers.size) return [...modifiers].map((modifier) => M.keycodeModifiers[modifier]).concat(caption(base)).join("+");
    const numerical = /^0x([\da-f]{1,4})$/i.exec(value);
    if (numerical) {
        const code = parseInt(numerical[1], 16);
        if (code >= 0x7E00 && code <= 0x7EFF) {
            const custom = project.device?.customKeycodes[code - 0x7E00];
            if (custom) return custom.shortName || custom.name;
        }
        if (code >= 0x7700 && code <= 0x771F) return "M" + (code - 0x7700);
        const glyph = M.keyRole({kind: "code", value}).glyph;
        if (glyph) return glyph;
        const entry = dmkViaCodes.get(code);
        if (entry) {
            const name = entry.names.split(" ")[0];
            if (code === 0) return "None";
            if (code === 1) return "Trans";
            const label = code >= 4 && code <= 0xA4 ? caption(name) : entry.title;
            return label === name ? entry.title : label;
        }
        const layerKind = ({0x5200: "TO", 0x5220: "MO", 0x5240: "DF", 0x5260: "TG", 0x5280: "OSL"})[code & 0xFFE0];
        if (layerKind) return `${layerKind}(${code & 31})`;
    }
    const symbol = /^(?:K|KC)_(.+)$/i.exec(value)?.[1]?.toUpperCase();
    if (/^(?:KC_NO|K_NO|K_NULL|XXXXXXX)$/i.test(value)) return "None";
    if (/^(?:KC_TRNS|K_TRNS|_______)$/i.test(value)) return "Trans";
    if (Object.hasOwn(displayCodes, value)) return displayCodes[value];
    return displayCodes["K_" + (aliases[symbol] || symbol)] || value;
}

function keyTitle(item, layer = activeLayer()) {
    const cells = M.resolvedLegends(project, layer, item, caption);
    return legendTitle(item, keyLegendsForDisplay(item, cells, boardMetrics)) || (item.matrix ? item.matrix.join(", ") : tr`Клавиша ${project.keys.indexOf(item) + 1}`);
}

function actionCaption(value) {
    const slot = M.macroSlot({kind: "code", value});
    if (slot >= 0) return tr`Макрос ${slot}`;
    return M.keyRole({kind: "code", value}).glyph || caption(value);
}

function keyLegendsForDisplay(item, cells, metrics) {
    const side = metrics && /HHKB/i.test(project.device?.name || "") ?
        (item.x + item.w / 2 < metrics.left + metrics.width / 2 ? "L" : "R") : "";
    return cells.map((value) => capitalizeKeyLegend(modifierKeyLegend(value, side)));
}

function legendTitle(item, cells) {
    const decalLabel = item.decal && cells.find((text) => text && text !== "●");
    return decalLabel || cells[4] || cells.find(Boolean);
}

function markerInfo(layer, items) {
    const visible = new Set(items.map((item) => item.id));
    const numbers = {chord: 0, dance: 0, other: 0};
    return layer.gestures.map((gesture) =>
        ({...gesture, keys: gesture.kind === "dance" ? gesture.keys.filter((id) => visible.has(id)) : gesture.keys,
            marker: ({chord: "C", dance: "T", other: "A"})[gesture.kind] + ++numbers[gesture.kind]}))
        .filter((gesture) => gesture.keys.length >= (gesture.kind === "chord" ? 2 : 1) &&
            gesture.keys.every((id) => visible.has(id)));
}

function gestureCondition(step) {
    const taps = M.tapCount(step);
    return taps ? tr`Нажатий: ${taps}` : step.trigger;
}

function bindingTooltip(binding, appearance) {
    if (!binding) return "";
    if (binding.kind === "mt") {
        return t("Mod-Tap: нажатие — {0}, удержание — {1}.",
            actionCaption(binding.tap), M.holdModifierLabel(binding.modifier));
    }
    if (binding.kind === "lt") {
        const target = project.layers.find(({id}) => id === binding.target);
        return t("Layer-Tap: нажатие — {0}, удержание — слой «{1}».",
            actionCaption(binding.tap), target ? M.layerName(target) : binding.target);
    }
    const value = M.splitModifiedKeycode(binding.value || "").code;
    const macro = M.macroSlot(binding);
    if (macro >= 0) return [tr`Макрос ${macro}`, project.macros[macro]].filter(Boolean).join(" — ");
    const code = /^0x[\da-f]{1,4}$/i.test(value) ? Number(value) : -1;
    const oneShot = /^(?:OSM|OS_MOD)\((.+)\)$/i.exec(value);
    if (oneShot || (code >= 0x52A0 && code <= 0x52BF)) {
        const modifiers = oneShot ? oneShot[1].split(/\s*\|\s*/).map((mod) => {
            const name = mod.replace(/^MOD_/i, "").toUpperCase();
            return M.keycodeModifiers[name] || mod;
        }) : ["CTL", "SFT", "ALT", "GUI"].filter((_, bit) => code & (1 << bit))
            .map((name) => M.keycodeModifiers[(code & 16 ? "R" : "L") + name]);
        return t("OSM: {0} применяется к следующему нажатию.", modifiers.join(" + "));
    }
    const layerAction = /^(MO|TO|DF|TG|OSL|OS_LAYER)\(\s*(\d+)\s*\)$/i.exec(value);
    const targetIndex = layerAction ? Number(layerAction[2]) : DmkKeycaps.layerTarget(code);
    if (targetIndex != null) {
        const target = project.layers[targetIndex];
        const name = target ? M.layerName(target) : String(targetIndex);
        const kind = layerAction?.[1].toUpperCase() || ({0x5200: "TO", 0x5220: "MO",
            0x5240: "DF", 0x5260: "TG", 0x5280: "OSL"})[code & 0xFFE0];
        const message = {MO: "Слой {0} при удержании", TO: "Перейти на слой {0}",
            DF: "Слой {0} по умолчанию", TG: "Включить или выключить слой {0}",
            OSL: "Слой {0} на одно нажатие", OS_LAYER: "Слой {0} на одно нажатие"}[kind];
        if (message) return t(message, name);
    }
    if (appearance.role === "transparent") return t("Прозрачная клавиша: используется назначение с нижнего слоя.");
    const custom = project.device?.customKeycodes[code - 0x7E00];
    return custom?.title || "";
}

function gestureTooltip(gesture, layer) {
    const type = ({chord: t("Аккорд"), dance: "Tap Dance", other: t("Действие")})[gesture.kind];
    const heading = [gesture.marker, type, gesture.name].filter(Boolean).join(" · ");
    const triggers = gesture.kind === "chord" ? gesture.keys.map((id) => project.keys.find((item) => item.id === id))
        .filter(Boolean).map((item) => keyTitle(item, layer)).join(" + ") : "";
    const actions = gesture.steps.map((step) => [gestureCondition(step), actionCaption(step.action)].filter(Boolean).join(" → "));
    if (triggers) {
        const chord = [t("Аккорд {0}", triggers), actions.join(" / ")].filter(Boolean).join(" → ");
        return [chord, gesture.description].filter(Boolean).join("\n");
    }
    return [heading, gesture.description, ...actions].filter(Boolean).join("\n");
}

function setPosition(node, item, metrics, printing) {
    const {left, top, width, height, unit, inset} = metrics;
    node.style.left = printing ? (item.x - left) / width * 100 + "%" : ((item.x - left) * unit + inset) + "px";
    node.style.top = printing ? (item.y - top) / height * 100 + "%" : ((item.y - top) * unit + inset) + "px";
    node.style.width = printing ? item.w / width * 100 + "%" : item.w * unit + "px";
    node.style.height = printing ? item.h / height * 100 + "%" : item.h * unit + "px";
    node.style.transformOrigin = `${(item.rx - item.x) / item.w * 100}% ${(item.ry - item.y) / item.h * 100}%`;
    node.style.transform = `rotate(${item.r}deg)`;
}

function drawKeyFace(node, item) {
    const percent = (value, size) => value / size * 100 + "%";
    const place = (part, shape) => Object.assign(part.style, {
        left: percent(shape.x, item.w), top: percent(shape.y, item.h),
        width: percent(shape.w, item.w), height: percent(shape.h, item.h),
    });
    const outline = M.keyOutline(item);
    if (outline) {
        const ns = "http://www.w3.org/2000/svg";
        const svg = document.createElementNS(ns, "svg");
        svg.setAttribute("class", "key-face key-face-outline");
        svg.setAttribute("viewBox", [outline.x, outline.y, outline.w, outline.h].join(" "));
        svg.setAttribute("preserveAspectRatio", "none");
        svg.setAttribute("aria-hidden", "true");
        const path = document.createElementNS(ns, "path");
        path.setAttribute("d", outline.d);
        path.setAttribute("vector-effect", "non-scaling-stroke");
        svg.append(path);
        if (item.stepped) {
            const step = document.createElementNS(ns, "rect");
            const inset = Math.min(0.08, item.w * 0.1, item.h * 0.1);
            for (const [name, value] of Object.entries({
                x: inset, y: inset, width: item.w - inset * 2, height: item.h - inset * 2, rx: inset,
            })) step.setAttribute(name, value);
            step.setAttribute("class", "key-face-step");
            svg.append(step);
        }
        place(svg, outline);
        node.append(svg);
        return;
    }
    if (item.extra) {
        const face = element("span", "key-face key-face-secondary");
        place(face, item.extra);
        node.append(face);
    }
    node.append(element("span", "key-face"));
}

function keyLegend(value, classes = "") {
    const label = element("span", "key-legend" + classes);
    for (const part of value.split(/(?<=[/\-])/u)) {
        if (label.childNodes.length) label.append(element("wbr"));
        label.append(part);
    }
    return label;
}

function layerEntryKeys(layer) {
    const index = project.layers.indexOf(layer);
    const entries = new Set();
    for (const source of project.layers) {
        if (source === layer) continue;
        for (const [id, binding] of Object.entries(source.bindings)) {
            if (binding.kind === "lt" && binding.target === layer.id) {
                entries.add(id);
            } else if (binding.kind === "code") {
                const expression = /^(?:TO|MO|DF|TG|OSL|OS_LAYER)\(\s*(\d+)\s*\)$/i.exec(binding.value.trim());
                const wire = /^0x[\da-f]{1,4}$/i.test(binding.value) ? Number(binding.value) : -1;
                if (Number(expression?.[1]) === index ||
                    DmkKeycaps.layerTarget(wire) === index) entries.add(id);
            }
        }
    }
    return entries;
}

function makeKey(item, layer, marks, metrics, printing, layerEntry) {
    const geometry = !printing && mode === "geometry";
    const node = element(printing ? "div" : "button", "keycap keycap-visual");
    const cells = geometry ? item.legends : keyLegendsForDisplay(item, M.resolvedLegends(project, layer, item, caption), metrics);
    const binding = geometry ? null : layer.bindings[item.id];
    const appearance = M.keyRole(binding, marks);
    if (!binding?.legends?.[4] && appearance.glyph) cells[4] = appearance.glyph;
    if (appearance.role || layerEntry) node.dataset.role = layerEntry ? "layer" : appearance.role;
    const wideCenter = !cells[3] && !cells[5];
    if (!printing) {
        node.type = "button";
        node.dataset.key = item.id;
        const label = geometry ? legendTitle(item, cells) || tr`Клавиша ${project.keys.indexOf(item) + 1}` : keyTitle(item, layer);
        node.setAttribute("aria-label", label);
        node.setAttribute("aria-pressed", (chordDraft?.keys || selected).has(item.id));
        const location = item.matrix && tr`Матрица ${item.matrix.join(",")}`;
        const details = bindingTooltip(binding, appearance);
        const available = appearance.role === "dance" && !marks.some(({kind}) => kind === "dance")
            ? t("Действия Tap Dance не указаны.") : "";
        node.title = [[label, location].filter(Boolean).join(" · "), details, available,
            ...marks.map((mark) => gestureTooltip(mark, layer))].filter(Boolean).join("\n");
        if (mode === "geometry") node.dataset.drag = "";
        else if (layerEntry) {
            const label = t("Переход на этот слой");
            node.title += " · " + label;
            node.setAttribute("aria-description", label);
        }
    }
    const held = layerEntry && (!printing || metrics.unit || $("print-sheet").classList.contains("highlight-print"));
    if (held) node.dataset.held = "";
    if (item.color) {
        node.dataset.color = "";
        node.style.setProperty("--cap-color", item.color);
        const [r, g, b] = [1, 3, 5].map((index) => parseInt(item.color.slice(index, index + 2), 16));
        node.style.setProperty("--ink", 0.299 * r + 0.587 * g + 0.114 * b > 140 ? "#242132" : "#ffffff");
    }
    if (item.decal) node.dataset.decal = "";
    if (item.stepped) node.dataset.stepped = "";
    if (item.ghosted) node.dataset.ghosted = "";
    if (item.homing && !item.decal) node.append(element("span", "key-homing"));
    drawKeyFace(node, item);
    const labels = element("span", "key-labels");
    const heldLegend = layerEntry && !cells.slice(6, 9).some(Boolean);
    if (heldLegend) cells[7] = M.layerName(layer);
    const automaticHold = heldLegend || (binding && ["lt", "mt"].includes(binding.kind) && !binding.legends?.[7] &&
        cells[7] && !cells[6] && !cells[8]);
    const pairedLegends = automaticHold && wideCenter && cells[4];
    const shortcut = M.splitModifiedKeycode(binding?.value || binding?.tap || "");
    if (pairedLegends) labels.classList.add("tap-hold-labels");
    cells.slice(0, 9).forEach((value, index) => {
        if (!value) return;
        const main = index === 4 && wideCenter;
        const modified = index === 4 && !binding?.legends?.[4] && shortcut.modifiers.size > 0;
        const display = modified ? caption(shortcut.code) : value;
        const parts = display.split(/\s+|(?<=[/\-])/u).filter(Boolean);
        const classes = main ? " main-legend" :
            index === 7 && automaticHold ? " hold-legend keycap-hold" : "";
        const label = keyLegend(display, classes);
        if (main && !geometry && binding && !binding.legends?.[4] && !modified) {
            const pair = DmkKeycaps.shiftedPair(shortcut.code);
            if (pair) DmkKeycaps.applyShiftedLegend(label, pair[1]);
        }
        if (main && legendMeasure) {
            const width = Math.max(1, ...parts.map((part) => legendMeasure.measureText(part).width)) / 100;
            label.style.setProperty("--legend-fit", 76 / width + "cqi");
        }
        const row = Math.floor(index / 3);
        const onlyInRow = cells.slice(row * 3, row * 3 + 3).filter(Boolean).length === 1;
        label.style.gridColumn = onlyInRow ? "1 / -1" : String(index % 3 + 1);
        label.style.gridRow = String(row + 1);
        if (main && parts.length > 1 && !pairedLegends) {
            const hasTop = cells.slice(0, 3).some(Boolean);
            const hasBottom = cells.slice(6, 9).some(Boolean);
            label.style.gridRow = `${hasTop ? 2 : 1} / ${hasBottom ? 3 : 4}`;
        }
        label.style.textAlign = ["left", "center", "right"][index % 3];
        labels.append(label);
    });
    node.append(labels);
    const front = cells.slice(9);
    if (front.some((value) => value.trim())) node.append(element("span", "key-front", front.map((value, index) => {
        const child = keyLegend(value);
        child.style.textAlign = ["left", "center", "right"][index];
        return child;
    })));
    const badges = [held ? "↓" : appearance.badge, ...marks.map((mark) => mark.marker)].filter(Boolean);
    const markers = badges.length ? element("span", "key-markers", badges.map((badge) => element("span", "marker", badge))) : null;
    if (shortcut.modifiers.size) {
        const modifiers = element("span", "keycap-modifiers", [...shortcut.modifiers].map((modifier) =>
            element("span", "", M.keycodeModifiers[modifier].replace(" ", "").slice(0, 2))));
        node.append(element("span", "keycap-top", markers ? [modifiers, markers] : [modifiers]));
    } else if (markers) node.append(markers);
    setPosition(node, item, metrics, printing && !metrics.unit);
    return node;
}

function metricsFor(items, printing) {
    const bounds = M.bounds(items);
    if (printing) return bounds;
    const inset = 6;
    const unit = Math.min(68, Math.max(26, (viewport.clientWidth - 57) / bounds.width),
        Math.max(26, (viewport.clientHeight - 55) / bounds.height)) * zoom;
    return {...bounds, unit, inset};
}

function renderBoard(target = boardElement, layer = mode === "geometry" ? project.layers[0] : activeLayer(), printing = false, compact = false) {
    DmkKeycaps.applyView(target, printing && !$("print-sheet").classList.contains("color-print") ? "mono" : undefined);
    const items = visibleKeys();
    if (legendMeasure) legendMeasure.font = "650 100px " + getComputedStyle(boardElement).fontFamily;
    const metrics = metricsFor(items, printing);
    const markers = printing || mode === "layers" ? markerInfo(layer, items) : [];
    if (printing) {
        const widthPerUnit = (compact ? 126 : 214) / metrics.width;
        const heightPerUnit = (compact ? 52 : 113) / metrics.height;
        target.style.width = metrics.width * Math.min(widthPerUnit, heightPerUnit) + "mm";
        target.style.maxWidth = "100%";
        target.style.aspectRatio = metrics.width + " / " + metrics.height;
        target.style.setProperty("--board-width", metrics.width);
        target.style.setProperty("--print-unit", Math.min(widthPerUnit, heightPerUnit) + "mm");
    } else {
        boardMetrics = metrics;
        target.style.width = (metrics.width * metrics.unit + 2 * metrics.inset) + "px";
        target.style.height = (metrics.height * metrics.unit + 2 * metrics.inset) + "px";
        target.style.setProperty("--u", metrics.unit + "px");
        $("zoom-reset").textContent = Math.round(zoom * 100) + "%";
        $("zoom-out").disabled = zoom <= 0.5;
        $("zoom-in").disabled = zoom >= 2.5;
        viewport.querySelector(".empty-board")?.remove();
        if (!items.length) viewport.append(element("p", "empty-board", t("Добавьте клавишу, сетку или импортируйте геометрию.")));
    }
    const entries = printing || mode === "layers" ? layerEntryKeys(layer) : new Set();
    target.replaceChildren(...items.map((item) =>
        makeKey(item, layer, markers.filter((mark) => mark.keys.includes(item.id)), metrics, printing, entries.has(item.id))));
}

function renderBoardAndGestures() {
    renderBoard();
    renderGestures();
}

function renderVariants() {
    const labels = M.variants(project);
    const bar = $("variant-bar");
    bar.hidden = !labels.length;
    const editVariants = $("add-variant-group");
    editVariants.hidden = mode !== "geometry";
    editVariants.textContent = t(labels.length ? "Редактировать варианты раскладки" : "＋ Варианты раскладки");
    bar.replaceChildren(...labels.map((label, index) => {
        const options = Array.isArray(label) ? label.slice(1) : [t("Выкл."), t("Вкл.")];
        const control = select(options.map((text, value) => [value, text]), String(choices[index] ?? 0));
        control.onfocus = () => { variantGroupIndex = index; };
        control.onchange = () => {
            variantGroupIndex = index;
            choices[index] = Number(control.value);
            setSelection([]);
            persist();
            render();
        };
        return field(Array.isArray(label) ? label[0] : label, control);
    }));
}

let variantGroupIndex = 0;
$("add-variant-group").onclick = openVariantGroup;

function openVariantGroup() {
    const labels = M.variants(project);
    const name = input("", {placeholder: "Layout", required: true});
    const options = element("textarea");
    Object.assign(options, {rows: 3, placeholder: "ANSI\nJIS", required: true});
    const index = Math.min(variantGroupIndex, Math.max(0, labels.length - 1));
    const label = labels[index];
    name.value = (Array.isArray(label) ? label[0] : label) || "";
    options.value = (Array.isArray(label) ? label.slice(1) : label ? [t("Выкл."), t("Вкл.")] : []).join("\n");
    openDialog(t("Варианты раскладки"), element("div", "fields", [
        field(t("Подпись рядом со списком"), name),
        field(t("Пункты списка, по одному на строку"), options),
    ]), () => edit(() => M.setVariantGroup(project, name.value, options.value.trim().split(/\r?\n/), index)),
    t(labels.length ? "Сохранить" : "Добавить"));
}

function renderVariantAssignment(body, items) {
    const labels = M.variants(project);
    if (!labels.length) return;
    const value = items[0].option?.join(",") || "";
    const mixed = items.some((item) => (item.option?.join(",") || "") !== value);
    const options = [["", t("Общая для всех вариантов")]];
    for (const [index, label] of labels.entries()) {
        const [name, ...values] = Array.isArray(label) ? label : [label, t("Выкл."), t("Вкл.")];
        for (const [choice, title] of values.entries()) options.push([`${index},${choice}`, name + " · " + title]);
    }
    if (mixed) options.unshift([":mixed", t("Разные варианты")]);
    const control = select(options, mixed ? ":mixed" : value);
    if (mixed) control.options[0].disabled = true;
    control.onchange = () => edit(() => {
        const option = control.value ? control.value.split(",").map(Number) : null;
        for (const item of items) item.option = option && [...option];
        if (option) {
            variantGroupIndex = option[0];
            choices[option[0]] = option[1];
        }
    });
    body.append(field(t("Вариант геометрии"), control));
}

function renderLayers() {
    const bar = $("layer-bar");
    const actions = $("layer-actions");
    bar.hidden = actions.hidden = mode !== "layers";
    if (bar.hidden) return;
    const current = activeLayer();
    const controls = project.layers.map((layer, i) => {
        const control = button(`${i} · ${M.layerName(layer)}`, () => {
            activeId = layer.id;
            persist();
            render();
            $("layer-bar").querySelector('[aria-pressed="true"]')?.focus();
        }, "layer-button");
        control.setAttribute("aria-pressed", layer === current);
        return control;
    });
    const add = iconButton(t("Добавить слой"), "M12 5v14M5 12h14", () => addLayer(false), "soft");
    const copy = iconButton(t("Дублировать слой"), "M9 9h12v12H9zM15 6V3H3v12h3", () => addLayer(true));
    const rename = iconButton(t("Переименовать слой"), "m4 16-1 5 5-1L21 7l-4-4L4 16zm10-10 4 4", renameLayer);
    const remove = iconButton(t("Удалить слой"), "M4 6h16M9 6V3h6v3M6 6l1 15h10l1-15M10 10v7m4-7v7", deleteLayer, "danger");
    add.disabled = copy.disabled = project.layers.length >= M.MAX_LAYERS;
    remove.disabled = project.layers.length === 1;
    bar.replaceChildren(...controls);
    actions.replaceChildren(add, copy, rename, remove);
}

function render() {
    if (!project.keys.length) mode = "geometry";
    const geometry = mode === "geometry";
    const visible = new Set(visibleKeys().map((item) => item.id));
    const count = visible.size;
    setSelection([...selected].filter((id) => visible.has(id)), visible.has(selectionAnchor) ? selectionAnchor : null);
    activeId = activeLayer().id;
    if (geometry || chordDraft?.layer !== activeLayer()) chordDraft = null;
    $("project-name").value = M.projectName(project);
    $(geometry ? "layer-mode" : "geometry-mode").removeAttribute("aria-current");
    $(geometry ? "geometry-mode" : "layer-mode").setAttribute("aria-current", "step");
    $("layer-mode").disabled = !project.keys.length;
    $("gestures-card").hidden = geometry;
    viewport.setAttribute("aria-label", geometry ? t("Геометрия клавиатуры") : t("Назначения клавиш"));
    $("key-count").textContent = count + t(" кл.");
    const hint = geometry ? t("Потяните по фону для выделения.") : t("Выберите клавишу для назначения.");
    $("canvas-hint").textContent = $("canvas-hint").title = hint;
    $("add-key-group").hidden = $("delete-key").hidden = $("snap-group").hidden = !geometry;
    $("add-key").disabled = project.keys.length >= M.MAX_KEYS;
    $("add-key-options").open = false;
    renderAddKeyMenu();
    renderSnap();
    $("print-button").disabled = $("snapshot-button").disabled = !count;
    renderVariants();
    renderLayers();
    renderBoard();
    renderInspector();
    renderGestures();
    updateUndo();
}

function applyMode(value) {
    if (value === "layers" && !project.keys.length) return;
    mode = value;
    if (selected.size > 1 && value === "layers") setSelection([]);
    persist();
    render();
}

function setSelection(ids, anchor = ids[0] ?? null) {
    selected.clear();
    for (const id of ids) selected.add(id);
    selectionAnchor = anchor;
}

function pickKey(id, {toggle = false, range = false} = {}) {
    if (range) {
        const order = visibleKeys().map((item) => item.id);
        const anchor = order.includes(selectionAnchor) ? selectionAnchor : id;
        const [start, end] = [order.indexOf(anchor), order.indexOf(id)].sort((a, b) => a - b);
        const between = order.slice(start, end + 1);
        setSelection(toggle ? [...selected, ...between] : between, anchor);
    } else if (toggle && selected.has(id)) {
        selected.delete(id);
        if (selectionAnchor === id) selectionAnchor = [...selected].at(-1) ?? null;
    } else if (toggle) {
        selected.add(id);
        selectionAnchor = id;
    } else setSelection([id]);
    updateSelection();
}

function updateSelection() {
    for (const node of boardElement.children) node.setAttribute("aria-pressed", selected.has(node.dataset.key));
    renderInspector();
}

function numberControl(value, minimum, maximum, change, step = "any") {
    const control = input(value, {type: "number", min: minimum, max: maximum, step});
    control.defaultValue = String(value);
    control.onchange = () => {
        if (control.value === "" || !control.checkValidity()) {
            control.value = control.defaultValue;
            return;
        }
        change(control.valueAsNumber);
        control.defaultValue = control.value;
    };
    return control;
}

function details(label, children) {
    return element("details", "", [element("summary", "", label), ...children]);
}

function renderGeometryControls(body, item) {
    const numeric = (name, value, min, max, change) =>
        field(name, numberControl(value, min, max, (number) => edit(() => change(number), renderBoard)));
    const xField = numeric("X, u", item.x, -256, 256, (x) => M.moveKey(item, x, item.y));
    const yField = numeric("Y, u", item.y, -256, 256, (y) => M.moveKey(item, item.x, y));
    const pivotXField = numeric(t("Центр поворота X, u"), item.rx, -256, 256, (rx) => { item.rx = rx; });
    const pivotYField = numeric(t("Центр поворота Y, u"), item.ry, -256, 256, (ry) => { item.ry = ry; });
    const main = [
        xField,
        yField,
        numeric(t("Ширина, u"), item.w, 0.25, 32, (w) => { item.w = w; }),
        numeric(t("Высота, u"), item.h, 0.25, 32, (h) => { item.h = h; }),
        numeric(t("Угол, °"), item.r, -360, 360, (r) => {
            M.rotateKey(item, r);
            for (const [field, value] of [[xField, item.x], [yField, item.y], [pivotXField, item.rx], [pivotYField, item.ry]]) {
                const control = field.querySelector("input");
                control.value = control.defaultValue = String(value);
            }
        }),
    ];
    const color = input(item.color || "#ffffff", {type: "color"});
    color.onchange = () => edit(() => { item.color = color.value; }, renderBoard);
    main.push(field(t("Цвет"), color));
    body.append(element("div", "fields fields-2", main));
    renderVariantAssignment(body, [item]);

    const matrix = input(item.matrix?.join(",") || "", {placeholder: t("Например, 0,4"), pattern: "\\s*[0-9]{1,3}\\s*,\\s*[0-9]{1,3}\\s*"});
    matrix.onchange = () => {
        const value = matrix.value.trim();
        const coords = value.split(",").map(Number);
        if (value && (!matrix.checkValidity() || coords.some((part) => part > 254))) {
            matrix.value = item.matrix?.join(",") || "";
            showNotice(t("Введите строку и столбец матрицы от 0 до 254."));
            return;
        }
        edit(() => { item.matrix = value ? coords : null; }, renderBoard);
        $("selection-id").textContent = item.matrix?.join(", ") || "";
    };
    const position = item.encoder ? element("p", "field-note field-wide", tr`Энкодер ${item.encoder[0]}, направление ${item.encoder[1]}`) :
        field(t("Строка, столбец матрицы"), matrix, true);
    const pivot = element("div", "fields fields-2", [position, pivotXField, pivotYField]);
    const extraToggle = input("", {type: "checkbox", checked: Boolean(item.extra)});
    const extraFields = element("div", "fields fields-2");

    function renderExtra() {
        extraFields.replaceChildren();
        if (!item.extra) return;
        for (const [property, name, min] of [["x", t("Смещение X"), -32], ["y", t("Смещение Y"), -32], ["w", t("Ширина"), 0.25], ["h", t("Высота"), 0.25]]) {
            extraFields.append(numeric(name, item.extra[property], min, 32, (value) => { item.extra[property] = value; }));
        }
    }
    extraToggle.onchange = () => {
        edit(() => { item.extra = extraToggle.checked ? {x: 0, y: 1, w: 1.5, h: 1} : null; }, renderBoard);
        renderExtra();
    };
    renderExtra();
    const advanced = details(t("Матрица, поворот и форма"), [pivot, element("label", "check-row", [extraToggle, t("Второй прямоугольник")]),
        extraFields]);
    const flags = [["ghosted", "Полупрозрачная"], ["stepped", "Ступенчатая клавиша"], ["homing", "Домашняя метка"],
        ["decal", "Текстовое поле"]].map(([property, name]) => {
        const toggle = input("", {type: "checkbox", checked: item[property]});
        toggle.onchange = () => edit(() => { item[property] = toggle.checked; }, renderBoard);
        return element("label", "check-row", [toggle, t(name)]);
    });
    body.append(advanced, element("div", "key-flags", flags));
    body.append(legendControls(item.legends, (index, value) => edit(() => { item.legends[index] = value; }, renderBoardAndGestures), t("Легенды геометрии")));
}

const legendSymbols = ["↖", "↑", "↗", "←", "•", "→", "↙", "↓", "↘", "↙", "↓", "↘"];
const positions = ["Верх слева", "Верх по центру", "Верх справа", "Середина слева", "Центр", "Середина справа",
    "Низ слева", "Низ по центру", "Низ справа", "Торец слева", "Торец по центру", "Торец справа"];

function legendControls(legends, change, title) {
    const fields = element("div", "fields fields-3 legend-fields", positions.map((name, index) => {
        const control = input(legends?.[index] || "", {placeholder: index < 9 ? legendSymbols[index] : t("Торец")});
        control.setAttribute("aria-label", t(name));
        control.title = t(name);
        control.onchange = () => change(index, control.value);
        return control;
    }));
    return details(title, [fields]);
}

function renderBindingControls(body, item) {
    const layer = activeLayer();
    const binding = layer.bindings[item.id] || {kind: "code", value: "", legends: []};
    const kind = binding.kind;
    const types = [["code", t("Кейкод")], ["mt", t("Hold/Tap · модификатор")],
        ["lt", t("Hold/Tap · слой")], ["label", t("Только текст")], ["none", t("Легенда геометрии")]];
    const type = select(types, kind);
    const save = (next, redraw = renderBoardAndGestures) => edit(() => {
        layer.bindings[item.id] = next;
    }, redraw);
    type.onchange = () => {
        const value = binding?.value || binding?.tap || "";
        const legends = kind === "label" && type.value !== "label" ? [] :
            (binding?.legends || (type.value === "label" ? [...item.legends] : []));
        const target = project.layers.find((candidate) => candidate !== layer) || layer;
        const next = {
            none: {kind: "none"}, code: {kind: "code", value, legends}, label: {kind: "label", legends},
            mt: {kind: "mt", tap: value, modifier: binding?.modifier || "LCTL", legends},
            lt: {kind: "lt", tap: value, target: binding?.target || target.id, legends},
        };
        save(next[type.value], () => {
            renderBoardAndGestures();
            renderInspector();
            $("binding-type").focus();
        });
    };
    type.id = "binding-type";
    const fields = element("div", "fields binding-controls", [field(t("Тип назначения"), type)]);
    if (["code", "lt", "mt"].includes(kind)) {
        const property = kind === "code" ? "value" : "tap";
        const current = M.splitModifiedKeycode(binding[property]);
        const updateCode = (value) => {
            const next = M.modifiedKeycode(value, current.modifiers);
            if (next !== binding[property]) {
                edit(() => {
                    binding[property] = next;
                    layer.bindings[item.id] = binding;
                }, renderBoardAndGestures);
            }
        };
        const code = keycodeField(t(kind === "code" ? "Кейкод или выражение" : "Tap · короткое нажатие"),
            current.code, updateCode);
        fields.append(code.contents);
        const checks = Object.entries(M.keycodeModifiers).map(([modifier, label]) => {
            const control = input("", {type: "checkbox", checked: current.modifiers.has(modifier)});
            control.onchange = () => {
                if (control.checked) current.modifiers.add(modifier);
                else current.modifiers.delete(modifier);
                updateCode(code.read());
            };
            return element("label", "check-row", [control, label]);
        });
        const modifierMenu = details(t("Модификаторы"), [element("div", "fields fields-2", checks)]);
        modifierMenu.open = current.modifiers.size > 0;
        fields.append(modifierMenu);
    }
    if (kind === "mt") {
        const options = Object.entries(M.modifierNames);
        if (!Object.hasOwn(M.modifierNames, binding.modifier)) {
            options.push([binding.modifier, M.holdModifierLabel(binding.modifier)]);
        }
        const modifier = select(options, binding.modifier);
        modifier.onchange = () => edit(() => { binding.modifier = modifier.value; }, renderBoard);
        fields.append(field(t("Hold · модификатор"), modifier));
    }
    if (kind === "lt") {
        const target = select(project.layers.map((candidate, index) => [candidate.id, `${index} · ${M.layerName(candidate)}`]), binding.target);
        target.onchange = () => edit(() => { binding.target = target.value; }, renderBoard);
        fields.append(field(t("Hold · слой"), target));
    }
    if (kind !== "none") {
        const legends = binding.legends ||= [];
        const custom = legendControls(legends,
            (index, value) => edit(() => {
                legends[index] = value;
                layer.bindings[item.id] = binding;
            }, renderBoardAndGestures),
            t(kind === "label" ? "Только текст" : "Легенды слоя"));
        custom.open = kind === "label";
        fields.append(custom);
    }
    renderAssignmentActions(fields, item, layer);
    body.append(fields);
}

let assignmentActionsOpen = false;
function renderAssignmentActions(body, item, layer) {
    const chords = layer.gestures.filter(({kind}) => kind === "chord");
    const chord = chords.find(({keys}) => keys.includes(item.id));
    const dances = layer.gestures.filter(({kind}) => kind === "dance");
    const dance = dances.find(({keys}) => keys.includes(item.id));
    const chordChoices = [["", t("Нет")], ...chords.map(({id, name}, index) => [
        id, name ? tr`Аккорд ${index + 1}` + " · " + name : tr`Аккорд ${index + 1}`,
    ])];
    if (layer.gestures.length < 100) chordChoices.push([":new", t("Новый аккорд")]);
    const chordSelect = select(chordChoices, chord?.id || "");
    chordSelect.onchange = () => {
        if (chordSelect.value === ":new") {
            chordSelect.value = chord?.id || "";
            openChordEditor(layer, null, [item.id], chord?.id);
        } else edit(() => M.assignGesture(layer, "chord", item.id, chord?.id, chordSelect.value));
    };

    const binding = layer.bindings[item.id];
    const macroIndex = M.macroSlot(binding);
    const macroSelect = select([["", t("Без макроса")], ...Array.from({length: 32}, (_, index) =>
        [String(index), "M" + index])], macroIndex >= 0 && macroIndex < 32 ? String(macroIndex) : "");
    macroSelect.onchange = () => edit(() => {
        if (macroSelect.value || macroIndex >= 0) {
            const value = macroSelect.value ? M.numericCode(0x7700 + Number(macroSelect.value)) : "";
            if (binding?.kind === "lt" || binding?.kind === "mt") binding.tap = value;
            else layer.bindings[item.id] = {kind: "code", value, legends: binding?.kind === "code" ? binding.legends : []};
        }
    });

    const chordControls = [field(t("Аккорды"), chordSelect)];
    if (chord) {
        if (chord.keys.length === 1) chordControls.push(element("p", "field-note", t("Выберите этот аккорд ещё на одной клавише.")));
        chordControls.push(button(t("Изменить аккорд"), () => openGesture(chord.id)));
    }
    const danceChoices = [["", t("Нет")], ...dances.map(({id, name}, index) =>
        [id, name ? `Tap Dance ${index + 1} · ${name}` : `Tap Dance ${index + 1}`])];
    if (layer.gestures.length < 100) danceChoices.push([":new", t("Новый Tap Dance")]);
    const danceSelect = select(danceChoices, dance?.id || "");
    danceSelect.onchange = () => {
        if (danceSelect.value === ":new") {
            danceSelect.value = dance?.id || "";
            openGesture(undefined, {kind: "dance", keys: [item.id]}, dance?.id);
        } else edit(() => M.assignGesture(layer, "dance", item.id, dance?.id, danceSelect.value));
    };
    const danceControls = [field("Tap Dance", danceSelect)];
    if (dance) danceControls.push(button(t("Изменить Tap Dance"), () => openGesture(dance.id)));
    const macroControls = [field(t("Макросы"), macroSelect)];
    if (macroIndex >= 0) {
        const description = element("textarea");
        Object.assign(description, {rows: 3, maxLength: 1000, value: project.macros[macroIndex] || "",
            placeholder: t("Например: Ctrl+C, пауза 50 мс, Ctrl+V")});
        description.onchange = () => edit(() => {
            const value = description.value.trim();
            if (value) project.macros[macroIndex] = value;
            else delete project.macros[macroIndex];
        }, renderBoard);
        macroControls.push(field(t("Что делает макрос"), description));
    }
    const groups = [chordControls, danceControls, macroControls].map((controls) =>
        element("div", "fields assignment-group", controls));
    const menu = details(t("Дополнительно"), [element("div", "fields", groups)]);
    menu.open = assignmentActionsOpen;
    menu.ontoggle = () => { if (menu.isConnected) assignmentActionsOpen = menu.open; };
    body.append(menu);
}

function renderInspector() {
    const body = $("inspector-body");
    const items = selectedKeys();
    $("delete-key").disabled = !items.length;
    const item = items[0];
    const geometry = mode === "geometry";
    $("inspector-title").textContent = geometry ? t("Свойства клавиши") : t("Назначение клавиши");
    $("selection-id").textContent = items.length > 1 ? items.length + t(" кл.") :
        item?.matrix?.join(", ") || (item ? String(project.keys.indexOf(item) + 1).padStart(2, "0") : "");
    body.replaceChildren();
    if (chordDraft) {
        renderChordEditor(body);
        return;
    }
    if (!item) {
        body.append(element("p", "field-note", t("Выберите клавишу на схеме.")));
        return;
    }
    if (!geometry) {
        renderBindingControls(body, item);
        return;
    }
    if (items.length === 1) {
        renderGeometryControls(body, item);
        if (item.color) body.append(element("div", "inspector-actions",
            [button(t("Цвет темы"), () => edit(() => { item.color = ""; }))]));
        return;
    }
    renderVariantAssignment(body, items);
    body.append(element("p", "field-note", t("Перетащите одну из выбранных клавиш, чтобы переместить группу.")));
    const dx = input(0, {type: "number", step: "any", min: -256, max: 256});
    const dy = input(0, {type: "number", step: "any", min: -256, max: 256});
    const angle = input(0, {type: "number", step: "any", min: -360, max: 360});
    const transform = element("form", "fields fields-2", [
        field(t("Смещение X, u"), dx),
        field(t("Смещение Y, u"), dy),
        field(t("Поворот группы, °"), angle),
    ]);
    const apply = element("button", "soft", t("Применить"));
    apply.type = "submit";
    apply.classList.add("group-transform-apply");
    transform.append(apply);
    transform.onsubmit = (event) => {
        event.preventDefault();
        const values = [dx, dy, angle].map((control) => Number(control.value));
        if (!values.some(Boolean)) return;
        edit(() => M.transformKeys(items, ...values), renderBoardAndGestures);
        transform.reset();
    };
    for (const control of [dx, dy, angle]) control.defaultValue = "0";
    body.append(transform);
    const fields = element("div", "fields fields-3 legend-fields", positions.map((name, index) => {
        const clear = button(legendSymbols[index], () => {
            edit(() => {
                for (const key of items) key.legends[index] = "";
            }, renderBoardAndGestures);
            clear.disabled = true;
        });
        clear.disabled = !items.some((key) => key.legends[index]);
        clear.title = tr`Очистить легенду · ${t(name)}`;
        clear.setAttribute("aria-label", clear.title);
        return clear;
    }));
    const batch = details(t("Очистить легенды выбранных клавиш"), [fields]);
    batch.open = true;
    body.append(batch);
}

function removeSelectedKeys() {
    const items = selectedKeys();
    if (!items.length) return;
    edit(() => {
        M.removeKeys(project, new Set(items.map(({id}) => id)));
        setSelection([]);
    });
    viewport.focus({preventScroll: true});
}

function renderGestureRow(gesture, layer, printing) {
    const row = element("div", "gesture-row");
    const keyNames = gesture.keys.map((id) => project.keys.find((item) => item.id === id))
        .filter(Boolean).map((item) => keyTitle(item, layer));
    const title = gesture.name || ({chord: t("Аккорд"), dance: "Tap Dance", other: t("Действие")})[gesture.kind];
    const heading = element("div", "gesture-name", [element("span", "marker", gesture.marker), element("strong", "", title)]);
    const keys = element("div", "gesture-combination");
    for (const [index, name] of keyNames.entries()) {
        if (index) keys.append(element("span", "gesture-plus", "+"));
        keys.append(element("kbd", "", name));
    }
    const steps = element("div", "gesture-results", gesture.steps.filter(({trigger, action}) => trigger || action)
        .map((step) => element("div", "gesture-result" + (M.tapCount(step) ? " tap-result" : ""), [
            ...(gestureCondition(step) ? [element("span", "gesture-trigger", gestureCondition(step))] : []),
            ...(step.action ? [element("strong", "", actionCaption(step.action))] : []),
        ])));
    if (gesture.description) steps.prepend(element("p", "macro-description", gesture.description));
    const flow = [...(keyNames.length ? [keys] : []), ...(steps.childElementCount ? [steps] : [])];
    row.append(heading);
    if (flow.length) row.append(element("div", "gesture-flow", flow));
    if (!printing && gesture.kind !== "macro") row.append(button(t("Изменить"), () => openGesture(gesture.id)));
    return row;
}

function layerActions(layer, items) {
    const slots = [...new Set(items.map((item) => M.macroSlot(layer.bindings[item.id])))]
        .filter((slot) => slot >= 0).sort((a, b) => a - b);
    return [...markerInfo(layer, items), ...slots.map((slot) => ({
        kind: "macro", marker: "M" + slot, name: tr`Макрос ${slot}`,
        keys: [], steps: [], description: project.macros[slot],
    }))];
}

function actionGroups(layer, items, printing) {
    const actions = layerActions(layer, items);
    return [["chord", t("Аккорды")], ["dance", "Tap Dance"], ["macro", t("Макросы")], ["other", t("Другое")]]
        .flatMap(([kind, name]) => {
            const matches = actions.filter((action) => action.kind === kind);
            return matches.length ? [element("section", "action-group", [
                element("h3", "", name),
                element("div", printing ? "print-gestures" : "action-grid",
                    matches.map((action) => renderGestureRow(action, layer, printing))),
            ])] : [];
        });
}

function renderGestures() {
    const layer = activeLayer();
    const groups = actionGroups(layer, visibleKeys(), false);
    $("gestures-description").textContent = tr`Слой «${M.layerName(layer)}»`;
    $("gestures").replaceChildren(...(groups.length ? groups :
        [element("p", "gesture-empty", t("Добавьте аккорд или Tap Dance в назначении клавиши."))]));
}

function openDialog(title, content, action, confirm = t("Готово")) {
    $("dialog-title").textContent = title;
    $("dialog-body").replaceChildren(content);
    $("dialog-submit").textContent = confirm;
    $("dialog-submit").hidden = !action;
    $("dialog-submit").disabled = false;
    $("dialog-error").hidden = true;
    submitDialog = action;
    if (!dialog.open) dialog.showModal();
    if (action) {
        const initial = content.querySelector("[autofocus], input:not([type=hidden]), select, textarea");
        (initial || $("dialog-submit")).focus();
    }
}

function dialogError(error) {
    $("dialog-error").textContent = error.message || String(error);
    $("dialog-error").hidden = false;
}

$("dialog-form").onsubmit = (event) => {
    event.preventDefault();
    if (!submitDialog) return;
    try {
        if (submitDialog() !== false) dialog.close();
    } catch (error) {
        dialogError(error);
    }
};
$("dialog-form").onkeydown = (event) => {
    if (event.key !== "Enter" || event.isComposing || event.defaultPrevented || !submitDialog ||
        $("dialog-submit").disabled || event.target.closest("button, summary")) return;
    if (event.target.closest("textarea, [contenteditable]") && !event.ctrlKey && !event.metaKey) return;
    event.preventDefault();
    event.currentTarget.requestSubmit($("dialog-submit"));
};
$("close-dialog").onclick = () => dialog.close();

function askName(title, value, action) {
    const name = input(value, {required: true, maxLength: 60, autofocus: true});
    openDialog(title, field(t("Название слоя"), name), () => {
        if (!name.value.trim()) throw Error(t("Введите название слоя."));
        action(name.value.trim());
    }, t("Сохранить"));
    name.focus();
    name.select();
}

function addLayer(copy) {
    const source = activeLayer();
    const index = project.layers.length;
    const proposal = copy ? M.layerName(source) + t(" (копия)") : tr`Слой ${index}`;
    askName(copy ? t("Копировать слой") : t("Добавить слой"), proposal, (name) => {
        edit(() => {
            const layer = !copy && name === proposal ? M.numberedLayer(index) : M.layer(name);
            if (copy) {
                layer.bindings = structuredClone(source.bindings);
                for (const binding of Object.values(layer.bindings)) {
                    if (binding.kind === "lt" && binding.target === source.id) binding.target = layer.id;
                }
                layer.gestures = source.gestures.map((item) => ({...structuredClone(item), id: M.id("gesture")}));
            }
            project.layers.push(layer);
            activeId = layer.id;
        });
    });
}

function renameLayer() {
    const layer = activeLayer();
    askName(t("Переименовать слой"), M.layerName(layer), (name) => edit(() => {
        layer.name = name;
        layer.defaultName = null;
    }));
}

function deleteLayer() {
    const layer = activeLayer();
    const references = project.layers.some((candidate) => candidate !== layer &&
        Object.values(candidate.bindings).some((binding) => binding.kind === "lt" && binding.target === layer.id));
    const message = references ? t("У связанных Hold/Tap сохранится Tap, а переключение на этот слой будет удалено.") : "";
    openDialog(t("Удалить слой"), element("div", "fields", [element("p", "", tr`Удалить слой «${M.layerName(layer)}»?`),
        ...(message ? [element("p", "field-note", message)] : [])]), () => edit(() => {
        const index = project.layers.indexOf(layer);
        project.layers.splice(index, 1);
        activeId = project.layers[Math.max(0, index - 1)].id;
        for (const current of project.layers) {
            for (const [id, binding] of Object.entries(current.bindings)) {
                if (binding.kind === "lt" && binding.target === layer.id) {
                    current.bindings[id] = {kind: "code", value: binding.tap, legends: binding.legends};
                }
            }
        }
    }), t("Удалить"));
}

function addKeys(rows, cols) {
    if (project.keys.length + rows * cols > M.MAX_KEYS) throw Error(tr`В проекте может быть до ${M.MAX_KEYS} клавиш.`);
    const taken = new Set(project.keys.flatMap(({matrix}) => matrix ? [matrix.join(",")] : []));
    const shapes = Array.from({length: rows * cols}, (_, i) => ({x: i % cols, y: Math.floor(i / cols)}));
    for (let row = 0; row <= 255 - rows; row++) {
        if (shapes.some(({x, y}) => taken.has(`${row + y},${x}`))) continue;
        insertKeys(shapes.map((shape) => ({...shape, matrix: [row + shape.y, shape.x]})));
        return;
    }
    throw Error(t("Нет свободных адресов для этой сетки."));
}

function openGrid() {
    const rows = input("3", {type: "number", min: 1, max: 32, required: true});
    const cols = input("5", {type: "number", min: 1, max: 32, required: true});
    openDialog(t("Добавить сетку клавиш"), element("div", "fields fields-2", [field(t("Ряды"), rows), field(t("Столбцы"), cols)]),
        () => addKeys(rows.valueAsNumber, cols.valueAsNumber), t("Добавить"));
}

function insertKeys(shapes) {
    if (project.keys.length + shapes.length > M.MAX_KEYS) throw Error(tr`В проекте может быть до ${M.MAX_KEYS} клавиш.`);
    const current = selectedKeys()[0];
    const visible = visibleKeys();
    const bounds = M.bounds(visible);
    const anchor = shapes.length === 1 && current ? M.bounds([current]) : null;
    const x = anchor ? anchor.left + anchor.width + 0.25 : visible.length ? Math.ceil(bounds.left) : 0;
    const y = anchor ? anchor.top : visible.length ? Math.ceil(bounds.top + bounds.height + 0.25) : 0;
    const group = Math.min(variantGroupIndex, M.variants(project).length - 1);
    const option = M.variantOption(project, choices, group);
    const items = shapes.map((shape) => M.key({...shape, option}));
    const inserted = M.bounds(items);
    edit(() => {
        for (const item of items) {
            M.moveKey(item, item.x + x - inserted.left, item.y + y - inserted.top);
            project.keys.push(item);
        }
        setSelection(items.map(({id}) => id));
    });
}

const keyPresetNames = {
    wideEnter: "Широкий угловой Enter",
    centerStepped: "Клавиша с центральной ступенькой",
    isoEnter: "ISO Enter",
    statusLeds: "Индикаторы",
    steppedCaps: "Ступенчатый Caps Lock",
};

function renderAddKeyMenu() {
    const options = $("add-key-options");
    const remaining = M.MAX_KEYS - project.keys.length;
    const item = (label, count, action) => {
        const control = button(label, () => {
            options.open = false;
            options.querySelector("summary").focus();
            action();
        });
        control.disabled = count > remaining;
        return control;
    };
    const counts = [1, 5, 10, 25].map((count) =>
        item(count === 1 ? t("Добавить 1 клавишу") : tr`Добавить ${count} клавиш`, count, () => addKeys(1, count)));
    const presets = Object.entries(M.keyPresets).map(([name, shapes]) =>
        item(t(keyPresetNames[name]), shapes.length, () => insertKeys(shapes)));
    counts.push(item(t("Сетка"), 1, openGrid));
    $("add-key-menu").replaceChildren(element("section", "", counts), element("section", "", presets));
}

function pasteGeometry(fragment) {
    if (!fragment?.keys.length) return;
    if (project.keys.length + fragment.keys.length > M.MAX_KEYS) {
        showNotice(tr`В проекте может быть до ${M.MAX_KEYS} клавиш.`);
        return;
    }
    const original = M.bounds(fragment.keys);
    const chosen = selectedKeys();
    const anchor = chosen.length ? M.bounds(chosen) : original;
    edit(() => {
        const group = Math.min(variantGroupIndex, M.variants(project).length - 1);
        const copies = M.pasteKeys(project, fragment, choices, anchor.left - original.left + 0.25,
            anchor.top - original.top + 0.25, group);
        setSelection(copies.map(({id}) => id));
    });
    focusSelectedKey();
}

function focusSelectedKey() {
    for (const node of boardElement.children) {
        if (selected.has(node.dataset.key)) {
            node.focus({preventScroll: true});
            return;
        }
    }
    viewport.focus({preventScroll: true});
}

const keycodeSearchNames = {
    KC_QUOT: "quote quotes quotation mark apostrophe single quote double quote кавычки апостроф",
    KC_LPRN: "left parenthesis open parenthesis opening parenthesis открывающая круглая скобка",
    KC_RPRN: "right parenthesis close parenthesis closing parenthesis закрывающая круглая скобка",
    KC_LBRC: "left bracket opening square bracket открывающая квадратная скобка",
    KC_RBRC: "right bracket closing square bracket закрывающая квадратная скобка",
    KC_LCBR: "left brace opening curly bracket открывающая фигурная скобка",
    KC_RCBR: "right brace closing curly bracket закрывающая фигурная скобка",
};

function pickerOptions() {
    const options = new Map();
    const optionsByCode = [...dmkViaCodes].sort(([left], [right]) => left - right);
    const customCodes = project.device?.customKeycodes || [];
    for (const [code, {title, names}] of optionsByCode) {
        if (customCodes[code - 0x7E00]) continue;
        const symbolic = names.split(" ")[0];
        const hex = M.numericCode(code);
        const value = symbolic.startsWith("KC_") && (code <= 0xA4 || (code >= 0xE0 && code <= 0xE7))
            ? symbolic : hex;
        const search = [names, names.replace(/KC_/g, "K_"), keycodeSearchNames[symbolic]].filter(Boolean).join(" ");
        const label = code >= 0x7700 && code <= 0x771F ? tr`Макрос ${code - 0x7700}` : title;
        options.set(value, {value, title: label, search: search + " " + title});
    }
    options.set("KC_NO", {value: "KC_NO", title: t("Нет действия"), search: "none no key KC_NO K_NO K_NULL XXXXXXX"});
    options.set("KC_TRNS", {value: "KC_TRNS", title: t("Прозрачная клавиша"), search: "trans transparent passthrough KC_TRNS K_TRNS _______"});
    for (const [value, title, search] of [
        ["K_LYRUP", t("Следующий слой"), "layer up next"],
        ["K_LYRDWN", t("Предыдущий слой"), "layer down previous"],
    ]) options.set(value, {value, title, search});
    const modifiers = ["LCTL", "LSFT", "LALT", "LGUI", "RCTL", "RSFT", "RALT", "RGUI"];
    for (const modifier of modifiers) {
        const value = `OSM(MOD_${modifier})`;
        options.set(value, {value, title: t("Одноразовый модификатор {0}", M.modifierNames[modifier]),
            search: `one-shot modifier OS_MOD MOD_${modifier}`});
    }
    if (/HHKB/i.test(project.device?.name || "")) {
        options.set("0x7C16", {value: "0x7C16", title: "Grave Escape", search: "KC_GESC"});
    }
    const layerActions = {
        TO: "Перейти на слой {0}",
        MO: "Слой {0} при удержании",
        DF: "Слой {0} по умолчанию",
        TG: "Включить или выключить слой {0}",
        OSL: "Слой {0} на одно нажатие",
    };
    for (const [index, layer] of project.layers.slice(0, 16).entries()) {
        for (const [code, label] of Object.entries(layerActions)) {
            const value = `${code}(${index})`;
            options.set(value, {value, title: t(label, index), search: `layer ${index} ${M.layerName(layer)}`});
        }
    }
    for (const [i, custom] of customCodes.entries()) {
        if (!custom) continue;
        const value = M.numericCode(0x7E00 + i);
        options.set(value, {value, title: custom.shortName || custom.name || value, search: [custom.name, custom.title].filter(Boolean).join(" ")});
    }
    return [...options.values()];
}

function keycodeField(label, initialValue, change = () => {}, display = null) {
    const readable = (value) => {
        const slot = M.macroSlot({kind: "code", value});
        return display ? display(value) : slot >= 0 ? tr`Макрос ${slot}` : /^0x/i.test(value) ? caption(value) : value;
    };
    let value = initialValue;
    const search = input(readable(value), {type: "search", placeholder: t("Кейкод, название или символ"), autocomplete: "off"});
    const results = element("div", "code-results");
    results.hidden = true;
    const contents = element("div", "keycode-field", [field(label, search), results]);
    const options = pickerOptions();
    const read = () => search.value.trim() === readable(value) ? value : search.value.trim();
    const commit = (next) => {
        value = next;
        search.value = readable(next);
        results.hidden = true;
        change(next);
    };
    function show() {
        const matches = M.searchKeycodes(options, search.value);
        results.replaceChildren(...(matches.length ? matches.map(({value: code, title}) => {
            const node = button("", () => {
                search.focus();
                commit(code);
            });
            node.append(element("span", "", title), element("code", "", code));
            return node;
        }) : [element("p", "field-note", t("Совпадений нет."))]));
        results.scrollTop = 0;
        results.hidden = false;
    }
    search.onfocus = search.oninput = show;
    search.onkeydown = (event) => {
        if (event.isComposing) return;
        const first = results.hidden ? null : results.querySelector("button");
        if (event.key === "Enter") {
            event.preventDefault();
            if (first && search.value.trim()) first.click();
            else commit(read());
        } else if (event.key === "ArrowDown" && first) {
            event.preventDefault();
            first.focus();
        }
    };
    contents.onkeydown = (event) => {
        if (event.key !== "Escape" || results.hidden) return;
        event.preventDefault();
        event.stopPropagation();
        search.focus();
        search.value = readable(value);
        results.hidden = true;
    };
    contents.onfocusout = (event) => {
        if (!contents.contains(event.relatedTarget)) commit(read());
    };
    return {contents, read};
}

function openChordEditor(layer, original, initialKeys, previousId) {
    chordDraft = {
        layer, original, previousId, firstKey: initialKeys[0], keys: new Set(initialKeys),
        description: original?.description || "", action: original?.steps[0]?.action || "",
    };
    renderBoardAndGestures();
    renderInspector();
}

function renderChordEditor(body) {
    const draft = chordDraft;
    const {layer, original} = draft;
    $("inspector-title").textContent = t(original ? "Изменить аккорд" : "Новый аккорд");
    $("selection-id").textContent = "";
    const description = element("textarea");
    Object.assign(description, {rows: 3, maxLength: 1000, value: draft.description});
    description.oninput = () => { draft.description = description.value; };
    const result = keycodeField(t("Кейкод аккорда"), draft.action, (value) => { draft.action = value; }, actionCaption);
    const save = button(t("Сохранить"), () => {
        if (!draft.keys.size) {
            showNotice(t("Выберите клавишу."));
            return;
        }
        const action = result.read();
        const steps = [...(action ? [{trigger: original?.steps[0]?.trigger || "", action}] : []),
            ...(original?.steps.slice(1) || [])];
        const next = {id: original?.id || M.id("chord"), kind: "chord", name: original?.name || "",
            keys: [...draft.keys], description: draft.description.trim(), steps};
        chordDraft = null;
        edit(() => {
            if (original) layer.gestures[layer.gestures.indexOf(original)] = next;
            else {
                layer.gestures.push(next);
                if (draft.previousId && draft.keys.has(draft.firstKey)) {
                    M.assignGesture(layer, "chord", draft.firstKey, draft.previousId, next.id);
                }
            }
        });
    }, "primary");
    const actions = element("div", "inspector-actions", [
        save, button(t("Отмена"), () => { chordDraft = null; render(); }),
    ]);
    if (original) actions.append(button(t("Удалить аккорд"), () => {
        chordDraft = null;
        edit(() => { layer.gestures = layer.gestures.filter(({id}) => id !== original.id); });
    }, "danger"));
    body.append(element("div", "fields", [
        element("p", "field-note", t("Щёлкните по клавишам аккорда на схеме.")),
        field(t("Что делает аккорд"), description), result.contents, actions,
    ]));
}

function openGesture(gestureId, defaults = {}, previousId) {
    const layer = activeLayer();
    const original = layer.gestures.find((gesture) => gesture.id === gestureId);
    if (original?.kind === "chord") {
        openChordEditor(layer, original, original.keys);
        return;
    }
    const source = original || {id: M.id("gesture"), kind: "dance", name: "", keys: [...selected], steps: [], ...defaults};
    const dance = source.kind === "dance";
    const steps = [];
    const list = element("div", "gesture-steps");
    function addStep({trigger = "", action = "", taps} = {}) {
        if (steps.length >= 20) return;
        const count = dance && M.tapCount({trigger, taps});
        const condition = count ? input(count, {type: "number", min: 1, max: 255, step: 1}) :
            input(trigger, {placeholder: t("Условие")});
        const keycode = keycodeField(t("Результат действия"), action, undefined, actionCaption);
        const step = {condition, keycode};
        const remove = button("×", () => {
            steps.splice(steps.indexOf(step), 1);
            row.remove();
        }, "icon-button");
        remove.setAttribute("aria-label", t("Удалить условие"));
        const row = element("div", "gesture-step", [
            field(t(count ? "Число нажатий" : "Условие"), condition), keycode.contents, remove,
        ]);
        steps.push(step);
        list.append(row);
    }
    const initialSteps = source.steps.length ? source.steps : dance ? [{taps: 1}, {taps: 2}] : [{}];
    for (const step of initialSteps) addStep(step);
    const add = button(t(dance ? "＋ Число нажатий" : "＋ Условие"), () => {
        if (!dance) {
            addStep();
            return;
        }
        const used = new Set(steps.map(({condition}) => condition.valueAsNumber));
        let taps = 1;
        while (used.has(taps)) taps++;
        addStep({taps});
    }, "soft");
    const contents = element("div", "fields", [list, add]);
    if (original) contents.append(button(t(dance ? "Удалить Tap Dance" : "Удалить действие"), () => {
        edit(() => { layer.gestures = layer.gestures.filter(({id}) => id !== original.id); });
        dialog.close();
    }, "danger"));
    const title = dance ? (original ? "Изменить Tap Dance" : "Добавить Tap Dance") : "Изменить действие";
    openDialog(t(title), contents, () => {
        const records = steps.flatMap(({condition, keycode}) => {
            const action = keycode.read();
            if (!action) return [];
            if (condition.type !== "number") return [{trigger: condition.value.trim(), action}];
            const taps = condition.valueAsNumber;
            if (!Number.isInteger(taps) || taps < 1 || taps > 255) throw Error(t("Число нажатий должно быть от 1 до 255."));
            return [{trigger: "", action, taps}];
        });
        if (!records.length) throw Error(t("Укажите хотя бы одно действие."));
        const counts = records.flatMap(({taps}) => taps ? [taps] : []);
        if (new Set(counts).size !== counts.length) throw Error(t("Для каждого числа нажатий укажите одно действие."));
        const entry = {...source, steps: records};
        edit(() => {
            if (original) layer.gestures[layer.gestures.indexOf(original)] = entry;
            else {
                layer.gestures.push(entry);
                if (dance && previousId) M.assignGesture(layer, "dance", entry.keys[0], previousId, entry.id);
            }
        });
    }, t("Сохранить"));
}

function chooseFile(handler) {
    receiveFile = handler;
    fileInput.value = "";
    fileInput.click();
}

fileInput.onchange = async () => {
    const file = fileInput.files[0];
    if (!file) return;
    try {
        if (file.size > 4 * 1024 * 1024) throw Error(t("Файл превышает 4 МБ."));
        const handler = receiveFile;
        handler(await file.text());
    } catch (error) {
        if (dialog.open) dialogError(error);
        else showNotice(error.message);
    }
};

function readJson(source) {
    try {
        return JSON.parse(source.replace(/^\uFEFF/, ""));
    } catch {
        throw Error(t("Не удалось прочитать JSON. Для KLE скачайте файл через Download JSON."));
    }
}

function installProject(next, layerMode = false, nextChoices = {}) {
    edit(() => {
        project = next;
        choices = nextChoices;
        mode = layerMode ? "layers" : "geometry";
        activeId = project.layers[0].id;
        zoom = 1;
        setSelection([]);
    });
}

function importDiaLayout(data) {
    const incoming = M.fromDiaLayout(data);
    installProject(incoming.project, true, incoming.choices);
    showNotice(incoming.unmatched
        ? tr`Раскладка загружена. Аккорды без однозначной привязки к клавишам: ${incoming.unmatched}.`
        : t("Раскладка из DIA загружена."));
    return true;
}

function importLayout(source) {
    const data = readJson(source);
    if (data?.format === "dia-layout") return importDiaLayout(data);
    else if (data?.format === "dia-backup") {
        const restored = M.fromDiaBackup(project, data);
        edit(() => {
            project = restored;
            mode = "layers";
        });
    } else if (data?.format === M.FORMAT) installProject(M.normalizeProject(data));
    else if (Array.isArray(data?.layers)) {
        const restored = M.fromDiaBackup(project, {format: "dia-backup", layers: data.layers});
        edit(() => {
            project = restored;
            mode = "layers";
        });
    } else if (Array.isArray(data?.layout) && Object.hasOwn(data, "uid")) {
        const incoming = M.fromVialLayout(project, data, choices);
        edit(() => {
            project = incoming.project;
            mode = "layers";
        });
        if (incoming.unmatched) {
            showNotice(tr`Раскладка загружена. Аккорды без однозначной привязки к клавишам: ${incoming.unmatched}.`);
            return true;
        }
    }
    else if (Array.isArray(data)) installProject(M.fromKle(data));
    else if (Array.isArray(data?.layouts?.keymap)) installProject(M.fromKle(data.layouts.keymap, data));
    else if (data && typeof data.layouts === "object" && data.layouts) {
        const variants = Object.keys(data.layouts).filter((name) => Array.isArray(data.layouts[name]?.layout));
        if (!variants.length) throw Error(t("В файле нет геометрии QMK."));
        if (variants.length > 1) {
            const choice = select(variants.map((name) => [name, name]), variants[0]);
            openDialog(t("Выбрать геометрию QMK"), field(t("Макрос раскладки"), choice), () => {
                installProject(M.fromQmk(data, choice.value));
                showNotice(t("Геометрия QMK загружена."));
            }, t("Импорт"));
            return false;
        }
        installProject(M.fromQmk(data, variants[0]));
    } else throw Error(t("Формат файла не распознан."));
    showNotice(t("Импорт завершён."));
    return true;
}

function openImport() {
    const source = element("textarea");
    Object.assign(source, {rows: 5, placeholder: t("Вставьте JSON")});
    const load = button(t("Выбрать файл…"), () => chooseFile((text) => {
        if (importLayout(text)) dialog.close();
    }), "soft");
    openDialog(t("Импорт раскладки"), element("div", "fields", [
        element("p", "field-note", t("Проект DMK, геометрия KLE, VIA/Vial или QMK. Для бэкапа DIA или файла .vil сначала загрузите геометрию той же клавиатуры.")),
        load, field(t("Или вставьте JSON"), source),
    ]), () => importLayout(source.value), t("Импорт"));
}

function download(data, fileName) {
    downloadBlob(new Blob([JSON.stringify(data, null, 2) + "\n"], {type: "application/json"}), fileName);
}

function downloadBlob(blob, fileName) {
    const url = URL.createObjectURL(blob);
    const link = element("a");
    link.href = url;
    link.download = fileName;
    link.click();
    setTimeout(() => URL.revokeObjectURL(url), 1000);
}

function radioOptions(name, options) {
    return element("div", "option-list", options.map(([value, title, detail], index) => {
        const control = input(value, {type: "radio", name, checked: index === 0});
        return element("label", "radio-row", [control, element("span", "", [title, ...(detail ? [element("small", "", detail)] : [])])]);
    }));
}

function openExport() {
    const formats = radioOptions("export-format", [
        ["project", t("Проект DMK"), t("Геометрия, все слои, легенды и действия.")],
        ["kle", "KLE JSON", t("Все слои текущего варианта, один под другим, с названиями.")],
        ["via", t("Описание VIA/Vial"), t("Геометрия с адресами матрицы и вариантами.")],
    ]);
    const vendor = input(project.device?.vendorId || "", {placeholder: "0xCAFE"});
    const product = input(project.device?.productId || "", {placeholder: "0x0001"});
    const ids = element("div", "fields fields-2", [field("VID", vendor), field("PID", product)]);
    ids.hidden = true;
    formats.onchange = () => {
        const format = formats.querySelector(":checked").value;
        ids.hidden = format !== "via";
    };
    openDialog(t("Экспорт раскладки"), element("div", "fields", [formats, ids]), () => {
        const format = formats.querySelector(":checked").value;
        const base = M.projectName(project).trim().replace(/[^\p{L}\p{N}_-]+/gu, "-").replace(/^-|-$/g, "") || "layout";
        if (format === "project") download(project, base + ".dmk.json");
        else if (format === "kle") {
            if (!visibleKeys().length) throw Error(t("Для экспорта KLE добавьте клавиши."));
            download(M.exportKleLayers(project, choices, caption), base + ".kle.json");
        } else download(M.exportVia(project, vendor.value.trim(), product.value.trim()), base + ".via.json");
    }, t("Скачать JSON"));
}

async function saveLayerSnapshot() {
    const items = visibleKeys();
    if (!items.length) return;
    const layer = activeLayer();
    const variants = M.variants(project).map((label, index) =>
        Array.isArray(label) ? label[1 + (choices[index] ?? 0)] : choices[index] ? label : "");
    const name = [M.projectName(project), M.layerName(layer), ...variants].filter(Boolean).join("-");
    const bounds = M.bounds(items);
    const unit = Math.min(80, 2400 / Math.max(bounds.width, bounds.height));
    const inset = 16;
    const width = Math.ceil(bounds.width * unit + 2 * inset);
    const height = Math.ceil(bounds.height * unit + 2 * inset);
    const metrics = {...bounds, unit, inset};
    const board = element("div", "board");
    Object.assign(board.style, {width: width + "px", height: height + "px", background: "var(--stage)"});
    board.style.setProperty("--u", unit + "px");
    DmkKeycaps.applyView(board);
    const markers = markerInfo(layer, items);
    const entries = layerEntryKeys(layer);
    if (legendMeasure) legendMeasure.font = "650 100px " + getComputedStyle(boardElement).fontFamily;
    board.append(...items.map((item) =>
        makeKey(item, layer, markers.filter((mark) => mark.keys.includes(item.id)), metrics, true, entries.has(item.id))));

    const serializer = new XMLSerializer();
    const svg = document.createElementNS("http://www.w3.org/2000/svg", "svg");
    svg.setAttribute("width", width);
    svg.setAttribute("height", height);
    const theme = document.documentElement;
    svg.setAttribute("data-theme", theme.dataset.theme || "midnight");
    for (const property of theme.style) {
        if (property.startsWith("--")) svg.style.setProperty(property, theme.style.getPropertyValue(property));
    }
    const style = document.createElementNS(svg.namespaceURI, "style");
    style.textContent = ["theme-styles", "keycap-styles", "layout-styles"].flatMap((id) => Array.from($(id).sheet.cssRules, (rule) => rule.cssText)).join("\n");
    const content = document.createElementNS(svg.namespaceURI, "foreignObject");
    content.setAttribute("width", "100%");
    content.setAttribute("height", "100%");
    content.append(board);
    svg.append(style, content);

    const image = new Image();
    image.src = "data:image/svg+xml;charset=utf-8," + encodeURIComponent(serializer.serializeToString(svg));
    await image.decode();
    const canvas = document.createElement("canvas");
    canvas.width = width * 2;
    canvas.height = height * 2;
    canvas.getContext("2d").drawImage(image, 0, 0, canvas.width, canvas.height);
    const blob = await new Promise((resolve) => canvas.toBlob(resolve, "image/png"));
    if (!blob) throw Error("PNG encoding failed");
    downloadBlob(blob, name.replace(/[^\p{L}\p{N}_-]+/gu, "-") + ".png");
}

let printAppearance = {colors: true, highlight: true};

function buildPrint({layers, compact = false, colors = printAppearance.colors, highlight = printAppearance.highlight}) {
    const container = $("print-sheet");
    container.classList.toggle("compact-print", compact);
    container.classList.toggle("color-print", colors && DmkKeycaps.readStyle() !== "mono");
    container.classList.toggle("highlight-print", highlight);
    const items = visibleKeys();
    container.replaceChildren(...layers.map((layer) => {
        const header = element("header", "sheet-header", [
            element("h1", "", M.projectName(project)),
            element("span", "", tr`Слой ${project.layers.indexOf(layer)} · ${M.layerName(layer)}`),
        ]);
        const diagram = element("div", "board");
        const sheet = element("section", "sheet", [header, element("figure", "", [diagram])]);
        renderBoard(diagram, layer, true, compact);
        const groups = actionGroups(layer, items, true);
        if (groups.length) sheet.append(element("h2", "", t("Дополнительно")), ...groups);
        return sheet;
    }));
}

let printSelection = null;
function openPrint() {
    const formats = radioOptions("print-scope", [
        ["active", t("Активный слой"), M.layerName(activeLayer())],
        ["compact", t("Все слои компактно"), t("Две колонки на листе с переносом по мере заполнения.")],
        ["all", t("Все слои крупно"), t("Каждый слой начинается с нового листа.")],
    ]);
    const palette = select([["color", t("Цвета клавиш")], ["mono", t("Чёрно-белая печать")]],
        printAppearance.colors && DmkKeycaps.readStyle() !== "mono" ? "color" : "mono");
    palette.disabled = DmkKeycaps.readStyle() === "mono";
    const highlight = input("", {type: "checkbox", checked: printAppearance.highlight});
    openDialog(t("Печать шпаргалки"), element("div", "fields", [
        formats, field(t("Цвет печати"), palette),
        element("label", "check-row", [highlight, t("Подсвечивать клавиши перехода на слой")]),
        element("p", "field-note", t("Формат A4, альбомная ориентация. В окне печати можно сохранить PDF.")),
    ]), () => {
        const scope = formats.querySelector(":checked").value;
        printAppearance = {colors: palette.disabled ? printAppearance.colors : palette.value === "color",
            highlight: highlight.checked};
        printSelection = {layers: scope === "active" ? [activeLayer()] : project.layers, compact: scope === "compact",
            ...printAppearance};
        dialog.close();
        buildPrint(printSelection);
        requestAnimationFrame(() => window.print());
    }, t("Печать"));
}
window.addEventListener("beforeprint", () => buildPrint(printSelection || {layers: [activeLayer()]}));
window.addEventListener("afterprint", () => {
    printSelection = null;
    $("print-sheet").replaceChildren();
});

viewport.addEventListener("pointerdown", (event) => {
    const node = event.target.closest("[data-key]");
    handledControlClick = null;
    if (mode !== "geometry" || !event.isPrimary || drag) return;
    if (!node) {
        if (event.button !== 0 || event.pointerType === "touch") return;
        suppressClick = false;
        const bounds = viewport.getBoundingClientRect();
        if (event.clientX >= bounds.left + viewport.clientLeft + viewport.clientWidth ||
            event.clientY >= bounds.top + viewport.clientTop + viewport.clientHeight) return;
        drag = {
            pointer: event.pointerId, startX: event.clientX, startY: event.clientY, started: false,
            marquee: true, previous: [...selected], previousAnchor: selectionAnchor,
            initial: event.ctrlKey || event.metaKey || event.shiftKey ? [...selected] : [],
        };
        event.preventDefault();
        viewport.focus({preventScroll: true});
        return;
    }
    if (isMac && event.ctrlKey && (event.button === 0 || event.button === 2)) {
        event.preventDefault();
        handledControlClick = node.dataset.key;
        pickKey(node.dataset.key, {toggle: true, range: event.shiftKey});
        node.focus({preventScroll: true});
        return;
    }
    if (event.button !== 0 || event.shiftKey || event.ctrlKey || event.metaKey) return;
    suppressClick = false;
    drag = {
        anchor: node.dataset.key, pointer: event.pointerId, startX: event.clientX, startY: event.clientY,
        metrics: boardMetrics, started: false,
    };
});
viewport.addEventListener("pointermove", (event) => {
    if (!drag || drag.pointer !== event.pointerId) return;
    const dx = event.clientX - drag.startX;
    const dy = event.clientY - drag.startY;
    if (!drag.started && Math.hypot(dx, dy) < 4) return;
    if (drag.marquee) {
        if (!drag.started) {
            drag.started = true;
            drag.overlay = element("div", "selection-rectangle");
            drag.overlay.setAttribute("aria-hidden", "true");
            viewport.append(drag.overlay);
            viewport.setPointerCapture(event.pointerId);
        }
        const left = Math.min(drag.startX, event.clientX), top = Math.min(drag.startY, event.clientY);
        const right = Math.max(drag.startX, event.clientX), bottom = Math.max(drag.startY, event.clientY);
        Object.assign(drag.overlay.style, {left: left + "px", top: top + "px",
            width: (right - left) + "px", height: (bottom - top) + "px"});
        const hits = [...boardElement.children].filter((node) =>
            [...node.querySelectorAll(".key-face")].some((face) => {
                const rect = face.getBoundingClientRect();
                return rect.left < right && rect.right > left && rect.top < bottom && rect.bottom > top;
            })).map((node) => node.dataset.key);
        const next = new Set([...drag.initial, ...hits]);
        if (next.size !== selected.size || [...next].some((id) => !selected.has(id))) {
            setSelection([...next]);
            updateSelection();
        }
        return;
    }
    if (!drag.started) {
        if (!selected.has(drag.anchor)) pickKey(drag.anchor);
        drag.before = snapshot();
        drag.items = selectedKeys().map((item) => ({
            item, x: item.x, y: item.y, node: boardElement.querySelector(`[data-key="${item.id}"]`),
        }));
        drag.started = true;
        viewport.setPointerCapture(event.pointerId);
        viewport.classList.add("dragging");
    }
    const step = snap && !event.altKey ? snapStep : 0.01;
    const xOffset = Math.round(dx / drag.metrics.unit / step) * step;
    const yOffset = Math.round(dy / drag.metrics.unit / step) * step;
    for (const {item, x, y, node} of drag.items) {
        M.moveKey(item, Math.max(-256, Math.min(256, x + xOffset)), Math.max(-256, Math.min(256, y + yOffset)));
        setPosition(node, item, drag.metrics, false);
    }
});

function finishDrag(event) {
    if (!drag || event.pointerId !== drag.pointer) return;
    const state = drag;
    drag = null;
    viewport.classList.remove("dragging");
    if (!state.started) return;
    suppressClick = true;
    if (state.marquee) {
        state.overlay.remove();
        if (event.type === "pointercancel") {
            setSelection(state.previous, state.previousAnchor);
            updateSelection();
        }
        return;
    }
    if (event.type === "pointercancel") ({project} = state.before);
    else if (state.items.some(({item, x, y}) => item.x !== x || item.y !== y)) record(state.before);
    render();
}
window.addEventListener("pointerup", finishDrag);
window.addEventListener("pointercancel", finishDrag);

boardElement.addEventListener("click", (event) => {
    if (suppressClick && event.detail !== 0) {
        suppressClick = false;
        return;
    }
    const node = event.target.closest("[data-key]");
    if (!node) return;
    if (event.ctrlKey && handledControlClick === node.dataset.key) {
        handledControlClick = null;
        return;
    }
    if (chordDraft) {
        const id = node.dataset.key;
        if (chordDraft.keys.has(id)) chordDraft.keys.delete(id);
        else chordDraft.keys.add(id);
        node.setAttribute("aria-pressed", String(chordDraft.keys.has(id)));
        return;
    }
    pickKey(node.dataset.key, {
        toggle: mode === "geometry" && (event.ctrlKey || event.metaKey),
        range: mode === "geometry" && event.shiftKey,
    });
});
boardElement.addEventListener("contextmenu", (event) => {
    if (mode === "geometry" && isMac && event.ctrlKey && event.target.closest("[data-key]")) event.preventDefault();
});
viewport.addEventListener("click", (event) => {
    if (!chordDraft && (event.target === viewport || event.target === boardElement) && !suppressClick) {
        setSelection([]);
        updateSelection();
        viewport.focus({preventScroll: true});
    }
    suppressClick = false;
});

function canUseShortcuts(target) {
    return !dialog.open && !drag?.started &&
        !target.closest?.("input, textarea, select, [contenteditable]:not([contenteditable=false]), summary, details[open] nav, #add-key-menu, #snap-menu");
}

function copyGeometry(cut = false) {
    const keys = selectedKeys();
    if (!keys.length) return null;
    clipboardKeys = M.copyKeys(project, keys);
    if (cut) clipboardKeys.cut = true;
    return clipboardKeys;
}

function clipboardWrite(event) {
    if (mode !== "geometry" || !canUseShortcuts(event.target) || !window.getSelection()?.isCollapsed) return;
    const clipboard = copyGeometry(event.type === "cut");
    if (!clipboard || !event.clipboardData) return;
    event.clipboardData.setData("text/plain", JSON.stringify(clipboard));
    event.preventDefault();
    if (event.type === "cut") removeSelectedKeys();
}
document.addEventListener("copy", clipboardWrite);
document.addEventListener("cut", clipboardWrite);

document.addEventListener("paste", (event) => {
    if (mode !== "geometry" || !canUseShortcuts(event.target)) return;
    const text = event.clipboardData?.getData("text/plain");
    const fragment = text ? M.readKeys(text) : clipboardKeys;
    if (!fragment) return;
    event.preventDefault();
    pasteGeometry(fragment);
});

document.addEventListener("keydown", (event) => {
    if (event.defaultPrevented || !canUseShortcuts(event.target) || event.isComposing) return;
    const primary = !event.altKey && (event.ctrlKey || event.metaKey);
    const key = /^[a-z]$/i.test(event.key) ? event.key.toLowerCase() : /^Key[A-Z]$/.test(event.code)
        ? event.code.slice(3).toLowerCase() : event.key;
    if (primary && key === "z") {
        event.preventDefault();
        if (event.shiftKey) restore(redo, undo);
        else restore(undo, redo);
        if (mode === "geometry") focusSelectedKey();
        return;
    }
    if (mode !== "geometry") return;
    if ((key === "Backspace" || key === "Delete") && !primary && !event.altKey && selectedKeys().length) {
        event.preventDefault();
        removeSelectedKeys();
        return;
    }
    const nativeClipboard = isMac ? event.metaKey : event.ctrlKey;
    if (primary && ["c", "x"].includes(key) && !nativeClipboard && window.getSelection()?.isCollapsed) {
        if (copyGeometry(key === "x")) {
            event.preventDefault();
            if (key === "x") removeSelectedKeys();
        }
        return;
    }
    if (primary && key === "v" && !nativeClipboard && clipboardKeys) {
        event.preventDefault();
        pasteGeometry(clipboardKeys);
        return;
    }
    if (primary && key === "a") {
        event.preventDefault();
        setSelection(visibleKeys().map(({id}) => id), selectionAnchor ?? undefined);
        updateSelection();
        return;
    }
    if (key === "Escape" && selected.size) {
        event.preventDefault();
        setSelection([]);
        updateSelection();
        return;
    }
    const items = selectedKeys();
    const offset = {ArrowLeft: [-1, 0], ArrowRight: [1, 0], ArrowUp: [0, -1], ArrowDown: [0, 1]}[key];
    if (!offset || !items.length || event.ctrlKey || event.metaKey || event.altKey) return;
    event.preventDefault();
    edit(() => {
        const step = event.shiftKey ? 1 : snap ? snapStep : 0.25;
        for (const item of items) M.moveKey(item, item.x + offset[0] * step, item.y + offset[1] * step);
    }, () => {
        renderBoard();
        renderInspector();
        focusSelectedKey();
    });
});

$("geometry-mode").onclick = () => applyMode("geometry");
$("layer-mode").onclick = () => applyMode("layers");
$("siteLanguage").onclick = () => {
    language = language === "ru" ? "en" : "ru";
    try { localStorage.setItem("dmk_lang", language); } catch { /* Local preferences may be unavailable. */ }
    renderLanguage();
    persist();
    render();
};

$("undo").onclick = () => restore(undo, redo);
$("redo").onclick = () => restore(redo, undo);
$("add-key").onclick = () => addKeys(1, 1);
$("delete-key").onclick = removeSelectedKeys;
for (const id of ["add-key-options", "snap-options"]) {
    const options = $(id);
    document.addEventListener("click", (event) => {
        if (options.open && !options.parentElement.contains(event.target)) options.open = false;
    });
    options.onkeydown = (event) => {
        if (event.key !== "Escape" || !options.open) return;
        event.preventDefault();
        options.open = false;
        options.querySelector("summary").focus();
    };
}
$("snap").onclick = () => {
    snap = !snap;
    persist();
    renderSnap();
};

function renderSnap() {
    const units = (step) => step + " u";
    $("snap").setAttribute("aria-pressed", snap);
    $("snap").textContent = snap ? tr`Шаг ${units(snapStep)}` : t("Свободный шаг");
    $("snap-menu").replaceChildren(...snapSteps.map((step) => {
        const option = button(units(step), () => {
            snapStep = step;
            snap = true;
            $("snap-options").open = false;
            $("snap-options").querySelector("summary").focus();
            persist();
            renderSnap();
        });
        option.setAttribute("aria-pressed", step === snapStep);
        return option;
    }));
}

$("inspector-body").addEventListener("wheel", (event) => {
    const control = event.target.closest("select");
    if (mode !== "layers" || !control || control !== document.activeElement ||
        !event.deltaY || event.ctrlKey || event.metaKey) return;
    event.preventDefault();
    const next = Math.max(0, Math.min(control.options.length - 1, control.selectedIndex + Math.sign(event.deltaY)));
    if (next === control.selectedIndex) return;
    control.selectedIndex = next;
    control.dispatchEvent(new Event("change", {bubbles: true}));
}, {passive: false});
$("zoom-reset").onclick = () => { zoom = 1; renderBoard(); };
$("zoom-out").onclick = () => { zoom = Math.max(0.5, M.round(zoom - 0.25)); renderBoard(); };
$("zoom-in").onclick = () => { zoom = Math.min(2.5, M.round(zoom + 0.25)); renderBoard(); };
$("project-name").onchange = () => edit(() => {
    const name = $("project-name").value.trim();
    project.defaultTitle = !name;
    project.name = name || t("Моя клавиатура");
});
$("new-project").onclick = () => {
    const options = radioOptions("project-template", [
        ["empty", t("Пустая геометрия")],
        ["split", "Split 36"],
        ["split42", "Split 42"],
        ["hhkb", "HHKB"],
        ["pncateho", "PNCATEHO"],
    ]);
    const templates = {empty: M.project, split: M.splitExample, ...LayoutTemplates};
    openDialog(t("Новый проект"), options, () => {
        installProject(templates[options.querySelector(":checked").value]());
    }, t("Создать"));
};
$("import-button").onclick = openImport;
$("export-button").onclick = openExport;
const keycapPreferences = DmkKeycaps.preferences(() => renderBoard());
DmkTheme.preferences(keycapPreferences.element, keycapPreferences.refresh);
$("themeToggle").onclick = DmkTheme.toggle;
$("print-button").onclick = openPrint;
$("snapshot-button").onclick = () => saveLayerSnapshot().catch(() => showNotice(t("Не удалось сохранить снимок слоя.")));

function renderLanguage() {
    applyLocale(language, document);
    $("siteLanguage").querySelector("span").textContent = language.toUpperCase();
    updateSiteLabels();
}

function updateSiteLabels() {
    for (const [id, label] of [["siteLanguage", "Переключить язык"], ["siteSettings", "Настройки"],
        ["siteGitHub", "Репозиторий GitHub"], ["themeToggle", theme.base === "light" ? "Включить тёмную тему" : "Включить светлую тему"]]) {
        $(id).title = t(label);
        $(id).setAttribute("aria-label", t(label));
    }
}

try {
    const saved = JSON.parse(localStorage.getItem(store));
    DmkKeycaps.migrateStyle(saved?.keycapStyle);
    language = (localStorage.getItem("dmk_lang") || saved?.language) === "en" ? "en" : "ru";
    applyLocale(language);
    if (saved?.project) {
        project = M.normalizeProject(saved.project);
        activeId = saved.activeId;
        choices = Object.fromEntries(Object.entries(saved.choices || {}).filter(([index, value]) =>
            /^\d+$/.test(index) && Number.isInteger(value) && value >= 0));
        mode = saved.mode === "layers" ? "layers" : "geometry";
        snap = saved.snap !== false;
        if (snapSteps.includes(saved.snapStep)) snapStep = saved.snapStep;
    }
} catch (error) {
    showNotice(t("Не удалось восстановить локальные настройки. ") + error.message);
}

DmkTheme.connect((value) => {
    theme = value;
    updateSiteLabels();
});
renderLanguage();
if (!project) {
    project = M.splitExample();
    setSelection([project.keys[10].id]);
}
activeId = activeLayer().id;
persist();
render();

new ResizeObserver(() => {
    if (!drag?.started) renderBoard();
}).observe(viewport);

try {
    const incoming = sessionStorage.getItem("dmk.dia-layout");
    if (incoming) {
        sessionStorage.removeItem("dmk.dia-layout");
        importDiaLayout(readJson(incoming));
    }
} catch (error) {
    showNotice(error.message);
}
