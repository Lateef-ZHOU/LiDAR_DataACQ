import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { resolve } from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";
import { setTimeout as delay } from "node:timers/promises";
import { WebSocket as TestSocket } from "ws";
import { workbench } from "../serve.mjs";
import { startRuntime } from "../runtime.mjs";

const root = process.argv[2];
if (!root) throw new Error("Usage: node tests/lifecycle.mjs ASSETS_ROOT");
const asset = (file) => pathToFileURL(resolve(root, file));
const format = await import(asset("Cdl5WasmValidation/spectrum-frame.mjs"));
const { createChartServer } = await import(asset("WebChartPrototype/chart-server.mjs"));
const raw = fileURLToPath(asset("Cdl5WasmValidation/fixtures/cdl5-real-frame.bin"));
const expected = format.packV5(await readFile(raw));
const local = (file) => fileURLToPath(new URL(file, import.meta.url));
const app = await workbench({ host: "127.0.0.1", ports: { total: 0, temperature: 0, gimbal: 0, spectrum: 0 },
    chartServer: createChartServer(true, true), temperatureProgram: process.execPath, serial: local("./temperature-fixture.cjs"),
    createRuntime: (emit) => startRuntime(process.execPath, [local("./runtime-fixture.mjs"), raw], format, emit),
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
    const { total, temperature: temperaturePort, gimbal: gimbalPort, spectrum } = app.ports;
    assert.equal(new Set(Object.values(app.ports)).size, 4);
    const totalUrl = `http://127.0.0.1:${total}/`;
    assert.match(await (await fetch(totalUrl)).text(), /总控/);
    const temperatureHtml = await (await fetch(`http://127.0.0.1:${temperaturePort}/`)).text();
    const gimbalHtml = await (await fetch(`http://127.0.0.1:${gimbalPort}/`)).text();
    assert.match(temperatureHtml, /业贤温控/);
    assert.doesNotMatch(temperatureHtml, /铭辰转台/);
    assert.match(gimbalHtml, /铭辰转台/);
    assert.doesNotMatch(gimbalHtml, /业贤温控/);
    assert.equal((await fetch(`http://127.0.0.1:${temperaturePort}/gimbal`)).status, 404);
    assert.equal((await fetch(`http://127.0.0.1:${gimbalPort}/app.js`)).status, 404);
    assert.equal(await rejectedUpgrade(temperaturePort, "/gimbal"), 404);
    assert.equal(await rejectedUpgrade(gimbalPort, "/temperature"), 404);
    assert.equal((await fetch(`http://127.0.0.1:${spectrum}/`)).status, 200);

    let controller = peer(total, "/control");
    const first = await snapshot(controller, ({ devices }) => devices.length === 3 && devices.every(({ phase }) => phase === "offline"));
    assert.deepEqual(first.devices.map(({ id, port, path }) => [id, port, path]),
        [["gimbal", gimbalPort, "/"], ["cdl5", spectrum, "/"], ["temperature", temperaturePort, "/"]]);
    for (const device of ["gimbal", "cdl5", "temperature"]) controller.send({ type: "connect", device });
    await snapshot(controller, ({ devices }) => devices.every(({ phase }) => phase === "online"));
    const temperature = peer(temperaturePort, "/temperature");
    await temperature.find(({ type, state }) => type === "snapshot" && state.reports.SYSSN === "FIXTURE-232");
    const gimbal = peer(gimbalPort, "/gimbal");
    await gimbal.find(({ type, samples }) => type === "snapshot" && samples.at(-1)?.values.pan === 160.03);

    controller.send({ type: "createTask", kind: "cycle" });
    controller.send({ type: "createTask", kind: "snake" });
    const { tasks } = await snapshot(controller, ({ tasks }) => tasks.length === 2);
    const cycle = tasks.find(({ kind }) => kind === "cycle");
    const snake = tasks.find(({ kind }) => kind === "snake");
    assert.equal(new Set([cycle.port, snake.port, ...Object.values(app.ports)]).size, 6);
    assert.match(await (await fetch(`http://127.0.0.1:${cycle.port}${cycle.path}`)).text(), /开始任务/);
    assert.equal((await fetch(`http://127.0.0.1:${cycle.port}${snake.path}`)).status, 404);
    let taskPage = peer(cycle.port, `${cycle.path}/updates`);
    await taskPage.find(({ task }) => task.id === cycle.id && !task.running);
    const frames = peer(spectrum, "/spectra");
    const settings = { azimuths: [10, 100, 190, 280], elevation: 30, accumSec: 1, settleSec: 2, panSpeed: 10, tiltSpeed: 10 };
    taskPage.send({ type: "preview", settings });
    await taskPage.find(({ task }) => task.preview?.length === 4 && !task.running);
    taskPage.send({ type: "start", settings });
    await taskPage.find(({ task }) => task.running);
    const decoded = format.decodeSpectrum(await frames.find((message) => message instanceof ArrayBuffer));
    assert.deepEqual(decoded.header.pose, { azimuthDeg: 10, elevationDeg: 30 });
    assert.deepEqual(new Uint8Array(decoded.payload), expected);

    taskPage.close();
    controller.close();
    await delay(500);
    taskPage = peer(cycle.port, `${cycle.path}/updates`);
    await taskPage.find(({ task }) => task.running && task.delivered >= 3);
    controller = peer(total, "/control");
    await snapshot(controller, ({ tasks }) => tasks.some(({ id, running }) => id === cycle.id && running));
    controller.send({ type: "destroyTask", id: cycle.id });
    await snapshot(controller, ({ tasks }) => tasks.length === 1 && tasks[0].id === snake.id);
    await delay(50);
    await assert.rejects(fetch(`http://127.0.0.1:${cycle.port}${cycle.path}`, { signal: AbortSignal.timeout(500) }));
    assert.equal((await fetch(`http://127.0.0.1:${snake.port}${snake.path}`)).status, 200);

    controller.send({ type: "destroyTask", id: snake.id });
    for (const device of ["temperature", "gimbal", "cdl5"]) controller.send({ type: "disconnect", device });
    await snapshot(controller, ({ tasks, devices }) => tasks.length === 0 && devices.every(({ phase }) => phase === "offline"));
    console.log("PASS: device connections, task ports, reconnect persistence, raw V5, and destruction");
} finally {
    await app.close();
}
