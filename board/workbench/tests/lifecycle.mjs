import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { createRequire } from "node:module";
import { resolve } from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";
import { setTimeout as delay } from "node:timers/promises";

const [root, raw] = process.argv.slice(2);
if (!root || !raw) throw new Error("Usage: node tests/lifecycle.mjs INSTALLED_PREFIX V5_FIXTURE");
const asset = (file) => pathToFileURL(resolve(root, file));
const { WebSocket: TestSocket } = createRequire(asset("board/workbench/package.json"))("ws");
const { workbench } = await import(asset("board/workbench/serve.mjs"));
const { startRuntime } = await import(asset("board/workbench/runtime.mjs"));
const format = await import(asset("http/cdl5/spectrum-frame.mjs"));
const expected = format.packV5(await readFile(raw));
const local = (file) => fileURLToPath(new URL(file, import.meta.url));
const app = await workbench({ host: "127.0.0.1", ports: { total: 0, temperature: 0, gimbal: 0, spectrum: 0, laser: 0 },
    temperatureProgram: process.execPath, serial: local("./temperature-fixture.cjs"),
    laserProgram: process.execPath, laserSerial: local("./laser-fixture.cjs"),
    createRuntime: (emit, spectrumFormat) =>
        startRuntime(process.execPath, [local("./runtime-fixture.mjs"), resolve(raw)], spectrumFormat, emit),
});

function peer(port, route) {
    const socket = new WebSocket(`ws://127.0.0.1:${port}${route}`);
    socket.binaryType = "arraybuffer";
    const messages = [];
    socket.addEventListener("message", ({ data }) => messages.push(typeof data === "string" ? JSON.parse(data) : data));
    return {
        send(message) { socket.send(JSON.stringify(message)); },
        close() { socket.close(); },
        async find(predicate) {
            for (let i = 0; i < 80; ++i) {
                const match = messages.findIndex(predicate);
                if (match >= 0) return messages.splice(match, 1)[0];
                await delay(25);
            }
            throw new Error(`${route} did not receive the expected state`);
        },
    };
}

const snapshot = (controller, test) => controller.find((message) => message.type === "snapshot" && test(message));
let nextControlId = 0;
async function sendGimbal(gimbal, action, values = {}) {
    const requestId = (++nextControlId).toString(16).padStart(16, "0");
    gimbal.send({ type: "control", requestId, action, values });
    return gimbal.find((message) => message.type === "gimbalResult" && message.requestId === requestId);
}

function rejectedUpgrade(port, route) {
    return new Promise((resolve, reject) => {
        const socket = new TestSocket(`ws://127.0.0.1:${port}${route}`, { handshakeTimeout: 2000 });
        socket.once("unexpected-response", (_request, response) => {
            response.resume();
            resolve(response.statusCode);
        });
        socket.once("error", reject);
        socket.once("open", () => { socket.close(); reject(new Error("Cross-device upgrade unexpectedly succeeded")); });
    });
}
try {
    const { total, temperature: temperaturePort, gimbal: gimbalPort, spectrum, laser: laserPort } = app.ports;
    assert.equal(new Set(Object.values(app.ports)).size, 5);
    const totalUrl = `http://127.0.0.1:${total}/`;
    assert.match(await (await fetch(totalUrl)).text(), /总控/);
    const temperatureHtml = await (await fetch(`http://127.0.0.1:${temperaturePort}/`)).text();
    const gimbalHtml = await (await fetch(`http://127.0.0.1:${gimbalPort}/`)).text();
    const laserHtml = await (await fetch(`http://127.0.0.1:${laserPort}/`)).text();
    assert.match(temperatureHtml, /业贤温控/);
    assert.doesNotMatch(temperatureHtml, /铭辰转台/);
    assert.match(gimbalHtml, /铭辰转台/);
    assert.doesNotMatch(gimbalHtml, /业贤温控/);
    assert.match(laserHtml, /镭晟激光/);
    for (const label of ["前往转台角", "前往世界角", "应用标定", "水平扇扫", "俯仰扇扫", "水平循环", "立即停止"])
        assert(gimbalHtml.includes(label), label);
    assert.equal((await fetch(`http://127.0.0.1:${temperaturePort}/gimbal`)).status, 404);
    assert.equal((await fetch(`http://127.0.0.1:${gimbalPort}/app.js`)).status, 404);
    assert.equal(await rejectedUpgrade(temperaturePort, "/gimbal"), 404);
    assert.equal(await rejectedUpgrade(gimbalPort, "/temperature"), 404);
    assert.equal(await rejectedUpgrade(temperaturePort, "/laser"), 404);
    assert.match(await (await fetch(`http://127.0.0.1:${spectrum}/`)).text(), /径向风与 CNR/);
    const wasm = await fetch(`http://127.0.0.1:${spectrum}/build/cdl5.wasm`);
    assert.equal(wasm.headers.get("content-type"), "application/wasm");
    await WebAssembly.compileStreaming(wasm);
    assert.equal((await fetch(`http://127.0.0.1:${spectrum}/data/capture.json`)).status, 404);
    const charts = await readFile(asset("http/charts/vendor/echarts.common.min.js"));
    for (const port of [temperaturePort, gimbalPort, laserPort, spectrum]) {
        const response = await fetch(`http://127.0.0.1:${port}/vendor/echarts.common.min.js`);
        assert.equal(response.status, 200);
        assert.deepEqual(Buffer.from(await response.arrayBuffer()), charts);
    }

    let controller = peer(total, "/control");
    const first = await snapshot(controller, ({ devices, tasks }) => devices.length === 4 && devices.every(({ phase }) => phase === "offline") &&
        tasks.length === 3 && tasks.every(({ ready }) => ready));
    assert.deepEqual(first.devices.map(({ id, port, path }) => [id, port, path]),
        [["gimbal", gimbalPort, "/"], ["cdl5", spectrum, "/"], ["temperature", temperaturePort, "/"], ["laser", laserPort, "/"]]);
    const [fixed, cycle, snake] = first.tasks;
    assert.deepEqual(first.tasks.map(({ id, kind }) => [id, kind]), [["fixed", "fixed"], ["cycle", "cycle"], ["snake", "snake"]]);
    assert(first.tasks.every(({ blocked, running, port }) => !running && port === total && blocked.includes("连接转台")));
    for (const task of first.tasks) {
        const taskUrl = `http://127.0.0.1:${task.port}${task.path}`;
        const response = await fetch(taskUrl);
        assert.equal(response.status, 200);
        const html = await response.text();
        assert.match(html, /设备绑定/);
        assert.doesNotMatch(html, /应用设置/);
    }
    assert.equal((await fetch(`http://127.0.0.1:${gimbalPort}${snake.path}`)).status, 404);
    assert.equal((await fetch(`http://127.0.0.1:${total}/task-settings.js`)).status, 200);
    const binding = { gimbal: "gimbal", cards: ["cdl5"] };
    const settings = { azimuths: [25, 100, 190, 280], elevation: 37, accumSec: 1, settleSec: 2, panSpeed: 10, tiltSpeed: 10 };
    controller.send({ type: "startTask", id: cycle.id, binding, settings });
    assert.match((await controller.find(({ type }) => type === "error")).message, /连接转台和采集卡/);
    const capture = peer(spectrum, "/control");
    await capture.find(({ type }) => type === "state");
    capture.send({ type: "start" });
    assert.equal((await capture.find(({ type }) => type === "error")).message, "请在总控连接采集卡");
    const laser = peer(laserPort, "/laser");
    const off = await laser.find(({ type }) => type === "snapshot");
    assert.equal(off.state.phase, "offline");
    laser.send({ type: "stop" });
    assert.equal((await laser.find(({ type }) => type === "error")).message, "请在总控连接激光");
    const gimbal = peer(gimbalPort, "/gimbal");
    const waiting = await gimbal.find(({ type, control }) => (type === "snapshot" || type === "controlState") &&
        control.phase === "offline" && control.mounting !== null);
    assert.deepEqual(waiting.control.mounting, { azimuth: 0, elevation: 0, roll: 0 });
    assert.equal((await sendGimbal(gimbal, "rotatePan", { speed: 2.5 })).ok, false);
    const mounting = { azimuth: 17.03, elevation: -2.5, roll: 0.1 };
    assert((await sendGimbal(gimbal, "mount", mounting)).ok);
    assert.deepEqual((await gimbal.find(({ type, control }) =>
        type === "controlState" && control.mounting?.azimuth === mounting.azimuth)).control.mounting, mounting);
    for (const device of ["gimbal", "cdl5", "temperature", "laser"]) controller.send({ type: "connect", device });
    await snapshot(controller, ({ devices }) => devices.every(({ phase }) => phase === "online"));
    const laserState = await laser.find(({ type, phase }) => type === "state" && phase === "online");
    assert.deepEqual(laserState.widths, [{ index: 4, ns: 200 }]);
    assert.equal(laserState.reports.emission, 0);
    assert.equal((await laser.find(({ type }) => type === "sample")).values.laserTemperature, 24.5);
    const draft = { type: "emit", widthIndex: 4, frequencyKhz: 8, powerPercent: 1 };
    laser.send({ ...draft, frequencyKhz: 9 });
    assert.equal((await laser.find(({ type }) => type === "error")).message, "激光命令或数值无效");
    for (const command of [draft, { type: "stop" }, { type: "mode", internal: false }, { type: "refreshWidths" }]) {
        laser.send(command);
        const { message } = await laser.find(({ type, message }) => type === "log" && message.startsWith("{"));
        assert.deepEqual(JSON.parse(message), command);
    }
    const laserReload = peer(laserPort, "/laser");
    assert.equal((await laserReload.find(({ type }) => type === "snapshot")).state.reports.emission, 0);
    laserReload.close();
    const temperature = peer(temperaturePort, "/temperature");
    await temperature.find(({ type, state }) => type === "snapshot" && state.reports.SYSSN === "FIXTURE-232");
    await gimbal.find(({ type, control }) => type === "controlState" && control.phase === "online");
    await gimbal.find(({ type, values }) => type === "sample" && values.pan === 160.03 && values.azimuth === 161.03);
    for (const [action, values] of [
        ["moveMechanical", { pan: 180.53, tilt: 5, panSpeed: 0.5, tiltSpeed: 2 }],
        ["moveWorld", { azimuth: 180.03, elevation: -5, panSpeed: 0.5, tiltSpeed: 2 }],
        ["rotatePan", { speed: 0.5 }],
        ["scanPan", { from: 350, to: 10, speed: 0.5 }],
        ["scanTilt", { from: 5, to: 35, speed: 2 }],
        ["stop", {}],
    ]) {
        const result = await sendGimbal(gimbal, action, values);
        assert(result.ok, result.message);
        assert.equal(result.action, action);
        assert.deepEqual(result.values, values);
    }

    let taskPage = peer(cycle.port, `${cycle.path}/updates`);
    const initial = await taskPage.find(({ task }) => task?.id === cycle.id && !task.running);
    assert(!Object.hasOwn(initial.task, "binding") && !Object.hasOwn(initial.task, "settings"));
    assert.deepEqual(initial.devices.map(({ id, phase }) => [id, phase]), [["gimbal", "online"], ["cdl5", "online"]]);
    const frames = peer(spectrum, "/spectra");
    taskPage.send({ type: "start", binding: { ...binding, cards: [] }, settings });
    assert.match((await taskPage.find(({ type }) => type === "error")).message, /选择转台和采集卡/);
    taskPage.send({ type: "start", binding: { ...binding, cards: ["laser"] }, settings });
    assert.match((await taskPage.find(({ type }) => type === "error")).message, /设备绑定无效/);
    taskPage.send({ type: "preview", binding, settings });
    const preview = await taskPage.find(({ task }) => task?.preview?.length === 4 && !task.running);
    assert(!Object.hasOwn(preview.task, "binding") && !Object.hasOwn(preview.task, "settings"));
    controller.send({ type: "startTask", id: cycle.id, binding });
    assert.match((await controller.find(({ type }) => type === "error")).message, /波束或采集参数无效/);
    controller.send({ type: "startTask", id: cycle.id, binding, settings: { ...settings, elevation: 181 } });
    const rejected = await snapshot(controller, ({ logs }) => logs.some(({ message }) => message.includes("环形四轴 · 设备或波束未准备好")));
    assert.equal(rejected.tasks.find(({ id }) => id === cycle.id).running, false);
    await snapshot(controller, ({ tasks }) => tasks.some(({ id, blocked }) => id === cycle.id && blocked === ""));
    controller.send({ type: "startTask", id: cycle.id, binding, settings });
    await taskPage.find(({ task }) => task?.running);
    await gimbal.find(({ type, control }) => type === "controlState" && control.holder === "环形四轴");
    assert.equal((await sendGimbal(gimbal, "stop")).ok, false);
    capture.send({ type: "start" });
    assert.match((await capture.find(({ type }) => type === "error")).message, /环形四轴占用/);
    capture.send({ type: "stop" });
    assert.match((await capture.find(({ type }) => type === "error")).message, /请在任务页结束任务/);
    taskPage.send({ type: "start", binding, settings });
    assert.equal((await taskPage.find(({ type }) => type === "error")).message, "任务正在运行");
    const decoded = format.decodeSpectrum(await frames.find((message) => message instanceof ArrayBuffer));
    assert.deepEqual(decoded.header.pose, { azimuthDeg: settings.azimuths[0], elevationDeg: settings.elevation });
    assert.equal(decoded.header.sync, true);
    assert.equal(decoded.header.frameSeq, 0n);
    assert.deepEqual(new Uint8Array(decoded.payload), expected);

    taskPage.close();
    controller.close();
    await delay(500);
    taskPage = peer(cycle.port, `${cycle.path}/updates`);
    const resumed = await taskPage.find(({ task }) => task?.running && task.delivered >= 3);
    assert(!Object.hasOwn(resumed.task, "binding") && !Object.hasOwn(resumed.task, "settings"));
    controller = peer(total, "/control");
    await snapshot(controller, ({ tasks }) => tasks.some(({ id, running }) => id === cycle.id && running));
    controller.send({ type: "stopTask", id: cycle.id });
    await taskPage.find(({ task }) => task && !task.running && task.delivered >= 3);
    await gimbal.find(({ type, control }) => type === "controlState" && control.phase === "online" && !control.holder);
    const stopped = await snapshot(controller, ({ tasks }) => tasks.length === 3 &&
        tasks.some(({ id, running, blocked }) => id === cycle.id && !running && blocked === ""));
    assert.deepEqual(stopped.tasks.map(({ id, port }) => [id, port]), first.tasks.map(({ id, port }) => [id, port]));
    capture.send({ type: "start" });
    await capture.find(({ type, phase }) => type === "state" && phase === "capturing");
    capture.send({ type: "stop" });
    await capture.find(({ type, phase }) => type === "state" && phase === "idle");
    capture.close();
    const unbound = peer(fixed.port, `${fixed.path}/updates`);
    assert(!Object.hasOwn((await unbound.find(({ task }) => task?.ready)).task, "binding"));
    unbound.close();

    taskPage.close();
    taskPage = peer(cycle.port, `${cycle.path}/updates`);
    await taskPage.find(({ task }) => task?.ready && !task.running);
    taskPage.send({ type: "start", binding });
    assert.match((await taskPage.find(({ type }) => type === "error")).message, /波束或采集参数无效/);
    taskPage.send({ type: "start", binding, settings });
    await taskPage.find(({ task }) => task?.running);
    taskPage.send({ type: "stop" });
    await taskPage.find(({ task, devices }) => task && !task.running && devices.every(({ holder }) => !holder));
    assert.equal((await fetch(`http://127.0.0.1:${cycle.port}${cycle.path}`)).status, 200);

    for (const device of ["temperature", "gimbal", "cdl5", "laser"]) controller.send({ type: "disconnect", device });
    await snapshot(controller, ({ tasks, devices }) => tasks.length === 3 && devices.every(({ phase }) => phase === "offline"));
    await laser.find(({ type, phase }) => type === "state" && phase === "offline");
    console.log("PASS: device connections, same-origin task pages, request-scoped settings, start/stop, reconnect, and raw V5");
} finally {
    await app.close();
}
