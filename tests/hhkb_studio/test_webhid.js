const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const { setImmediate } = require("node:timers/promises");
const { test } = require("node:test");
const vm = require("node:vm");

const flasher = fs.readFileSync(path.join(__dirname,
  "../../keyboards/hhkb_studio/tools/hhkb_studio_flasher.html"), "utf8");
const script = flasher.match(/<script>([\s\S]*?)<\/script(?:[\t\n\f\r /][^>]*)?>/i)[1];

test("a WebHID transfer completes beyond the first reply deadline", async () => {
  const image = new Uint8Array(92000);
  const timers = new Map();
  const elements = new Map();
  let now = 0;
  let nextTimer = 0;
  let received = 0;
  let rebooted = false;
  let finished = false;
  let error;

  function schedule(callback, delay) {
    const id = ++nextTimer;
    timers.set(id, { callback, time: now + delay });
    return id;
  }

  const device = new EventTarget();
  device.collections = [{
    usagePage: 0xFF00, usage: 1,
    inputReports: [{ reportId: 1 }], outputReports: [{ reportId: 2 }],
  }];
  device.sendReport = async (reportId, request) => {
    assert.equal(reportId, 2);
    const command = request[1];
    let replyCommand;
    let payload;
    switch (command) {
      case 0x31:
        replyCommand = 0x41;
        payload = request.slice(4, 11);
        break;
      case 0x33: {
        const offset = (request[4] << 16) | (request[5] << 8) | request[6];
        assert.equal(offset, received);
        received = Math.min(received + 56, image.length);
        replyCommand = 0x42;
        payload = [received >>> 16, (received >>> 8) & 255, received & 255, request[7]];
        break;
      }
      case 0x34:
        assert.equal(received, image.length);
        replyCommand = 0x44;
        payload = [request[4]];
        break;
      case 0x63:
        rebooted = true;
        return;
      default:
        assert.fail(`Unexpected bootloader command ${command}`);
    }
    const bytes = Uint8Array.from([0xF6, replyCommand, replyCommand ^ 0xFF, 0, ...payload]);
    schedule(() => {
      const event = new Event("inputreport");
      event.reportId = 1;
      event.data = new DataView(bytes.buffer);
      device.dispatchEvent(event);
    }, 4);
  };

  const context = vm.createContext({
    device,
    image,
    document: {
      getElementById(id) {
        if (!elements.has(id)) elements.set(id, { textContent: "" });
        return elements.get(id);
      },
    },
    setTimeout: schedule,
    clearTimeout: id => timers.delete(id),
  });
  vm.runInContext(script + "\nflash(device, image)", context)
    .then(() => { finished = true; }, failure => { error = failure; });
  await setImmediate();
  while (!finished && !error && timers.size && now < 15000) {
    const [id, timer] = [...timers].reduce((earliest, entry) =>
      entry[1].time < earliest[1].time ? entry : earliest);
    timers.delete(id);
    now = timer.time;
    timer.callback();
    await setImmediate();
  }

  if (error) throw error;
  assert.ok(now > 5000, "the transfer must cross the original timeout");
  assert.ok(finished, `transfer stalled after ${received} of ${image.length} bytes`);
  assert.ok(rebooted);
  assert.equal(timers.size, 0, "completed commands must clear their timers");
});

test("bootloader-only mode uses Studio boot channels without a firmware image", async () => {
  for (const [vendorId, productId, usagePage] of [
    [0x04FE, 0x0015, 0xFF60],
    [0x04FE, 0x0016, 0xFF60],
    [0xCAFE, 0x4015, 0xFF63],
  ]) {
    const elements = new Map();
    function element(id) {
      if (!elements.has(id)) elements.set(id, { textContent: "", checked: id === "bootloaderOnly" });
      return elements.get(id);
    }
    const writes = [];
    const device = {
      vendorId, productId,
      collections: [{ usagePage, usage: 0x61, inputReports: [{ reportId: 0 }], outputReports: [{ reportId: 0 }] }],
      opened: false,
      async open() { this.opened = true; },
      async close() { this.opened = false; },
      async sendReport(id, packet) { writes.push([id, ...packet]); },
    };
    const context = vm.createContext({
      document: { getElementById: element },
      navigator: { hid: { async requestDevice({filters}) {
        assert.ok(filters.some(filter => filter.vendorId === vendorId && filter.productId === productId &&
          filter.usagePage === usagePage && filter.usage === 0x61));
        return [device];
      } } },
    });
    await vm.runInContext(script + "\nresetFlashButton(); startFlash()", context);
    assert.deepEqual(writes, [[0, 0x0B, 0x02, ...Array(30).fill(0)]]);
    assert.equal(device.opened, false);
    assert.equal(element("flashButton").disabled, false);
    assert.match(element("log").textContent, /PFU bootloader requested/);
  }
});
