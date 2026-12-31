"use strict";

const LayoutModel = (() => {
    const {t, tr, matches} = typeof module === "undefined" ? LayoutI18n : require("./i18n.js");

    const {keyRole, splitModifiedKeycode, wireModifiers} = typeof module === "undefined" ? DmkKeycaps : require("../common/keycaps.js");

    const FORMAT = "dmk-layout";
    const KEY_FRAGMENT = "dmk-layout-keys";
    const MAX_KEYS = 512;
    const MAX_LAYERS = 32;
    const modifierNames = {
        LCTL: "LCTRL", LSFT: "LSHIFT", LALT: "LALT", LGUI: "LGUI",
        RCTL: "RCTRL", RSFT: "RSHIFT", RALT: "RALT", RGUI: "RGUI",
    };
    const modifierParts = (value) => typeof value === "string" ? value.split("+") : [];
    const validHoldModifiers = (value) => {
        const parts = modifierParts(value);
        return parts.length > 0 && parts.length <= 4 && new Set(parts).size === parts.length &&
            parts.every((part) => Object.hasOwn(modifierNames, part) && part[0] === parts[0][0]);
    };
    const holdModifierLabel = (value) => modifierParts(value).map((part) => modifierNames[part]).join("+");
    // KLE serializes legends in alignment-dependent order. Internally use a 3×3 face and 3 front positions.
    const kleAlignments = [
        [0, 6, 2, 8, 9, 11, 3, 5, 1, 4, 7, 10],
        [1, 7, -1, -1, 9, 11, 4, -1, -1, -1, -1, 10],
        [3, -1, 5, -1, 9, 11, -1, -1, 4, -1, -1, 10],
        [4, -1, -1, -1, 9, 11, -1, -1, -1, -1, -1, 10],
        [0, 6, 2, 8, 10, -1, 3, 5, 1, 4, 7, -1],
        [1, 7, -1, -1, 10, -1, 4],
        [3, -1, 5, -1, 10, -1, -1, -1, 4],
        [4, -1, -1, -1, 10],
    ];

    const object = (value) => value !== null && typeof value === "object" && !Array.isArray(value);
    const text = (value, limit = 160) => typeof value === "string" ? value.slice(0, limit) : "";
    const number = (value, fallback = 0) => Number.isFinite(value) ? Math.min(256, Math.max(-256, value)) : fallback;
    const size = (value, fallback = 1) => Math.min(32, Math.max(0.25, number(value, fallback)));
    const hex = (value) => typeof value === "string" && /^#[\da-f]{6}$/i.test(value) ? value : "";
    const uint = (value, max = 255) => Number.isInteger(value) && value >= 0 && value <= max;
    const round = (value) => Math.round(value * 10000) / 10000;
    const legendFields = (values) => Array.from({length: 12}, (_, i) => text(values?.[i]));
    const id = (prefix) => prefix + "-" + globalThis.crypto.randomUUID();

    const keyPresets = {
        wideEnter: [{w: 1.5, h: 2, extra: {x: -0.75, y: 1, w: 2.25, h: 1}, legends: {4: "Enter"}}],
        centerStepped: [{extra: {x: -0.25, y: 0, w: 1.5, h: 1}, stepped: true}],
        isoEnter: [{w: 1.25, h: 2, extra: {x: -0.25, y: 0, w: 1.5, h: 1}, legends: {4: "Enter"}}],
        statusLeds: ["Num Lock", "Caps Lock", "Scroll Lock"].map((name, index) =>
            ({x: index * 1.25, decal: true, legends: {4: "●", 7: name}})),
        steppedCaps: [{extra: {x: 0, y: 0, w: 1.75, h: 1}, stepped: true, legends: {4: "Caps"}}],
    };

    function key(properties = {}) {
        return {
            id: properties.id || id("key"),
            x: number(properties.x), y: number(properties.y), w: size(properties.w), h: size(properties.h),
            r: Number.isFinite(properties.r) ? properties.r % 360 : 0,
            rx: number(properties.rx, number(properties.x)), ry: number(properties.ry, number(properties.y)),
            extra: object(properties.extra) ? {
                x: number(properties.extra.x), y: number(properties.extra.y),
                w: size(properties.extra.w), h: size(properties.extra.h),
            } : null,
            matrix: Array.isArray(properties.matrix) && properties.matrix.length === 2 &&
                properties.matrix.every((value) => uint(value, 254)) ? properties.matrix : null,
            option: Array.isArray(properties.option) && properties.option.length === 2 &&
                properties.option.every((value) => uint(value)) ? properties.option : null,
            encoder: Array.isArray(properties.encoder) && properties.encoder.length === 2 &&
                uint(properties.encoder[0]) && uint(properties.encoder[1], 1) ? properties.encoder : null,
            color: hex(properties.color), decal: properties.decal === true,
            stepped: properties.stepped === true,
            ghosted: properties.ghosted === true, homing: properties.homing === true,
            legends: legendFields(properties.legends),
        };
    }

    function layer(name, layerId = id("layer")) {
        return {id: layerId, name, bindings: {}, gestures: [], defaultName: null};
    }

    const defaultLayerNames = {base: "Базовый", navigation: "Навигация"};

    function defaultLayer(kind) {
        return {...layer(t(defaultLayerNames[kind])), defaultName: kind};
    }

    function numberedLayer(index) {
        return {...layer(tr`Слой ${index}`), defaultName: index};
    }

    function layerName(current) {
        const name = current.defaultName;
        if (uint(name, MAX_LAYERS - 1)) return tr`Слой ${name}`;
        return Object.hasOwn(defaultLayerNames, name) ? t(defaultLayerNames[name]) : current.name;
    }

    function project(name) {
        return {format: FORMAT, version: 1, name: name || t("Моя клавиатура"),
            defaultTitle: !name, keys: [], layers: [defaultLayer("base")], device: null, macros: {}};
    }

    function projectName(board) {
        return board.defaultTitle ? t("Моя клавиатура") : board.name;
    }

    function legacyLayerName(board, source, index) {
        if (Object.hasOwn(source, "defaultName")) return null;
        if (index === 0 && matches(source.name, defaultLayerNames.base)) return "base";
        if (index === 1 && board.name === "Split 36" && matches(source.name, defaultLayerNames.navigation)) return "navigation";
        return matches(source.name, "Слой {0}", index) ? index : null;
    }

    function splitExample() {
        const board = project("Split 36");
        const symbols = ["QWERTYUIOP", "ASDFGHJKL;", "ZXCVBNM,./"];
        const punctuation = {";": "KC_SCLN", ",": "KC_COMM", ".": "KC_DOT", "/": "KC_SLSH"};
        const base = board.layers[0];
        const nav = defaultLayer("navigation");
        board.layers.push(nav);
        for (let row = 0; row < 3; row++) {
            for (let col = 0; col < 10; col++) {
                const right = col >= 5;
                const inward = right ? 9 - col : col;
                const x = col + (right ? 2 : 0);
                const y = row + [0.41, 0.21, 0, 0.14, 0.3][inward];
                const item = key({x, y, matrix: [row, col]});
                board.keys.push(item);
                const symbol = symbols[row][col];
                base.bindings[item.id] = {kind: "code", value: punctuation[symbol] || "KC_" + symbol};
                const navigation = ["KC_HOME", "KC_PGDN", "KC_PGUP", "KC_END", "", "KC_LEFT", "KC_DOWN", "KC_UP", "KC_RGHT"];
                if (row === 1 && navigation[col]) nav.bindings[item.id] = {kind: "code", value: navigation[col]};
            }
        }
        const thumbs = ["KC_ESC", "KC_SPC", "KC_TAB", "KC_ENT", "KC_BSPC", "KC_DEL"];
        thumbs.forEach((tap, index) => {
            const x = [2.4, 3.48, 4.55, 6.45, 7.52, 8.6][index];
            const y = [3.48, 3.64, 3.93, 3.93, 3.64, 3.48][index];
            const r = [8, 15, 23, -23, -15, -8][index];
            const item = key({x, y, r, rx: x + 0.5, ry: y + 0.5, matrix: [3, index + 2]});
            board.keys.push(item);
            base.bindings[item.id] = index === 1 ? {kind: "lt", tap, target: nav.id} :
                index === 4 ? {kind: "mt", tap, modifier: "LCTL"} : {kind: "code", value: tap};
        });
        base.gestures.push({
            id: id("gesture"), kind: "chord", name: "Esc",
            keys: [board.keys[10].id, board.keys[11].id], steps: [{trigger: "", action: "KC_ESC"}],
        });
        return board;
    }

    function normalizeProject(data) {
        if (data?.format !== FORMAT || data.version !== 1 || !Array.isArray(data.keys) ||
            !Array.isArray(data.layers) || !data.layers.length || data.layers.length > MAX_LAYERS ||
            data.keys.length > MAX_KEYS) throw Error(t("Неподдерживаемый формат проекта."));
        const validId = (value) => typeof value === "string" && /^[\w-]{1,80}$/.test(value) &&
            !Object.hasOwn(Object.prototype, value) && value !== "prototype";
        const keyIds = new Set(data.keys.map((item) => item?.id));
        const layerIds = new Set(data.layers.map((item) => item?.id));
        if (keyIds.size !== data.keys.length || layerIds.size !== data.layers.length ||
            ![...keyIds, ...layerIds].every(validId)) throw Error(t("Некорректные идентификаторы клавиш или слоёв."));
        const board = project(text(data.name));
        if (typeof data.defaultTitle === "boolean") board.defaultTitle = data.defaultTitle;
        else if (matches(data.name, "Моя клавиатура")) board.defaultTitle = true;
        board.keys = data.keys.map(key);
        board.device = deviceInfo(data.device);
        if (object(data.macros)) {
            for (let slot = 0; slot < 32; slot++) {
                const description = text(data.macros[slot], 1000);
                if (description) board.macros[slot] = description;
            }
        }
        board.layers = data.layers.map((source, index) => {
            const result = layer(text(source.name, 60) || tr`Слой ${index}`, source.id);
            result.defaultName = Object.hasOwn(defaultLayerNames, source.defaultName) || uint(source.defaultName, MAX_LAYERS - 1)
                ? source.defaultName : legacyLayerName(board, source, index);
            for (const [keyId, binding] of Object.entries(source.bindings || {})) {
                if (!keyIds.has(keyId) || !object(binding)) continue;
                const legends = legendFields(binding.legends);
                const normalized = {kind: binding.kind, legends};
                if (binding.kind === "code") normalized.value = text(binding.value);
                else if (binding.kind === "lt" && layerIds.has(binding.target)) {
                    normalized.target = binding.target;
                    normalized.tap = text(binding.tap);
                } else if (binding.kind === "mt" && validHoldModifiers(binding.modifier)) {
                    normalized.modifier = binding.modifier;
                    normalized.tap = text(binding.tap);
                } else if (binding.kind !== "none") normalized.kind = "label";
                result.bindings[keyId] = normalized;
            }
            const gestures = Array.isArray(source.gestures) ? source.gestures.slice(0, 100) : [];
            const seen = new Set();
            for (const gesture of gestures) {
                if (!validId(gesture?.id) || seen.has(gesture.id) || !["chord", "dance", "other"].includes(gesture.kind)) continue;
                const keys = Array.isArray(gesture.keys) ? [...new Set(gesture.keys.filter((ref) => keyIds.has(ref)))] : [];
                if (!keys.length && gesture.kind !== "dance") continue;
                const steps = Array.isArray(gesture.steps) ? gesture.steps.slice(0, 20).filter(object)
                    .map(({trigger, action, taps}) => ({trigger: text(trigger), action: text(action),
                        ...(gesture.kind === "dance" && uint(taps, 255) && taps > 0 ? {taps} : {})})) : [];
                result.gestures.push({id: gesture.id, kind: gesture.kind, name: text(gesture.name, 60),
                    ...(gesture.description ? {description: text(gesture.description, 1000)} : {}),
                    keys, steps});
                seen.add(gesture.id);
            }
            return result;
        });
        return board;
    }

    function deviceInfo(source) {
        if (!object(source)) return null;
        const {rows, cols} = source.matrix || {};
        const result = {
            name: text(source.name), vendorId: hexId(source.vendorId), productId: hexId(source.productId),
            matrix: uint(rows) && uint(cols) && rows && cols ? {rows, cols} : null,
            labels: Array.isArray(source.labels) ? source.labels.slice(0, 32).map((label) =>
                Array.isArray(label) ? label.slice(0, 256).map((part) => text(part)) : text(label)) : [],
            customKeycodes: Array.isArray(source.customKeycodes) ? source.customKeycodes.slice(0, 256)
                .map((entry) => object(entry) ?
                    {name: text(entry.name), shortName: text(entry.shortName), title: text(entry.title)} : null) : [],
        };
        return result;
    }

    function hexId(value) {
        const parsed = typeof value === "string" && /^(?:0x[\da-f]{1,4}|\d{1,5})$/i.test(value) ? Number(value) : value;
        return uint(parsed, 65535) ? "0x" + parsed.toString(16).toUpperCase().padStart(4, "0") : "";
    }

    function matrixPosition(label) {
        const match = /^(\d+),\s*(\d+)$/.exec(label?.trim());
        return match ? match.slice(1).map(Number) : null;
    }

    function fromKle(rows, definition = null) {
        if (!Array.isArray(rows)) throw Error(t("Ожидается массив рядов KLE."));
        const board = project(text(definition?.name || rows[0]?.name) || t("Раскладка KLE"));
        if (definition) board.device = deviceInfo({...definition, labels: definition.layouts.labels});
        let y = 0;
        let r = 0;
        let rx = 0;
        let ry = 0;
        let align = 4;
        let color = "";
        for (const [index, row] of rows.entries()) {
            if (index === 0 && object(row)) continue;
            if (!Array.isArray(row)) throw Error(t("Ряды KLE должны быть массивами."));
            let x = rx;
            let props = {};
            for (const item of row) {
                if (object(item)) {
                    props = {...props, ...item};
                    if (item.r !== undefined) r = number(item.r, r);
                    if (item.rx !== undefined || item.ry !== undefined) {
                        rx = number(item.rx, rx);
                        ry = number(item.ry, ry);
                        x = rx;
                        y = ry;
                    }
                    x += number(item.x);
                    y += number(item.y);
                    if (uint(item.a, 7)) align = item.a;
                    if (item.c !== undefined) color = hex(item.c);
                    continue;
                }
                if (typeof item !== "string" || board.keys.length >= MAX_KEYS) throw Error(t("Некорректный ряд или слишком много клавиш."));
                const labels = item.split("\n");
                const encoder = definition && [labels[9], labels[6]].some((label) => label?.trim().toLowerCase() === "e");
                const legends = legendFields();
                if (!definition) {
                    for (const [i, position] of kleAlignments[align].entries()) {
                        if (position >= 0) legends[position] = text(labels[i]);
                    }
                }
                const w = size(props.w), h = size(props.h);
                const extra = ["x2", "y2", "w2", "h2"].some((part) => props[part] !== undefined) ?
                    {x: props.x2, y: props.y2, w: props.w2 ?? w, h: props.h2 ?? h} : null;
                board.keys.push(key({
                    x, y, w, h, r, rx, ry, extra, color, legends, decal: props.d, stepped: props.l,
                    ghosted: props.g, homing: props.n,
                    matrix: definition && !encoder ? matrixPosition(labels[0]) : null,
                    encoder: encoder ? matrixPosition(labels[0]) : null,
                    option: definition ? matrixPosition(labels[3]) : null,
                }));
                x += w;
                props = {};
            }
            y += 1;
        }
        if (!board.keys.length) throw Error(t("В файле нет клавиш."));
        return board;
    }

    function fromQmk(data, layoutName) {
        const entries = data.layouts[layoutName]?.layout;
        if (!Array.isArray(entries) || !entries.length || entries.length > MAX_KEYS ||
            entries.some((entry) => !object(entry) || !Number.isFinite(entry.x) || !Number.isFinite(entry.y))) {
            throw Error(t("Некорректная геометрия QMK."));
        }
        const board = project(text(data.keyboard_name || data.name) || layoutName);
        board.device = deviceInfo({name: board.name, vendorId: data.usb?.vid, productId: data.usb?.pid});
        board.keys = entries.map((entry) => key({...entry, legends: [entry.label]}));
        return board;
    }

    function fromDiaLayout(data) {
        const definition = data.definition;
        if (data.version !== 1 || !uint(data.layers, MAX_LAYERS) || !data.layers ||
            !object(data.keymap) || !Array.isArray(definition?.layouts?.keymap)) {
            throw Error(t("Некорректная раскладка DIA."));
        }
        const board = fromKle(definition.layouts.keymap, definition);
        if (Array.isArray(data.macros)) board.macros = Object.fromEntries(data.macros.slice(0, 32).entries());
        const first = variants(board)[0];
        const maxOption = Array.isArray(first) ? first.length - 2 : first ? 1 : 0;
        const choices = uint(data.layoutOption, maxOption) ? {0: data.layoutOption} : {};
        const demoDefaults = Array.isArray(data.demoDefaults) ? data.demoDefaults : [];
        const codeAt = (item, index) => {
            if (item.matrix) {
                const address = item.matrix.join(",");
                const variant = item.option?.[0] === 0 ? item.option[1] : choices[0] ?? 0;
                return data.keymap[`${index}:${address}`] ?? (index === 0 ? demoDefaults[variant]?.[address] : null);
            }
            if (item.encoder && object(data.encoders)) return data.encoders[`${index}:${item.encoder.join(":")}`];
            return null;
        };
        const result = importBindings(board, data.layers, codeAt);
        const unmatched = importDiaCombos(result, data.combos, maxOption, codeAt);
        return {project: result, choices, unmatched};
    }

    function importDiaCombos(board, combos, maxOption, codeAt) {
        if (!Array.isArray(combos)) return 0;
        let unmatched = 0;
        const layouts = Array.from({length: maxOption + 1}, (_, variant) => visibleKeys(board, {0: variant}));
        for (const combo of combos.slice(0, 100)) {
            if (!object(combo) || !uint(combo.slot) || !Array.isArray(combo.codes) || !uint(combo.scope) ||
                !uint(combo.codes[4], 65535) || !combo.codes[4]) continue;
            const triggers = combo.codes.slice(0, 4).filter(Boolean);
            if (triggers.length < 2 || new Set(triggers).size !== triggers.length ||
                !triggers.every((code) => uint(code, 65535))) continue;
            const matrix = Boolean(combo.scope & 0x80);
            const scope = combo.scope & 0x7F;
            let mapped = false;
            for (const [index, current] of board.layers.entries()) {
                if (scope && scope !== index + 1) continue;
                const seen = new Set();
                for (const items of layouts) {
                    if (current.gestures.length >= 100) break;
                    const matches = triggers.map((trigger) => items.filter((item) => {
                        if (!matrix) return codeAt(item, index) === trigger;
                        return item.matrix && ((item.matrix[0] << 8) | item.matrix[1]) + 1 === trigger;
                    }));
                    if (!matches.every((keys) => keys.length === 1)) continue;
                    const keys = matches.map(([item]) => item.id);
                    if (seen.has(keys.join(","))) continue;
                    seen.add(keys.join(","));
                    current.gestures.push({id: id("dia-combo"), kind: "chord", name: tr`Аккорд ${combo.slot + 1}`, keys,
                        steps: [{trigger: "", action: numericCode(combo.codes[4])}]});
                    mapped = true;
                }
            }
            if (!mapped) unmatched++;
        }
        return unmatched;
    }

    function fromDiaBackup(board, data) {
        const device = board.device;
        if (data.version !== 1 || !uint(data.layers, MAX_LAYERS) || !data.layers || !object(data.keymap) ||
            !device?.vendorId || !device.productId || !Array.isArray(data.device) ||
            hexId(data.device[0]) !== device.vendorId || hexId(data.device[1]) !== device.productId ||
            data.device[2] !== device.name) {
            throw Error(t("Для этого бэкапа DIA сначала загрузите соответствующее описание VIA/Vial."));
        }
        return importBindings(board, data.layers, (item, index) =>
            item.matrix ? data.keymap[`${index}:${item.matrix.join(",")}`] : null);
    }

    function importBindings(board, count, codeAt) {
        const result = structuredClone(board);
        result.layers = Array.from({length: count}, (_, i) =>
            result.layers[i] || (i === 0 ? defaultLayer("base") : numberedLayer(i)));
        for (const [index, current] of result.layers.entries()) {
            for (const item of result.keys) {
                const code = codeAt(item, index);
                if (!uint(code, 65535) && (typeof code !== "string" || !code.trim())) continue;
                const legends = current.bindings[item.id]?.legends;
                const value = typeof code === "number" ? numericCode(code) : text(code.trim());
                current.bindings[item.id] = {...importBinding(result.layers, code, value), legends};
            }
        }
        return normalizeProject(result);
    }

    function importBinding(layers, code, value) {
        if (typeof code === "number") {
            const tap = numericCode(code & 255);
            const modifier = wireModifiers((code >> 8) & 31).join("+");
            const target = layers[(code >> 8) & 15];
            if (code >= 0x4000 && code <= 0x4FFF && target) return {kind: "lt", tap, target: target.id};
            if (code >= 0x2000 && code <= 0x3FFF && modifier) return {kind: "mt", tap, modifier};
        } else {
            const lt = /^LT(?:([0-9]+)\(\s*|\(\s*([0-9]+)\s*,\s*)([^(),]+)\)$/i.exec(value);
            const mt = /^(?:(\w+)_T\(\s*|MT\(\s*MOD_(\w+)\s*,\s*)([^(),]+)\)$/i.exec(value);
            const target = lt && layers[Number(lt[1] || lt[2])];
            const modifier = mt && (mt[1] || mt[2]).toUpperCase();
            if (target) return {kind: "lt", tap: lt[3].trim(), target: target.id};
            if (modifier && validHoldModifiers(modifier)) return {kind: "mt", tap: mt[3].trim(), modifier};
        }
        return {kind: "code", value};
    }

    function fromVialLayout(board, data, choices = {}) {
        if (data.version !== 1 || !Array.isArray(data.layout) || !data.layout.length || data.layout.length > MAX_LAYERS) {
            throw Error(t("Неподдерживаемая версия раскладки Vial."));
        }
        const keys = board.keys.filter((item) => item.matrix || item.encoder);
        if (!keys.length) throw Error(t("Для .vil загрузите геометрию VIA/Vial или задайте адреса матрицы."));
        const {rows, cols} = board.device?.matrix || {};
        for (const [index, matrix] of data.layout.entries()) {
            if (!Array.isArray(matrix) || !matrix.every(Array.isArray) || (rows && cols &&
                (matrix.length !== rows || matrix.some((row) => row.length !== cols))) ||
                keys.some(({matrix: address}) => address && matrix[address[0]]?.[address[1]] === undefined)) {
                throw Error(tr`Размер матрицы в слое Vial ${index} не совпадает с геометрией.`);
            }
        }
        const codeAt = ({matrix, encoder}, index) => {
            if (encoder) return data.encoder_layout?.[index]?.[encoder[0]]?.[encoder[1]];
            if (matrix) return data.layout[index][matrix[0]][matrix[1]];
            return null;
        };
        const result = importBindings(board, data.layout.length, codeAt);
        const items = visibleKeys(result, choices).filter((item) => item.matrix || item.encoder);
        const combos = Array.isArray(data.combo) ? data.combo.slice(0, 100) : [];
        const dances = Array.isArray(data.tap_dance) ? data.tap_dance : [];
        const mappedCombos = new Set();
        for (const [index, current] of result.layers.entries()) {
            current.gestures = current.gestures.filter(({id}) => !/^vial-(?:dance|combo)-/.test(id));
            const codeKeys = new Map();
            for (const item of items) {
                const code = vialCode(codeAt(item, index));
                if (!code) continue;
                const matches = codeKeys.get(code) || [];
                matches.push(item.id);
                codeKeys.set(code, matches);
                const danceId = /^TD\((\d+)\)$/i.exec(code);
                const entry = danceId && dances[Number(danceId[1])];
                if (!Array.isArray(entry) || current.gestures.length >= 100) continue;
                const steps = [t("1 нажатие"), t("Удержание"), t("2 нажатия"), t("Нажатие и удержание")].map((trigger, step) =>
                    ({trigger, action: vialCode(entry[step])})).filter(({action}) => action);
                if (steps.length) current.gestures.push({id: id("vial-dance"), kind: "dance",
                    name: `Vial TD(${danceId[1]})`, keys: [item.id], steps});
            }
            for (const [slot, entry] of combos.entries()) {
                if (!Array.isArray(entry) || current.gestures.length >= 100) continue;
                const triggers = [...new Set(entry.slice(0, 4).map(vialCode).filter(Boolean))];
                const action = vialCode(entry[4]);
                const matches = triggers.map((code) => codeKeys.get(code));
                if (!action || triggers.length < 2 || !matches.every((match) => match?.length === 1)) continue;
                current.gestures.push({id: `vial-combo-${slot}`, kind: "chord", name: `Vial Combo ${slot + 1}`,
                    keys: matches.map(([keyId]) => keyId), steps: [{trigger: "", action}]});
                mappedCombos.add(slot);
            }
        }
        const unmatched = combos.filter((entry, slot) => !mappedCombos.has(slot) &&
            Array.isArray(entry) && vialCode(entry[4]) && entry.slice(0, 4).map(vialCode).filter(Boolean).length >= 2).length;
        return {project: result, unmatched};
    }

    function vialCode(value) {
        if (uint(value, 65535) && value !== 0) return numericCode(value);
        return typeof value === "string" && !/^(?:KC_NO|XXXXXXX|0x0+|0)?$/i.test(value.trim()) ? text(value.trim()) : "";
    }

    const numericCode = (code) => "0x" + code.toString(16).toUpperCase().padStart(4, "0");
    function macroSlot(binding) {
        const {code: value} = splitModifiedKeycode(binding?.value || binding?.tap || "");
        const symbolic = /^M(\d+)$/i.exec(value);
        const slot = symbolic ? Number(symbolic[1]) : /^0x77[01][\da-f]$/i.test(value) ? Number(value) - 0x7700 : -1;
        return uint(slot, 31) ? slot : -1;
    }

    function tapCount({trigger = "", taps}) {
        if (taps) return taps;
        if (matches(trigger, "1 нажатие")) return 1;
        if (matches(trigger, "2 нажатия")) return 2;
        return Number(/^(?:Нажатий:\s*(\d+)|(\d+)\s+taps?)$/i.exec(trigger)?.slice(1).find(Boolean)) || 0;
    }
    const keycodeModifiers = {
        LCTL: "L Ctrl", RCTL: "R Ctrl", LSFT: "L Shift", RSFT: "R Shift",
        LALT: "L Alt", RALT: "R Alt", LGUI: "L GUI", RGUI: "R GUI",
    };



    function modifiedKeycode(code, modifiers) {
        if (!code) return "";
        return Object.keys(keycodeModifiers).filter((modifier) => modifiers.has(modifier))
            .reduceRight((tap, modifier) => `${modifier}(${tap})`, code);
    }


    const variants = (board) => board.device?.labels || [];
    function setVariantGroup(board, name, options, index = variants(board).length) {
        const current = variants(board)[index];
        if (index >= 32) throw Error(t("Можно добавить не больше 32 групп вариантов."));
        const label = text(name.trim());
        const values = options.map((option) => text(option.trim()));
        if (!label || values.length < 2 || values.length > 255 || values.some((option) => !option) ||
            new Set(values).size !== values.length) {
            throw Error(t("Укажите название группы и от 2 до 255 разных вариантов."));
        }
        const previousCount = Array.isArray(current) ? current.length - 1 : current ? 2 : 0;
        if (values.length < previousCount) {
            throw Error(t("Сохраните существующие варианты, чтобы не потерять привязки клавиш."));
        }
        const seedFirst = !current && index === 0;
        const first = board.keys.filter((item) => seedFirst ? !item.option :
            item.option?.[0] === index && item.option[1] === 0);
        const start = Math.max(1, previousCount);
        if (board.keys.length + first.length * (values.length - start) > MAX_KEYS) {
            throw Error(t("Слишком много клавиш для копирования вариантов."));
        }
        const firstIds = new Set(first.map(({id: keyId}) => keyId));
        for (const layer of board.layers) {
            const copies = layer.gestures.filter(({keys}) => keys.some((keyId) => firstIds.has(keyId))).length;
            if (layer.gestures.length + copies * (values.length - start) > 100) {
                throw Error(t("Слишком много действий для копирования вариантов."));
            }
        }
        board.device ||= deviceInfo({});
        board.device.labels[index] = [label, ...values];
        if (seedFirst) for (const item of first) item.option = [index, 0];
        for (let variant = start; variant < values.length; variant++) {
            const ids = new Map();
            for (const item of first) {
                const copy = key({...item, id: null, option: [index, variant]});
                board.keys.push(copy);
                ids.set(item.id, copy.id);
            }
            for (const layer of board.layers) {
                for (const [source, target] of ids) {
                    if (layer.bindings[source]) layer.bindings[target] = structuredClone(layer.bindings[source]);
                }
                for (const gesture of [...layer.gestures]) {
                    if (gesture.keys.some((keyId) => ids.has(keyId))) {
                        layer.gestures.push({...structuredClone(gesture), id: id("gesture"),
                            keys: gesture.keys.map((keyId) => ids.get(keyId) || keyId)});
                    }
                }
            }
        }
        return index;
    }
    const visibleKeys = (board, choices) => board.keys.filter((item) => !item.option ||
        item.option[1] === (choices[item.option[0]] ?? 0));
    const variantOption = (board, choices, group) =>
        variants(board)[group] == null ? null : [group, choices[group] ?? 0];

    function kleRows(items, serialize) {
        let y = 0, rx = 0, ry = 0, r = 0, color = "#cccccc";
        return [...items].sort((a, b) => (a.layerIndex ?? 0) - (b.layerIndex ?? 0) ||
            Number(Boolean(b.layerTitle)) - Number(Boolean(a.layerTitle)) ||
            a.r - b.r || a.rx - b.rx || a.ry - b.ry || a.y - b.y || a.x - b.x)
            .map((item) => {
                const pivotX = item.r ? item.rx : 0;
                const pivotY = item.r ? item.ry : 0;
                const props = {};
                if (item.r !== r) props.r = item.r;
                if (pivotX !== rx || pivotY !== ry) {
                    props.rx = pivotX;
                    props.ry = pivotY;
                    y = pivotY;
                }
                const dx = round(item.x - pivotX), dy = round(item.y - y);
                if (dx) props.x = dx;
                if (dy) props.y = dy;
                if (item.w !== 1) props.w = item.w;
                if (item.h !== 1) props.h = item.h;
                if (item.extra) Object.assign(props, {x2: item.extra.x, y2: item.extra.y, w2: item.extra.w, h2: item.extra.h});
                if (item.decal) props.d = true;
                if (item.stepped) props.l = true;
                if (item.ghosted) props.g = true;
                if (item.homing) props.n = true;
                const nextColor = item.color || "#cccccc";
                if (color !== nextColor) props.c = nextColor;
                const [label, alignment] = serialize(item);
                props.a = alignment;
                ({r, color, rx, ry, y} = {r: item.r, color: nextColor, rx: pivotX, ry: pivotY, y: item.y + 1});
                return [props, label];
            });
    }

    function exportKle(board, activeLayer, choices, labelFor = (value) => value) {
        const rows = kleRows(visibleKeys(board, choices), (item) => kleLegend(board, activeLayer, item, labelFor));
        return [{name: projectName(board)}, ...rows];
    }

    function kleLegend(board, currentLayer, item, labelFor) {
        const cells = resolvedLegends(board, currentLayer, item, labelFor);
        return [kleAlignments[0].map((position) => cells[position].replaceAll("\n", " ")).join("\n").trimEnd(), 0];
    }

    function exportKleLayers(board, choices, labelFor = (value) => value) {
        const keys = visibleKeys(board, choices);
        const frame = bounds(keys);
        const items = board.layers.flatMap((layer, layerIndex) => {
            const top = layerIndex * (frame.height + 2);
            const offset = top + 1 - frame.top;
            const heading = {x: 0, y: top, w: Math.max(2, round(frame.width)), h: 1,
                r: 0, rx: 0, ry: 0, decal: true, layerIndex, layerTitle: true};
            return [heading, ...keys.map((item) => ({...item, layerIndex,
                x: item.x - frame.left, rx: item.rx - frame.left, y: item.y + offset, ry: item.ry + offset}))];
        });
        const rows = kleRows(items, (item) => {
            const current = board.layers[item.layerIndex];
            return item.layerTitle ? [layerName(current).replaceAll("\n", " "), 7] :
                kleLegend(board, current, item, labelFor);
        });
        return [{name: projectName(board)}, ...rows];
    }

    function exportVia(board, vendorId, productId) {
        vendorId = hexId(vendorId);
        productId = hexId(productId);
        if (!vendorId || !productId) throw Error(t("Укажите VID и PID в формате 0x0000."));
        const items = board.keys.filter((item) => !item.decal);
        if (!items.some((item) => item.matrix) || items.some((item) => !item.matrix && !item.encoder)) {
            throw Error(t("Укажите строку и столбец матрицы у каждой клавиши."));
        }
        const positions = new Map();
        for (const item of items) {
            const address = item.encoder ? "e:" + item.encoder : item.matrix.join(",");
            const peers = positions.get(address) || [];
            if (peers.some((peer) => !item.option || !peer || item.option[0] !== peer[0] || item.option[1] === peer[1])) {
                throw Error(tr`Позиция ${address} используется несколькими клавишами одного варианта.`);
            }
            peers.push(item.option);
            positions.set(address, peers);
        }
        const rows = Math.max(board.device?.matrix?.rows || 0, ...items.map((item) => (item.matrix?.[0] ?? -1) + 1));
        const cols = Math.max(board.device?.matrix?.cols || 0, ...items.map((item) => (item.matrix?.[1] ?? -1) + 1));
        const labels = variants(board);
        const keymap = kleRows(items, (item) => {
            const values = [];
            values[0] = (item.encoder || item.matrix).join(",");
            if (item.option) values[3] = item.option.join(",");
            if (item.encoder) values[9] = "e";
            return [values.join("\n"), 4];
        });
        return {name: projectName(board), vendorId, productId, matrix: {rows, cols},
            layouts: {...(labels.length ? {labels} : {}), keymap},
            ...(board.device?.customKeycodes.length ? {customKeycodes: board.device.customKeycodes} : {})};
    }

    function resolvedLegends(board, activeLayer, item, labelFor) {
        const binding = activeLayer.bindings[item.id];
        if (!binding || binding.kind === "none") return [...item.legends];
        const cells = legendFields(binding.legends);
        if (binding.kind === "code") cells[4] ||= labelFor(binding.value);
        if (binding.kind === "lt" || binding.kind === "mt") {
            cells[4] ||= labelFor(binding.tap);
            const target = board.layers.find((candidate) => candidate.id === binding.target);
            cells[7] ||= binding.kind === "mt" ? holdModifierLabel(binding.modifier) : target ? layerName(target) : "";
        }
        return cells;
    }

    function removeKeys(board, ids) {
        board.keys = board.keys.filter((item) => !ids.has(item.id));
        for (const current of board.layers) {
            for (const keyId of ids) delete current.bindings[keyId];
            current.gestures = current.gestures.flatMap((gesture) => {
                const keys = gesture.keys.filter((keyId) => !ids.has(keyId));
                const minimum = gesture.kind === "dance" ? 0 : gesture.kind === "chord" && gesture.keys.length > 1 ? 2 : 1;
                return keys.length >= minimum ? [{...gesture, keys}] : [];
            });
        }
    }

    function assignGesture(layer, kind, keyId, previousId, nextId) {
        const next = layer.gestures.find((gesture) => gesture.kind === kind && gesture.id === nextId);
        if (next && !next.keys.includes(keyId)) next.keys.push(keyId);
        if (previousId && previousId !== nextId) {
            const previous = layer.gestures.find((gesture) => gesture.kind === kind && gesture.id === previousId);
            if (previous) {
                previous.keys = previous.keys.filter((id) => id !== keyId);
                if (!previous.keys.length && kind !== "dance") layer.gestures.splice(layer.gestures.indexOf(previous), 1);
            }
        }
    }

    function moveKey(item, x, y) {
        item.rx = round(item.rx + x - item.x);
        item.ry = round(item.ry + y - item.y);
        item.x = round(x);
        item.y = round(y);
    }

    function rotateKey(item, angle) {
        const nextAngle = angle % 360;
        if (nextAngle === item.r) return;
        const radians = item.r * Math.PI / 180;
        const dx = item.x + item.w / 2 - item.rx;
        const dy = item.y + item.h / 2 - item.ry;
        // Convert the key's center from its current pivot to board coordinates.
        item.rx = round(item.rx + dx * Math.cos(radians) - dy * Math.sin(radians));
        item.ry = round(item.ry + dx * Math.sin(radians) + dy * Math.cos(radians));
        item.x = round(item.rx - item.w / 2);
        item.y = round(item.ry - item.h / 2);
        item.r = nextAngle;
    }

    function transformKeys(items, dx, dy, angle) {
        const frame = bounds(items);
        const centerX = frame.left + frame.width / 2;
        const centerY = frame.top + frame.height / 2;
        const radians = (angle % 360) * Math.PI / 180;
        const cos = Math.cos(radians);
        const sin = Math.sin(radians);
        for (const item of items) {
            const x = item.rx - centerX;
            const y = item.ry - centerY;
            const rx = centerX + x * cos - y * sin + dx;
            const ry = centerY + x * sin + y * cos + dy;
            moveKey(item, item.x + rx - item.rx, item.y + ry - item.ry);
            item.r = round((item.r + angle) % 360);
        }
    }

    function copyKeys(board, keys) {
        const layers = board.layers.map(({id, name, defaultName, bindings}) => ({
            id, name, defaultName,
            bindings: Object.fromEntries(keys.filter((item) => bindings[item.id])
                .map((item) => [item.id, bindings[item.id]])),
        }));
        return structuredClone({format: KEY_FRAGMENT, version: 1, keys, layers});
    }

    function readKeys(text) {
        try {
            const fragment = JSON.parse(text);
            if (fragment?.format !== KEY_FRAGMENT || !fragment.keys?.length) return null;
            return {...normalizeProject({...fragment, format: FORMAT}), cut: fragment.cut === true};
        } catch {
            return null;
        }
    }

    function pasteKeys(board, fragment, choices, dx, dy, variantGroup) {
        if (board.keys.length + fragment.keys.length > MAX_KEYS) return [];
        const layers = new Map(fragment.layers.map((source) => [source.id,
            board.layers.find((target) => target.id === source.id) ??
            (source.defaultName == null ? null : board.layers.find((target) => target.defaultName === source.defaultName))]));
        const occupied = new Set(board.keys.flatMap(({matrix, encoder}) =>
            matrix ? ["m:" + matrix] : encoder ? ["e:" + encoder] : []));
        return fragment.keys.map((item) => {
            const option = variantOption(board, choices, variantGroup ?? item.option?.[0]);
            const address = item.matrix ? "m:" + item.matrix : item.encoder ? "e:" + item.encoder : "";
            const preserveAddress = fragment.cut && address && !occupied.has(address);
            if (preserveAddress) occupied.add(address);
            const copy = key({...item, id: null, matrix: preserveAddress ? item.matrix : null,
                encoder: preserveAddress ? item.encoder : null, option});
            moveKey(copy, item.x + dx, item.y + dy);
            board.keys.push(copy);
            for (const source of fragment.layers) {
                const layer = layers.get(source.id);
                if (!layer || !source.bindings[item.id]) continue;
                let binding = structuredClone(source.bindings[item.id]);
                if (binding.kind === "lt") {
                    const target = layers.get(binding.target);
                    if (target) binding.target = target.id;
                    else binding = {kind: "code", value: binding.tap, legends: binding.legends};
                }
                layer.bindings[copy.id] = binding;
            }
            return copy;
        });
    }

    function keyOutline(item) {
        const extra = item.extra;
        if (!extra) return null;
        const {x, y, w, h} = extra;
        const overlapX = Math.min(item.w, x + w) - Math.max(0, x);
        const overlapY = Math.min(item.h, y + h) - Math.max(0, y);
        if (overlapX < 0 || overlapY < 0 || (overlapX === 0 && overlapY === 0)) return null;
        const axis = (...values) => [...new Set(values.map(round))].sort((a, b) => a - b);
        const xs = axis(0, item.w, x, x + w);
        const ys = axis(0, item.h, y, y + h);
        // Trace just the exposed edges of the cells covered by either rectangle.
        const filled = (i, j) => {
            if (i < 0 || i >= xs.length - 1 || j < 0 || j >= ys.length - 1) return false;
            const cx = (xs[i] + xs[i + 1]) / 2;
            const cy = (ys[j] + ys[j + 1]) / 2;
            return (cx >= 0 && cx <= item.w && cy >= 0 && cy <= item.h) ||
                (cx >= x && cx <= x + w && cy >= y && cy <= y + h);
        };
        const edges = new Map();
        const point = (i, j) => `${xs[i]} ${ys[j]}`;
        for (let j = 0; j < ys.length - 1; j++) {
            for (let i = 0; i < xs.length - 1; i++) {
                if (!filled(i, j)) continue;
                if (!filled(i, j - 1)) edges.set(point(i, j), point(i + 1, j));
                if (!filled(i + 1, j)) edges.set(point(i + 1, j), point(i + 1, j + 1));
                if (!filled(i, j + 1)) edges.set(point(i + 1, j + 1), point(i, j + 1));
                if (!filled(i - 1, j)) edges.set(point(i, j + 1), point(i, j));
            }
        }
        const [start] = edges.keys();
        const points = [start];
        for (let next = edges.get(start); next !== start; next = edges.get(next)) {
            if (!next || points.length >= edges.size) return null;
            points.push(next);
        }
        const vertices = points.map((entry) => entry.split(" ").map(Number));
        const corners = vertices.filter(([cx, cy], index) => {
            const [px, py] = vertices.at(index - 1);
            const [nx, ny] = vertices[(index + 1) % vertices.length];
            return (cx - px) * (ny - cy) !== (cy - py) * (nx - cx);
        });
        const trim = (corner, adjacent) => {
            const distance = Math.hypot(adjacent[0] - corner[0], adjacent[1] - corner[1]);
            const fraction = Math.min(0.10, distance / 2) / distance;
            return corner.map((value, i) => round(value + (adjacent[i] - value) * fraction)).join(" ");
        };
        const path = corners.map((corner, index) => {
            const before = trim(corner, corners.at(index - 1));
            const after = trim(corner, corners[(index + 1) % corners.length]);
            return `${index ? "L" : "M"} ${before} Q ${corner.join(" ")} ${after}`;
        }).join(" ");
        return {x: xs[0], y: ys[0], w: xs.at(-1) - xs[0], h: ys.at(-1) - ys[0], d: path + " Z"};
    }

    function bounds(items) {
        if (!items.length) return {left: 0, top: 0, width: 10, height: 4};
        const points = [];
        for (const item of items) {
            const radians = item.r * Math.PI / 180;
            const cos = Math.cos(radians), sin = Math.sin(radians);
            const faces = [{x: 0, y: 0, w: item.w, h: item.h}];
            if (item.extra) faces.push(item.extra);
            for (const face of faces) {
                for (const dx of [0, face.w]) {
                    for (const dy of [0, face.h]) {
                        const x = item.x + face.x + dx - item.rx, y = item.y + face.y + dy - item.ry;
                        points.push([item.rx + x * cos - y * sin, item.ry + x * sin + y * cos]);
                    }
                }
            }
        }
        const left = Math.min(...points.map(([x]) => x));
        const top = Math.min(...points.map(([, y]) => y));
        return {
            left, top,
            width: Math.max(...points.map(([x]) => x)) - left,
            height: Math.max(...points.map(([, y]) => y)) - top,
        };
    }

    function searchKeycodes(options, text) {
        const query = text.trim().toLowerCase();
        if (!query) return options;
        const symbol = !/[\p{L}\p{N}]/u.test(query);
        return options.map((option) => {
            const {value, title, search} = option;
            const names = [title, search, value].filter((name) => name && !/^0x[\da-f]+$/i.test(name))
                .map((name) => name.toLowerCase());
            const exact = names.includes(query) || (/^KC_/i.test(value) && value.slice(3).toLowerCase() === query);
            const rank = exact ? 0
                : names.some((name) => name.split(/\s+/).includes(query)) ? 1
                : symbol ? Infinity
                : names.some((name) => name.startsWith(query)) ? 2
                : names.some((name) => name.includes(query)) ? 3 : Infinity;
            return {option, rank};
        }).filter(({rank}) => Number.isFinite(rank)).sort((a, b) => a.rank - b.rank)
            .map(({option}) => option);
    }

    return {FORMAT, MAX_KEYS, MAX_LAYERS, modifierNames, holdModifierLabel, keyPresets, id, key, layer, layerName, numberedLayer,
        project, projectName, splitExample, normalizeProject,
        fromKle, fromQmk, fromDiaLayout, fromDiaBackup, fromVialLayout, variants, setVariantGroup, visibleKeys, variantOption, exportKle, exportKleLayers, exportVia, resolvedLegends,
        removeKeys, assignGesture, moveKey, rotateKey, transformKeys, copyKeys, readKeys, pasteKeys, keyOutline, bounds, round, numericCode, macroSlot, tapCount, searchKeycodes, keycodeModifiers, splitModifiedKeycode, modifiedKeycode, keyRole};
})();

if (typeof module !== "undefined") module.exports = LayoutModel;
