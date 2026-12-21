"use strict";

const M = LayoutModel;
const {t, tr, apply: applyLocale} = LayoutI18n;
const $ = (name) => document.getElementById(name);
const store = "dmk-layout-studio-v1";
const viewport = $("viewport");
const boardElement = $("board");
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
let drag = null;
let suppressClick = false;
let handledControlClick = null;
let theme;
let language = "ru";
let noticeTimer;
let submitDialog;
let receiveFile;
let boardMetrics;

const displayCodes = window.DISPLAY_MAP;
const basicCodes = [
    "NO", "TRNS", "", "",
    ..."ABCDEFGHIJKLMNOPQRSTUVWXYZ", ..."1234567890", "ENT", "ESC", "BSPC", "TAB", "SPC",
    "MINS", "EQL", "LBRC", "RBRC", "BSLS", "NONUS_HASH", "SCLN", "QUOT", "GRV", "COMM", "DOT", "SLSH", "CAPS",
    ...Array.from({length: 12}, (_, i) => "F" + (i + 1)),
    "PSCR", "SCRL", "PAUS", "INS", "HOME", "PGUP", "DEL", "END", "PGDN", "RGHT", "LEFT", "DOWN", "UP",
    "NLCK", "KP_SLASH", "KP_ASTERISK", "KP_MINUS", "KP_PLUS", "KP_ENTER", "KP1", "KP2", "KP3", "KP4", "KP5",
    "KP6", "KP7", "KP8", "KP9", "KP0", "KP_DOT", "NONUS_BSLASH", "MENU", "POWER", "KP_EQUAL",
    ...Array.from({length: 12}, (_, i) => "F" + (i + 13)),
];
const hid = new Map(basicCodes.map((symbol, i) => [i, symbol]).filter(([, symbol]) => symbol));
["LCTRL", "LSHIFT", "LALT", "LGUI", "RCTRL", "RSHIFT", "RALT", "RGUI"].forEach((symbol, i) => hid.set(224 + i, symbol));
const qmkNames = {LCTRL: "LCTL", RCTRL: "RCTL", LSHIFT: "LSFT", RSHIFT: "RSFT", NONUS_HASH: "NUHS", NONUS_BSLASH: "NUBS"};
const aliases = {ENTER: "ENT", ESCAPE: "ESC", SPACE: "SPC", BACKSPACE: "BSPC", BSPACE: "BSPC", DELETE: "DEL", RGHT: "RIGHT",
    TRANSPARENT: "TRNS", SCOLON: "SCLN", QUOTE: "QUOT", SLASH: "SLSH", COMMA: "COMM",
    LBRACKET: "LBRC", RBRACKET: "RBRC", MINUS: "MINS", EQUAL: "EQL", PGDOWN: "PGDN"};
for (const [dmk, qmk] of Object.entries(qmkNames)) aliases[qmk] = dmk;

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

function field(label, control, wide = false) {
    return element("label", "field" + (wide ? " field-wide" : ""), [element("span", "", label), control]);
}

function input(value = "", options = {}) {
    const node = element("input");
    Object.assign(node, {type: "text", maxLength: 160, spellcheck: false, ...options});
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
        localStorage.setItem(store, JSON.stringify({project, language, activeId, choices, mode}));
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
    const numerical = /^0x([\da-f]{1,4})$/i.exec(value);
    if (numerical) {
        const code = parseInt(numerical[1], 16);
        if (hid.has(code)) return caption("KC_" + hid.get(code));
        if (code >= 0x7E00 && code <= 0x7EFF) {
            const custom = project.device?.customKeycodes[code - 0x7E00];
            if (custom) return custom.shortName || custom.name;
        }
        if (code >= 0x7700 && code <= 0x771F) return "M" + (code - 0x7700);
        const layerKind = ({0x5200: "TO", 0x5220: "MO", 0x5240: "DF", 0x5260: "TG", 0x5280: "OSL"})[code & 0xFFE0];
        if (layerKind) return `${layerKind}(${code & 31})`;
    }
    const symbol = /^(?:K|KC)_(.+)$/i.exec(value)?.[1]?.toUpperCase();
    if (Object.hasOwn(displayCodes, value)) return displayCodes[value];
    return displayCodes["K_" + (aliases[symbol] || symbol)] || value;
}

function keyTitle(item, layer = activeLayer()) {
    const cells = M.resolvedLegends(project, layer, item, caption);
    return legendTitle(item, cells) || (item.matrix ? item.matrix.join(", ") : tr`Клавиша ${project.keys.indexOf(item) + 1}`);
}

function legendTitle(item, cells) {
    const decalLabel = item.decal && cells.find((text) => text && text !== "●");
    return decalLabel || cells[4] || cells.find(Boolean);
}

function markerInfo(layer, items) {
    const visible = new Set(items.map((item) => item.id));
    const numbers = {chord: 0, dance: 0, other: 0};
    return layer.gestures.filter((gesture) => gesture.keys.every((id) => visible.has(id))).map((gesture) =>
        ({...gesture, marker: ({chord: "C", dance: "T", other: "A"})[gesture.kind] + ++numbers[gesture.kind]}));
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

function makeKey(item, layer, marks, metrics, printing) {
    const geometry = !printing && mode === "geometry";
    const node = element(printing ? "div" : "button", "keycap");
    const ownLegends = geometry && item.legends.some(Boolean);
    const cells = ownLegends ? [...item.legends] : M.resolvedLegends(project, layer, item, caption);
    const binding = ownLegends ? null : layer.bindings[item.id];
    const wideCenter = !cells[3] && !cells[5];
    if (!printing) {
        node.type = "button";
        node.dataset.key = item.id;
        const label = ownLegends ? legendTitle(item, cells) : keyTitle(item, layer);
        node.setAttribute("aria-label", label);
        node.setAttribute("aria-pressed", selected.has(item.id));
        node.title = [label, binding?.value || binding?.tap, item.matrix && tr`Матрица ${item.matrix.join(",")}`]
            .filter(Boolean).join(" · ");
        if (mode === "geometry") node.dataset.drag = "";
    }
    if (item.color) {
        node.dataset.color = "";
        node.style.setProperty("--cap-color", item.color);
        const [r, g, b] = [1, 3, 5].map((index) => parseInt(item.color.slice(index, index + 2), 16));
        node.style.setProperty("--ink", 0.299 * r + 0.587 * g + 0.114 * b > 140 ? "#242132" : "#ffffff");
    }
    if (item.decal) node.dataset.decal = "";
    if (item.stepped) node.dataset.stepped = "";
    drawKeyFace(node, item);
    if (!cells.some(Boolean) && !printing && mode === "geometry" && item.matrix) cells[4] = item.matrix.join(",");
    const labels = element("span", "key-labels");
    const automaticHold = binding && ["lt", "mt"].includes(binding.kind) && !binding.legends?.[7] &&
        cells[7] && !cells[6] && !cells[8];
    cells.slice(0, 9).forEach((value, index) => {
        if (!value) return;
        const main = index === 4 && wideCenter;
        const parts = value.split(/[\s/\-]+/u).filter(Boolean);
        const longest = Math.max(1, ...parts.map((part) => part.length));
        const classes = main ? (longest < 6 ? " main-legend" : " wide-legend") :
            index === 7 && automaticHold ? " hold-legend" : "";
        const label = keyLegend(value, classes);
        if (main) label.style.setProperty("--legend-scale", Math.min(longest < 6 ? 0.26 : 0.14, 0.83 / longest));
        const row = Math.floor(index / 3);
        const onlyInRow = cells.slice(row * 3, row * 3 + 3).filter(Boolean).length === 1;
        label.style.gridColumn = onlyInRow ? "1 / -1" : String(index % 3 + 1);
        label.style.gridRow = String(row + 1);
        if (main && parts.length > 1) {
            const hasTop = cells.slice(0, 3).some(Boolean);
            const hasBottom = cells.slice(6, 9).some(Boolean);
            label.style.gridRow = `${hasTop ? 2 : 1} / ${hasBottom ? 3 : 4}`;
        }
        label.style.textAlign = ["left", "center", "right"][index % 3];
        labels.append(label);
    });
    node.append(labels);
    if (cells.slice(9).some(Boolean)) node.append(element("span", "key-front", cells.slice(9).map((value, index) => {
        const child = keyLegend(value);
        child.style.textAlign = ["left", "center", "right"][index];
        return child;
    })));
    if (marks.length) node.append(element("span", "key-markers", marks.map((mark) => element("span", "marker", mark.marker))));
    setPosition(node, item, metrics, printing);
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
    const items = visibleKeys();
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
    target.replaceChildren(...items.map((item) => makeKey(item, layer, markers.filter((mark) => mark.keys.includes(item.id)), metrics, printing)));
}

function renderBoardAndGestures() {
    renderBoard();
    renderGestures();
}

function renderVariants() {
    const labels = M.variants(project);
    const bar = $("variant-bar");
    bar.hidden = !labels.length;
    bar.replaceChildren(...labels.map((label, index) => {
        const options = Array.isArray(label) ? label.slice(1) : [t("Выкл."), t("Вкл.")];
        const control = select(options.map((text, value) => [value, text]), String(choices[index] ?? 0));
        control.onchange = () => {
            choices[index] = Number(control.value);
            setSelection([]);
            persist();
            render();
        };
        return field(Array.isArray(label) ? label[0] : label, control);
    }));
}

function renderLayers() {
    const bar = $("layer-bar");
    bar.hidden = mode !== "layers";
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
    const add = button(t("+ Слой"), () => addLayer(false), "soft");
    const copy = button(t("Копия"), () => addLayer(true));
    const rename = button(t("Имя"), () => renameLayer());
    const remove = button(t("Удалить"), () => deleteLayer(), "danger");
    add.disabled = copy.disabled = project.layers.length >= M.MAX_LAYERS;
    remove.disabled = project.layers.length === 1;
    bar.replaceChildren(...controls, element("div", "layer-actions", [add, copy, rename, remove]));
}

function render() {
    if (!project.keys.length) mode = "geometry";
    const geometry = mode === "geometry";
    const visible = new Set(visibleKeys().map((item) => item.id));
    const count = visible.size;
    setSelection([...selected].filter((id) => visible.has(id)), visible.has(selectionAnchor) ? selectionAnchor : null);
    activeId = activeLayer().id;
    $("project-name").value = M.projectName(project);
    $(geometry ? "layer-mode" : "geometry-mode").removeAttribute("aria-current");
    $(geometry ? "geometry-mode" : "layer-mode").setAttribute("aria-current", "step");
    $("layer-mode").disabled = !project.keys.length;
    $("gestures-card").hidden = geometry;
    $("canvas-title").textContent = geometry ? t("Геометрия клавиатуры") : t("Назначения клавиш");
    $("key-count").textContent = count + t(" кл.");
    $("canvas-hint").textContent = geometry ? t("Ctrl/⌘ + клик добавляет клавишу к выделению. Shift + клик выделяет диапазон. Стрелки перемещают, Shift ускоряет.") :
        t("Выберите клавишу, чтобы изменить назначение и подписи.");
    $("add-key-group").hidden = $("add-grid").hidden = $("snap").hidden = !geometry;
    $("add-key").disabled = $("add-grid").disabled = project.keys.length >= M.MAX_KEYS;
    $("add-key-options").open = false;
    renderAddKeyMenu();
    $("snap").setAttribute("aria-pressed", snap);
    $("snap").textContent = snap ? t("Шаг 0,25 u") : t("Свободный шаг");
    $("print-button").disabled = !count;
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
    control.onchange = () => {
        if (control.value === "" || !control.checkValidity()) {
            control.value = value;
            return;
        }
        change(control.valueAsNumber);
        value = control.valueAsNumber;
    };
    return control;
}

function details(label, children) {
    return element("details", "", [element("summary", "", label), ...children]);
}

function renderGeometryControls(body, item) {
    const numeric = (name, value, min, max, change) =>
        field(name, numberControl(value, min, max, (number) => edit(() => change(number), renderBoard)));
    const main = [
        numeric("X, u", item.x, -256, 256, (x) => M.moveKey(item, x, item.y)),
        numeric("Y, u", item.y, -256, 256, (y) => M.moveKey(item, item.x, y)),
        numeric(t("Ширина, u"), item.w, 0.25, 32, (w) => { item.w = w; }),
        numeric(t("Высота, u"), item.h, 0.25, 32, (h) => { item.h = h; }),
        numeric(t("Угол, °"), item.r, -360, 360, (r) => { item.r = r % 360; }),
    ];
    const color = input(item.color || "#ffffff", {type: "color"});
    color.onchange = () => edit(() => { item.color = color.value; }, renderBoard);
    main.push(field(t("Цвет"), color));
    body.append(element("div", "fields fields-2", main));
    if (item.option) body.append(element("p", "inspector-section", tr`Вариант VIA ${item.option.join(", ")}`));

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
    const pivot = element("div", "fields fields-2", [position,
        numeric(t("Центр поворота X, u"), item.rx, -256, 256, (rx) => { item.rx = rx; }),
        numeric(t("Центр поворота Y, u"), item.ry, -256, 256, (ry) => { item.ry = ry; }),
    ]);
    const extraToggle = input("", {type: "checkbox", checked: Boolean(item.extra)});
    const decalToggle = input("", {type: "checkbox", checked: item.decal});
    const stepToggle = input("", {type: "checkbox", checked: item.stepped});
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
    decalToggle.onchange = () => edit(() => { item.decal = decalToggle.checked; }, renderBoard);
    stepToggle.onchange = () => edit(() => { item.stepped = stepToggle.checked; }, renderBoard);
    renderExtra();
    const advanced = details(t("Матрица, поворот и форма"), [pivot, element("label", "check-row", [extraToggle, t("Второй прямоугольник")]),
        extraFields, element("label", "check-row", [stepToggle, t("Ступенчатая клавиша")]),
        element("label", "check-row", [decalToggle, t("Текст без контура клавиши")])]);
    body.append(advanced);
    body.append(legendControls(item.legends, (index, value) => edit(() => { item.legends[index] = value; }, renderBoardAndGestures), t("Легенды геометрии")));
}

const positions = ["Верх слева", "Верх по центру", "Верх справа", "Середина слева", "Центр", "Середина справа",
    "Низ слева", "Низ по центру", "Низ справа", "Торец слева", "Торец по центру", "Торец справа"];

function legendControls(legends, change, title) {
    const fields = element("div", "fields fields-3 legend-fields", positions.map((name, index) => {
        const control = input(legends?.[index] || "", {placeholder: index < 9 ? ["↖", "↑", "↗", "←", "•", "→", "↙", "↓", "↘"][index] : t("Торец")});
        control.setAttribute("aria-label", t(name));
        control.title = t(name);
        control.onchange = () => change(index, control.value);
        return control;
    }));
    return details(title, [fields]);
}

function renderBindingControls(body, item) {
    const layer = activeLayer();
    const binding = layer.bindings[item.id];
    const kind = binding?.kind || "none";
    const types = [["none", t("Легенда геометрии")], ["code", t("Кейкод")], ["mt", t("Hold/Tap · модификатор")],
        ["lt", t("Hold/Tap · слой")], ["label", t("Только текст")]];
    const type = select(types, kind);
    const save = (next, redraw = renderBoardAndGestures) => edit(() => {
        if (next) layer.bindings[item.id] = next;
        else delete layer.bindings[item.id];
    }, redraw);
    type.onchange = () => {
        const value = binding?.value || binding?.tap || "";
        const legends = binding?.legends || (type.value === "label" ? [...item.legends] : []);
        const target = project.layers.find((candidate) => candidate !== layer) || layer;
        const next = {
            none: null, code: {kind: "code", value, legends}, label: {kind: "label", legends},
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
    const fields = element("div", "fields", [field(t("Тип назначения"), type)]);
    if (["code", "lt", "mt"].includes(kind)) {
        const property = kind === "code" ? "value" : "tap";
        const code = input(binding[property], {placeholder: "KC_A, K_A, MO(1), 0x0004…"});
        const updateCode = (value) => {
            code.value = value;
            edit(() => { binding[property] = value; }, renderBoardAndGestures);
        };
        code.onchange = () => updateCode(code.value.trim());
        fields.append(field(kind === "code" ? t("Кейкод или выражение") : t("Tap · короткое нажатие"), code),
            button(t("Выбрать кейкод"), () => openKeycodes(updateCode), "soft"));
    }
    if (kind === "mt") {
        const modifier = select(Object.entries(M.modifierNames), binding.modifier);
        modifier.onchange = () => edit(() => { binding.modifier = modifier.value; }, renderBoard);
        fields.append(field(t("Hold · модификатор"), modifier));
    }
    if (kind === "lt") {
        const target = select(project.layers.map((candidate, index) => [candidate.id, `${index} · ${M.layerName(candidate)}`]), binding.target);
        target.onchange = () => edit(() => { binding.target = target.value; }, renderBoard);
        fields.append(field(t("Hold · слой"), target));
    }
    if (binding) {
        const legends = binding.legends ||= [];
        const updateLegend = (index, value) => edit(() => { legends[index] = value; }, renderBoardAndGestures);
        const central = input(legends[4] || "", {placeholder: t("Подпись на клавише")});
        if (kind === "label") {
            central.onchange = () => updateLegend(4, central.value);
            fields.append(field(t("Текст"), central));
        }
        const custom = legendControls(legends, (index, value) => {
            updateLegend(index, value);
            if (index === 4) central.value = value;
        }, t("Легенды слоя · 12 позиций"));
        if (kind === "label") central.addEventListener("change", () => {
            custom.querySelectorAll("input")[4].value = central.value;
        });
        fields.append(custom);
    }
    body.append(fields);
}

function renderInspector() {
    const body = $("inspector-body");
    const items = selectedKeys();
    const item = items[0];
    const geometry = mode === "geometry";
    $("inspector-title").textContent = geometry ? t("Свойства клавиши") : t("Назначение клавиши");
    $("selection-id").textContent = items.length > 1 ? items.length + t(" кл.") :
        item?.matrix?.join(", ") || (item ? String(project.keys.indexOf(item) + 1).padStart(2, "0") : "");
    body.replaceChildren();
    if (!item) {
        body.append(element("p", "field-note", t("Выберите клавишу на схеме.")));
        return;
    }
    if (!geometry) {
        renderBindingControls(body, item);
        return;
    }
    if (items.length === 1) renderGeometryControls(body, item);
    else body.append(element("p", "field-note", t("Перетащите одну из выбранных клавиш, чтобы переместить группу.")));
    const duplicate = button(t("Дублировать"), () => duplicateKeys());
    duplicate.disabled = project.keys.length + items.length > M.MAX_KEYS;
    body.append(element("div", "inspector-actions", [duplicate, button(t("Удалить"), removeSelectedKeys, "danger"),
        ...(items.length === 1 && item.color ? [button(t("Цвет темы"), () => edit(() => { item.color = ""; }))] : [])]));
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
        .filter(Boolean).map((item) => keyTitle(item, layer)).join(" + ");
    const steps = gesture.steps.map(({trigger, action}) => [trigger, action].filter(Boolean).join(" · ")).filter(Boolean);
    const title = gesture.name || ({chord: t("Аккорд"), dance: "Tap Dance", other: t("Действие")})[gesture.kind];
    const header = element("div", "", [element("strong", "", title), element("small", "", keyNames),
        ...(steps.length ? [element("small", "", steps.join(" / "))] : [])]);
    row.append(element("span", "marker", gesture.marker), header);
    if (!printing) row.append(button(t("Изменить"), () => openGesture(gesture.id)));
    return row;
}

function renderGestures() {
    const layer = activeLayer();
    const gestures = markerInfo(layer, visibleKeys());
    $("gestures-description").textContent = tr`Слой «${M.layerName(layer)}» · метки на клавишах попадут на распечатку.`;
    $("add-gesture").disabled = !visibleKeys().length || layer.gestures.length >= 100;
    $("gestures").replaceChildren(...(gestures.length ? gestures.map((gesture) => renderGestureRow(gesture, layer, false)) :
        [element("p", "gesture-empty", t("Добавьте комбинацию клавиш, серию нажатий или своё действие."))]));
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
}

function dialogError(error) {
    $("dialog-error").textContent = error.message || String(error);
    $("dialog-error").hidden = false;
}

$("dialog-form").onsubmit = (event) => {
    event.preventDefault();
    try {
        if (submitDialog?.() !== false) dialog.close();
    } catch (error) {
        dialogError(error);
    }
};
$("close-dialog").onclick = $("cancel-dialog").onclick = () => dialog.close();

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
    const shapes = Array.from({length: rows * cols}, (_, i) => ({x: i % cols, y: Math.floor(i / cols)}));
    insertKeys(shapes);
}

function insertKeys(shapes) {
    if (project.keys.length + shapes.length > M.MAX_KEYS) throw Error(tr`В проекте может быть до ${M.MAX_KEYS} клавиш.`);
    const current = selectedKeys()[0];
    const visible = visibleKeys();
    const bounds = M.bounds(visible);
    const anchor = shapes.length === 1 && current ? M.bounds([current]) : null;
    const x = anchor ? anchor.left + anchor.width + 0.25 : visible.length ? Math.ceil(bounds.left) : 0;
    const y = anchor ? anchor.top : visible.length ? Math.ceil(bounds.top + bounds.height + 0.25) : 0;
    const items = shapes.map((shape) => M.key({...shape, option: current?.option}));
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
    $("add-key-menu").replaceChildren(element("section", "", counts), element("section", "", presets));
}

function duplicateKeys() {
    pasteGeometry(M.copyKeys(project, selectedKeys()));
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
        const copies = M.pasteKeys(project, fragment, choices, anchor.left - original.left + 0.25, anchor.top - original.top + 0.25);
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

function pickerOptions() {
    const options = new Map();
    for (const symbol of hid.values()) {
        const name = "KC_" + (qmkNames[symbol] || symbol);
        options.set(name, {value: name, title: caption(name), search: "K_" + symbol});
    }
    for (const [value, title] of Object.entries(displayCodes)) {
        const qmkName = value.startsWith("K_") ? "KC_" + (qmkNames[value.slice(2)] || value.slice(2)) : "";
        if (!options.has(qmkName) && /^[A-Z][A-Z_0-9]*$/.test(value) && !value.startsWith("MOD_")) {
            options.set(value, {value, title, search: ""});
        }
    }
    for (const [i, custom] of (project.device?.customKeycodes || []).entries()) {
        const value = M.numericCode(0x7E00 + i);
        options.set(value, {value, title: custom.shortName || custom.name || value, search: custom.name});
    }
    return [...options.values()];
}

function openKeycodes(action) {
    const search = input("", {type: "search", placeholder: t("Кейкод, название или символ"), className: "choice-search"});
    search.setAttribute("aria-label", t("Поиск кейкодов"));
    const results = element("div", "code-results");
    const options = pickerOptions();
    function filter() {
        const query = search.value.toLowerCase().trim();
        const matches = options.filter(({value, title, search}) =>
            `${value} ${title} ${search}`.toLowerCase().includes(query));
        const links = matches.map(({value, title}) => {
            const node = button("", () => {
                action(value);
                dialog.close();
            });
            node.append(element("span", "", title), element("code", "", value));
            return node;
        });
        results.replaceChildren(...(links.length ? links : [element("p", "field-note", t("Совпадений нет."))]));
    }
    search.oninput = filter;
    openDialog(t("Выбрать кейкод"), element("div", "", [search, results]));
    filter();
    search.focus();
}

function openGesture(gestureId) {
    const layer = activeLayer();
    const original = layer.gestures.find((gesture) => gesture.id === gestureId);
    const source = original || {id: M.id("gesture"), kind: "chord", name: "", keys: [...selected], steps: []};
    const kind = select([["chord", t("Аккорд")], ["dance", "Tap Dance"], ["other", t("Другое")]], source.kind);
    const title = input(source.name, {placeholder: t("Например, выход или скриншот"), maxLength: 60});
    const keys = element("div", "gesture-keys");
    const steps = element("div", "gesture-steps");
    const chosen = new Set(source.keys);
    const hiddenIds = source.keys.filter((id) => !visibleKeys().some((item) => item.id === id));
    function paintKeys() {
        keys.replaceChildren(...visibleKeys().map((item) => {
            const control = input(item.id, {type: kind.value === "dance" ? "radio" : "checkbox",
                name: "gesture-keys", checked: chosen.has(item.id)});
            control.onchange = () => {
                if (kind.value === "dance") chosen.clear();
                if (control.checked) chosen.add(item.id);
                else chosen.delete(item.id);
            };
            return element("label", "", [control, keyTitle(item, layer)]);
        }));
    }
    function addStep(trigger = "", action = "") {
        if (steps.children.length >= 20) return;
        const when = input(trigger, {placeholder: t("Условие")});
        const result = input(action, {placeholder: t("Кейкод или текст")});
        when.setAttribute("aria-label", t("Условие действия"));
        result.setAttribute("aria-label", t("Результат действия"));
        const row = element("div", "gesture-step", [when, result, button("×", () => row.remove())]);
        row.lastElementChild.setAttribute("aria-label", t("Удалить условие"));
        steps.append(row);
    }
    kind.onchange = () => {
        if (kind.value === "dance" && chosen.size > 1) {
            const [first] = chosen;
            chosen.clear();
            chosen.add(first);
        }
        if (kind.value === "dance" && steps.children.length === 1 && [...steps.querySelectorAll("input")].every((control) => !control.value)) {
            steps.replaceChildren();
            addStep(t("1 нажатие"));
            addStep(t("2 нажатия"));
        }
        paintKeys();
    };
    if (source.steps.length) {
        for (const {trigger, action} of source.steps) addStep(trigger, action);
    } else addStep();
    paintKeys();
    const contents = element("div", "fields", [field(t("Тип"), kind), field(t("Название"), title),
        element("h3", "", t("Клавиши на схеме")), keys, element("h3", "", t("Действия для шпаргалки")), steps,
        button(t("＋ Условие"), () => addStep(), "soft")]);
    if (hiddenIds.length) contents.append(element("p", "field-note", t("Часть клавиш этого действия находится в другом варианте геометрии.")));
    if (original) contents.append(button(t("Удалить действие"), () => {
        edit(() => { layer.gestures = layer.gestures.filter((gesture) => gesture.id !== original.id); });
        dialog.close();
    }, "danger"));
    openDialog(original ? t("Изменить действие") : t("Добавить действие"), contents, () => {
        const minimum = kind.value === "chord" ? 2 : 1;
        if (chosen.size < minimum) throw Error(kind.value === "chord" ? t("Выберите хотя бы две клавиши.") : t("Выберите клавишу."));
        const records = [...steps.children].map((row) => {
            const [trigger, action] = row.querySelectorAll("input");
            return {trigger: trigger.value.trim(), action: action.value.trim()};
        }).filter(({action}) => action);
        if (!records.length) throw Error(t("Укажите хотя бы одно действие."));
        const entry = {id: source.id, kind: kind.value, name: title.value.trim(),
            keys: kind.value === "dance" ? [...chosen].slice(0, 1) : [...chosen], steps: records};
        edit(() => {
            if (original) layer.gestures[layer.gestures.indexOf(original)] = entry;
            else layer.gestures.push(entry);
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

function installProject(next, layerMode = false) {
    edit(() => {
        project = next;
        choices = {};
        mode = layerMode ? "layers" : "geometry";
        activeId = project.layers[0].id;
        zoom = 1;
        setSelection([]);
    });
}

function importLayout(source) {
    const data = readJson(source);
    if (data?.format === "dia-backup") {
        const restored = M.fromDiaBackup(project, data);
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
    } else if (data?.format === M.FORMAT) installProject(M.normalizeProject(data));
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
        load, button(t("Загрузить из GitHub Gist"), () => openGist(false)), field(t("Или вставьте JSON"), source),
    ]), () => importLayout(source.value), t("Импорт"));
}

function download(data, fileName) {
    const url = URL.createObjectURL(new Blob([JSON.stringify(data, null, 2) + "\n"], {type: "application/json"}));
    const link = element("a");
    link.href = url;
    link.download = fileName;
    link.click();
    setTimeout(() => URL.revokeObjectURL(url), 1000);
}

function radioOptions(name, options) {
    return element("div", "option-list", options.map(([value, title, detail], index) => {
        const control = input(value, {type: "radio", name, checked: index === 0});
        return element("label", "radio-row", [control, element("span", "", [title, element("small", "", detail)])]);
    }));
}

function openExport() {
    const formats = radioOptions("export-format", [
        ["project", t("Проект DMK"), t("Геометрия, все слои, легенды и действия.")],
        ["kle", "KLE JSON", t("Геометрия текущего варианта с легендами выбранного слоя.")],
        ["via", t("Описание VIA/Vial"), t("Геометрия с адресами матрицы и вариантами.")],
        ["gist", "GitHub Gist", t("Сохранить проект в свой Gist.")],
    ]);
    const vendor = input(project.device?.vendorId || "", {placeholder: "0xCAFE"});
    const product = input(project.device?.productId || "", {placeholder: "0x0001"});
    const ids = element("div", "fields fields-2", [field("VID", vendor), field("PID", product)]);
    ids.hidden = true;
    formats.onchange = () => {
        const format = formats.querySelector(":checked").value;
        ids.hidden = format !== "via";
        $("dialog-submit").textContent = format === "gist" ? t("Далее") : t("Скачать JSON");
    };
    openDialog(t("Экспорт раскладки"), element("div", "fields", [formats, ids]), () => {
        const format = formats.querySelector(":checked").value;
        if (format === "gist") {
            openGist(true);
            return false;
        }
        const base = M.projectName(project).trim().replace(/[^\p{L}\p{N}_-]+/gu, "-").replace(/^-|-$/g, "") || "layout";
        if (format === "project") download(project, base + ".dmk.json");
        else if (format === "kle") {
            if (!visibleKeys().length) throw Error(t("Для экспорта KLE добавьте клавиши."));
            download(M.exportKle(project, activeLayer(), choices, caption), base + ".kle.json");
        } else download(M.exportVia(project, vendor.value.trim(), product.value.trim()), base + ".via.json");
    }, t("Скачать JSON"));
}

function openGist(saving, outcome) {
    const reference = input("", {placeholder: "https://gist.github.com/…"});
    const status = element("output", "field-note");
    status.setAttribute("role", "status");
    const account = element("p", "field-note");
    const recent = element("div", "code-results");
    const controller = new AbortController();
    const onClose = () => controller.abort();
    dialog.addEventListener("close", onClose, {once: true});
    let busy = false;
    let session = {available: false, user: null};

    const login = button(t("Войти через GitHub"), () => {
        persist();
        LayoutGists.login(saving ? "save" : "load");
    }, "soft");
    const logout = button(t("Выйти из GitHub"), () => run(async () => {
        await LayoutGists.logout(controller.signal);
        session.user = null;
        recent.replaceChildren();
        status.textContent = "";
        refreshControls();
    }));
    const list = button(t("Мои Gist"), () => run(async () => {
        const items = await LayoutGists.recent(controller.signal);
        if (controller.signal.aborted) return;
        status.textContent = items.length ? "" : t("В недавних Gist нет файлов JSON.");
        recent.replaceChildren(...items.map(({id, description}) => button(description || id, () => {
            reference.value = id;
            reference.focus();
        })));
    }));

    function refreshControls() {
        login.hidden = Boolean(session.user);
        logout.hidden = !session.user;
        list.hidden = saving || !session.user;
        list.disabled = logout.disabled = busy;
        login.disabled = busy || !session.available;
        $("dialog-submit").disabled = busy || (saving && !session.user);
        account.textContent = session.user ? tr`GitHub · ${session.user}` :
            session.available ? t("Войдите через GitHub, чтобы сохранить раскладку или открыть свои Gist.") :
                t("Вход в GitHub доступен на сервере DLE с настроенным OAuth.");
    }

    async function run(action) {
        if (busy) return;
        busy = true;
        refreshControls();
        $("dialog-error").hidden = true;
        status.textContent = t("Подключение к GitHub…");
        try {
            await action();
        } catch (error) {
            if (!controller.signal.aborted) {
                if (error.status === 401) session.user = null;
                status.textContent = "";
                dialogError(error);
            }
        } finally {
            busy = false;
            if ($("dialog-body").contains(account)) refreshControls();
        }
    }

    openDialog(saving ? t("Сохранить в GitHub Gist") : t("Загрузить из GitHub Gist"), element("div", "fields", [
        field(saving ? t("Ссылка на Gist для обновления") : t("Ссылка или ID Gist"), reference),
        ...(saving ? [element("p", "field-note", t("Оставьте ссылку пустой, чтобы создать Gist с доступом по ссылке."))] : []),
        account, element("div", "inspector-actions", [login, logout, list]), recent, status,
    ]), () => {
        run(async () => {
            if (saving) {
                const url = await LayoutGists.save({reference: reference.value, name: M.projectName(project),
                    project, kle: visibleKeys().length ? M.exportKle(project, activeLayer(), choices, caption) : null,
                    signal: controller.signal});
                if (controller.signal.aborted) return;
                const link = element("a", "", url);
                link.href = url;
                link.target = "_blank";
                link.rel = "noopener noreferrer";
                status.replaceChildren(t("Сохранено в Gist. "), link);
                dialog.removeEventListener("close", onClose);
                onClose();
                openDialog(t("Сохранено в GitHub Gist"), status);
            } else {
                const source = await LayoutGists.read(reference.value, Boolean(session.user), controller.signal);
                if (controller.signal.aborted) return;
                if (importLayout(source)) dialog.close();
            }
        });
        return false;
    }, saving ? t("Сохранить") : t("Загрузить"));
    run(async () => {
        session = await LayoutGists.status(controller.signal);
        if (controller.signal.aborted) return;
        status.textContent = outcome === "cancelled" ? t("Вход в GitHub отменён.") :
            outcome === "failed" ? t("Не удалось завершить вход в GitHub.") : "";
    });
}

function openTheme() {
    const control = element("select");
    const source = element("textarea");
    Object.assign(source, {rows: 3, placeholder: '{"name":"Ocean","base":"midnight","colors":{"accent":"#70d6ff"}}'});

    function exportTheme() {
        const style = getComputedStyle(document.documentElement);
        const colors = Object.fromEntries(DmkTheme.properties.map((name) =>
            [name, style.getPropertyValue("--" + name).trim()]));
        download({name: theme.name || theme.base, base: theme.base, colors}, "dmk-layout-theme.json");
    }

    function removeTheme() {
        DmkTheme.remove();
        refreshThemes();
    }

    const status = element("output", "field-note");
    status.setAttribute("role", "status");
    const remove = button(t("Удалить тему"), removeTheme, "danger");
    function refreshThemes() {
        const builtIn = element("optgroup");
        builtIn.label = t("Встроенные темы");
        builtIn.append(...DmkTheme.bases.map((base) =>
            new Option(({midnight: "Midnight", graphite: "Graphite", light: t("Светлая")})[base], base)));
        const custom = element("optgroup");
        custom.label = t("Пользовательские темы");
        custom.append(...DmkTheme.list().map((item) => new Option(item.name, DmkTheme.id(item))));
        control.replaceChildren(builtIn, ...(custom.children.length ? [custom] : []));
        control.value = DmkTheme.id(theme);
        remove.hidden = !theme.name;
    }

    function loadTheme(text) {
        const next = DmkTheme.parseText(text, t("Пользовательская тема"));
        if (!next) throw Error(t("В теме нет поддерживаемых цветов HEX."));
        DmkTheme.add(next);
        source.value = "";
        refreshThemes();
        $("dialog-error").hidden = true;
        status.textContent = t("Тема загружена.");
    }

    control.onchange = () => {
        status.textContent = "";
        DmkTheme.select(control.value);
        refreshThemes();
    };
    refreshThemes();
    openDialog(t("Настройки"), element("div", "fields", [
        field(t("Тема"), control),
        element("p", "field-note", t("Темы DIA можно загрузить из JSON.")),
        field(t("Или вставьте JSON-палитру"), source),
        status,
        element("div", "inspector-actions", [
            button(t("Импорт темы"), () => chooseFile(loadTheme)),
            button(t("Скачать тему"), exportTheme),
            remove,
        ]),
    ]), () => {
        if (!source.value.trim()) return;
        loadTheme(source.value);
        return false;
    }, t("Применить"));
}

function buildPrint({layers, compact = false}) {
    const container = $("print-sheet");
    container.classList.toggle("compact-print", compact);
    const items = visibleKeys();
    container.replaceChildren(...layers.map((layer) => {
        const header = element("header", "sheet-header", [
            element("h1", "", M.projectName(project)),
            element("span", "", tr`Слой ${project.layers.indexOf(layer)} · ${M.layerName(layer)}`),
        ]);
        const diagram = element("div", "board");
        const sheet = element("section", "sheet", [header, element("figure", "", [diagram])]);
        renderBoard(diagram, layer, true, compact);
        const gestures = markerInfo(layer, items);
        if (gestures.length) sheet.append(element("h2", "", t("Аккорды и действия")),
            element("div", "print-gestures", gestures.map((gesture) => renderGestureRow(gesture, layer, true))));
        const longLegends = items.flatMap((item) => {
            const cells = M.resolvedLegends(project, layer, item, caption);
            const long = cells.filter((label, index) => label.length > (index === 4 ? 8 : 5));
            if (!long.length) return [];
            const position = item.matrix?.join(",") || `№${project.keys.indexOf(item) + 1}`;
            return [element("p", "", [element("strong", "", (cells[4].length <= 8 && cells[4]) || position),
                " · " + [...new Set(long)].join(" / ")])];
        });
        if (longLegends.length) sheet.append(element("h2", "print-notes-title", t("Легенды")),
            element("div", "print-notes", longLegends));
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
    openDialog(t("Печать шпаргалки"), element("div", "fields", [
        formats, element("p", "field-note", t("Формат A4, альбомная ориентация. В окне печати можно сохранить PDF.")),
    ]), () => {
        const scope = formats.querySelector(":checked").value;
        printSelection = {layers: scope === "active" ? [activeLayer()] : project.layers, compact: scope === "compact"};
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

boardElement.addEventListener("pointerdown", (event) => {
    const node = event.target.closest("[data-key]");
    handledControlClick = null;
    if (!node || mode !== "geometry") return;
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
    const step = snap && !event.altKey ? 0.25 : 0.01;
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
    pickKey(node.dataset.key, {
        toggle: mode === "geometry" && (event.ctrlKey || event.metaKey),
        range: mode === "geometry" && event.shiftKey,
    });
});
boardElement.addEventListener("contextmenu", (event) => {
    if (mode === "geometry" && isMac && event.ctrlKey && event.target.closest("[data-key]")) event.preventDefault();
});
viewport.addEventListener("click", (event) => {
    if ((event.target === viewport || event.target === boardElement) && !suppressClick) {
        setSelection([]);
        updateSelection();
        viewport.focus({preventScroll: true});
    }
    suppressClick = false;
});

function canUseShortcuts(target) {
    return !dialog.open && !drag?.started &&
        !target.closest?.("input, textarea, select, [contenteditable]:not([contenteditable=false]), summary, details[open] nav, #add-key-menu");
}

function copyGeometry() {
    const keys = selectedKeys();
    if (!keys.length) return null;
    clipboardKeys = M.copyKeys(project, keys);
    return clipboardKeys;
}

document.addEventListener("copy", (event) => {
    if (mode !== "geometry" || !canUseShortcuts(event.target) || !window.getSelection()?.isCollapsed) return;
    const clipboard = copyGeometry();
    if (!clipboard || !event.clipboardData) return;
    event.clipboardData.setData("text/plain", JSON.stringify(clipboard));
    event.preventDefault();
});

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
    if (primary && key === "c" && window.getSelection()?.isCollapsed) {
        if (copyGeometry() && !nativeClipboard) event.preventDefault();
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
        const step = event.shiftKey ? 1 : 0.25;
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
document.addEventListener("click", (event) => {
    const options = $("add-key-options");
    if (options.open && !options.contains(event.target)) options.open = false;
});
$("add-key-options").onkeydown = (event) => {
    const options = event.currentTarget;
    if (event.key !== "Escape" || !options.open) return;
    event.preventDefault();
    options.open = false;
    options.querySelector("summary").focus();
};
$("add-grid").onclick = () => {
    const rows = input("3", {type: "number", min: 1, max: 32, required: true});
    const cols = input("5", {type: "number", min: 1, max: 32, required: true});
    openDialog(t("Добавить сетку клавиш"), element("div", "fields fields-2", [field(t("Ряды"), rows), field(t("Столбцы"), cols)]),
        () => addKeys(rows.valueAsNumber, cols.valueAsNumber), t("Добавить"));
};
$("add-gesture").onclick = () => openGesture();
$("snap").onclick = () => {
    snap = !snap;
    $("snap").setAttribute("aria-pressed", snap);
    $("snap").textContent = snap ? t("Шаг 0,25 u") : t("Свободный шаг");
};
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
        ["empty", t("Пустая геометрия"), t("Добавьте клавиши или прямоугольную сетку.")],
        ["split", "Split 36", t("Разнесённые половины, смещённые колонки и повёрнутые клавиши большого пальца.")],
    ]);
    openDialog(t("Новый проект"), options, () => installProject(options.querySelector(":checked").value === "split" ?
        M.splitExample() : M.project()), t("Создать"));
};
$("import-button").onclick = openImport;
$("export-button").onclick = openExport;
$("siteSettings").onclick = openTheme;
$("themeToggle").onclick = DmkTheme.toggle;
$("print-button").onclick = openPrint;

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
    language = (localStorage.getItem("dmk_lang") || saved?.language) === "en" ? "en" : "ru";
    applyLocale(language);
    if (saved?.project) {
        project = M.normalizeProject(saved.project);
        activeId = saved.activeId;
        choices = Object.fromEntries(Object.entries(saved.choices || {}).filter(([index, value]) =>
            /^\d+$/.test(index) && Number.isInteger(value) && value >= 0));
        mode = saved.mode === "layers" ? "layers" : "geometry";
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

const returnUrl = new URL(location.href);
const gistMode = returnUrl.searchParams.get("gist");
if (gistMode === "save" || gistMode === "load") {
    const outcome = returnUrl.searchParams.get("github");
    returnUrl.searchParams.delete("gist");
    returnUrl.searchParams.delete("github");
    history.replaceState(history.state, "", returnUrl);
    openGist(gistMode === "save", outcome);
}

new ResizeObserver(() => {
    if (!drag?.started) renderBoard();
}).observe(viewport);
