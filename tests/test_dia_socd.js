const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const test = require("node:test");
const vm = require("node:vm");

const root = path.join(__dirname, "..");
const html = fs.readFileSync(path.join(root, "tools/dia.html"), "utf8");
const script = html.match(/<script>([\s\S]+?)<\/script>/)[1];
const demo = JSON.parse(html.match(/id="hhkbDemoDefinition">([^<]+)<\/script>/)[1]);

function diaParser() {
  const context = vm.createContext({
    state: {
      values: new Map(), ctrlMeta: new Map(), tabMeta: new Map(),
    },
  });
  const slice = (first, after) => {
    const start = script.indexOf(first);
    const end = script.indexOf(after, start);
    assert.ok(start >= 0 && end > start);
    return script.slice(start, end);
  };
  vm.runInContext(
    slice("function* diaMetadata(", "// --- Rendering ---") +
    slice("const controlTypes =", "async function readControl(") +
    slice("function rangeMeta(", "function controlPages(") +
    slice("function validateDefinition(", "function renderDesign("),
    context,
  );
  return context;
}

const cases = [
  ...["hhkb_pro", "le_capybara"].map((board) => [
    board, JSON.parse(fs.readFileSync(path.join(root, "keyboards", board, "via.json"), "utf8")),
  ]),
  ["HHKB offline demo", demo],
];
const ids = ["enabled", "mode", "vertical", "horizontal", "delay"].map((name) => "id_socd_" + name);

for (const [name, definition] of cases) {
  test(`DIA parses and binds the SOCD submenu for ${name}`, () => {
    const dia = diaParser();
    dia.state.def = definition;
    dia.validateDefinition(definition, false);
    dia.parseMetaFromDef(definition);
    const menu = definition.menus.find((entry) => entry.label?.includes("Settings"));
    const group = menu.content.find((section) => section.label === "SOCD");
    assert.deepEqual(group.content.map((item) => item.content[0]), ids);
    group.content.forEach((item, index) => {
      const binding = dia.binding(item);
      assert.deepEqual(Array.from(binding.address), [0, 68 + index]);
      assert.equal(binding.wide, false);
      assert.equal(dia.isControlVisible(item), index === 0);
    });

    const [toggle, mode, vertical, horizontal, delay] = group.content;
    dia.state.values.set(toggle.content[0], 1);
    assert.ok(dia.isControlVisible(mode));
    assert.ok(dia.isControlVisible(delay));
    for (const selected of [0, 1, 2]) {
      dia.state.values.set(mode.content[0], selected);
      assert.equal(dia.isControlVisible(vertical), selected === 1);
      assert.equal(dia.isControlVisible(horizontal), selected === 1);
    }

    assert.equal(delay.type, "range");
    assert.deepEqual(delay.options, [0, 31]);
    const {label, scale, step, unit} = dia.rangeMeta(delay, delay.content[0]);
    assert.deepEqual({label, scale, step, unit}, {label: "Switch delay", scale: 1, step: 1, unit: "ms"});
    dia.state.values.set(toggle.content[0], 0);
    assert.ok(group.content.slice(1).every((item) => !dia.isControlVisible(item)));
  });
}
