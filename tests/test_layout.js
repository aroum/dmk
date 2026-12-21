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

test("DLE uses the OAuth session for Gist writes and supports tokenless public links", async (t) => {
    const gists = require("../tools/web/dle/gists.js");
    const id = "abcdef012345";
    const calls = [];
    globalThis.location = new URL("https://example.test/dmk/dle/");
    t.after(() => { delete globalThis.location; });
    const board = model.splitExample();
    const kle = model.exportKle(board, board.layers[0], {});
    t.mock.method(globalThis, "fetch", async (url, options) => {
        calls.push({url: String(url), options});
        return {ok: true, json: async () => ({id, files: {"original.kbd.json": {content: JSON.stringify(kle)}}})};
    });
    const details = {name: board.name, project: board, kle, reference: ""};
    const url = await gists.save(details);
    assert.equal(url, "https://gist.github.com/" + id);
    assert.equal(calls[0].url, "https://example.test/dmk/dle/auth/gists");
    assert.equal(calls[0].options.method, "POST");
    assert.equal(calls[0].options.headers.Authorization, undefined);
    const payload = JSON.parse(calls[0].options.body);
    assert.equal(payload.public, false);
    assert.equal(JSON.parse(payload.files["layout.dmk.json"].content).keys.length, board.keys.length);
    assert.deepEqual(JSON.parse(payload.files["layout.kbd.json"].content), kle);
    await gists.save({...details, reference: url});
    assert.equal(calls[1].options.method, "PATCH");
    assert.equal(calls[1].url, "https://example.test/dmk/dle/auth/gists/" + id);
    assert.deepEqual(JSON.parse(await gists.read("https://www.keyboard-layout-editor.com/#/gists/" + id, false)), kle);
    assert.equal(calls[2].url, "https://api.github.com/gists/" + id);
    await assert.rejects(gists.read("https://example.test/" + id, false));
    assert.equal(calls.length, 3);
});

test("shared theme accepts only known palettes and safe colors", () => {
    const theme = require("../tools/web/common/theme.js");
    assert.deepEqual(theme.normalize({base: "graphite", name: " Test ", colors: {
        accent: "#ff00ff", key: "#adc", bg: "url(https://example.test)", unknown: "#000",
    }}), {base: "graphite", name: "Test", colors: {accent: "#ff00ff", key: "#adc"}});
    assert.equal(theme.normalize({base: "custom"}), null);
});

test("theme library migrates older palettes and shares selection across documents", () => {
    const source = readFileSync(require.resolve("../tools/web/common/theme.js"), "utf8");
    const storage = new Map([
        ["dia-themes", JSON.stringify([{name: "Ocean", base: "graphite", colors: {accent: "#acf"}}])],
        ["dmk-layout-studio-v1", JSON.stringify({customThemes: [{name: "Paper", base: "paper", page: "#eee"}]})],
    ]);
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
    assert.deepEqual(Array.from(first.theme.list(), ({name}) => name), ["Ocean", "Paper"]);
    assert.equal(first.theme.parseText('{"colors":{"accent":"red"}}'), null);
    first.theme.add(first.theme.parseText('{"name":"Frost","colors":{"accent":"#fea","key":"#222"}}'));
    const second = page();
    assert.equal(second.painted.get("--accent"), "#fea");
    assert.equal(second.painted.get("--key"), "#222");
    second.theme.remove();
    first.listeners.storage({key: "dmk-web-theme-library"});
    assert.deepEqual(Array.from(first.theme.list(), ({name}) => name), ["Ocean", "Paper"]);
    assert.equal(first.painted.has("--accent"), false);
    first.theme.select("custom:Paper");
    assert.equal(first.root.dataset.theme, "light");
    assert.equal(first.painted.get("--bg"), "#eee");
});
