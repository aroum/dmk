"use strict";

const assert = require("node:assert/strict");
const { readFileSync } = require("node:fs");
const path = require("node:path");
const test = require("node:test");
const vm = require("node:vm");

const root = path.join(__dirname, "..");
const html = readFileSync(path.join(root, "tools/web/dia/index.html"), "utf8");
const script = html.match(/<script>([\s\S]*?)<\/script(?:[\t\n\f\r /][^>]*)?>/i)[1];
const themeScript = readFileSync(path.join(root, "tools/web/common/theme.js"), "utf8");
const keycodeScript = readFileSync(path.join(root, "tools/web/common/via-keycodes.js"), "utf8");
const definition = JSON.parse(readFileSync(path.join(root, "keyboards/hhkb_pro/via.json"), "utf8"));

function loadDia(extraContext = {}) {
    const elements = new Map();
    const createElement = (tag) => {
        let htmlText = "";
        const el = {
            tagName: (tag || "").toUpperCase(),
            children: [],
            textContent: "",
            classList: { add() {}, remove() {}, toggle() {}, contains() { return false; } },
            dataset: {},
            style: {},
            querySelectorAll(selector) {
                return this.children.flatMap((child) => [
                    ...((selector === "optgroup" && child.tagName === "OPTGROUP") ||
                        (selector === "[data-combo-keycode]" && child.dataset?.comboKeycode != null) ? [child] : []),
                    ...(child.querySelectorAll?.(selector) || []),
                ]);
            },
            contains(el) { return this === el || this.children.some(child => child.contains?.(el)); },
            prepend(...nodes) { this.children.unshift(...nodes); },
            append(...nodes) {
                this.children.push(...nodes);
                if (this.tagName === "SELECT") this.options.push(...nodes);
            },
            appendChild(node) {
                this.children.push(node);
                if (this.tagName === "SELECT") this.options.push(node);
                return node;
            },
            replaceChildren(...nodes) {
                this.children = [...nodes];
                if (this.tagName === "SELECT") this.options = [...nodes];
            },
            setAttribute() {},
            click() {},
            addEventListener() {},
            getContext() {
                return new Proxy({ measureText: () => ({ width: 10 }) }, {
                    get(target, prop) { return prop in target ? target[prop] : () => {}; },
                });
            },
        };
        Object.defineProperty(el, "innerHTML", {
            get() { return htmlText; },
            set(val) {
                htmlText = String(val);
                if (htmlText === "") el.children = [];
                else if (el.className === "keycap") {
                    const legend = createElement("span");
                    legend.append(createElement("span"), createElement("span"));
                    el.children = [createElement("div"), legend, createElement("span")];
                }
            },
        });
        if (el.tagName === "SELECT") el.options = [];
        return el;
    };
    const document = {
        documentElement: {
            dataset: {},
            style: { setProperty() {}, removeProperty() {} },
        },
        createElement,
        addEventListener() {},
        querySelectorAll() { return []; },
        getElementById(id) {
            if (!elements.has(id)) {
                const el = createElement(id.startsWith("sel") || ["themeSelect", "comboSlot", "comboLayer"].includes(id) ? "select" : "div");
                if (id === "themeSelect") el.options = ["midnight", "graphite", "light"].map((value) => ({value}));
                if (id === "modComboForm") {
                    for (const [, side, value] of html.matchAll(/data-mod-side="(left|right)" value="(\d+)"/g)) {
                        const input = createElement("input");
                        input.dataset.modSide = side;
                        input.value = value;
                        el.append(input);
                    }
                    const query = el.querySelectorAll.bind(el);
                    el.querySelectorAll = (selector) => selector === "[data-mod-side]" ? el.children : query(selector);
                }
                if (id === "selDisplayLayout") {
                    el.options = ["en-us", "en-uk", "ru", "de"].map((value) => ({ value }));
                }
                elements.set(id, el);
            }
            return elements.get(id);
        },
    };
    const context = vm.createContext({
        document,
        navigator: {},
        window: { addEventListener() {} },
        getComputedStyle: () => ({ getPropertyValue: () => "#ffffff" }),
        setTimeout, clearTimeout, setInterval, clearInterval, queueMicrotask, TextDecoder, TextEncoder,
        definition: structuredClone(definition),
        ...extraContext,
    });
    vm.runInContext(readFileSync(path.join(root, "tools/web/common/keycaps.js"), "utf8"), context);
    vm.runInContext(themeScript, context, { filename: "theme.js" });
    vm.runInContext(keycodeScript, context, { filename: "via-keycodes.js" });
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
    const snapshot = html.match(/<script type="application\/json" id="hhkbDemoDefinition">([\s\S]*?)<\/script(?:[\t\n\f\r /][^>]*)?>/i)[1];
    assert.deepEqual(JSON.parse(snapshot), definition);
});

test("DIA validates the real HHKB Pro definition and rejects an out-of-matrix key", () => {
    const run = loadDia();
    assert.doesNotThrow(() => run("validateDefinition(definition, false)"));
    run('definition.layouts.keymap.push(["99,0\\nKey"])');
    assert.throws(() => run("validateDefinition(definition, false)"), /key must be inside the matrix/);
});

function hhkbOverrideDefinition() {
    const { execFileSync } = require("node:child_process");
    const { mkdtempSync, rmSync } = require("node:fs");
    const tmp = mkdtempSync(path.join(require("node:os").tmpdir(), "dmk-overrides-"));
    let via;
    try {
        const output = path.join(tmp, "via.json");
        execFileSync("python3", [path.join(root, "keyboards/hhkb_pro/tools/generate_vial.py"),
            path.join(root, "keyboards/hhkb_pro/via.json"), output, "--key-overrides"]);
        via = JSON.parse(readFileSync(output, "utf8"));
    } finally {
        rmSync(tmp, {recursive: true, force: true});
    }
    return via;
}

test("DIA writes and reloads the HHKB override controls", async () => {
    const run = loadDia({definition: hhkbOverrideDefinition()});
    const result = await run(`(async () => {
        validateDefinition(definition, false);
        const page = definition.menus[0].content.at(-1);
        state.def = {menus: [{label: "HHKB Settings", content: [page]}]};
        state.values.set("id_firmware_version", 6);
        const fields = controls();
        const visible = () => page.content.filter(isControlVisible).map(c => c.content[2]);
        const disabled = visible();
        const data = new Uint8Array(144);
        connectMockKeyboard({input: 1, output: 1}, (_, packet) => {
            const reply = packet.slice();
            if (packet[0] === 2 && packet[1] === 4) reply[5] = 6;
            if (packet[0] === 7) data[packet[2]] = packet[3];
            if (packet[0] === 8) reply[3] = data[packet[2]];
            return reply;
        });
        const values = Array.from({length: 16}, (_, i) => [1, i % 4, 4 + i, 80]).flat();
        for (const [i, field] of fields.entries()) await writeControl(field, values[i]);
        await saveControls();
        state.values.clear();
        await refreshAllControls(true);
        const saved = fields.map(field => state.values.get(field.id));
        const enabled = visible();
        await writeControl(fields[0], 0);
        const firstDisabled = visible();
        await writeControl(fields[0], 1);
        return JSON.stringify({disabled, saved, enabled, firstDisabled, restored: visible()});
    })()`);
    const checks = JSON.parse(result);
    assert.deepEqual(checks.disabled, Array.from({length: 16}, (_, i) => 80 + 4 * i));
    assert.deepEqual(checks.saved, Array.from({length: 16}, (_, i) => [1, i % 4, 4 + i, 80]).flat());
    assert.deepEqual(checks.enabled, Array.from({length: 64}, (_, i) => 80 + i));
    assert.deepEqual(checks.firstDisabled, [80, ...checks.enabled.slice(4)]);
    assert.deepEqual(checks.restored, checks.enabled);
});

test("DIA edits HHKB overrides in rows and saves a new rule only when complete", async () => {
    const alerts = [];
    const run = loadDia({definition: hhkbOverrideDefinition(), alert: message => alerts.push(message)});
    const result = await run(`(async () => {
        const page = definition.menus[0].content.at(-1);
        state.def = {menus: [{label: "HHKB Settings", content: [page]}]};
        const data = new Uint8Array(144);
        data.set([1, 0, 5, 80], 80);
        const writes = [];
        const statuses = ["Pending", "Saving", "Saved (compressed)", "Full: not saved"];
        const observed = [];
        connectMockKeyboard({input: 1, output: 1}, (_, packet) => {
            const reply = packet.slice();
            if (packet[0] === 2 && packet[1] === 4) reply[5] = 6;
            if (packet[0] === 7) {
                writes.push([packet[2], packet[3]]);
                data[packet[2]] = packet[3];
            }
            if (packet[0] === 8 && packet[1] === 0 && packet[2] === 12) {
                const status = statuses.shift();
                observed.push(status);
                reply.set(new TextEncoder().encode(status), 3);
            } else if (packet[0] === 8) reply[3] = data[packet[2]];
            return reply;
        });
        await refreshAllControls(true);
        renderSettings();
        const card = () => $("settingsGrid").children[0].children[1].children[0];
        const footer = () => card().children.at(-1).children;
        const select = (row, field) => card().children[row + 1].children[field].children[1];
        const set = async (row, field, value) => {
            const input = select(row, field);
            input.value = value;
            await input.onchange();
        };
        const initial = footer()[0].textContent;
        const none = select(1, 3).options.some(o => Number(o.value) === 0);
        footer()[2].onclick();
        const locked = select(1, 3).disabled && footer()[2].disabled;
        await set(2, 3, 9);
        await set(2, 5, 79);
        const pending = writes.length;
        footer()[1].onclick();
        const cancelled = writes.length;
        footer()[2].onclick();
        await set(2, 3, 9);
        await set(2, 5, 79);
        const saving = footer()[2].onclick();
        renderSettings();
        const busy = footer()[2].disabled && select(1, 2).disabled;
        await saving;
        const added = footer()[0].textContent;
        await set(2, 2, 0);
        const removed = footer()[0].textContent;
        state.values.delete("id_hhkb_override_143");
        renderSettings();
        const blocked = card().children[1].textContent;
        const oldGroups = Array.from({length: 16}, (_, i) => ({
            label: "Rule " + (i+1), content: page.content.slice(i*4, i*4+4)
        }));
        state.def = {menus: [{label: "Key Overrides", content: oldGroups}]};
        const legacy = controlPages().settings.length;
        return JSON.stringify({initial, none, locked, pending, cancelled, busy, added, removed, blocked, writes, legacy, observed});
    })()`);
    assert.deepEqual(JSON.parse(result), {
        initial: "Enabled · 1 / 16", none: false, locked: true, pending: 0, cancelled: 0, busy: true,
        added: "Enabled · 2 / 16", removed: "Enabled · 1 / 16",
        blocked: "Could not read all rules. Reconnect the keyboard.",
        writes: [[85, 0], [86, 9], [87, 79], [84, 1], [84, 0]], legacy: 1,
        observed: ["Pending", "Saving", "Saved (compressed)", "Full: not saved"]
    });
    assert.equal(alerts.length, 1);
    assert.match(alerts[0], /Full: not saved/);
});

test("DIA skips Key Overrides on HHKB firmware without support", async () => {
    const run = loadDia({definition: hhkbOverrideDefinition()});
    const result = await run(`(async () => {
        const page = definition.menus[0].content.at(-1);
        state.def = {menus: [{label: "HHKB Settings", content: [page]}]};
        let version = 6;
        let reads = 0;
        connectMockKeyboard({input: 1, output: 1}, (_, packet) => {
            const reply = packet.slice();
            if (packet[0] === 2 && packet[1] === 4) reply[5] = version;
            if (packet[0] === 8) {
                reads++;
                if (version === 2) throw Error("Unsupported override read");
            }
            return reply;
        });
        await refreshAllControls(true);
        const before = [reads, controlPages().settings.length];
        version = 2;
        await refreshAllControls(true);
        return JSON.stringify([before, [reads, controlPages().settings.length, controls().length,
            state.values.has("id_hhkb_override_80")]]);
    })()`);
    assert.deepEqual(JSON.parse(result), [[64, 1], [64, 0, 0, false]]);
});

test("DIA never confirms an unfinished or unreadable HHKB save", async () => {
    const run = loadDia();
    await assert.rejects(run(`(async () => {
        connectMockKeyboard({input: 1, output: 1}, (_, packet) => {
            const reply = packet.slice();
            reply.set(new TextEncoder().encode("Pending"), 3);
            return reply;
        });
        await waitForOverrideStorage(state.keyboard, 0);
    })()`), /Could not confirm/);
    await assert.rejects(run(`(async () => {
        connectMockKeyboard({input: 1, output: 1}, (_, packet) => packet.slice());
        await waitForOverrideStorage(state.keyboard);
    })()`), /Could not confirm/);
});

test("DIA groups Studio overrides and checks the Studio flash status", async () => {
    const run = loadDia();
    assert.equal(run(`overrideRules(Array.from({length: 64}, (_, i) => ({
        type: "dropdown", options: [], content: [\`id_hhkb_override_\${144 + i}\`, 0, 144 + i]
    }))).length`), 16);
    const address = await run(`(async () => {
        let address;
        connectMockKeyboard({input: 1, output: 1}, (_, packet) => {
            address = packet[2];
            const reply = packet.slice();
            reply.set(new TextEncoder().encode("Saved"), 3);
            return reply;
        });
        await waitForOverrideStorage(state.keyboard, 0, 208);
        return address;
    })()`);
    assert.equal(address, 208);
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
    const snapshot = html.match(/<script type="application\/json" id="kabargaVialDefinition">([\s\S]*?)<\/script(?:[\t\n\f\r /][^>]*)?>/i)[1];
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
        await refreshDeviceLayout();
        return [state.layoutOpt, ...keycapLegends(["6,3"], 0x422B, "us", false),
            ...keycapLegends(["6,4"], 0x222C, "us", false)];
    })()`);
    assert.equal(result[0], 1);
    assert.equal(result[1], "MO(2)/");
    assert.match(result[2], /Tab/i);
    assert.equal(result[3], "LSFT/");
    assert.match(result[4], /Space/i);
});

test("DIA uses Studio firmware layout for the shared VIA definition and backup identity", async () => {
    const studio = JSON.parse(readFileSync(path.join(root, "keyboards/hhkb_studio/via.json"), "utf8"));
    const run = loadDia({ studio });
    const result = await run(`(async () => {
        validateDefinition(studio, false);
        useDefinition(studio);
        if (!hasCaps(["digital", "mouse"]) || hasCaps(["analog"])) throw Error("Incorrect Studio capabilities");
        if (state.ctrlMeta.get("id_studio_tapping_term")?.unit !== "ms" ||
            state.ctrlMeta.get("id_studio_sleep_minutes")?.unit !== "min")
            throw Error("Missing Studio timing units");
        const meta = studio.menus[0].content.find(group => group.label === "Debug").content[0];
        state.values.set("id_socd_enabled", 1);
        if (evalShowIf(meta.showIf) || controls(true).some(control => control.id === "id_dia_metadata"))
            throw Error("Studio metadata exposed as a setting");
        const completionPage = () => controlPages().settings.find(({sub}) => sub.label === "Language Model");
        state.values.set("id_firmware_version", 1);
        if (completionPage()) throw Error("Autocomplete section shown in a regular build");
        state.values.set("id_firmware_version", 2);
        if (!completionPage()?.sub.content.some(control => control.content[0] === "id_studio_autocomplete"))
            throw Error("Autocomplete section or toggle missing from the experimental build");
        const ansi = backupIdentity();
        const device = {vendorId: 0xCAFE, productId: 0x4015, opened: true};
        state.keyboard = {device, transport: {assertOpen() {}}};
        state.viaDev = device;
        viaCommand = async ([command, value]) => Uint8Array.of(command, value, 0, 0, 0, 1);
        refreshKeymapLayer = async () => {};
        refreshAllControls = async () => {};
        loadMacros = async () => {};
        renderAll = renderStageSelectors;
        await syncDeviceState({includeCombos: false});
        return JSON.stringify([ansi, backupIdentity(), $("layoutOptionsBar").children[0].disabled]);
    })()`);
    assert.deepEqual(JSON.parse(result), [
        [0xCAFE, 0x4015, "DMK HHKB Studio", 0],
        [0xCAFE, 0x4015, "DMK HHKB Studio", 1],
        true,
    ]);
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
    assert.doesNotMatch(html, /id="btnCalFinish"/);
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
            if (el.tagName === "SELECT") el.options = [];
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
            if (el.tagName === "SELECT") el.options = [];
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
    assert.match(html, /<dialog id="modComboDialog" class="dia-dialog"/);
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
            if (el.tagName === "SELECT") el.options = [];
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

test("DIA copies a layer and pastes its keys and encoder actions into another layer", async () => {
    let dismiss;
    const run = loadDia({
        setTimeout(callback, delay) {
            if (delay === 5000) { dismiss = callback; return; }
            return setTimeout(callback, delay);
        },
    });
    const result = await run(`(async () => {
        useDefinition({name: "Layer test", layouts: {keymap: [
            ["0,0", "0,1", "0,2", ["0,1", "", "", "", "", "", "", "", "", "e"].join("\\n")],
        ]}});
        state.layerCount = 3;
        state.keymap.set("2:0,0", 4);
        state.keymap.set("2:0,1", 1);
        state.keymap.set("2:0,2", 0);
        state.keymap.set("1:0,2", 5);
        state.encoderMap.set("2:0:1", 0xA9);
        renderLayerBar();
        const buttons = () => $("layerBar").children;
        const transfer = () => buttons().find(({id}) => id === "btnLayerTransfer");
        await buttons().find(({textContent}) => textContent === "2").onclick();
        const copyLabel = transfer().dataset.keyTooltip;
        await transfer().onclick();
        const pasteMode = transfer().dataset.mode;
        state.keymap.set("2:0,0", 6); // The clipboard keeps the captured values.
        await buttons().find(({textContent}) => textContent === "1").onclick();
        const pasteLabel = transfer().dataset.keyTooltip;
        await transfer().onclick();
        return JSON.stringify({
            copyLabel, pasteMode, pasteLabel, finalMode: transfer().dataset.mode,
            status: $("layerTransferStatus").textContent,
            codes: [0, 1, 2].map((col) => state.keymap.get("1:0," + col)),
            encoder: state.encoderMap.get("1:0:1"),
        });
    })()`);
    assert.deepEqual(JSON.parse(result), {
        copyLabel: "Copy layer 2",
        pasteMode: "paste",
        pasteLabel: "Paste layer 2 into layer 1",
        finalMode: "copy",
        status: "Layer 2 pasted to layer 1.",
        codes: [4, 1, 0],
        encoder: 0xA9,
    });
    assert.equal(typeof dismiss, "function");
    dismiss();
    assert.equal(run('$("layerTransferStatus").textContent'), "");
});

test("DIA displays the tap legend and modifier hold bar separately", () => {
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
                    append(node) { this.children.push(node); },
                    children: [
                        { textContent: "", clientWidth: 0, scrollWidth: 0 },
                        { textContent: "", clientWidth: 0, scrollWidth: 0 },
                    ],
                },
                {},
            ];
            created.push(el);
            if (el.tagName === "SELECT") el.options = [];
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
            hold: created[0].children[1].children[2].textContent,
            role: created[0].dataset.role,
            mtCompact: created[0].classList.contains("is-compact"),
        };
    })()`);
    assert.equal(res.mtCode, 0x2104);
    assert.equal(res.mtLabel, "A");
    assert.equal(res.hold, "LCTRL");
    assert.equal(res.role, "modifier");
    assert.equal(res.mtCompact, false);
    const legend = (code) => JSON.parse(run(`JSON.stringify(keycapIndication(${code}, "Original", ""))`));
    assert.deepEqual(legend(0x1104).modifiers, ["RC"]);
    assert.equal(legend(0x5262).badge, "TG");
    assert.equal(legend(0x5241).badge, "DF");
    assert.equal(legend(0x5221).badge, "MO");
    assert.equal(legend(0x5701).legend, "T2");
    assert.equal(legend(0x7701).role, "macro");
    assert.equal(legend(1).legend, "▽");
    assert.match(html, /\.keycap\.is-compact\s+\.key-legend\s*\{\s*font-size:\s*10px;\s*\}/);
});

test("DIA Calibration reads HHKB status outside the VIA definition and shows demo progress", async () => {
    const run = loadDia();
    const result = await run(`(async () => {
        useDefinition(definition);
        const sent = [];
        connectMockKeyboard({ output: 3 }, (id, payload) => {
            sent.push([...payload.subarray(0, 3)]);
            return [...payload.subarray(0, 3), ...new TextEncoder().encode("In progress: 12/60 keys"), 0];
        });
        $("tab-cal").hidden = false;
        updateCalibrationStatus();
        await new Promise(resolve => setTimeout(resolve, 0));
        const deviceStatus = $("calFirmwareStatus").textContent;
        const connectedAction = $("btnCalStart").textContent;
        $("tab-cal").hidden = true;
        updateCalibrationStatus();
        const hidden = $("calFirmwareStatus").hidden;

        clearKeyboardSession();
        delete state.def.vendorId;
        delete state.def.productId;
        $("demoEnabled").checked = true;
        state.demoMode = "analog";
        $("tab-cal").hidden = false;
        $("kbdCal").querySelector = () => null;
        $("kbdCal").querySelectorAll = () => [{dataset: {rc: "0,0"}}];
        updateCalibrationStatus();
        const initial = $("calFirmwareStatus").textContent;
        const initialAction = $("btnCalStart").textContent;
        await $("btnCalStart").onclick();
        const activeAction = $("btnCalStart").textContent;
        handleConsoleLine("[CAL] [KEY] 100% 1/1 R0 C0 peak=1420 base=410");
        const progress = $("calFirmwareStatus").textContent;
        await $("btnCalStart").onclick();
        return JSON.stringify({sent, deviceStatus, connectedAction, hidden, initial, initialAction,
            activeAction, progress, saved: $("calFirmwareStatus").textContent, savedAction: $("btnCalStart").textContent});
    })()`);
    assert.deepEqual(JSON.parse(result), {
        sent: [[8, 0, 26]],
        deviceStatus: "Calibration status: In progress: 12/60 keys",
        connectedAction: "Finish & Save",
        hidden: true,
        initial: "Calibration status: Using defaults",
        initialAction: "Start",
        activeAction: "Finish & Save",
        savedAction: "Start",
        progress: "Calibration status: In progress: 1/1 keys",
        saved: "Calibration status: 1/1 saved custom ranges",
    });
});

test("DIA persists layout dropdown options and display layout in localStorage across reloads", async () => {
    const capybara = JSON.parse(readFileSync(path.join(root, "keyboards/le_capybara/via.json"), "utf8"));
    const store = new Map();
    const localStorage = {
        getItem: (key) => (store.has(key) ? store.get(key) : null),
        setItem: (key, value) => store.set(key, String(value)),
        removeItem: (key) => store.delete(key),
    };

    const run1 = loadDia({ localStorage, capybara });
    await run1(`(async () => {
        rememberDefinition(capybara);
        rememberDefinition(definition);
        useDefinition(capybara);
        renderAll();
        const selLayout = document.getElementById("layoutOptionsBar").children[0];
        selLayout.value = "1";
        await selLayout.onchange();

        const selDisplay = document.getElementById("selDisplayLayout");
        selDisplay.value = "ru";
        selDisplay.onchange();

        useDefinition(definition);
        renderAll();
        const hhkbSel = document.getElementById("layoutOptionsBar").children[0];
        hhkbSel.value = "1";
        await hhkbSel.onchange();

        // Make Le Capybara the last active definition before reload.
        rememberDefinition(capybara);
    })()`);

    const savedOptions = JSON.parse(store.get("dia-via-layout-options-v1"));
    assert.equal(savedOptions["105:1056"], 1);
    assert.equal(savedOptions["51966:16404"], 1);
    assert.equal(store.get("dia-displayLayout"), "ru");

    const run2 = loadDia({ localStorage });
    const reloaded = run2(`(() => {
        const selLayout = document.getElementById("layoutOptionsBar").children[0];
        const selectedOpt = selLayout?.children?.find((o) => o.selected);
        const capybaraState = {
            name: state.def?.name,
            layoutOpt: state.layoutOpt,
            selectedText: selectedOpt?.textContent,
            displayLayout: state.displayLayout,
            displaySelectValue: document.getElementById("selDisplayLayout").value,
        };
        useDefinition(definition);
        const hhkbRestored = state.layoutOpt;
        localStorage.setItem("dia-via-layout-options-v1", JSON.stringify({ "105:1056": 99 }));
        useDefinition(savedDefinitions()["105:1056"]);
        const clamped = state.layoutOpt;
        return JSON.stringify({ capybaraState, hhkbRestored, clamped });
    })()`);

    assert.deepEqual(JSON.parse(reloaded), {
        capybaraState: {
            name: "Le Capybara",
            layoutOpt: 1,
            selectedText: "Options du pouce: trente-six cl\u00e9s",
            displayLayout: "ru",
            displaySelectValue: "ru",
        },
        hhkbRestored: 1,
        clamped: 0,
    });
});

function loadDiaWithDecoders() {
    const lzmaScript = html.match(/<script id="lzmaDecoderScript">([\s\S]*?)<\/script(?:[\t\n\f\r /][^>]*)?>/i)[1];
    const xzScript = html.match(/<script id="xzDecoderScript">([\s\S]*?)<\/script(?:[\t\n\f\r /][^>]*)?>/i)[1];
    const extra = {
        WebAssembly, Response: globalThis.Response, Request: globalThis.Request, URL: globalThis.URL, atob,
        ReadableStream: globalThis.ReadableStream, TransformStream: globalThis.TransformStream,
        WritableStream: globalThis.WritableStream,
    };
    const run = loadDia(extra);
    run(`globalThis.window = globalThis; globalThis.self = globalThis;`);
    run(lzmaScript);
    run(xzScript);
    return run;
}

test("DIA decodes XZ and LZMA Vial definitions locally", async () => {
    assert.equal(/\bfetch\s*\(|XMLHttpRequest/i.test(script), false);
    assert.equal(/https?:\/\//i.test(script), false);
    assert.match(html, /Embedded lzma v2\.3\.2 decoder-only/);
    assert.match(html, /Embedded xz-decompress v0\.2\.3/);
    assert.match(html, /Permission is hereby granted, free of charge/);

    const run = loadDiaWithDecoders();
    const xzBytes = Uint8Array.from(Buffer.from(
        "/Td6WFoAAATm1rRGAgAhARYAAAB0L+WjAQAzeyJuYW1lIjoiT2ZmbGluZSBWaWFsIiwibWF0cml4Ijp7InJvd3MiOjEsImNvbHMiOjF9fQDrwdJXEpfDXAABTDSXQf5dH7bzfQEAAAAABFla",
        "base64"
    ));
    const lzmaBytes = Uint8Array.from(Buffer.from(
        "XQAAgAD//////////wA9iInGVDbDF0/k49Cy9qNcA+58wgqrQZblbG9lAhEplJ+WhzzA/Q3XXecUogUsRsIuJNtp65//gRWAAA==",
        "base64"
    ));
    const decoded = await run(`(async () => {
        const outXz = await decompressVialDefinition(Uint8Array.from(${JSON.stringify([...xzBytes])}));
        const outLzma = await decompressVialDefinition(Uint8Array.from(${JSON.stringify([...lzmaBytes])}));
        return JSON.stringify([
            JSON.parse(new TextDecoder().decode(outXz)),
            JSON.parse(new TextDecoder().decode(outLzma)),
        ]);
    })()`);
    assert.deepEqual(JSON.parse(decoded), [
        { name: "Offline Vial", matrix: { rows: 1, cols: 1 } },
        { name: "Offline Vial", matrix: { rows: 1, cols: 1 } },
    ]);
});

test("DIA Console Save and Copy include logConsole lines and fall back when clipboard rejects", async () => {
    let copiedWithExec = "";
    let savedBlobText = "";
    let clickedDownload = "";
    const run = loadDia({
        Blob: class { constructor(parts) { savedBlobText = parts.join(""); } },
        URL: { createObjectURL: () => "blob:mock", revokeObjectURL() {} },
        navigator: {
            clipboard: {
                async writeText() { throw Error("NotAllowedError"); },
            },
        },
    });
    const res = await run(`(async () => {
        const pre = document.getElementById("consoleOut");
        pre.textContent = "";
        pre.scrollHeight = 0;
        pre.clientHeight = 0;
        pre.scrollTop = 0;
        document.body = { append() {} };
        const origCreate = document.createElement;
        let lastTextarea = null;
        document.createElement = (tag) => {
            const el = origCreate(tag);
            el.select = () => {};
            el.remove = () => {};
            el.click = () => { globalThis.__clickedDownload = el.download; };
            if (tag === "textarea") lastTextarea = el;
            if (el.tagName === "SELECT") el.options = [];
        return el;
        };
        document.execCommand = (cmd) => {
            if (cmd === "copy") { globalThis.__copiedExec = lastTextarea?.value || ""; return true; }
            return false;
        };

        logConsole("[DIA] Connected le_capybara (Vial v6)");
        recordConsoleLine("[KEY] R0 C0 DN");
        await document.getElementById("consoleCopy").onclick();
        document.getElementById("consoleSave").onclick();
        const afterSave = exportedConsoleText();
        document.getElementById("btnClearConsole").onclick();
        const afterClear = exportedConsoleText();
        return JSON.stringify({
            copied: globalThis.__copiedExec,
            status: document.getElementById("consoleStatus").textContent,
            download: globalThis.__clickedDownload,
            afterSave,
            afterClear,
        });
    })()`);

    const parsed = JSON.parse(res);
    assert.equal(parsed.copied, "[DIA] Connected le_capybara (Vial v6)\r\n[KEY] R0 C0 DN\r\n");
    assert.equal(savedBlobText, "[DIA] Connected le_capybara (Vial v6)\r\n[KEY] R0 C0 DN\r\n");
    assert.equal(parsed.status, "Copied");
    assert.match(parsed.download, /^dia-.*\.log$/);
    assert.equal(parsed.afterSave, "[DIA] Connected le_capybara (Vial v6)\r\n[KEY] R0 C0 DN\r\n");
    assert.equal(parsed.afterClear, "");
});

test("DIA parses, formats, searches, and assigns keycodes including Hold-Tap and DMK filtering", async () => {
    const run = loadDia();
    const res = await run(`(async () => {
        useDefinition(definition);
        const parsed = {
            a: parseKeycode("KC_A"),
            trns: parseKeycode("KC_TRNS"),
            mt: parseKeycode("MT(MOD_LCTL,KC_A)"),
            lt: parseKeycode("LT(2,KC_SPC)"),
            mo: parseKeycode("MO(1)"),
            tg: parseKeycode("TG(3)"),
            modCombo: parseKeycode("LCTL(KC_C)"),
            macro: parseKeycode("M3"),
            custom: parseKeycode("Select 1"),
            hex: parseKeycode("0x1234"),
        };
        const formatted = {
            a: fmtKeycode(parsed.a),
            trns: fmtKeycode(parsed.trns),
            mt: fmtKeycode(parsed.mt),
            lt: fmtKeycode(parsed.lt),
            mo: fmtKeycode(parsed.mo),
            tg: fmtKeycode(parsed.tg),
            modCombo: fmtKeycode(parsed.modCombo),
            macro: fmtKeycode(parsed.macro),
            custom: fmtKeycode(parsed.custom),
            hex: fmtKeycode(parsed.hex),
        };
        state.selectedKey = { r: 1, c: 0 };
        await assignSelectedKey(parsed.mt);
        const assigned = state.keymap.get("0:1,0");
        const exactScore = searchScore("kc_a", { code: parsed.a, label: "A", aliases: "kc_a", category: "BASIC" });
        const missScore = searchScore("zzzzzz", { code: parsed.a, label: "A", aliases: "kc_a", category: "BASIC" });
        const dmkRejects5 = dmkRejectsKeycode(parseKeycode("MO(5)"));
        const dmkAllows3 = dmkRejectsKeycode(parseKeycode("MO(3)"));
        return JSON.stringify({
            parsed, formatted, assigned, exactScore, missScore, dmkRejects5, dmkAllows3,
        });
    })()`);
    const out = JSON.parse(res);
    assert.equal(out.parsed.a, 4);
    assert.equal(out.parsed.trns, 1);
    assert.equal(out.formatted.a, "A");
    assert.equal(out.formatted.trns, "Transparent");
    assert.equal(out.formatted.mt, "MT(LCTL,A)");
    assert.equal(out.formatted.lt, "LT(2,KC_SPC)");
    assert.equal(out.formatted.mo, "MO(1)");
    assert.equal(out.formatted.tg, "TG(3)");
    assert.equal(out.parsed.modCombo, 0x0106);
    assert.equal(out.formatted.modCombo, "LC(C)");
    assert.equal(out.formatted.macro, "M3");
    assert.equal(out.formatted.custom, "Select 1");
    assert.equal(out.formatted.hex, `RS(' ")`);
    assert.equal(out.assigned, out.parsed.mt);
    assert.ok(out.exactScore > 0);
    assert.equal(out.missScore, -1);
    assert.equal(out.dmkRejects5, true);
    assert.equal(out.dmkAllows3, false);
});

test("DIA encodes, splits, and loads VIA macros including chords and hex records", async () => {
    const run = loadDia();
    const res = await run(`(async () => {
        const plain = encodeMacro("hi");
        const chord = encodeMacro("a{KC_LCTL,KC_C}b");
        const hex = encodeMacro("{HEX:01 01 04}");
        let invalidHex = false;
        try { encodeMacro("{HEX:zz}"); } catch { invalidHex = true; }

        const buffer = [...plain, 0, ...chord, 0, ...hex, 0, 0xFF, 0xFF];
        const parts = splitMacros(buffer, 4);
        const texts = parts.map(macroText);

        state.keyboard = {
            transport: { assertOpen() {} },
            async macroCount() { return 2; },
            async readMacroBytes() { return [...plain, 0, ...chord, 0]; },
        };
        state.def = definition;
        await loadMacros(state.keyboard);
        return JSON.stringify({ plain, chord, hex, invalidHex, texts, loaded: state.macros });
    })()`);
    const out = JSON.parse(res);
    assert.deepEqual(out.plain, [104, 105]);
    assert.deepEqual(out.hex, [1, 1, 4]);
    assert.equal(out.invalidHex, true);
    assert.equal(out.texts[0], "hi");
    assert.match(out.texts[1], /^\{HEX:/);
    assert.equal(out.texts[2], "{HEX:01 01 04}");
    assert.equal(out.texts[3], "");
    assert.equal(out.loaded.length, 2);
    assert.equal(out.loaded[0], "hi");
});

test("DIA exports and imports backups offline and validates backup integrity", async () => {
    let exportedJson = "";
    const run = loadDia({
        Blob: class { constructor(parts) { exportedJson = parts.join(""); } },
        URL: { createObjectURL: () => "blob:backup", revokeObjectURL() {} },
    });
    const res = await run(`(async () => {
        useDefinition(definition);
        state.layerCount = 2;
        state.keymap.set("0:1,0", 4);
        state.values.set("id_hhkb_scan_rate", 3);
        state.macros = ["ok"];
        await exportBackup();

        const backup = JSON.parse(${JSON.stringify("")} || globalThis.__exported || "{}");
        return JSON.stringify({ ok: true });
    })()`);
    assert.equal(JSON.parse(res).ok, true);
    const backup = JSON.parse(exportedJson);
    assert.equal(backup.format, "dia-backup");
    assert.equal(backup.version, 1);
    assert.equal(backup.keymap["0:1,0"], 4);
    assert.equal(backup.controls.id_hhkb_scan_rate, 3);
    assert.deepEqual(backup.macros, ["ok"]);

    const importRes = await run(`(async () => {
        state.keymap.clear();
        state.values.clear();
        state.macros = [];
        const msg = await importBackup(${JSON.stringify(backup)});
        let badIdentity = false;
        try { await importBackup({ ...${JSON.stringify(backup)}, device: [1, 2, "Other"] }); }
        catch { badIdentity = true; }
        let badCoord = false;
        try { await importBackup({ ...${JSON.stringify(backup)}, keymap: { "0:99,99": 4 } }); }
        catch { badCoord = true; }
        return JSON.stringify({
            msg,
            restoredKey: state.keymap.get("0:1,0"),
            restoredCtrl: state.values.get("id_hhkb_scan_rate"),
            restoredMacros: state.macros,
            badIdentity,
            badCoord,
        });
    })()`);
    const imported = JSON.parse(importRes);
    assert.equal(imported.msg, "Backup loaded.");
    assert.equal(imported.restoredKey, 4);
    assert.equal(imported.restoredCtrl, 3);
    assert.deepEqual(imported.restoredMacros, ["ok"]);
    assert.equal(imported.badIdentity, true);
    assert.equal(imported.badCoord, true);
});

test("DIA evaluates showIf, numericDropdown, buildTravelLut, and writeControl encodings", async () => {
    const run = loadDia();
    const res = await run(`(async () => {
        state.values.set("id_a", 2);
        state.values.set("id_b", 5);
        const showTrue = evalShowIf("{id_a} == 2 && {id_b} > 3");
        const showFalse = evalShowIf("{id_a} == 1 || {id_b} < 2");

        const uniform = numericDropdown({
            type: "dropdown",
            options: [["10 ms", 1], ["20 ms", 2], ["30 ms", 3]],
        });
        const nonUniform = numericDropdown({
            type: "dropdown",
            options: [["10 ms", 1], ["25 ms", 2], ["30 ms", 3]],
        });
        const lut = buildTravelLut([20, 50, 80, 40, 2]);
        const monotonic = lut.every((v, i) => i === 0 || v >= lut[i - 1]);

        const writes = [];
        const kb = {
            transport: { assertOpen() {} },
            async via(cmd, payload) { writes.push([cmd, payload]); return [cmd]; },
        };
        state.keyboard = kb;
        await writeControl({ id: "c1", address: [0, 10], wide: false, color: false }, 42, kb);
        await writeControl({ id: "c2", address: [0, 11], wide: true, color: false }, 0x1234, kb);
        await writeControl({ id: "c3", address: [3, 4], wide: false, color: true }, [120, 255], kb);

        return JSON.stringify({
            showTrue, showFalse,
            uniformStep: uniform?.step, uniformUnit: uniform?.unit,
            nonUniform,
            lutLen: lut.length, monotonic,
            writes,
        });
    })()`);
    const out = JSON.parse(res);
    assert.equal(out.showTrue, true);
    assert.equal(out.showFalse, false);
    assert.equal(out.uniformStep, 10);
    assert.equal(out.uniformUnit, "ms");
    assert.equal(out.nonUniform, null);
    assert.ok(out.lutLen > 0);
    assert.equal(out.monotonic, true);
    assert.deepEqual(out.writes, [
        [7, [0, 10, 42]],
        [7, [0, 11, 0x12, 0x34]],
        [7, [3, 4, 120, 255]],
    ]);
});

test("DIA Vial combos read, validate, save, and clear slots", async () => {
    const run = loadDia();
    const res = await run(`(async () => {
        useDefinition(definition);
        const comboWrites = [];
        state.viaDev = { opened: true };
        state.keyboard = {
            device: state.viaDev,
            transport: { assertOpen() {} },
            capabilities: {},
            async combo(op, args) {
                if (op === COMBO.count) return [0, 2];
                if (op === COMBO.read) return [0, 4, 0, 5, 0, 0, 0, 0, 0, 6, 0];
                if (op === COMBO.write) { comboWrites.push(args); return [0]; }
                return [0];
            },
        };
        document.getElementById("comboSlot").value = "0";
        await document.getElementById("comboRead").onclick();
        document.getElementById("comboSlot").value = "0";
        await readComboSlot();
        const fields = document.getElementById("comboFields");
        const [first, second, , , output] = fields.querySelectorAll("[data-combo-keycode]");
        first.onclick();
        submitKeycode(4);
        second.onclick();
        submitKeycode(4); // duplicate trigger should fail validation
        output.onclick();
        submitKeycode(6);
        let dupRejected = false;
        try { await saveCombo(false); } catch { dupRejected = true; }

        second.onclick();
        submitKeycode(5);
        await saveCombo(false);
        const savedStatus = document.getElementById("comboStatus").textContent;
        await saveCombo(true);
        const clearedStatus = document.getElementById("comboStatus").textContent;
        return JSON.stringify({ dupRejected, comboWrites, savedStatus, clearedStatus });
    })()`);
    const out = JSON.parse(res);
    assert.equal(out.dupRejected, true);
    assert.equal(out.comboWrites.length, 2);
    assert.deepEqual(out.comboWrites[0], [0, 4, 0, 5, 0, 0, 0, 0, 0, 6, 0]);
    assert.deepEqual(out.comboWrites[1], [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]);
    assert.equal(out.savedStatus, "Combo saved.");
    assert.equal(out.clearedStatus, "Combo cleared.");
});

test("DIA loads analog and digital demos, switches tabs, and handles console telemetry", () => {
    const run = loadDia();
    const res = run(`(() => {
        document.getElementById("hhkbDemoDefinition").textContent = JSON.stringify(definition);
        document.getElementById("demoEnabled").checked = true;
        loadDemo("analog");
        const analogCalHidden = document.querySelectorAll ? document.getElementById("tab-cal").hidden : null;
        const analogSensing = state.board.sensing;
        const analogName = state.def.name;

        loadDemo("analog");
        document.getElementById("tab-travel").hidden = false;
        const fillEl = { style: {} };
        const pctEl = { textContent: "" };
        const keyCap = {
            dataset: { rc: "0,3" },
            classList: { toggle() {} },
            querySelector: (sel) => (sel === ".fill" ? fillEl : pctEl),
        };
        document.getElementById("kbdTravel").querySelector = () => keyCap;
        handleConsoleLine("[ANALOG] R0 C3 : raw=1240 base=420 peak=1420 travel=82% DN");
        const testerText = document.getElementById("travelInspector").textContent;

        loadDemo("digital");
        const digitalSensing = state.board.sensing;
        const digitalName = state.def.name;

        demoConsoleActive = true;
        consoleRunning = true;
        simulateButtonCommand("id_hhkb_bt_show_battery");
        const batExported = exportedConsoleText();

        return JSON.stringify({
            analogSensing, analogName, digitalSensing, digitalName, testerText, batExported,
        });
    })()`);
    const out = JSON.parse(res);
    assert.equal(out.analogSensing, "analog");
    assert.match(out.analogName, /Demo/);
    assert.equal(out.digitalSensing, "digital");
    assert.match(out.digitalName, /Mechanical/);
    assert.equal(out.testerText, "R0 C3 · raw=1240 base=420 peak=1420 travel=82% · Pressed");
    assert.match(out.batExported, /\[BAT\] level=76% \(demo\)/);
});

test("DIA opens imported VIA JSON in demo mode and switches saved keyboards", async () => {
    const studio = JSON.parse(readFileSync(path.join(root, "keyboards/hhkb_studio/via.json"), "utf8"));
    const store = new Map();
    const run = loadDia({
        studio,
        localStorage: {
            getItem: (key) => store.get(key) ?? null,
            setItem: (key, value) => store.set(key, String(value)),
        },
    });
    const result = await run(`(async () => {
        const upload = (def) => $("fileVia").onchange({
            target: {files: [{name: def.name + ".json", text: async () => JSON.stringify(def)}]},
        });
        $("designV2").checked = false;
        $("tab-travel").hidden = true;
        $("tab-cal").hidden = true;
        await upload(definition);
        await upload(studio);
        rememberLayoutOption(studio, 1);
        const importedOffline = !isDemoProfile();
        $("designDemo").onclick();

        const studioId = definitionId(studio);
        const typingControls = () => controlPages().settings.find(({sub}) => sub.label === "Language Model")
            ?.sub.content.filter(isControlVisible).map((control) => binding(control).id) ?? [];
        const studioTyping = typingControls();
        state.values.set("id_firmware_version", 1);
        const stockTyping = typingControls();
        state.values.set("id_firmware_version", 2);
        const legacyTyping = typingControls();
        state.values.set("id_firmware_version", 3);
        const selector = $("selBoardProfile");
        const studioDemo = {
            id: definitionId(state.def),
            layout: state.layoutOpt,
            status: $("connectionStatus").dataset.state,
            simulation: !$("btnSimTravel").hidden,
            autocomplete: controlPages().settings.some(({sub}) => sub.label === "Language Model"),
            selected: selector.children.find((option) => option.selected)?.value,
        };
        state.keymap.set("0:0,0", 42);
        selector.value = definitionId(definition);
        selector.onchange();
        const switched = isDemoProfile() && state.def.name === definition.name && !state.keymap.size;
        const preserved = JSON.stringify(savedDefinitions()[studioId]) === JSON.stringify(studio);

        $("demoEnabled").checked = false;
        $("demoEnabled").onchange();
        const disabled = !isDemoProfile() && $("connectionStatus").dataset.state === "disconnected";

        connectMockKeyboard({}, () => { throw Error("Demo attempted a HID request"); });
        renderAll();
        $("designDemo").onclick();
        const protectedConnection = selector.disabled && $("designDemo").disabled && !state.demoMode;
        return JSON.stringify({
            importedOffline, studioDemo, switched, preserved, disabled, protectedConnection,
            studioTyping, stockTyping, legacyTyping,
        });
    })()`);
    assert.deepEqual(JSON.parse(result), {
        importedOffline: true,
        studioDemo: {id: "51966:16405", layout: 1, status: "demo", simulation: true, autocomplete: true, selected: "51966:16405"},
        switched: true,
        preserved: true,
        disabled: true,
        protectedConnection: true,
        studioTyping: ["id_studio_autocomplete", "id_studio_autocorrect"],
        stockTyping: [],
        legacyTyping: ["id_studio_autocomplete"],
    });
});

test("DIA readVialDefinition fetches paged LZMA bytes, decompresses, and checks device ID", async () => {
    const run = loadDiaWithDecoders();
    const lzmaBytes = Uint8Array.from(Buffer.from(
        "XQAAgAD//////////wA9iInGVDbDF0/k5GUJI8Y4HpeyhbWCZJ5q8nQlsxnWCyFxcHQNJFh4rzdfDkS1c3HHquREgbr8gjdATy8L2zmQtDE95CfsC/LgJpHw58HVJAcPYhGdicx6jlEa0zDMjO1Yt6A+Iz2jIyW36bSBxzqeNxUiW49Xn//qdKAA",
        "base64"
    ));
    const res = await run(`(async () => {
        const lzmaBytes = Uint8Array.from(${JSON.stringify([...lzmaBytes])});
        const sizeReply = new Uint8Array(4);
        new DataView(sizeReply.buffer).setUint32(0, lzmaBytes.length, true);
        const keyboard = {
            device: { vendorId: 0x0069, productId: 0x0420, productName: "Paged Vial" },
            transport: { assertOpen() {} },
            async vial(cmd, args) {
                if (cmd === VIAL_CMD.DEFINITION_SIZE) return sizeReply;
                if (cmd === VIAL_CMD.DEFINITION_PAGE) {
                    const page = args[0] | (args[1] << 8);
                    return lzmaBytes.subarray(page * 32, page * 32 + 32);
                }
                throw Error("Unexpected cmd");
            },
        };
        state.keyboard = keyboard;
        const loaded = await readVialDefinition(keyboard);
        let mismatch = false;
        keyboard.device = { vendorId: 0x1234, productId: 0x5678, productName: "Other" };
        try { await readVialDefinition(keyboard); } catch { mismatch = true; }
        return JSON.stringify({ name: loaded.name, rows: loaded.matrix.rows, mismatch });
    })()`);
    const out = JSON.parse(res);
    assert.equal(out.name, "Paged Vial");
    assert.equal(out.rows, 2);
    assert.equal(out.mismatch, true);
});

{
    const socdDemo = JSON.parse(html.match(/id="hhkbDemoDefinition">([^<]+)<\/script(?:[\t\n\f\r /][^>]*)?>/i)[1]);
    const socdCases = [
        ...["hhkb_pro", "le_capybara"].map((board) => [
            board, JSON.parse(readFileSync(path.join(root, "keyboards", board, "via.json"), "utf8")),
        ]),
        ["HHKB offline demo", socdDemo],
    ];
    const socdIds = ["enabled", "mode", "vertical", "horizontal", "delay"].map((name) => "id_socd_" + name);

    for (const [name, boardDef] of socdCases) {
        test(`DIA parses and binds the SOCD submenu for ${name}`, () => {
            const run = loadDia();
            const res = run(`(() => {
                const def = ${JSON.stringify(boardDef)};
                state.def = def;
                validateDefinition(def, false);
                parseMetaFromDef(def);
                const menu = def.menus.find((entry) => entry.label?.includes("Settings"));
                const group = menu.content.find((section) => section.label === "SOCD");
                const itemIds = group.content.map((item) => item.content[0]);
                const initialBindings = group.content.map((item) => ({
                    address: Array.from(binding(item).address),
                    wide: binding(item).wide,
                    visible: isControlVisible(item),
                }));

                const [toggle, mode, vertical, horizontal, delay] = group.content;
                state.values.set(toggle.content[0], 1);
                const modeVisible = isControlVisible(mode);
                const delayVisible = isControlVisible(delay);
                const dirVisibility = [0, 1, 2].map((selected) => {
                    state.values.set(mode.content[0], selected);
                    return [isControlVisible(vertical), isControlVisible(horizontal)];
                });
                const delayMeta = rangeMeta(delay, delay.content[0]);
                state.values.set(toggle.content[0], 0);
                const hiddenAfterDisable = group.content.slice(1).every((item) => !isControlVisible(item));
                return JSON.stringify({
                    itemIds,
                    initialBindings,
                    modeVisible,
                    delayVisible,
                    dirVisibility,
                    delayType: delay.type,
                    delayOptions: delay.options,
                    delayMeta: {
                        label: delayMeta.label,
                        scale: delayMeta.scale,
                        step: delayMeta.step,
                        unit: delayMeta.unit,
                    },
                    hiddenAfterDisable,
                });
            })()`);

            const out = JSON.parse(res);
            assert.deepEqual(out.itemIds, socdIds);
            out.initialBindings.forEach((b, index) => {
                assert.deepEqual(b.address, [0, 68 + index]);
                assert.equal(b.wide, false);
                assert.equal(b.visible, index === 0);
            });
            assert.ok(out.modeVisible);
            assert.ok(out.delayVisible);
            assert.deepEqual(out.dirVisibility, [[false, false], [true, true], [false, false]]);
            assert.equal(out.delayType, "range");
            assert.deepEqual(out.delayOptions, [0, 31]);
            assert.deepEqual(out.delayMeta, { label: "Switch delay", scale: 1, step: 1, unit: "ms" });
            assert.ok(out.hiddenAfterDisable);
        });
    }
}

test("DIA palette tooltips and modComboDialog handle MODIFIERS, CUSTOM, SPECIAL, and encoders", () => {
    const run = loadDia();
    const res = run(`(() => {
        const origCreate = document.createElement;
        document.createElement = (tag) => {
            const el = origCreate(tag);
            el.children = [];
            el.options = [];
            el.append = (...args) => {
                el.children.push(...args);
                if (el.tagName === "SELECT") el.options.push(...args);
            };
            el.replaceChildren = () => { el.children.length = 0; el.options.length = 0; };
            return el;
        };
        const pal = document.getElementById("keycodePalette");
        const palButtons = [];
        pal.replaceChildren = () => { palButtons.length = 0; };
        pal.append = (...args) => palButtons.push(...args);

        useDefinition(definition);
        state.activeCat = "MODIFIERS";
        renderKeymapPalette();
        const modTitles = Object.fromEntries(palButtons.map((b) => [b.textContent, b.dataset.keyTooltip]));

        state.activeCat = "SPECIAL";
        renderKeymapPalette();
        const anyTitle = palButtons.find((b) => b.textContent === "Any")?.dataset.keyTooltip;

        state.activeCat = "CUSTOM";
        renderKeymapPalette();
        const customTitle = palButtons.find((b) => b.textContent === "Select 1")?.dataset.keyTooltip;

        state.selectedKey = null;
        state.selectedEncoder = { id: 0, clockwise: true };
        document.getElementById("modComboDialog").showModal = () => {};
        document.getElementById("modComboDialog").close = () => {};
        state.board.caps = new Set();
        const checked = () => modComboInputs.filter((input) => input.checked)
            .map((input) => [input.dataset.modSide, input.value]);
        openModComboDialog(0x11);
        const rightChecks = checked();
        const leftDisabled = modComboInputs.filter((input) => input.dataset.modSide === "left")
            .every((input) => input.disabled);
        document.getElementById("modComboForm").onsubmit({preventDefault() {}});
        const noMouse = !document.getElementById("viaCats").children.some((button) => button.textContent === "MOUSE");
        stopPalettePick();
        state.board.caps = new Set(["mouse"]);
        openModComboDialog(0x07);
        const mehChecks = checked();
        document.getElementById("modComboForm").onsubmit({preventDefault() {}});
        const withMouse = document.getElementById("viaCats").children.some((button) => button.textContent === "MOUSE");
        return JSON.stringify({ modTitles, anyTitle, customTitle, noMouse, withMouse, rightChecks, leftDisabled, mehChecks });
    })()`);
    const out = JSON.parse(res);
    assert.equal(out.modTitles["Mod + Key"], "Custom modifier + key combination");
    assert.equal(out.modTitles["LC(...)"], "Left Ctrl + Key · LCTL(kc)");
    assert.equal(out.modTitles["RC(...)"], "Right Ctrl + Key · RCTL(kc)");
    assert.equal(out.modTitles["MEH(...)"], "Ctrl + Shift + Alt + Key · MEH(kc)");
    assert.equal(out.modTitles["HYPER(...)"], "Ctrl + Shift + Alt + GUI + Key · HYPR(kc)");
    assert.equal(out.anyTitle, "Enter any keycode or QMK expression");
    assert.equal(out.customTitle, "Select Bluetooth profile 1 (Hybrid) (0x7E02)");
    assert.equal(out.noMouse, true);
    assert.equal(out.withMouse, true);
    assert.deepEqual(out.rightChecks, [["right", "1"]]);
    assert.equal(out.leftDisabled, true);
    assert.deepEqual(out.mehChecks, [["left", "1"], ["left", "2"], ["left", "4"]]);
});

test("DIA start screen wires all three entry points", async () => {
    const run = loadDia();
    const calls = run(`
        const startCalls = [];
        connectWebHID = async () => startCalls.push("connect");
        startDemo = (profile) => startCalls.push(profile);
        switchTab = (tab) => startCalls.push(tab);
        $("startConnect").onclick();
        $("startDemo").onclick();
        $("startDesign").onclick();
        startCalls.join(",")
    `);
    assert.equal(calls, "connect,analog,design");
});

test("DIA translates its controls when switching languages", () => {
    const run = loadDia();
    assert.equal(run('diaText("Try demo")'), "Try demo");
    run('$("siteLanguage").onclick()');
    assert.equal(run("document.documentElement.lang"), "ru");
    assert.match(run('diaText("Try demo")'), /[А-Яа-яЁё]/);
    assert.match(run('$("siteSettings").title'), /[А-Яа-яЁё]/);
    for (const [, message] of script.matchAll(/\bdiaText\("([^"\n]+)"\)/g)) {
        assert.notEqual(run("diaText(" + JSON.stringify(message) + ")"), message);
    }
    run('$("siteLanguage").onclick()');
    assert.equal(run("document.documentElement.lang"), "en");
    assert.equal(run('diaText("Try demo")'), "Try demo");
});

test("DIA hands off layers, geometry and custom keycodes to DLE", async () => {
    const run = loadDia();
    const result = JSON.parse(await run(`(async () => {
        useDefinition({name: "Custom", vendorId: 1, productId: 2, matrix: {rows: 1, cols: 2},
            layouts: {labels: [["Layout", "ANSI", "ISO"]],
                keymap: [["0,0\\nA\\n\\n0,0", "0,1\\nB\\n\\n0,1"]]},
            customKeycodes: [null, {name: "Profile select", shortName: "Profile", title: "Select a profile"}]});
        state.layerCount = 2;
        state.layoutOpt = 1;
        state.keymap.set("0:0,1", 0x7E01);
        state.keymap.set("1:0,1", 0x7E02);
        state.macros = ["Hello"];
        const result = {};
        const tab = {sessionStorage: {setItem(key, source) { result.key = key; result.payload = JSON.parse(source); }},
            location: {replace(url) { result.url = url; }}};
        await exportDle(tab, "https://example.test/dmk/dle/");
        return JSON.stringify(result);
    })()`));
    assert.equal(result.key, "dmk.dia-layout");
    assert.equal(result.url, "https://example.test/dmk/dle/");
    const model = require("../tools/web/dle/model.js");
    const {project, choices} = model.fromDiaLayout(result.payload);
    assert.deepEqual(choices, {0: 1});
    assert.equal(project.layers.length, 2);
    const [key] = model.visibleKeys(project, choices);
    assert.deepEqual(key.matrix, [0, 1]);
    assert.equal(project.layers[0].bindings[key.id].value, "0x7E01");
    assert.equal(project.layers[1].bindings[key.id].value, "0x7E02");
    assert.equal(project.device.customKeycodes[0], null);
    assert.equal(project.device.customKeycodes[1].shortName, "Profile");
    assert.equal(project.macros[0], "Hello");
});

test("DIA demo opens, saves and clears combo slots without a device", async () => {
    const run = loadDia();
    const result = await run(`(async () => {
        $("hhkbDemoDefinition").textContent = JSON.stringify(definition);
        startDemo("analog");
        state.activeCat = "COMBOS";
        renderKeymapPalette();
        const select = $("comboSlot");
        const capFor = (code) => $("kbdKeymap").children.find((cap) => Number(cap.dataset.demoKeycode) === code);
        const clickKey = (code) => capFor(code).onclick();
        const positions = [4, 5].map((code) => comboMatrixCode(...capFor(code).dataset.rc.split(",").map(Number)));
        const hasMarker = () => $("kbdKeymap").children
            .find((cap) => Number(cap.dataset.demoKeycode) === 4)
            .children.some((part) => part.className === "keycap-top" &&
                part.children.some((group) => group.children.some((mark) => mark.textContent === "C1")));
        $("comboPickTriggers").onclick();
        clickKey(4);
        clickKey(6);
        clickKey(6);
        clickKey(5);
        const draftMarker = hasMarker();
        $("comboPickTriggers").onclick();
        const output = $("comboFields").querySelectorAll("[data-combo-keycode]")[4];
        output.onclick();
        submitKeycode(6);
        await saveCombo(false);
        const saved = keycapCombos.get(0);
        const savedMarker = hasMarker();
        select.value = "1";
        await select.onchange();
        const empty = $("comboFields").querySelectorAll("[data-combo-keycode]")[0].dataset.comboKeycode;
        select.value = "0";
        await select.onchange();
        const reopened = $("comboFields").querySelectorAll("[data-combo-keycode]")[0].dataset.comboKeycode;
        await saveCombo(true);
        return JSON.stringify({slots: select.options.length, saved, empty, reopened, draftMarker, savedMarker, positions,
            cleared: !keycapCombos.has(0), hiddenRead: $("comboRead").hidden});
    })()`);
    const {positions, ...out} = JSON.parse(result);
    assert.deepEqual(out, {slots: 8, saved: [...positions, 0, 0, 6], empty: "0",
        reopened: String(positions[0]), draftMarker: true, savedMarker: true, cleared: true, hiddenRead: true});
});

test("DIA keycap hints explain chords, one-shot modifiers and unavailable tap dance details", () => {
    const run = loadDia();
    const hints = JSON.parse(run(`JSON.stringify([
        keycapTooltip(4, new Map([[0, [4, 5, 0, 0, 6]]])),
        describeKeycode(0x52A1), describeKeycode(0x5701)
    ])`));
    assert.match(hints[0], /Chord A \+ B → C/);
    assert.match(hints[1], /OSM: Left Ctrl applies to the next keypress/);
    assert.match(hints[2], /Tap Dance 2:.+\nThe keyboard does not provide the individual actions/);
});

test("DIA reads and writes DMK combo layer scopes after VIA and Vial negotiation", async () => {
    const run = loadDia();
    const result = await run(`(async () => {
        const results = [];
        for (const version of [9, 11, 12]) {
            const writes = [];
            let scope = 2;
            const device = {opened: true, vendorId: 0xCAFE};
            const keyboard = new KeyboardSession({device, assertOpen() {}, async request(bytes) {
                const [command, subcommand, operation] = bytes;
                if (command === VIA_CMD.PROTO) return Uint8Array.of(command, 0, version);
                if (subcommand === VIAL_CMD.VERSION) return Uint8Array.of(6, 0, 0, 0);
                if (operation === COMBO.count) return Uint8Array.of(0, 1);
                if (operation === COMBO.write) { writes.push(bytes.slice(14)); scope = bytes[18]; }
                const reply = new Uint8Array(32);
                if (operation === COMBO.read) reply.set([4, 0, 5, 0, 0, 0, 0, 0, 6, 0], 1);
                if (bytes.slice(14, 18).join() === comboScopeTag.join()) {
                    reply[11] = scope;
                    reply.set(comboScopeTag, 12);
                    reply[16] = 0x80;
                }
                return reply;
            }});
            useDefinition(definition);
            state.keyboard = keyboard;
            state.viaDev = device;
            await keyboard.negotiate();
            await $("comboRead").onclick();
            const readScope = $("comboLayer").value;
            $("comboUseMatrix").onclick();
            $("comboLayer").value = "3";
            $("comboLayer").onchange();
            state.activeLayer = 2;
            $("comboPickTriggers").onclick();
            toggleComboTrigger(1);
            toggleComboTrigger(2);
            await saveCombo(false);
            results.push({readScope, savedScope: comboLayerScopes.get(0), writes});
        }
        return JSON.stringify(results);
    })()`);
    assert.deepEqual(JSON.parse(result), Array(3).fill({
        readScope: "2", savedScope: 0x83, writes: [[0x44, 0x4D, 0x4B, 0x43, 0x83, 0x80]],
    }));
});


test("DIA hides Combos on VIA devices without a supported slot count", async () => {
    const run = loadDia();
    const counts = JSON.parse(await run(`(async () => {
        useDefinition(definition);
        const device = {opened: true};
        state.viaDev = device;
        const results = [];
        for (const response of [null, [0, 0], [0, 2]]) {
            const keyboard = new KeyboardSession({device, async request() {
                if (!response) throw Error("VIA timeout");
                return response;
            }});
            keyboard.protocol.via = 12;
            state.comboCount = await keyboard.probeCombos();
            renderKeymapPalette();
            results.push($("viaCats").children.some((button) => button.textContent === "COMBOS"));
        }
        return JSON.stringify(results);
    })()`));
    assert.deepEqual(counts, [false, false, true]);
});

test("DIA demo exports independent ANSI and JIS defaults and keeps explicit key assignments", async () => {
    const run = loadDia();
    const transfer = JSON.parse(await run(`(async () => {
        $("hhkbDemoDefinition").textContent = JSON.stringify(definition);
        startDemo("analog");
        state.layoutOpt = 1;
        state.keymap.set("0:1,0", 0x0417);
        const tab = {sessionStorage: {setItem(key, source) { this.source = source; }},
            location: {replace() {}}};
        await exportDle(tab, "https://example.test/dle/");
        return tab.sessionStorage.source;
    })()`));
    const model = require("../tools/web/dle/model.js");
    const {project, choices} = model.fromDiaLayout(transfer);
    assert.deepEqual(choices, {0: 1});
    const ansi = model.visibleKeys(project, {0: 0});
    const jis = model.visibleKeys(project, choices);
    assert.equal(ansi.length, 60);
    assert.equal(jis.length, 69);
    const bindingAt = (keys, address) => project.layers[0].bindings[keys.find(({matrix}) => matrix?.join(",") === address).id];
    assert.equal(bindingAt(ansi, "0,0").value, "0x00E1");
    assert.equal(bindingAt(jis, "0,0").value, "0x00E0");
    const shortcut = model.splitModifiedKeycode(bindingAt(ansi, "1,0").value);
    assert.equal(shortcut.code, "0x0017");
    assert.deepEqual([...shortcut.modifiers], ["LALT"]);
});

test("DIA uses the shared preference to reveal shifted legends on the board", () => {
    const values = new Map();
    const run = loadDia({localStorage: {
        getItem: (key) => values.get(key) ?? null,
        setItem: (key, value) => values.set(key, String(value)),
    }});
    const result = JSON.parse(run(`(() => {
        $("hhkbDemoDefinition").textContent = JSON.stringify(definition);
        startDemo("analog");
        const board = $("kbdKeymap");
        const control = diaKeycapPreferences.element.children.at(-1).children[1];
        const initial = board.dataset.shiftedSymbols;
        control.checked = true;
        control.onchange();
        const slash = board.children.find((cap) => Number(cap.dataset.demoKeycode) === 0x38);
        const label = slash.children[1].children[0];
        const enabled = board.dataset.shiftedSymbols;
        control.checked = false;
        control.onchange();
        return JSON.stringify({initial, enabled, disabled: board.dataset.shiftedSymbols,
            glyph: label.textContent, shifted: label.dataset.shifted});
    })()`));
    assert.deepEqual(result, {initial: "false", enabled: "true", disabled: "false", glyph: "/", shifted: "?"});
});

test("DIA offers an importable JSON file when no DLE tab opens", async () => {
    let exported = "";
    const run = loadDia({
        Blob: class { constructor(parts) { exported = parts.join(""); } },
        URL: { createObjectURL: () => "blob:dle", revokeObjectURL() {} },
    });
    const status = await run(`(async () => {
        useDefinition(definition);
        state.layerCount = 2;
        state.keymap.set("0:1,0", 0x0417);
        return exportDle(null);
    })()`);
    assert.match(status, /Import the JSON file in DLE/);
    const incoming = require("../tools/web/dle/model.js").fromDiaLayout(JSON.parse(exported));
    const first = incoming.project.keys.find(({matrix}) => matrix?.join(",") === "1,0");
    assert.equal(incoming.project.layers[0].bindings[first.id].value, "0x0417");
});
