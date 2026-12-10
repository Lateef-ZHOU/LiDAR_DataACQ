import assert from "node:assert/strict";
import { readFile, writeFile } from "node:fs/promises";
import { createRequire } from "node:module";
import { join, resolve } from "node:path";
import { createInterface } from "node:readline";
import { setTimeout as delay } from "node:timers/promises";
import { pathToFileURL } from "node:url";

const [folder, edge, playwright, replayAssets] = process.argv.slice(2);
const { chromium } = createRequire(import.meta.url)(playwright);
const replay = replayAssets ? await startReplay(replayAssets) : undefined;
const host = replay ? "127.0.0.1" : "192.168.1.11";
const totalPort = String(replay?.app.ports.total ?? 8780);
const spectrumPort = String(replay?.app.ports.spectrum ?? 8769);
const home = `http://${host}:${totalPort}/`;
const totalRoute = `${totalPort}/control`;
const captureRoute = `${spectrumPort}/control`;
const spectraRoute = `${spectrumPort}/spectra`;
const report = { actions: [], blocked: [], frames: [], phases: [], controls: [], pageErrors: [],
    assets: [], board: {}, record: false, rawSpectrumSaved: false };
const waiters = new Map();
const input = replay ? undefined : createInterface({ input: process.stdin });
input?.on("line", line => {
    const value = JSON.parse(line);
    waiters.get(value.phase)?.(value);
});
const emit = (event, data = {}) => console.log(JSON.stringify({ event, ...data }));
let browser;
let root;
let chart;
let row;
let total;
let capture;
let requested;
let captureBackend;
let firstFrame;

async function startReplay(root) {
    const asset = (path) => pathToFileURL(resolve(root, path));
    const { workbench } = await import("../serve.mjs");
    const { createChartServer } = await import(asset("WebChartPrototype/chart-server.mjs"));
    const { packV5, encodeSpectrum } = await import(asset("Cdl5WasmValidation/spectrum-frame.mjs"));
    const spectrum = packV5(await readFile(asset("Cdl5WasmValidation/fixtures/cdl5-real-frame.bin")));
    const sessionId = Buffer.from("9d6c1e360d4743ba8914a83ca347e016", "hex");
    const commands = [];
    let timer;
    let frames = 0;
    const app = await workbench({
        host: "127.0.0.1", ports: { total: 0, temperature: 0, gimbal: 0, spectrum: 0 },
        chartServer: createChartServer(true, true),
        createRuntime(emit) {
            const phase = (phase, failure) => emit({ type: "captureState", phase, failure });
            const device = (phase, holder = null) => emit({ type: "device", device: "cdl5", phase, holder });
            phase("fault", "请在总控连接采集卡");
            return {
                send(command) {
                    commands.push(command.type);
                    switch (command.type) {
                    case "connect":
                        device("online");
                        phase("idle");
                        break;
                    case "capture":
                        device("online", "单卡采集");
                        phase("capturing");
                        timer = setInterval(() => {
                            emit({ type: "frame", packet: encodeSpectrum({ sessionId, frameSeq: BigInt(frames++),
                                frameTimeMs: BigInt(Date.now()), accumSec: 1, pose: null, sync: false }, spectrum) });
                        }, 1000);
                        break;
                    case "stopCapture":
                        clearInterval(timer);
                        device("online");
                        phase("idle");
                        break;
                    case "disconnect":
                        device("offline");
                        phase("fault", "请在总控连接采集卡");
                        break;
                    default: throw new Error(`Unexpected replay command: ${command.type}`);
                    }
                },
                close() { clearInterval(timer); emit({ type: "runtimeClosed", code: 0 }); },
            };
        },
    });
    return { app, commands, frames: () => frames };
}

function decode(bytes) {
    const result = { bytes: bytes.length, receivedAt: Date.now(), complete: false };
    if (bytes.length < 64) return result;
    Object.assign(result, {
        magic: bytes.toString("ascii", 0, 4),
        version: bytes.readUInt16LE(4),
        headerBytes: bytes.readUInt16LE(6),
        sessionId: bytes.toString("hex", 8, 24),
        frameSeq: String(bytes.readBigUInt64LE(24)),
        frameTimeMs: String(bytes.readBigInt64LE(32)),
        accumSec: bytes.readUInt16LE(56),
        flags: bytes.readUInt16LE(58),
        payloadBytes: bytes.readUInt32LE(60),
    });
    result.complete = result.bytes === 921664 && result.magic === "CDSP" &&
        result.version === 1 && result.headerBytes === 64 && result.payloadBytes === 921600 &&
        result.headerBytes + result.payloadBytes === result.bytes && result.accumSec === 1 &&
        (result.flags & ~3) === 0 && /[1-9a-f]/.test(result.sessionId);
    if (result.complete) Object.assign(result, { channels: 4, gates: 240, bins: 240 });
    return result;
}

const command = kind => report.actions.find(action => action.type === kind);
const cdl5 = () => total?.devices.find(item => item.id === "cdl5");
async function until(test, label, timeout = 9500) {
    const limit = Date.now() + timeout;
    do {
        const result = await test();
        if (result) return result;
        await delay(60);
    } while (Date.now() < limit);
    throw new Error("Timed out: " + label);
}

function safe() {
    assert.equal(total?.tasks.length, 0, "A task exists");
    assert.equal(total.devices.length, 3);
    assert(total.devices.filter(item => item.id !== "cdl5").every(item => item.phase === "offline" && item.holder == null),
        "Temperature or gimbal is in use");
}

async function board(phase) {
    if (replay) return;
    const reply = await new Promise(resolve => {
        const timer = setTimeout(() => resolve({ error: "Board observation timed out" }), 9000);
        waiters.set(phase, value => { clearTimeout(timer); resolve(value); });
        emit("board", { phase });
    }).finally(() => waiters.delete(phase));
    assert(!reply.error, reply.error);
    report.board[phase] = reply.result;
}

async function click(kind, button) {
    requested = kind;
    try {
        await button.click({ timeout: 4500 });
        return await until(() => command(kind), "forward " + kind, 1900);
    } finally {
        requested = undefined;
    }
}

function stopOnce(reason) {
    if (!command("start") || command("stop")) return;
    assert(captureBackend, "No capture control socket for STOP");
    const message = { type: "stop" };
    captureBackend.send(JSON.stringify(message));
    const record = { ...message, key: captureRoute, sentAt: Date.now(), reason };
    report.actions.push(record);
    emit("action", record);
}

async function waitIdle() {
    await until(async () => capture?.phase === "idle" && cdl5()?.holder == null &&
        (await chart.locator("#capture-state").innerText()) === "空闲", "capture stopped and ownership released", 12500);
    report.stopped = { capture, text: await chart.locator("#capture-state").innerText(), holder: cdl5()?.holder };
}

async function disconnect() {
    if (!command("connect") || command("disconnect")) return;
    safe();
    if (cdl5()?.phase !== "offline") {
        assert(cdl5()?.holder == null && !["capturing", "starting", "stopping"].includes(capture?.phase),
            "CDL5 still busy");
        await click("disconnect", row.getByRole("button", { name: "断开", exact: true }));
    }
    await until(async () => cdl5()?.phase === "offline" &&
        (await row.locator(".subtext").innerText()) === "未连接" &&
        capture?.failure?.includes("请在总控连接采集卡"), "CDL5 disconnected");
    assert((await chart.locator("#capture-state").innerText()).includes("请在总控连接采集卡"));
}

try {
    browser = await chromium.launch({ executablePath: edge, headless: true, args: ["--no-proxy-server"] });
    const context = await browser.newContext({ viewport: { width: 1440, height: 990 } });
    report.edge = await browser.version();
    context.on("response", response => {
        const url = new URL(response.url());
        if (url.port === spectrumPort && ["/worker.mjs", "/build/cdl5.mjs", "/build/cdl5.wasm"].includes(url.pathname))
            report.assets.push({ path: url.pathname, status: response.status() });
    });
    await context.addInitScript(() => {
        const observation = window.__singleCardProof = {
            workers: [], workerReady: false, workerResults: [], workerErrors: [],
            spectraOpen: false, spectrumDraw: null,
        };
        const NativeWorker = window.Worker;
        window.Worker = class extends NativeWorker {
            constructor(url, options) {
                super(url, options);
                observation.workers.push(new URL(url, document.baseURI).pathname);
                this.addEventListener("message", ({ data }) => {
                    if (data.ready) observation.workerReady = true;
                    if (data.error) observation.workerErrors.push(String(data.error));
                    if (data.header && data.spectrum) observation.workerResults.push({
                        sessionId: data.header.sessionId,
                        frameSeq: String(data.header.frameSeq),
                        spectrumSections: data.spectrum.parts.map(part => part.byteLength),
                        radialBytes: data.values?.byteLength,
                    });
                });
            }
        };
        const NativeSocket = window.WebSocket;
        window.WebSocket = class extends NativeSocket {
            constructor(url, protocols) {
                if (protocols === undefined) super(url);
                else super(url, protocols);
                if (new URL(url, location.href).pathname !== "/spectra") return;
                this.addEventListener("open", () => { observation.spectraOpen = true; });
                this.addEventListener("close", () => { observation.spectraOpen = false; });
            }
        };
        const seen = new WeakSet();
        const getContext = HTMLCanvasElement.prototype.getContext;
        HTMLCanvasElement.prototype.getContext = function (type, ...args) {
            const gl = getContext.call(this, type, ...args);
            if (!gl || !["webgl", "webgl2", "experimental-webgl"].includes(type) || seen.has(gl)) return gl;
            seen.add(gl);
            for (const [method, countIndex] of [["drawElements", 1], ["drawArrays", 2]]) {
                const draw = gl[method].bind(gl);
                gl[method] = (...params) => {
                    const result = draw(...params);
                    const frame = observation.workerResults.at(-1);
                    if (frame && this.matches("#spectrum .spectrum-canvas")
                        && params[0] === gl.TRIANGLES && params[countIndex] > 0) {
                        observation.spectrumDraw = { sessionId: frame.sessionId, frameSeq: frame.frameSeq,
                            method, count: params[countIndex], at: Date.now() };
                    }
                    return result;
                };
            }
            return gl;
        };
    });
    await context.routeWebSocket("**/*", route => {
        const address = new URL(route.url());
        const key = address.port + address.pathname;
        const backend = route.connectToServer();
        if (address.hostname === host && key === captureRoute) captureBackend = backend;
        route.onMessage(data => {
            let incoming;
            try { incoming = JSON.parse(String(data)); } catch {}
            const kind = incoming?.type;
            const totalCommand = key === totalRoute && ["connect", "disconnect"].includes(kind) &&
                incoming.device === "cdl5" && Object.keys(incoming).length === 2 && requested === kind;
            const spectrumCommand = key === captureRoute && kind === "start" &&
                Object.keys(incoming).length === 1 && requested === "start";
            if (address.hostname !== host || command(kind) || (!totalCommand && !spectrumCommand)) {
                report.blocked.push({ key, kind });
                return;
            }
            try {
                safe();
                if (kind === "connect") assert.equal(cdl5()?.phase, "offline");
                if (kind === "start") assert(command("connect") && cdl5()?.phase === "online" &&
                    cdl5()?.holder == null && capture?.phase === "idle");
                if (kind === "disconnect") assert(command("connect") && cdl5()?.phase === "online" &&
                    cdl5()?.holder == null && !["capturing", "starting", "stopping"].includes(capture?.phase));
            } catch (error) {
                report.blocked.push({ key, kind, reason: error.message });
                return;
            }
            const record = { ...incoming, sentAt: Date.now(), key };
            report.actions.push(record);
            backend.send(data);
            emit("action", record);
        });
        backend.onMessage(data => {
            if (key === spectraRoute) {
                const bytes = typeof data === "string" ? Buffer.alloc(0) : Buffer.from(data);
                const frame = decode(bytes);
                report.frames.push(frame);
                if (frame.complete && command("start") && !firstFrame) {
                    firstFrame = frame;
                    // Use the existing page control connection before forwarding the frame to the page.
                    stopOnce("first-complete-frame");
                }
                route.send(data);
                emit("frame", frame);
                return;
            }
            try {
                const value = JSON.parse(String(data));
                if (key === totalRoute && value.type === "snapshot") {
                    total = value;
                    report.phases.push({ time: Date.now(), devices: value.devices, tasksCount: value.tasks.length });
                }
                if (key === captureRoute) {
                    report.controls.push({ at: Date.now(), ...value });
                    if (value.type === "state") capture = value;
                }
            } catch {}
            route.send(data);
        });
    });

    root = await context.newPage();
    root.on("pageerror", error => report.pageErrors.push(String(error)));
    assert.equal((await root.goto(home, { waitUntil: "domcontentloaded", timeout: 7500 })).status(), 200);
    await root.getByText("总控已连接", { exact: true }).waitFor({ timeout: 7000 });
    await until(() => total?.devices.length === 3, "workbench snapshot");
    safe();
    assert(total.devices.every(item => item.phase === "offline" && item.holder == null));
    row = root.locator("#devices li").filter({ has: root.getByText("国实 CDL5", { exact: true }) });
    [chart] = await Promise.all([
        context.waitForEvent("page", { timeout: 7500 }),
        row.getByRole("link", { name: "打开设备页", exact: true }).click({ timeout: 4000 }),
    ]);
    chart.on("pageerror", error => report.pageErrors.push(String(error)));
    await chart.waitForLoadState("domcontentloaded", { timeout: 7500 });
    assert.equal(new URL(chart.url()).port, spectrumPort);
    await until(() => capture?.failure?.includes("请在总控连接采集卡"), "CDL5 offline page state");
    report.initial = { capture, devices: total.devices, tasks: total.tasks };
    await click("connect", row.getByRole("button", { name: "连接", exact: true }));
    await until(async () => cdl5()?.phase === "online" && (await row.locator(".subtext").innerText()) === "已连接" &&
        capture?.phase === "idle" && (await chart.locator("#capture-state").innerText()) === "空闲", "CDL5 connected idle");
    report.connected = { state: capture, phase: cdl5().phase };
    await board("connected");
    report.ready = await until(async () => {
        const data = await chart.evaluate(() => ({
            observation: window.__singleCardProof,
            graphics: document.querySelector("#graphics-status").textContent,
            playback: document.querySelector("#playback-status").textContent,
        }));
        return data.observation.workerReady && data.observation.spectraOpen && data.graphics.includes("WebGL 2") &&
            data.playback.includes("等待谱流") ? data : null;
    }, "WebGL, Worker/WASM and spectra subscriber", 14000);
    assert(report.ready.observation.workers.includes("/worker.mjs"));
    assert.equal(report.frames.length, 0);
    assert.deepEqual(report.pageErrors, []);
    await click("start", chart.getByRole("button", { name: "开始采集", exact: true }));
    const first = await until(() => firstFrame, "first complete CDSP frame", 5700);
    assert.equal(command("stop")?.reason, "first-complete-frame", "STOP was not sent on first complete frame");
    report.stopFromFirstFrameMs = command("stop").sentAt - first.receivedAt;
    await waitIdle();
    await board("stopped");
    report.draw = await until(async () => {
        const seen = await chart.evaluate(() => ({
            observation: window.__singleCardProof,
            playback: document.querySelector("#playback-status").textContent,
            capture: document.querySelector("#capture-state").textContent,
            notice: document.querySelector("#notice").hidden ? null : document.querySelector("#notice").textContent,
            surface: [...document.querySelectorAll("#spectrum canvas")].map(canvas => ({
                width: canvas.width, height: canvas.height,
                visible: canvas.getBoundingClientRect().width > 0 && canvas.getBoundingClientRect().height > 0,
            })),
        }));
        const processed = seen.observation.workerResults.some(result => result.frameSeq === first.frameSeq &&
            result.sessionId === first.sessionId && result.radialBytes === 15360 &&
            result.spectrumSections.join(",") === "230400,172800");
        const drawn = seen.observation.spectrumDraw;
        return processed && drawn?.frameSeq === first.frameSeq && drawn.sessionId === first.sessionId &&
            seen.playback.includes(`帧序 ${first.frameSeq}`) &&
            seen.surface.some(canvas => canvas.visible && canvas.width > 100 && canvas.height > 100) ? seen : null;
    }, "matching Worker/WASM result and WebGL spectrum draw", 20000);
    assert.equal(report.draw.notice, null);
    assert.deepEqual(report.draw.observation.workerErrors, []);
    assert.deepEqual(report.pageErrors, []);
    await chart.screenshot({ path: join(folder, "edge-spectrum.png"), timeout: 7000 });
    emit("draw", { state: report.draw.playback, surface: report.draw.surface });
} catch (error) {
    report.error = String(error.stack ?? error);
    emit("error", { message: error.message });
} finally {
    if (command("connect") && chart) {
        try {
            if (command("start") && !command("stop")) stopOnce("cleanup");
            if (command("start") && ["capturing", "starting", "stopping"].includes(capture?.phase)) await waitIdle();
            await disconnect();
        } catch (error) { report.cleanupError = String(error.stack ?? error); }
    }
    try {
        if (total) {
            safe();
            assert(total.devices.every(item => item.phase === "offline" && item.holder == null));
            report.final = { capture, devices: total.devices, tasks: total.tasks };
        }
        await board("final");
    } catch (error) { report.finalError = String(error.stack ?? error); }
    report.completeFrames = report.frames.filter(frame => frame.complete).length;
    if (replay) report.replay = { commands: replay.commands, framesSent: replay.frames() };
    report.passed = !report.error && !report.cleanupError && !report.finalError && !report.blocked.length &&
        report.actions.map(action => action.type).join(",") === "connect,start,stop,disconnect" &&
        report.frames.length === 1 && report.completeFrames === 1 && Boolean(report.draw) &&
        (!replay || (report.replay.commands.join(",") === "connect,capture,stopCapture,disconnect" && report.replay.framesSent === 1));
    if (browser) await browser.close();
    input?.close();
    await replay?.app.close();
    await writeFile(join(folder, "result.json"), JSON.stringify(report, null, 2) + "\n");
    emit("summary", { passed: report.passed, completeFrames: report.completeFrames, frames: report.frames.length,
        stopFromFirstFrameMs: report.stopFromFirstFrameMs, error: report.error, cleanupError: report.cleanupError,
        finalError: report.finalError });
    if (!report.passed) process.exitCode = 1;
}
