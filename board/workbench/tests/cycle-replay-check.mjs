import assert from "node:assert/strict";
import { createRequire } from "node:module";
import { once } from "node:events";
import { resolve } from "node:path";
import { pathToFileURL } from "node:url";
import { captureCycle, readRecording, receiveCycle, serveReplay, spectrumFormat } from "./cycle-spectra.mjs";

const [root, playwrightEntry, executablePath] = process.argv.slice(2);
if (!root) throw new Error("用法 node cycle-replay-check.mjs 安装目录 [Playwright 入口] [浏览器 exe]");
const { WebSocketServer } = createRequire(pathToFileURL(resolve(root, "board/workbench/package.json")))("ws");
const format = await spectrumFormat(root);
const { rows, columns, points, channels, spacings } = format;
const sessionId = Buffer.from("913e530243174d8dbf29fd365f8ea5a8", "hex");
const start = 1797154710000;
const spectrum = new Float32Array(channels * points);
for (let slot = 0; slot < channels; ++slot) {
    for (let gate = 0; gate < rows; ++gate) {
        for (let bin = 0; bin < columns; ++bin) {
            const amplitude = gate ? 60 + gate / 2 : 0;
            const distance = bin - 68 - slot;
            spectrum[slot * points + gate * columns + bin] =
                100 + slot * 50 + amplitude * Math.exp(-distance * distance / 30);
        }
    }
}
function frame(index, overrides = {}) {
    return Buffer.from(format.encodeSpectrum({
        sessionId, frameSeq: BigInt(index), frameTimeMs: BigInt(start + index * 1000), accumSec: 1,
        pose: { azimuthDeg: 90 * (index % 4), elevationDeg: 30 }, sync: true, ...overrides,
    }, new Uint8Array(spectrum.buffer)));
}
// 从第三束接入，连续四束横跨两圈。
const firstSeq = 6;
const originals = Array.from({ length: 4 }, (_, i) => frame(firstSeq + i));

async function simulatedSource(frames, action) {
    const server = new WebSocketServer({ host: "127.0.0.1", port: 0, path: "/spectra" });
    await once(server, "listening");
    const sentByRecorder = [];
    server.on("connection", (socket) => {
        socket.on("error", () => {});
        socket.on("message", (message) => sentByRecorder.push(message));
        for (const bytes of frames) socket.send(bytes);
    });
    try {
        const result = await action("ws://127.0.0.1:" + server.address().port + "/spectra");
        assert.deepEqual(sentByRecorder, []);
        return result;
    } finally {
        for (const client of server.clients) client.terminate();
        await new Promise((done) => server.close(done));
    }
}

await simulatedSource([originals[0], originals[2]], async (url) => {
    await assert.rejects(receiveCycle(url, format), /帧序/);
});
await simulatedSource([originals[0], frame(firstSeq + 1, { sessionId: Buffer.alloc(16, 1) })], async (url) => {
    await assert.rejects(receiveCycle(url, format), /同一会话/);
});
for (let i = 0; i < originals.length; ++i) {
    const invalid = originals.with(i, frame(firstSeq + i, { sync: false }));
    await simulatedSource(invalid, (url) => assert.rejects(receiveCycle(url, format), /sync/));
}
console.log("帧序跳号、混入不同会话、任一束缺 sync 均被拒绝");
const directory = await simulatedSource(originals, (url) => captureCycle(url, format));
const saved = await readRecording(directory, format);
assert.deepEqual(saved.map(({bytes}) => bytes), originals);
console.log("四帧留存目录 " + directory);

const { chromium } = await import(playwrightEntry ? pathToFileURL(resolve(playwrightEntry)) : "playwright");
const replay = await serveReplay(root, directory);
let browser;
try {
    const wire = await receiveCycle(replay.spectrumUrl, format);
    assert.deepEqual(wire.map(({bytes}) => bytes), originals);
    console.log("回放 /spectra 的四条消息与留存前的原始字节一致");

    browser = await chromium.launch({ executablePath, headless: true, args: ["--enable-webgl"] });
    const page = await browser.newPage({ viewport: {width:1440,height:900} });
    const errors = [];
    page.on("pageerror", (failure) => errors.push(failure.message));
    await page.addInitScript(() => {
        const Actual = globalThis.Worker;
        globalThis.testProfiles = [];
        globalThis.testFrames = [];
        globalThis.Worker = class extends Actual {
            constructor(url,...args) {
                super(url,...args);
                this.addEventListener("message", ({data}) => {
                    if (data.error) globalThis.testWorkerError = data.error;
                    if (data.values) testFrames.push({ seq: Number(data.header.frameSeq), hasProfile: !!data.profile });
                    if (data.profile) testProfiles.push({ time: Number(data.header.frameTimeMs), values: data.profile.byteLength / 8 });
                });
            }
        };
    });
    await page.goto(replay.url);
    await page.locator("#show-barbs").click();
    await page.evaluate(async () => {
        const { WindBarbPlot } = await import("/wind-barbs.js");
        const draw = WindBarbPlot.prototype.draw;
        globalThis.testBarbs = {};
        WindBarbPlot.prototype.draw = function () {
            testBarbs[this.element.id] = this;
            return draw.call(this);
        };
    });
    await page.waitForFunction(() => testFrames.length >= 4 || globalThis.testWorkerError, undefined, { timeout: 18000 });
    const reported = await page.evaluate(() => ({ frames:testFrames, profiles:testProfiles, error:globalThis.testWorkerError }));
    assert.equal(reported.error,undefined);
    assert.deepEqual(reported.frames, originals.map((_, i) => ({ seq: firstSeq + i, hasProfile: i === 3 })));
    const firstProfileTime = start + (firstSeq + 3) * 1000;
    assert.deepEqual(reported.profiles, [{ time: firstProfileTime, values: channels * rows * 4 }]);
    assert.deepEqual(await page.locator("#gate-width option").allTextContents(), spacings.map((width) => width + " m"));

    async function column(slot) {
        const id = slot ? "wind-barbs-" + slot : "wind-barbs";
        await page.selectOption("#gate-width", String(slot));
        await page.waitForFunction((id) => testBarbs[id]?.columns.length === 1 &&
            testBarbs[id].renderer?.info.render.calls > 0 && testBarbs[id].geometry.drawRange.count > 0, id, { timeout: 9000 });
        const result = await page.evaluate((id) => {
            const {timeMs,layers} = testBarbs[id].columns[0];
            return { timeMs, layers: Array.from(layers) };
        }, id);
        assert.equal(result.timeMs, firstProfileTime);
        assert.equal(result.layers.length,240*4);
        assert(Math.abs(result.layers.at(-4) - spacings[slot]*239/2) < 1e-6);
        return result;
    }
    const beforeSwitch = [];
    for (let slot = 0; slot < 4; ++slot) beforeSwitch.push(await column(slot));
    for (const slot of [1,3,0,2]) assert.deepEqual(await column(slot),beforeSwitch[slot]);
    assert.equal(await page.evaluate(() => testProfiles.length),1);
    assert.deepEqual(errors,[]);
    assert.deepEqual(replay.socketErrors,[]);
    console.log("四路从帧序 6 接入，收到帧序 9 才各新增一列 240 门，切换后数据和时刻一致");
    await page.close();

    // 两个页面接收同一段谱流，第二个页面在第三束才订阅。
    async function subscriber() {
        const client = await browser.newPage();
        const subscribed = Promise.withResolvers();
        await client.routeWebSocket(replay.spectrumUrl, (socket) => subscribed.resolve(socket));
        await client.goto(replay.url);
        await client.locator("#show-barbs").click();
        const stream = await subscribed.promise;
        return async (packet, seq, count) => {
            stream.send(packet);
            await client.waitForFunction((seq) =>
                document.querySelector("#playback-status").textContent.endsWith("帧序 " + seq), seq, { timeout: 8000 });
            const label = await client.locator("#barb-status").textContent();
            if (count === 0) assert.match(label, /等待/);
            else assert(label.startsWith(count + " 列"), label);
        };
    }
    const early = await subscriber();
    await early(frame(0), 0, 0);
    await early(frame(1), 1, 0);
    const late = await subscriber();
    for (let seq = 2; seq <= 6; ++seq) {
        const packet = frame(seq);
        await Promise.all([early(packet, seq, Math.max(0, seq - 2)), late(packet, seq, Math.max(0, seq - 4))]);
    }
    console.log("同时回放七帧，首个页面得到四列，中途打开的页面得到两列");

    // 跳号和任务切换会重置反演输入，已画出的列仍留在各自的时间历史中。
    for (let seq = 8; seq <= 11; ++seq) await early(frame(seq), seq, seq === 11 ? 5 : 4);
    const nextSession = Buffer.alloc(16, 2);
    for (let seq = 12; seq <= 15; ++seq) {
        await early(frame(seq, { sessionId: nextSession }), seq, seq === 15 ? 6 : 5);
    }
    await early(frame(16, { sessionId: nextSession, pose: null }), 16, 6);
    for (let seq = 17; seq <= 20; ++seq) {
        await early(frame(seq, { sessionId: nextSession }), seq, seq === 20 ? 7 : 6);
    }
    console.log("帧序中断、换会话和缺姿态后均等待四束有效数据");

    const snake = await subscriber();
    const order = [0, 1, 2, 3, 2, 1, 0];
    for (const [seq, beam] of order.entries()) {
        const sync = seq === 3 || seq === 6;
        await snake(frame(seq, { pose: { azimuthDeg: beam * 90, elevationDeg: 30 }, sync }), seq, Math.floor(seq / 3));
    }
    console.log("蛇形往返七帧，在两个端点各新增一列");
} finally {
    await browser?.close();
    await replay.close();
}
