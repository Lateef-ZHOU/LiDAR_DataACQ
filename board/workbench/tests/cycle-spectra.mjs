import assert from "node:assert/strict";
import { createHash } from "node:crypto";
import { mkdtemp, readFile, writeFile } from "node:fs/promises";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";
import { setTimeout as delay } from "node:timers/promises";
import { performance } from "node:perf_hooks";
import { pathToFileURL } from "node:url";

const frameCount = 4;
const defaultStream = "ws://192.168.1.11:8769/spectra";
const captureTimeoutMs = 120_000;
const fromInstall = (root, file) => pathToFileURL(resolve(root, file));
const frameName = (index) => "frame-" + index + ".cdsp";
const sha256 = (bytes) => createHash("sha256").update(bytes).digest("hex");

export async function spectrumFormat(root) {
    return import(fromInstall(root, "http/cdl5/spectrum-frame.mjs"));
}

function checkFrame(header, previous, expectedSync) {
    assert.equal(header.sync, expectedSync, "环形帧 sync 与留存规则不符");
    assert(header.pose, "缺少实测世界角");
    if (previous) {
        assert.equal(header.sessionId, previous.sessionId, "四帧必须属于同一会话");
        assert.equal(header.frameSeq, previous.frameSeq + 1n, "帧序必须连续");
        assert.equal(header.accumSec, previous.accumSec, "本轮累积时间发生变化");
        assert(header.frameTimeMs > previous.frameTimeMs, "本轮帧时刻须递增");
    }
}

export function receiveCycle(url, format, { timeoutMs = captureTimeoutMs, onReady = () => {} } = {}) {
    const stream = new URL(url);
    assert(["ws:", "wss:"].includes(stream.protocol) && stream.pathname === "/spectra", "请输入 /spectra 的 WebSocket 地址");
    return new Promise((resolve, reject) => {
        const socket = new WebSocket(stream);
        socket.binaryType = "arraybuffer";
        const frames = [];
        let done = false;
        const timer = setTimeout(() => finish(new Error("等待四束完整 CDSP 帧超时，已收 " + frames.length + " 帧")), timeoutMs);
        function finish(error) {
            if (done) return;
            done = true;
            clearTimeout(timer);
            socket.close();
            if (error) reject(error);
            else resolve(frames);
        }
        socket.addEventListener("open", onReady, { once: true });
        socket.addEventListener("error", () => finish(new Error("谱流 WebSocket 通信失败")), { once: true });
        socket.addEventListener("close", () => finish(new Error("谱流在四束收齐前已关闭")), { once: true });
        socket.addEventListener("message", ({ data }) => {
            if (done) return;
            try {
                const { header } = format.decodeSpectrum(data);
                // 允许从环形任务的任意一束开始留存，跳过订阅时尚在传输的单卡帧。
                if (!frames.length && !header.pose) return;
                checkFrame(header, frames.at(-1)?.header, true);
                frames.push({ header, bytes: Buffer.from(data) });
                if (frames.length === frameCount) finish();
            } catch (error) {
                finish(error);
            }
        });
    });
}

function manifest(frames) {
    return { format: "CDSP v1", sessionId: frames[0].header.sessionId, frames: frames.map(({ header, bytes }, index) => ({
        file: frameName(index),
        frameSeq: header.frameSeq <= Number.MAX_SAFE_INTEGER ? Number(header.frameSeq) : String(header.frameSeq),
        frameTimeMs: String(header.frameTimeMs),
        accumSec: header.accumSec, pose: header.pose, sync: header.sync, bytes: bytes.length, sha256: sha256(bytes),
    })) };
}

export async function captureCycle(url, format, options) {
    const frames = await receiveCycle(url, format, options);
    const directory = await mkdtemp(join(tmpdir(), "cdl5-cdsp-cycle-"));
    for (const [index, {bytes}] of frames.entries()) await writeFile(join(directory, frameName(index)), bytes, {flag:"wx"});
    await writeFile(join(directory, "manifest.json"), JSON.stringify(manifest(frames), null, 2) + "\n", {flag:"wx"});
    return directory;
}

export async function readRecording(directory, format) {
    const stated = JSON.parse(await readFile(join(directory, "manifest.json"), "utf8"));
    // 兼容旧留存目录的 0–3 帧，只有最后一束带同步位。
    const legacy = stated.frames[0]?.frameSeq === 0 && stated.frames[0]?.sync === false;
    const frames = [];
    for (let index = 0; index < frameCount; ++index) {
        const bytes = await readFile(join(directory, frameName(index)));
        const { header } = format.decodeSpectrum(bytes.buffer.slice(bytes.byteOffset, bytes.byteOffset + bytes.length));
        checkFrame(header, frames.at(-1)?.header, !legacy || index === frameCount - 1);
        frames.push({ header, bytes });
    }
    assert.deepEqual(stated, manifest(frames), "留存清单或帧 SHA256 校验失败");
    return frames;
}

export async function serveReplay(root, directory) {
    const format = await spectrumFormat(root);
    const frames = await readRecording(directory, format);
    const elapsed = frames.map(({header}) => Number(header.frameTimeMs - frames[0].header.frameTimeMs));
    assert(elapsed.at(-1) <= 2 ** 31 - 1, "留存帧时间跨度超出回放计时范围");

    const [{ pages, pageFiles, channels, listen, receive }, { spectrumPage }, { deviceFiles }, { spectrumFiles }] =
        await Promise.all([
            "board/workbench/web.mjs", "http/cdl5/page.mjs", "http/ui/assets.mjs", "http/charts/assets.mjs",
        ].map((file) => import(fromInstall(root, file))));
    const socketErrors = [];
    const replay = spectrumPage({
        createPage: (assetRoot, routes) => pages({ ...deviceFiles, ...spectrumFiles, ...pageFiles(assetRoot, routes) }),
        channels(server, routes) {
            return channels(server, { ...routes, "/spectra": (socket) => {
                const cancel = new AbortController();
                socket.once("close", () => cancel.abort());
                void (async () => {
                    const start = performance.now();
                    for (const [index, {bytes}] of frames.entries()) {
                        const wait = start + elapsed[index] - performance.now();
                        if (wait > 0) await delay(wait, undefined, {signal: cancel.signal});
                        if (socket.readyState !== WebSocket.OPEN) return;
                        await new Promise((done, fail) => socket.send(bytes, (error) => error ? fail(error) : done()));
                    }
                })().catch((error) => {
                    if (!cancel.signal.aborted) {
                        socketErrors.push(error);
                        socket.close();
                    }
                });
            }});
        },
        receive,
    }, () => { throw new Error("本机回放不接受采集控制"); });
    replay.state({ phase: "fault", failure: "本机回放" });
    const port = await listen(replay.server, "127.0.0.1", 0);
    return { url: "http://127.0.0.1:" + port + "/", spectrumUrl: "ws://127.0.0.1:" + port + "/spectra",
        close: replay.close, socketErrors };
}

async function main() {
    const [verb, root, argument] = process.argv.slice(2);
    if (root && verb === "capture") {
        const directory = await captureCycle(argument ?? defaultStream, await spectrumFormat(root), {
            onReady: () => console.log("已订阅 /spectra，等待连续四束"),
        });
        console.log(directory);
    } else if (root && verb === "replay" && argument) {
        const replay = await serveReplay(root, argument);
        console.log(replay.url);
        try {
            await new Promise((done) => {
                process.once("SIGINT", done);
                process.once("SIGTERM", done);
            });
        } finally {
            await replay.close();
        }
    } else {
        throw new Error("用法 node cycle-spectra.mjs capture 安装目录 [谱流地址]，或 replay 安装目录 留存目录");
    }
}

if (process.argv[1] && import.meta.url === pathToFileURL(resolve(process.argv[1])).href) {
    await main().catch((error) => { console.error(error.message); process.exitCode = 1; });
}
