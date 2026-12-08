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
        setTimeout, clearTimeout, setInterval, clearInterval, queueMicrotask, TextDecoder, TextEncoder,
        definition: structuredClone(definition),
    });
    vm.runInContext(script, context, { filename: "dia.html" });
    vm.runInContext(`function connectMockKeyboard(channels, onSendReport) {
        let onReport;
        const resolved = { input: 0, output: 0, ...channels };
        const device = {
            opened: true,
            addEventListener(type, fn) { if (type === "inputreport") onReport = fn; },
            removeEventListener() {},
            async sendReport(id, payload) {
                const reply = await onSendReport(id, payload);
                if (reply) {
                    const bytes = reply instanceof Uint8Array ? reply : Uint8Array.from(reply);
                    queueMicrotask(() => onReport({
                        reportId: resolved.input,
                        data: new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength),
                    }));
                }
            },
        };
        state.viaDev = device;
        state.keyboard = new KeyboardSession(new HidTransport(device, resolved));
        return device;
    }`, context);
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
        connectMockKeyboard({ output: 3 }, (id, payload) => {
            sent.push([id, payload.length, payload[0], payload[1], payload[31]]);
            if (payload[0] !== 0x09) return [payload[0], 0, 11];
        });
        const timedOut = viaCommand([0x09, 4], 1).then(() => false, error => error.message === "VIA timeout");
        const version = viaCommand([VIA_CMD.PROTO]);
        const skipped = viaCommand([0x08], 20, () => false);
        return JSON.stringify([await timedOut, (await version)[2], await skipped, sent]);
    })()`);
    assert.deepEqual(JSON.parse(result), [true, 11, null, [[3, 32, 9, 4, 0], [3, 32, 1, 0, 0]]]);
});

test("DIA reads a VIA text label without treating it as a writable setting", async () => {
    const run = loadDia();
    const result = await run(`(async () => {
        const version = definition.menus.flatMap(menu => menu.content ?? [])
            .flatMap(group => group.content ?? []).find(control => control.content[0] === "id_hhkb_fw_version");
        const instruction = {type: "label", label: "Instructions", content: ["Keep SW6 off"]};
        state.def = {menus: [{label: "HHKB", content: [{label: "Debug", content: [version, instruction]}]}]};
        const requests = [];
        connectMockKeyboard({ input: 1, output: 1 }, (_, packet) => {
            requests.push(Array.from(packet.slice(0, 3)));
            const reply = new Uint8Array(32);
            reply.set(packet.slice(0, 3));
            reply.set(new TextEncoder().encode("26.12.03-7ac4f4d-A\\0extra"), 3);
            return reply;
        });
        await refreshAllControls();
        await saveControls();
        return JSON.stringify([state.labels.get("id_hhkb_fw_version"), controls().length, binding(instruction), requests]);
    })()`);
    assert.deepEqual(JSON.parse(result), ["26.12.03-7ac4f4d-A", 0, null, [[8, 0, 28]]]);
});

test("DIA bundles the Kabarga Vial definition for first connection", () => {
    const snapshot = html.match(/<script type="application\/json" id="kabargaVialDefinition">([\s\S]*?)<\/script>/)[1];
    assert.deepEqual(JSON.parse(snapshot), JSON.parse(readFileSync(path.join(root, "keyboards/kabarga/vial.json"), "utf8")));
});

test("DIA host tester recognizes Mod-Tap modifiers and punctuation taps", () => {
    const run = loadDia();
    for (const [eventCode, usage] of Object.entries({
        Minus: 45, Equal: 46, BracketLeft: 47, BracketRight: 48, Backslash: 49,
        Semicolon: 51, Quote: 52, Backquote: 53, Comma: 54, Period: 55, Slash: 56,
    })) {
        assert.equal(run(`hostKeycode(${JSON.stringify(eventCode)})`), usage);
        assert.equal(run(`testerMatchesHost(0x2800 | ${usage}, ${usage})`), true);
    }
    assert.equal(run('testerMatchesHost(0x2830, hostKeycode("MetaLeft"))'), true);
    assert.equal(run('testerMatchesHost(0x2830, hostKeycode("MetaRight"))'), false);
    assert.equal(run('testerMatchesHost(0x3830, hostKeycode("MetaRight"))'), true);
    assert.equal(run('testerMatchesHost(0x4030, hostKeycode("BracketRight"))'), true);
    assert.equal(run('testerMatchesHost(0x5230, hostKeycode("BracketRight"))'), false);
});

test("DIA reads Kabarga Mini layout options and shows VIA dual-role legends", async () => {
    const run = loadDia();
    const result = await run(`(async () => {
        viaCommand = async ([command, value]) => Uint8Array.of(command, value, 0, 0, 0, 1);
        await refreshKabargaLayout();
        return [state.layoutOpt, ...keycapLegends(["6,3"], 0x422B, "us", false),
            ...keycapLegends(["6,4"], 0x222C, "us", false)];
    })()`);
    assert.equal(result[0], 1);
    assert.equal(result[1], "LT 2");
    assert.match(result[2], /Tab/i);
    assert.equal(result[3], "LSFT_T");
    assert.match(result[4], /Space/i);
});

test("Kabarga Mini firmware coordinates match the 36-key 5-column matrix", () => {
    const config = readFileSync(path.join(root, "keyboards/kabarga/config.h"), "utf8");
    const miniLayout = config.match(/#define NUM_KEYS 36[\s\S]*?#define LAYOUT ([\s\S]*?)#else/)[1];
    const firmwareKeys = [...miniLayout.matchAll(/\{(\d), (\d)\}/g)].map(([, row, col]) => `${row},${col}`);
    const expected = [];
    for (let r = 0; r < 6; r++) for (let c = 0; c < 5; c++) expected.push(`${r},${c}`);
    for (let c = 0; c < 6; c++) expected.push(`6,${c}`);
    assert.equal(firmwareKeys.length, 36);
    assert.deepEqual(firmwareKeys.sort(), expected.sort());
});

test("DIA keeps consistent tab width, centers Debug device label, and exposes Reset button", () => {
    assert.match(html, /main\s*\{[^}]*width:\s*100%;[^}]*max-width:\s*1180px;/);
    assert.match(html, /\.statbar\s+label\s*\{[^}]*display:\s*inline-flex;[^}]*align-items:\s*center;/);
    assert.match(html, /\.kbd-stage\s+\.kbd-wrap\s*\{[^}]*display:\s*flex;\s*justify-content:\s*center;/);
    assert.match(html, /\.console-actions\s*\{[^}]*margin-left:\s*auto;/);
    assert.match(html, /<button id="consoleSave">Save<\/button>/);
    assert.match(html, /<button id="consoleCopy">Copy<\/button>/);
    assert.match(html, /<button id="btnCalStart" disabled>Start<\/button>/);
    assert.match(html, /<button id="btnSimCal">Simulate<\/button>/);
    assert.match(html, /<button id="resetBackup">Reset<\/button>/);
    assert.match(html, /<button id="bootloaderBackup">Bootloader<\/button>/);
});

test("DIA resetBackup sends VIA_EEPROM_RESET (0x0A) for VIA/Vial", async () => {
    const run = loadDia();
    await assert.rejects(() => run("resetBackup()"), /VIA device not connected/);
    const sent = await run(`(async () => {
        const packets = [];
        connectMockKeyboard({ input: 0, output: 0 }, (id, data) => {
            packets.push(Array.from(data));
            return [data[0]];
        });
        await resetBackup();
        return packets;
    })()`);
    assert.ok(sent.length >= 1);
    assert.equal(sent[0][0], 0x0A);
});

test("DIA bootloaderBackup sends VIA_BOOTLOADER_JUMP (0x0B)", async () => {
    const run = loadDia();
    await assert.rejects(() => run("bootloaderBackup()"), /Connect a keyboard first/);
    const sent = await run(`(async () => {
        const packets = [];
        connectMockKeyboard({ input: 0, output: 0 }, (id, data) => {
            packets.push(Array.from(data));
            return [data[0]];
        });
        await bootloaderBackup();
        return packets;
    })()`);
    assert.equal(sent.length, 1);
    assert.equal(sent[0][0], 0x0B);
});

test("DIA renderKeyboard strips hidden left columns so 5-col Kabarga Mini stays centered", () => {
    const run = loadDia();
    const vial = JSON.parse(readFileSync(path.join(root, "keyboards/kabarga/vial.json"), "utf8"));
    const result = run(`(() => {
        const def = ${JSON.stringify(vial)};
        const created = [];
        const origCreate = document.createElement;
        document.createElement = (tag) => {
            const el = origCreate(tag);
            el.children = [{}, { children: [{}, {}], classList: { add() {} } }, {}];
            created.push(el);
            return el;
        };
        const kbd = document.getElementById("kbdKeymap");
        kbd.children = created;
        state.def = def;
        state.layoutOpt = 0;
        renderKeyboard("kbdKeymap", def);
        const fullWidth = parseInt(kbd.style.width, 10);
        created.length = 0;
        state.layoutOpt = 1;
        renderKeyboard("kbdKeymap", def);
        const lefts = created.map((c) => parseInt(c.style.left.match(/([-\\d.]+)px/)[1], 10));
        return { fullWidth, miniWidth: parseInt(kbd.style.width, 10), minLeft: Math.min(...lefts) };
    })()`);
    assert.equal(result.minLeft, 0);
    assert.ok(result.miniWidth < result.fullWidth);
});

test("DIA palette gates MOUSE/GAMEPAD by board features and supports MODIFIERS combo builder", () => {
    const run = loadDia();
    const res = run(`(() => {
        state.def = { name: "Plain", vendorId: "0xCAFE", keycodes: [] };
        state.board.caps = new Set();
        const catsEl = document.getElementById("viaCats");
        const catButtons = [];
        catsEl.replaceChildren = () => { catButtons.length = 0; };
        catsEl.append = (...args) => catButtons.push(...args);
        const origCreate = document.createElement;
        document.createElement = (tag) => {
            const el = origCreate(tag);
            el.children = [];
            el.append = (...args) => el.children.push(...args);
            return el;
        };
        renderKeymapPalette();
        const plainCats = catButtons.map((b) => b.textContent);
        const rejectedWithout = dmkRejectsKeycode(0x7200);

        state.board.caps = new Set(["mouse", "gamepad"]);
        state.activeCat = "BASIC";
        const pal = document.getElementById("keycodePalette");
        const children = [];
        pal.replaceChildren = () => { children.length = 0; };
        pal.append = (el) => children.push(el);
        renderKeymapPalette();
        const enabledCats = catButtons.map((b) => b.textContent);
        return {
            plainCats,
            enabledCats,
            rejectedWithout,
            rejectedWith: dmkRejectsKeycode(0x7200),
            gpName: fmtKeycode(0x7200),
            ctrlAltA: buildModComboCode(0x05, 0x04),
            boardClass: children[0]?.className,
            keyCount: children[0]?.children?.length || 0,
        };
    })()`);
    assert.equal(res.plainCats.includes("MOUSE"), false);
    assert.equal(res.plainCats.includes("GAMEPAD"), false);
    assert.equal(res.rejectedWithout, true);
    assert.equal(res.enabledCats.includes("MODIFIERS"), true);
    assert.equal(res.enabledCats.includes("MOUSE"), true);
    assert.equal(res.enabledCats.includes("GAMEPAD"), true);
    assert.equal(res.rejectedWith, false);
    assert.equal(res.gpName, "GP A");
    assert.equal(res.ctrlAltA, 0x0504);
    assert.equal(res.boardClass, "via-basic-kbd");
    assert.ok(res.keyCount >= 100);
    assert.match(html, /<dialog id="modComboDialog">/);
});

test("DIA renders Layout selector for Kabarga boolean label and +/- layer buttons when offline", () => {
    const run = loadDia();
    const vial = JSON.parse(readFileSync(path.join(root, "keyboards/kabarga/vial.json"), "utf8"));
    const res = run(`(() => {
        const origCreate = document.createElement;
        document.createElement = (tag) => {
            const el = origCreate(tag);
            el.children = tag === "div" ? [{}, { children: [{}, {}], classList: { add() {} } }, {}] : [];
            el.appendChild = (c) => el.children.push(c);
            return el;
        };
        const optBar = document.getElementById("layoutOptionsBar");
        optBar.children = [];
        optBar.appendChild = (c) => optBar.children.push(c);
        const layerBar = document.getElementById("layerBar");
        layerBar.children = [];
        layerBar.appendChild = (c) => layerBar.children.push(c);

        state.viaDev = null;
        state.def = ${JSON.stringify(vial)};
        state.layoutOpt = 0;
        state.layerCount = 4;
        renderKeymapBar();
        const sel = optBar.children[0];
        const layerBtns = layerBar.children.map((c) => c.id || c.textContent);
        const plus = layerBar.children.find((c) => c.id === "btnLayerAdd");
        plus.onclick();
        const countAfterAdd = state.layerCount;
        const minus = layerBar.children.find((c) => c.id === "btnLayerRemove");
        minus.onclick();
        const countAfterRemove = state.layerCount;
        return {
            selId: sel?.id,
            optTexts: sel?.children?.map((o) => o.textContent),
            layerBtns,
            countAfterAdd,
            countAfterRemove,
        };
    })()`);
    assert.equal(res.selId, "selLayoutOption");
    assert.deepEqual(Array.from(res.optTexts), ["Layout: Default", "Layout: 5-Column (Mini)"]);
    assert.ok(res.layerBtns.includes("btnLayerRemove"));
    assert.ok(res.layerBtns.includes("btnLayerAdd"));
    assert.equal(res.countAfterAdd, 5);
    assert.equal(res.countAfterRemove, 4);
});

test("DIA applies single compact font step when keycap legend overflows (MT(MOD_LCTL,KC_A))", () => {
    const run = loadDia();
    const res = run(`(() => {
        const origCreate = document.createElement;
        const created = [];
        document.createElement = (tag) => {
            const el = origCreate(tag);
            const classes = new Set();
            el.classList = {
                add: (c) => classes.add(c),
                contains: (c) => classes.has(c),
                toggle: (c, f) => (f ? classes.add(c) : classes.delete(c)),
            };
            el.children = [
                {},
                {
                    classList: { add: () => {} },
                    children: [
                        { textContent: "", clientWidth: 0, scrollWidth: 0 },
                        { textContent: "", clientWidth: 0, scrollWidth: 0 },
                    ],
                },
                {},
            ];
            created.push(el);
            return el;
        };
        const mtCode = parseKeycode("MT(MOD_LCTL,KC_A)");
        state.keymap.set("0:0,0", mtCode);
        state.keymap.set("0:0,1", 0x0004);
        state.activeLayer = 0;
        renderKeyboard("kbdKeymap", { name: "Test", layouts: { keymap: [["0,0", "0,1"]] } });
        return {
            mtCode,
            mtLabel: created[0].children[1].children[0].textContent,
            mtCompact: created[0].classList.contains("is-compact"),
            aCompact: created[1].classList.contains("is-compact"),
        };
    })()`);
    assert.equal(res.mtCode, 0x2104);
    assert.equal(res.mtLabel, "LCTL_T");
    assert.equal(res.mtCompact, true);
    assert.equal(res.aCompact, false);
    assert.match(html, /\.keycap\.is-compact\s+\.key-legend\s*\{\s*font-size:\s*10px;\s*\}/);
});

test("DIA Calibration reads HHKB status outside the VIA definition and shows demo progress", async () => {
    const run = loadDia();
    const result = await run(`(async () => {
        useDefinition(definition);
        const sent = [];
        connectMockKeyboard({ output: 3 }, (id, payload) => {
            sent.push([...payload.subarray(0, 3)]);
            return [...payload.subarray(0, 3), ...new TextEncoder().encode("60/60 saved custom ranges"), 0];
        });
        $("tab-cal").hidden = false;
        updateCalibrationStatus();
        await new Promise(resolve => setTimeout(resolve, 0));
        const deviceStatus = $("calFirmwareStatus").textContent;
        $("tab-cal").hidden = true;
        updateCalibrationStatus();
        const hidden = $("calFirmwareStatus").hidden;

        clearKeyboardSession();
        delete state.def.vendorId;
        delete state.def.productId;
        $("demoEnabled").checked = true;
        $("tab-cal").hidden = false;
        $("kbdCal").querySelector = () => null;
        $("kbdCal").querySelectorAll = () => [{dataset: {rc: "0,0"}}];
        updateCalibrationStatus();
        const initial = $("calFirmwareStatus").textContent;
        demoCalibrationActive = true;
        handleConsoleLine("[CAL] [KEY] 100% 1/1 R0 C0 peak=1420 base=410");
        const progress = $("calFirmwareStatus").textContent;
        await runButtonCommand(calibrationCommand("finish").item, 1);
        return JSON.stringify({sent, deviceStatus, hidden, initial, progress, saved: $("calFirmwareStatus").textContent});
    })()`);
    assert.deepEqual(JSON.parse(result), {
        sent: [[8, 0, 26]],
        deviceStatus: "Calibration status: 60/60 saved custom ranges",
        hidden: true,
        initial: "Calibration status: Using defaults",
        progress: "Calibration status: In progress: 1/1 keys",
        saved: "Calibration status: 1/1 saved custom ranges",
    });
});
