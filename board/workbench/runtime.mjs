import { spawn } from "node:child_process";
import { createInterface } from "node:readline";

export function startRuntime(program, args, spectra, onEvent) {
    const child = spawn(program, args, { stdio: ["pipe", "pipe", "inherit", "pipe"] });
    let closed = false;
    child.stdin.on("error", (error) => { if (!closed) onEvent({ type: "error", message: error.message }); });
    child.on("error", (error) => onEvent({ type: "error", message: error.message }));
    createInterface({ input: child.stdout }).on("line", (line) => {
        try { onEvent(JSON.parse(line)); }
        catch (error) { onEvent({ type: "error", message: error.message }); }
    });
    const done = new Promise((resolve) => child.on("close", (code) => {
        closed = true;
        onEvent({ type: "runtimeClosed", code });
        resolve();
    }));
    void readFrames(child.stdio[3], spectra, onEvent).catch((error) => {
        onEvent({ type: "error", message: error.message });
        child.stdin.end();
    });
    return {
        send(command) {
            if (closed || !child.stdin.writable) throw new Error("板端业务进程已停止");
            child.stdin.write(`${JSON.stringify(command)}\n`);
        },
        close() {
            if (!closed) child.stdin.end();
            return done;
        },
    };
}

async function readFrames(stream, { v5Bytes, packV5, encodeSpectrum }, onEvent) {
    // 一个记录由 32 位元数据字节数、UTF-8 元数据和原始 V5 整帧组成。
    const size = Buffer.alloc(4);
    let part = size;
    let written = 0;
    let metadata;
    for await (let chunk of stream) {
        while (chunk.length) {
            const count = Math.min(chunk.length, part.length - written);
            written += chunk.copy(part, written, 0, count);
            chunk = chunk.subarray(count);
            if (written !== part.length) continue;
            if (part === size) {
                const length = size.readUInt32LE();
                if (!length || length > 4096) throw new Error("谱流元数据长度无效");
                part = Buffer.allocUnsafe(length);
            } else if (!metadata) {
                metadata = JSON.parse(part.toString("utf8"));
                part = Buffer.allocUnsafe(v5Bytes);
            } else {
                const { sessionId, frameSeq, frameTimeMs, accumSec, pose, sync } = metadata;
                const packet = encodeSpectrum({ sessionId: Buffer.from(sessionId, "hex"),
                    frameSeq: BigInt(frameSeq), frameTimeMs: BigInt(frameTimeMs), accumSec, pose, sync }, packV5(part));
                onEvent({ type: "frame", packet });
                metadata = undefined;
                part = size;
            }
            written = 0;
        }
    }
    if (part !== size || written) throw new Error("谱流在一帧中途断开");
}
