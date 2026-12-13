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
        pose: { azimuthDeg: 90 * index, elevationDeg: 30 }, sync: index === 3, ...overrides,
    }, new Uint8Array(spectrum.buffer)));
}
const originals = Array.from({ length: 4 }, (_, i) => frame(i));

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
await simulatedSource([originals[0], frame(1, { sessionId: Buffer.alloc(16, 1) })], async (url) => {
    await assert.rejects(receiveCycle(url, format), /同一会话/);
});
await simulatedSource([...originals.slice(0, 3), frame(3, { sync: false })], async (url) => {
    await assert.rejects(receiveCycle(url, format), /第四束/);
});
console.log("帧序跳号、混入不同会话、第四束缺 sync 均被拒绝");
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
    assert.deepEqual(reported.frames, [0,1,2,3].map((seq) => ({seq, hasProfile:seq===3})));
    assert.deepEqual(reported.profiles, [{time:start+3000,values:4*240*4}]);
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
        assert.equal(result.timeMs,start+3000);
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
    console.log("Edge + WASM 通过，前三束不产风廓线，第四束后四路各新增一列 240 门，切换保留列与时刻");
} finally {
    await browser?.close();
    await replay.close();
}
