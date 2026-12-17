import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { webcrypto } from "node:crypto";
import vm from "node:vm";

const calls = [];
let displayed = [];
class Element {
    constructor() {
        this.handlers = new Map();
        this.elements = { namedItem: (name) => byId("mounting-" + name) };
        this.dataset = {};
        this.hidden = false;
        this.textContent = "";
        this.button = { addEventListener() {} };
    }
    querySelectorAll() { return []; }
    querySelector() { return this.button; }
    addEventListener(name, fn) { this.handlers.set(name, fn); }
    fire(name, args = {}) { this.handlers.get(name)?.(args); }
}
const ids = new Map();
function byId(id) {
    if (!ids.has(id)) ids.set(id, new Element());
    return ids.get(id);
}
const stop = new Element();
const document = {
    getElementById: byId,
    querySelectorAll: (query) => query === "[data-gimbal-stop]" ? [stop] : [],
};
class MockWS {
    static instances = [];
    static OPEN = 1;
    #listeners = new Map();
    constructor(url) {
        this.url = String(url);
        this.readyState = 1;
        MockWS.instances.push(this);
    }
    addEventListener(event, fn) { this.#listeners.set(event, fn); }
    send(data) { calls.push(JSON.parse(data)); }
    dispatch(event, args) { this.#listeners.get(event)?.(args); }
    receive(wire) { this.dispatch("message", { data: JSON.stringify(wire) }); }
}
const source = readFileSync(new URL("../gimbal-main.js", import.meta.url), "utf8");
const script = source.replace(/^import .*"\.\/trend\.js";\r?\n/, "");
assert.notEqual(script, source);
const timers = [];
vm.runInNewContext(script, {
    URL, document, location: { href: "http://127.0.0.1:18771/", protocol: "http:" },
    WebSocket: MockWS, crypto: webcrypto,
    setTimeout: (fn) => timers.push(fn),
    createTrend: () => (values) => { displayed = JSON.parse(JSON.stringify(values)); },
});
const [first] = MockWS.instances;
assert.equal(first.url, "ws://127.0.0.1:18771/control");
first.dispatch("open");
assert.deepEqual(calls[0], { op: "getState", id: "gimbal-init", args: {} });
assert.deepEqual(displayed, []);
first.receive({ type: "reply", id: "gimbal-init", body: {
    type: "controlState", control: {
        phase: "online", holder: null, interfaceName: "offline-fixture",
        mounting: { azimuth: 23, elevation: 1, roll: -7 },
    },
} });
assert.equal(byId("link").dataset.phase, "online");
assert.equal(byId("interface").textContent, "offline-fixture");
assert.equal(byId("mounting-roll").value, "-7.00");
first.receive({ type: "sample", time: 1, values: { pan: 8, tilt: 2, azimuth: 3, elevation: 4 } });
assert.equal(displayed.length, 1);
assert.match(byId("pan").textContent, /^8\.00/);

stop.fire("click");
const emitted = calls[1];
assert.equal(emitted.op, "gimbalCommand");
assert.match(emitted.id, /^[0-9a-f]{16}$/);
assert.deepEqual(emitted.args, { action: "stop", values: {}, requestId: emitted.id });
assert.equal(byId("command-feedback").hidden, true, "a send is not a device result");
first.receive({ type: "reply", id: emitted.id, body: { type: "accepted" } });
assert.equal(byId("command-feedback").hidden, true);
first.receive({ type: "gimbalResult", requestId: "unrelated-result", ok: true });
assert.equal(byId("command-feedback").hidden, true);
first.receive({ type: "gimbalResult", requestId: emitted.id, ok: false, message: "fixture rejected" });
assert.equal(byId("control-result").textContent, "fixture rejected");
assert.equal(byId("control-result").dataset.outcome, "error");

first.readyState = 3;
first.dispatch("close");
assert.equal(timers.length, 1);
timers.shift()();
const second = MockWS.instances[1];
second.dispatch("open");
assert.deepEqual(displayed, []);
assert.deepEqual(calls.slice(2), [{ op: "getState", id: "gimbal-init", args: {} }], "no command replay");
console.log("gimbal native frontend: getState, samples, async command/result and reconnect OK");
