"use strict";

const assert = require("node:assert/strict");
const {readFileSync} = require("node:fs");
const test = require("node:test");
const vm = require("node:vm");
const model = require("../tools/web/dle/model.js");

test("KLE round-trip preserves rotation pivots, ISO geometry and positioned legends", () => {
    const source = [
        {name: "Split ISO"},
        [{r: 17, rx: 2.5, ry: 1.2, x: -0.5, w: 1.25, h: 2, x2: -0.25, w2: 1.5, h2: 1, a: 0}, "Home\nHold"],
        [{r: -17, rx: 8, ry: 1.2, a: 7}, "Right"],
        [{r: 0, rx: 0, ry: 0, x: 4, y: 3}, "Space"],
    ];
    const project = model.fromKle(source);
    const back = model.fromKle(model.exportKle(project, project.layers[0], {}));
    const geometry = (board) => board.keys.map(({id, rx, ry, r, ...item}) =>
        ({...item, r, rx: r ? rx : 0, ry: r ? ry : 0})).sort((a, b) => a.x - b.x);
    assert.deepEqual(geometry(back), geometry(project));
    assert.deepEqual(model.bounds(back.keys), model.bounds(project.keys));
});

test("VIA definition preserves layout variants and matrix coordinates", () => {
    const definition = require("../keyboards/hhkb_pro/via.json");
    const board = model.fromKle(definition.layouts.keymap, definition);
    const layout = model.exportVia(board, definition.vendorId, definition.productId);
    const back = model.fromKle(layout.layouts.keymap, layout);
    assert.deepEqual(layout.matrix, definition.matrix);
    assert.deepEqual(model.variants(back), definition.layouts.labels);
    for (const variant of [0, 1]) {
        const addresses = (project) => model.visibleKeys(project, {0: variant}).map(({matrix}) => matrix.join(",")).sort();
        assert.deepEqual(addresses(back), addresses(board));
    }
});

test("DIA backup restores LT and MT against stable layer IDs", () => {
    const definition = require("../keyboards/corne/vial.json");
    const board = model.fromKle(definition.layouts.keymap, definition);
    const [first, second] = board.keys;
    const backup = {
        format: "dia-backup", version: 1, device: [Number(definition.vendorId), Number(definition.productId), definition.name],
        layers: 2,
        keymap: {[`0:${first.matrix}`]: 0x4104, [`0:${second.matrix}`]: 0x2129},
    };
    const restored = model.fromDiaBackup(board, backup);
    const [base, target] = restored.layers;
    assert.equal(base.bindings[first.id].kind, "lt");
    assert.equal(base.bindings[first.id].target, target.id);
    assert.equal(base.bindings[first.id].tap, "0x0004");
    assert.equal(base.bindings[second.id].kind, "mt");
    assert.equal(base.bindings[second.id].modifier, "LCTL");
    assert.throws(() => model.fromDiaBackup(board, {...backup, device: [0, 0, definition.name]}));
});

test("Vial layout restores symbolic Hold/Tap, combo, Tap Dance and encoder direction", () => {
    const definition = {
        name: "Test", matrix: {rows: 1, cols: 4},
        layouts: {keymap: [["0,0", "0,1", "0,2", "0,3", "0,1\n\n\n\n\n\n\n\n\ne"]]},
    };
    const board = model.fromKle(definition.layouts.keymap, definition);
    const [left, right, dance, hold, encoder] = board.keys;
    const save = {
        version: 1, uid: 12345,
        layout: [[["KC_A", "KC_B", "TD(0)", "LT1(KC_SPC)"]], [["KC_C", "KC_D", "KC_NO", "LCTL_T(KC_ESC)"]]],
        encoder_layout: [[["KC_VOLD", "KC_VOLU"]]],
        combo: [["KC_A", "KC_B", "KC_NO", "KC_NO", "KC_ESC"], ["KC_Q", "KC_W", "KC_NO", "KC_NO", "KC_TAB"]],
        tap_dance: [["KC_ENT", "KC_NO", "KC_TAB", "KC_NO", 200]],
    };
    const {project, unmatched} = model.fromVialLayout(board, save);
    const [base, second] = project.layers;
    assert.equal(base.bindings[hold.id].target, second.id);
    assert.equal(second.bindings[hold.id].modifier, "LCTL");
    assert.equal(base.bindings[encoder.id].value, "KC_VOLU");
    assert.deepEqual(base.gestures.find(({kind}) => kind === "dance").keys, [dance.id]);
    assert.deepEqual(base.gestures.find(({kind}) => kind === "chord").keys, [left.id, right.id]);
    assert.equal(unmatched, 1);
    assert.equal(model.fromVialLayout(project, save).project.layers[0].gestures.length, 2);
    model.removeKeys(project, new Set([left.id]));
    assert.equal(base.gestures.some(({kind}) => kind === "chord"), false);
    assert.equal(base.bindings[left.id], undefined);
});

test("switching languages translates generated layer labels without modifying custom names", () => {
    const locale = require("../tools/web/dle/i18n.js");
    const board = model.splitExample();
    board.layers.push(model.layer("Мой слой"));
    try {
        locale.apply("en");
        const restored = model.normalizeProject(board);
        assert.deepEqual(restored.layers.map(model.layerName), ["Base", "Navigation", "Мой слой"]);
        assert.equal(locale.tr`Слой «${"Мой слой"}» · метки на клавишах попадут на распечатку.`,
            "Layer “Мой слой” · key markers appear on the printout.");
        locale.apply("ru");
        assert.deepEqual(restored.layers.map(model.layerName), ["Базовый", "Навигация", "Мой слой"]);
    } finally {
        locale.apply("ru");
    }
});

test("legacy Split 36 recovers localized defaults and keeps explicit custom names", () => {
    const locale = require("../tools/web/dle/i18n.js");
    const old = model.splitExample();
    delete old.layers[0].defaultName;
    delete old.layers[1].defaultName;
    old.layers.push(model.layer("Слой 2"), model.numberedLayer(3));
    try {
        locale.apply("en");
        const restored = model.normalizeProject(old);
        assert.deepEqual(restored.layers.map(model.layerName), ["Base", "Navigation", "Слой 2", "Layer 3"]);
        const thumb = restored.keys.find((key) => restored.layers[0].bindings[key.id]?.kind === "lt");
        assert.equal(model.resolvedLegends(restored, restored.layers[0], thumb, (code) => code)[7], "Navigation");
        const legacyBlank = model.normalizeProject({...model.project(), name: "Моя клавиатура", defaultTitle: undefined});
        assert.equal(model.projectName(legacyBlank), "My keyboard");
    } finally {
        locale.apply("ru");
    }
});

test("key insertion presets retain secondary geometry, stepped caps and status decals through KLE", () => {
    const board = model.project("Key shapes");
    const shapes = Object.values(model.keyPresets).flat();
    board.keys = shapes.map((shape, index) => model.key({...shape, x: index * 3}));
    const restored = model.fromKle(model.exportKle(board, board.layers[0], {}));
    assert.equal(restored.keys.length, 7);
    assert.equal(restored.keys[0].extra.w, 2.25);
    assert.equal(restored.keys[1].stepped, true);
    assert.equal(restored.keys[2].extra.x, -0.25);
    assert.deepEqual(restored.keys.filter(({decal}) => decal).map(({legends}) => legends[7]),
        ["Num Lock", "Caps Lock", "Scroll Lock"]);
    assert.equal(restored.keys.at(-1).stepped, true);
});

test("clipboard copies geometry and bindings with new IDs and no hardware addresses", () => {
    const board = model.splitExample();
    const thumb = board.keys.find((key) => board.layers[0].bindings[key.id]?.kind === "lt");
    const encoder = model.key({x: 2, encoder: [1, 0], legends: {4: "Volume"}});
    board.keys.push(encoder);
    const fragment = model.readKeys(JSON.stringify(model.copyKeys(board, [thumb, encoder])));
    const [copy, second] = model.pasteKeys(board, fragment, {}, 0.25, 1);
    assert.notEqual(copy.id, thumb.id);
    assert.equal(copy.matrix, null);
    assert.equal(second.encoder, null);
    assert.equal(second.legends[4], "Volume");
    assert.equal(copy.x, model.round(thumb.x + 0.25));
    assert.equal(copy.ry, model.round(thumb.ry + 1));
    assert.equal(copy.r, thumb.r);
    assert.deepEqual(board.layers[0].bindings[copy.id], model.normalizeProject(board).layers[0].bindings[thumb.id]);
    const other = model.project();
    const [crossProject] = model.pasteKeys(other, fragment, {}, 0, 0);
    assert.equal(other.layers[0].bindings[crossProject.id].kind, "code");
    assert.equal(other.layers[0].bindings[crossProject.id].value, "KC_SPC");
    assert.equal(model.readKeys(JSON.stringify(board)), null);
});

test("all connected complex key shapes have one closed perimeter", () => {
    for (const id of ["isoEnter", "wideEnter", "centerStepped", "steppedCaps"]) {
        const outline = model.keyOutline(model.key(model.keyPresets[id][0]));
        assert.equal(outline.h, id.endsWith("Enter") ? 2 : 1);
        assert.equal((outline.d.match(/M /g) || []).length, 1);
        assert.equal(outline.d.endsWith(" Z"), true);
    }
    for (const led of model.keyPresets.statusLeds) {
        assert.equal(model.key(led).decal, true);
        assert.equal(model.keyOutline(model.key(led)), null);
    }
    assert.equal(model.keyOutline(model.key({extra: {x: 2, y: 0, w: 1, h: 1}})), null);
});

test("shared theme accepts only known palettes and safe colors", () => {
    const theme = require("../tools/web/common/theme.js");
    assert.deepEqual(theme.normalize({base: "graphite", name: " Test ", colors: {
        accent: "#ff00ff", key: "#adc", bg: "url(https://example.test)", unknown: "#000",
    }}), {base: "graphite", name: "Test", colors: {accent: "#ff00ff", key: "#adc"}});
    assert.equal(theme.normalize({base: "custom"}), null);
});

test("paired themes share selection and appearance across documents", () => {
    const source = readFileSync(require.resolve("../tools/web/common/theme.js"), "utf8");
    const storage = new Map();
    function page() {
        const listeners = {};
        const painted = new Map();
        const root = {dataset: {}, style: {
            setProperty: (name, value) => painted.set(name, value),
            removeProperty: (name) => painted.delete(name),
        }};
        const theme = vm.runInNewContext(source + "\nDmkTheme", {
            localStorage: {getItem: (key) => storage.get(key), setItem: (key, value) => storage.set(key, value)},
            document: {documentElement: root},
            window: {addEventListener: (name, callback) => { listeners[name] = callback; }},
        });
        theme.connect(() => {});
        return {theme, listeners, root, painted};
    }

    const first = page();
    first.theme.select("gruvbox");
    assert.equal(first.painted.get("--bg"), "#282828");
    first.theme.toggle();
    assert.equal(first.painted.get("--bg"), "#fbf1c7");
    const second = page();
    assert.equal(second.painted.get("--bg"), "#fbf1c7");
    second.theme.toggle();
    first.listeners.storage({key: "dmk-web-theme"});
    assert.equal(first.painted.get("--bg"), "#282828");

    assert.equal(first.theme.parseText('{"colors":{"accent":"#acf"}}'), null);
    first.theme.add(first.theme.parseText(JSON.stringify({
        name: "Ocean", light: {colors: {accent: "#458588"}}, dark: {colors: {accent: "#acf"}},
    })));
    second.listeners.storage({key: "dmk-web-theme-library"});
    assert.deepEqual(Array.from(second.theme.list(), ({name}) => name), ["Ocean"]);
    assert.equal(second.painted.get("--accent"), "#acf");
    second.theme.remove();
    first.listeners.storage({key: "dmk-web-theme-library"});
    assert.equal(first.theme.list().length, 0);
    assert.equal(first.painted.has("--accent"), false);
});

test("keycode search prioritizes literal keys and matches symbols and names", () => {
    const options = [
        {value: "KC_TRNS", title: "Transparent", hex: "0x0001"},
        {value: "KC_M", title: "M", hex: "0x0010"},
        {value: "KC_F1", title: "F1", hex: "0x003a"},
        {value: "KC_1", title: "! 1", hex: "0x001e"},
        {value: "0x0059", title: "Keypad 1", search: "KC_KP_1"},
        {value: "KC_9", title: "( 9"},
        {value: "0x0226", title: "(", search: "KC_LPRN open parenthesis"},
        {value: "KC_QUOT", title: "' \"", search: "quote apostrophe"},
        {value: "MO(0)", title: "Hold layer 0"},
    ];
    const find = (query) => model.searchKeycodes(options, query).map(({value}) => value);
    assert.deepEqual(find("1"), ["KC_1", "0x0059", "KC_F1"]);
    assert.deepEqual(find(" KC_1 "), ["KC_1"]);
    assert.deepEqual(find("0x001"), []);
    assert.deepEqual(find("0x0226"), []);
    assert.deepEqual(find("("), ["0x0226", "KC_9"]);
    assert.deepEqual(find('"'), ["KC_QUOT"]);
    assert.deepEqual(find("quote"), ["KC_QUOT"]);
    assert.deepEqual(find("open parenthesis"), ["0x0226"]);
    assert.deepEqual(find("kp_1"), ["0x0059"]);
});

test("editing the angle keeps the rendered key center fixed", () => {
    const key = model.key({id: "rotated", x: 8, y: 3, w: 2, h: 1, r: 90, rx: 4, ry: 2});
    model.rotateKey(key, 180);
    assert.deepEqual([key.rx, key.ry, key.x, key.y, key.r], [2.5, 7, 1.5, 6.5, 180]);
    model.rotateKey(key, -45);
    assert.deepEqual([key.rx, key.ry, key.x, key.y, key.r], [2.5, 7, 1.5, 6.5, -45]);
    const fresh = model.key({id: "fresh", x: 4, y: 3});
    model.rotateKey(fresh, 45);
    assert.deepEqual([fresh.x, fresh.y, fresh.rx, fresh.ry], [4, 3, 4.5, 3.5]);
});

test("group transform rotates key centers together and translates the selection", () => {
    const keys = [model.key({id: "left"}), model.key({id: "right", x: 2})];
    model.transformKeys(keys, 4, -2, 90);
    assert.deepEqual(keys.map(({x, y, rx, ry, r}) => [x, y, rx, ry, r]),
        [[6, -3, 6, -3, 90], [6, -1, 6, -1, 90]]);
    assert.deepEqual(model.bounds(keys), {left: 5, top: -3, width: 1, height: 3});
});

test("KLE export stacks variants of the selected geometry with layer decals", () => {
    const board = model.fromKle([[{a: 7}, "A"], [{r: 20, rx: 2, ry: 1, a: 7}, "B"]]);
    board.layers[0].name = "Base";
    board.layers[0].defaultName = null;
    const second = model.layer("Symbols");
    second.bindings[board.keys[0].id] = {kind: "code", value: "KC_EXLM"};
    board.layers.push(second);
    const original = JSON.stringify(board);
    const data = model.exportKleLayers(board, {});
    assert.equal(JSON.stringify(board), original);
    const back = model.fromKle(data);
    const headings = back.keys.filter((key) => key.decal);
    assert.deepEqual(headings.map((item) => item.legends[4]), ["Base", "Symbols"]);
    const first = back.keys.slice(1, 3);
    const next = back.keys.slice(4, 6);
    assert.equal(next.find((item) => item.legends[4] === "KC_EXLM").r, 0);
    assert.equal(next.find((item) => item.legends[4] === "B").r, 20);
    const bounds = model.bounds(first);
    assert.ok(Math.abs(headings[1].y - bounds.top - bounds.height - 1) < 0.001);
    assert.ok(Math.abs(model.bounds(next).top - headings[1].y - 1) < 0.001);
});

test("modifier checkboxes round-trip a modified keycode", () => {
    const {code, modifiers} = model.splitModifiedKeycode("LCTL(LSFT(KC_Z))");
    assert.equal(code, "KC_Z");
    assert.deepEqual([...modifiers], ["LCTL", "LSFT"]);
    assert.equal(model.modifiedKeycode(code, modifiers), "LCTL(LSFT(KC_Z))");
    modifiers.delete("LSFT");
    assert.equal(model.modifiedKeycode(code, modifiers), "LCTL(KC_Z)");
    const right = model.splitModifiedKeycode("RCTL(RALT(KC_Z))");
    assert.deepEqual([...right.modifiers], ["RCTL", "RALT"]);
    assert.equal(model.modifiedKeycode(right.code, right.modifiers), "RCTL(RALT(KC_Z))");
    assert.equal(model.splitModifiedKeycode("MO(1)").code, "MO(1)");
});

test("explicit geometry legend mode survives project reload", () => {
    const board = model.fromKle([[{a: 7}, "Custom"]]);
    board.layers[0].bindings[board.keys[0].id] = {kind: "none"};
    const loaded = model.normalizeProject(board);
    assert.equal(loaded.layers[0].bindings[loaded.keys[0].id].kind, "none");
    assert.equal(model.resolvedLegends(loaded, loaded.layers[0], loaded.keys[0], (code) => code)[4], "Custom");
});

test("semantic keycap roles distinguish hold, layer, dance and transparent keys", () => {
    assert.deepEqual(model.keyRole({kind: "mt", tap: "KC_ESC"}), {role: "modifier"});
    assert.deepEqual(model.keyRole({kind: "lt", tap: "KC_SPC"}), {role: "layer"});
    assert.deepEqual(model.keyRole({kind: "code", value: "TG(2)"}), {role: "layer", badge: "TG"});
    assert.deepEqual(model.keyRole({kind: "code", value: "0x5242"}), {role: "layer", badge: "DF"});
    assert.deepEqual(model.keyRole({kind: "code", value: "MO(1)"}), {role: "layer", badge: "MO"});
    assert.deepEqual(model.keyRole({kind: "code", value: "MIDI_NOTE_C_SHARP_4"}), {role: "midi", glyph: "C♯4"});
    assert.deepEqual(model.keyRole({kind: "code", value: "0x7134"}), {role: "midi", glyph: "C♯4"});
    assert.deepEqual(model.keyRole({kind: "code", value: "LCTL(KC_Z)"}, [{kind: "dance"}]), {role: "dance"});
    assert.deepEqual(model.keyRole({kind: "code", value: "0x5702"}), {role: "dance", glyph: "T3"});
    assert.deepEqual(model.keyRole({kind: "code", value: "KC_TRNS"}), {role: "transparent", glyph: "▽"});
});

test("a chord can start on one key and gain another after reload", () => {
    const board = model.fromKle([["A", "B"]]);
    const layer = board.layers[0];
    const [a, b] = board.keys.map(({id}) => id);
    layer.gestures.push({id: "chord-1", kind: "chord", name: "", keys: [], steps: []});
    model.assignGesture(layer, "chord", a, "", "chord-1");
    const loaded = model.normalizeProject(board);
    const current = loaded.layers[0];
    assert.deepEqual(current.gestures[0].keys, [a]);
    model.assignGesture(current, "chord", b, "", "chord-1");
    model.assignGesture(current, "chord", b, "", "chord-1");
    assert.deepEqual(current.gestures[0].keys, [a, b]);
    model.assignGesture(current, "chord", a, "chord-1", "");
    assert.deepEqual(current.gestures[0].keys, [b]);
    model.assignGesture(current, "chord", b, "chord-1", "");
    assert.equal(current.gestures.length, 0);
});

test("project reload preserves macro descriptions and counted tap dance actions", () => {
    const board = model.fromKle([["A"]]);
    const [key] = board.keys;
    const [layer] = board.layers;
    board.macros = {3: "Copy\nWait 50 ms\nPaste", 32: "Invalid slot"};
    layer.bindings[key.id] = {kind: "code", value: "0x7703"};
    layer.gestures.push({id: "dance-1", kind: "dance", keys: [key.id], steps: [
        {trigger: "", taps: 2, action: "KC_A"},
        {trigger: "", taps: 3, action: "KC_B"},
        {trigger: "Hold", action: "KC_ESC"},
    ]});
    const restored = model.normalizeProject(board);
    assert.deepEqual(restored.macros, {3: "Copy\nWait 50 ms\nPaste"});
    assert.equal(model.macroSlot(restored.layers[0].bindings[key.id]), 3);
    assert.equal(model.macroSlot({kind: "lt", tap: "0x7707"}), 7);
    assert.deepEqual(restored.layers[0].gestures[0].steps, layer.gestures[0].steps);
});

test("tap counts are recognized in old and new project labels", () => {
    assert.equal(model.tapCount({trigger: "Single tap"}), 1);
    assert.equal(model.tapCount({trigger: "Double tap"}), 2);
    assert.equal(model.tapCount({trigger: "2 taps"}), 2);
    assert.equal(model.tapCount({trigger: "Нажатий: 3"}), 3);
    assert.equal(model.tapCount({trigger: "", taps: 4}), 4);
    assert.equal(model.tapCount({trigger: "Hold"}), 0);
});

test("DLE translates all literal Russian UI messages passed to the translator", () => {
    const locale = require("../tools/web/dle/i18n.js");
    locale.apply("en");
    try {
        for (const file of ["studio.js", "model.js", "templates.js"]) {
            const code = readFileSync(require.resolve("../tools/web/dle/" + file), "utf8");
            const messages = [...code.matchAll(/\bt\("([^"\n]*[А-Яа-яЁё][^"\n]*)"\s*[,)]/g)].map((match) => match[1]);
            for (const message of new Set(messages)) assert.notEqual(locale.t(message), message, file + ": " + message);
        }
        assert.equal(locale.t("Нет"), "None");
        assert.equal(locale.t("Макрос {0}", 7), "Macro 7");
    } finally {
        locale.apply("ru");
    }
});

test("Tap Dance can be shared by keys and kept as an unassigned slot", () => {
    const board = model.fromKle([["A", "B"]]);
    const [a, b] = board.keys.map(({id}) => id);
    const layer = board.layers[0];
    layer.gestures.push({id: "dance-1", kind: "dance", keys: [a], steps: [{action: "KC_ESC"}]});
    model.assignGesture(layer, "dance", b, "", "dance-1");
    assert.deepEqual(model.normalizeProject(board).layers[0].gestures[0].keys, [a, b]);
    model.assignGesture(layer, "dance", a, "dance-1", "");
    model.assignGesture(layer, "dance", b, "dance-1", "");
    const saved = model.normalizeProject(board).layers[0].gestures[0];
    assert.deepEqual(saved.keys, []);
    assert.equal(saved.steps[0].action, "KC_ESC");
});

test("new variants copy the first layout once and remain independent", () => {
    const board = model.fromKle([["A", "B"]]);
    const [source] = board.keys;
    board.layers[0].bindings[source.id] = {kind: "code", value: "KC_A"};
    board.layers[0].gestures.push({id: "dance-a", kind: "dance", keys: [source.id], steps: [{action: "KC_ESC"}]});
    const group = model.setVariantGroup(board, "Layout", ["ANSI", "JIS"]);
    const saved = model.normalizeProject(board);
    const [first] = model.visibleKeys(saved, {});
    const [second] = model.visibleKeys(saved, {[group]: 1});
    assert.notEqual(first.id, second.id);
    assert.equal(first.x, second.x);
    assert.equal(saved.layers[0].bindings[second.id].value, "KC_A");
    assert.deepEqual(saved.layers[0].gestures[1].keys, [second.id]);
    model.moveKey(second, 5, 0);
    model.setVariantGroup(saved, "Physical layout", ["ANSI", "Japanese", "ISO"], group);
    assert.equal(model.visibleKeys(saved, {[group]: 1})[0].x, 5);
    assert.equal(model.visibleKeys(saved, {[group]: 2})[0].x, first.x);
    assert.equal(saved.keys.length, 6);
    assert.throws(() => model.setVariantGroup(saved, "Layout", ["ANSI", "JIS"], group));
});

test("HHKB contains aligned ANSI and JIS geometry in one variant group", () => {
    const catalog = readFileSync(require.resolve("../tools/web/common/via-keycodes.js"), "utf8");
    const templates = readFileSync(require.resolve("../tools/web/dle/templates.js"), "utf8");
    const board = vm.runInNewContext(catalog + "\n" + templates + "\nLayoutTemplates.hhkb()", {LayoutModel: model});
    assert.equal(board.name, "HHKB");
    assert.equal(JSON.stringify(model.variants(board)), '[["Layout","ANSI","JIS"]]');
    const ansi = model.visibleKeys(board, {});
    const jis = model.visibleKeys(board, {0: 1});
    assert.equal(ansi.length, 60);
    assert.equal(jis.length, 69);
    assert.equal(model.bounds(ansi).top, 0);
    assert.equal(model.bounds(jis).top, 0);
    assert.ok(ansi.every(({option}) => option[1] === 0));
    assert.ok(jis.every(({option}) => option[1] === 1));
});

test("keys pasted into an active variant do not appear in another variant", () => {
    const board = model.fromKle([["A"]]);
    const fragment = model.copyKeys(board, board.keys);
    const group = model.setVariantGroup(board, "Layout", ["ANSI", "JIS"]);
    const choices = {[group]: 1};
    assert.deepEqual(model.variantOption(board, choices, group), [group, 1]);
    const [inserted] = model.pasteKeys(board, fragment, choices, 1, 0, group);
    assert.ok(model.visibleKeys(board, choices).includes(inserted));
    assert.ok(!model.visibleKeys(board, {}).includes(inserted));
});

test("DIA layout import decodes wire modifiers and hold actions across their full mask range", () => {
    const options = {name: "Modifiers", layouts: {keymap: [["0,0", "0,1", "0,2"]]}};
    for (let mask = 1; mask < 32; mask++) {
        if (mask === 16) continue;
        const side = mask & 16 ? "R" : "L";
        const names = ["CTL", "SFT", "ALT", "GUI"].filter((_, bit) => mask & (1 << bit)).map((name) => side + name);
        const {project} = model.fromDiaLayout({version: 1, definition: options, layers: 2, layoutOption: 0,
            keymap: {"0:0,0": (mask << 8) | 0x17, "0:0,1": 0x2004 | (mask << 8), "0:0,2": 0x412C}});
        const [shortcut, modTap, layerTap] = project.keys.map(({id}) => project.layers[0].bindings[id]);
        assert.equal(shortcut.value, model.numericCode((mask << 8) | 0x17));
        const split = model.splitModifiedKeycode(shortcut.value);
        assert.equal(split.code, "0x0017");
        assert.deepEqual([...split.modifiers], names);
        assert.equal(model.keyRole(shortcut).role, "modifier");
        assert.equal(modTap.kind, "mt");
        assert.equal(modTap.modifier, names.join("+"));
        assert.equal(modTap.tap, "0x0004");
        assert.equal(layerTap.kind, "lt");
        assert.equal(layerTap.target, project.layers[1].id);
        assert.equal(model.normalizeProject(project).layers[0].bindings[project.keys[1].id].modifier, names.join("+"));
    }
});

test("DIA layout import retains actions and matrix chords across layers and variants", () => {
    const definition = {name: "Transfer", layouts: {labels: [["Layout", "ANSI", "JIS"]], keymap: [[
        "0,0\n\n\n0,0", "0,1\n\n\n0,0", "0,0\n\n\n0,1", "0,1\n\n\n0,1", "0,0\n\n\n\n\n\n\n\n\ne",
        "0,2", "0,3", "0,4", "0,5", "0,6", "0,7", "0,8", "0,9", "0,10",
    ]]}, customKeycodes: [{name: "Profile", shortName: "Prf"}]};
    const wireCodes = [0x5201, 0x5221, 0x5241, 0x5261, 0x5281, 0x52B4, 0x5701, 0x7134, 0x7E00];
    const {project, choices, unmatched} = model.fromDiaLayout({version: 1, definition, layers: 2, layoutOption: 1,
        keymap: {"0:0,0": 4, "0:0,1": 5, "1:0,0": 1, "1:0,1": 0,
            ...Object.fromEntries(wireCodes.map((code, index) => [`0:0,${index + 2}`, code]))},
        encoders: {"0:0:0": 0x7703}, macros: ["", "", "", "Hello"],
        combos: [{slot: 0, codes: [1, 2, 0, 0, 0x2B], scope: 0x82},
            {slot: 1, codes: [4, 5, 0, 0, 0x28], scope: 0},
            {slot: 2, codes: [4, 99, 0, 0, 0x28], scope: 0}]});
    assert.deepEqual(choices, {0: 1});
    assert.equal(unmatched, 1);
    assert.equal(project.macros[3], "Hello");
    assert.equal(project.device.customKeycodes[0].shortName, "Prf");
    const roles = [{role: "layer", badge: "TO"}, {role: "layer", badge: "MO"}, {role: "layer", badge: "DF"},
        {role: "layer", badge: "TG"}, {role: "layer", badge: "1×"}, {role: "modifier", badge: "1×", glyph: "RA"},
        {role: "dance", glyph: "T2"}, {role: "midi", glyph: "C♯4"}, {}];
    for (const variant of [0, 1]) {
        const visible = model.visibleKeys(project, {0: variant});
        const [first, second, encoder, ...actionKeys] = visible;
        assert.equal(model.macroSlot(project.layers[0].bindings[encoder.id]), 3);
        assert.deepEqual(actionKeys.map(({id}) => model.keyRole(project.layers[0].bindings[id])), roles);
        const chordOn = (layer) => layer.gestures.find(({keys}) => keys.includes(first.id));
        assert.deepEqual(chordOn(project.layers[0]).keys, [first.id, second.id]);
        assert.equal(chordOn(project.layers[0]).steps[0].action, "0x0028");
        assert.equal(chordOn(project.layers[1]).steps[0].action, "0x002B");
    }
});

test("shared shifted legends accept the wire codes and expressions used by DLE", () => {
    const {shiftedPair} = require("../tools/web/common/keycaps.js");
    for (const [wire, symbolic, base, shifted] of [
        [0x38, "KC_SLSH", "/", "?"], [0x1E, "K_1", "1", "!"],
        [0x2F, "KC_LBRC", "[", "{"], [0x34, "KC_QUOTE", "'", '"'],
        [0x31, "K_BSLS", "\\", "|"],
    ]) {
        assert.deepEqual(shiftedPair(wire), [base, shifted]);
        assert.deepEqual(shiftedPair(model.numericCode(wire)), [base, shifted]);
        assert.deepEqual(shiftedPair(symbolic), [base, shifted]);
    }
    assert.deepEqual(shiftedPair("KC_3", "en-uk"), ["3", "£"]);
    assert.equal(shiftedPair("KC_A"), null);
    assert.equal(shiftedPair("LALT(KC_SLSH)"), null);
});
