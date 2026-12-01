"use strict";

const assert = require("node:assert/strict");
const { readFileSync } = require("node:fs");
const path = require("node:path");
const test = require("node:test");
const vm = require("node:vm");

const root = path.join(__dirname, "..");
const html = readFileSync(path.join(root, "tools/dia.html"), "utf8");
const script = html.match(/<script>([\s\S]*?)<\/script>/)[1];
const definition = JSON.parse(readFileSync(path.join(root, "keyboards/hhkb_pro/via.json"), "utf8"));

function loadDia() {
    const elements = new Map();
    const createElement = () => ({
        classList: { toggle() {}, contains() { return false; } },
        dataset: {},
        style: {},
        querySelectorAll() { return []; },
        append() {},
        appendChild() {},
        replaceChildren() {},
        addEventListener() {},
    });
    const document = {
        documentElement: { dataset: {} },
        createElement,
        addEventListener() {},
        querySelectorAll() { return []; },
        getElementById(id) {
            if (!elements.has(id)) elements.set(id, createElement());
            return elements.get(id);
        },
    };
    const context = vm.createContext({
        document,
        navigator: {},
        window: { addEventListener() {} },
        setTimeout, clearTimeout, setInterval, clearInterval, queueMicrotask,
        definition: structuredClone(definition),
    });
    vm.runInContext(script, context, { filename: "dia.html" });
    return (code) => vm.runInContext(code, context);
}

test("DIA offline demo matches the current HHKB Pro VIA definition", () => {
    const snapshot = html.match(/<script type="application\/json" id="hhkbDemoDefinition">([\s\S]*?)<\/script>/)[1];
    assert.deepEqual(JSON.parse(snapshot), definition);
});

test("DIA validates the real HHKB Pro definition and rejects an out-of-matrix key", () => {
    const run = loadDia();
    assert.doesNotThrow(() => run("validateDefinition(definition, false)"));
    run('definition.layouts.keymap.push(["99,0\\nKey"])');
    assert.throws(() => run("validateDefinition(definition, false)"), /key must be inside the matrix/);
});

test("DIA metadata gates analog features and decodes control scale", () => {
    const run = loadDia();
    run(`parseMetaFromDef({
        menus: [{content: [{label: "__dmk_meta", options: [
            "@board|sensing=analog|caps=midi",
            "@ctrl|id=travel|unit=mm|scale=0.1|req=analog",
        ]}]}],
    })`);
    assert.equal(run('hasCaps(["analog", "cal", "midi"])'), true);
    assert.equal(run('hasCaps(["digital"])'), false);
    assert.equal(run('state.ctrlMeta.get("travel").scale'), 0.1);
    run('parseMetaFromDef({menus: []})');
    assert.equal(run('hasCaps(["analog"]) || state.ctrlMeta.has("travel")'), false);
});

test("DIA serializes VIA commands, pads reports, and resumes after a timeout", async () => {
    const run = loadDia();
    const result = await run(`(async () => {
        const sent = [];
        state.viaIds = {output: 3};
        state.viaDev = {
            opened: true,
            async sendReport(id, payload) {
                sent.push([id, payload.length, payload[0], payload[1], payload[31]]);
                if (payload[0] !== 0x09) {
                    queueMicrotask(() => viaWait(Uint8Array.from([payload[0], 0, 11])));
                }
            },
        };
        const timedOut = viaCommand([0x09, 4], 1).then(() => false, error => error.message === "VIA timeout");
        const version = viaCommand([VIA_CMD.PROTO]);
        const skipped = viaCommand([0x08], 20, () => false);
        return JSON.stringify([await timedOut, (await version)[2], await skipped, sent]);
    })()`);
    assert.deepEqual(JSON.parse(result), [true, 11, null, [[3, 32, 9, 4, 0], [3, 32, 1, 0, 0]]]);
});
