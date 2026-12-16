import { randomBytes } from "node:crypto";
import { readFileSync, writeSync } from "node:fs";
import { createInterface } from "node:readline";

const raw = readFileSync(process.argv[2]);
const tasks = new Map();
const taskNames = { fixed: "单轴采集", cycle: "环形四轴", snake: "蛇形四轴" };
const devices = new Set();
const send = (message) => console.log(JSON.stringify(message));
let mounting = { azimuth: 0, elevation: 0, roll: 0 };
let angles;
send({ type: "gimbalMounting", mounting });

function sample() {
    send({ type: "sample", time: Date.now(), interfaceName: "fixture",
        values: { pan: 160.03, tilt: 5, azimuth: 161.03, elevation: 6 } });
}

function write(bytes) {
    while (bytes.length) bytes = bytes.subarray(writeSync(3, bytes));
}

function publish(task, id) {
    const { azimuths, elevation, accumSec } = task.settings;
    const frameSeq = task.frames++;
    const last = azimuths.length - 1;
    const beam = task.kind === "snake" ? last - Math.abs(frameSeq % (2 * last) - last) : frameSeq % azimuths.length;
    const sync = task.kind === "cycle" || (task.kind === "snake" && frameSeq > 0 && (beam === 0 || beam === last));
    const state = { running: true, phase: "采集中", beam: `第 ${beam + 1}/${azimuths.length} 束`, delivered: task.frames };
    send({ type: "taskState", id, state });
    const data = Buffer.from(JSON.stringify({ sessionId: task.sessionId, frameSeq, frameTimeMs: Date.now(), accumSec,
        pose: { azimuthDeg: azimuths[beam], elevationDeg: elevation }, sync }));
    const size = Buffer.alloc(4);
    size.writeUInt32LE(data.length);
    write(size);
    write(data);
    write(raw);
}

function stop(task, id) {
    const wasRunning = task.timer !== undefined;
    clearInterval(task.timer);
    task.timer = undefined;
    send({ type: "taskState", id, state: { running: false, phase: "空闲" } });
    if (wasRunning) for (const device of ["gimbal", "cdl5"]) {
        if (devices.has(device)) send({ type: "device", device, phase: "online", holder: null, interfaceName: "fixture" });
    }
}

const input = createInterface({ input: process.stdin });
input.on("line", (line) => {
    const { type, device, id, kind, settings, requestId, action, values } = JSON.parse(line);
    switch (type) {
    case "connect":
        devices.add(device);
        send({ type: "device", device, phase: "online", interfaceName: "fixture" });
        if (device === "gimbal" && !angles) {
            sample();
            angles = setInterval(sample, 100);
        }
        if (device === "cdl5") send({ type: "captureState", phase: "idle" });
        break;
    case "disconnect":
        devices.delete(device);
        if (device === "gimbal") {
            clearInterval(angles);
            angles = undefined;
        }
        send({ type: "device", device, phase: "offline" });
        break;
    case "gimbalCommand": {
        const mountingCommand = action === "mount";
        const owner = [...tasks.values()].find((task) => task.timer);
        const message = owner ? "转台已被任务占用"
            : !mountingCommand && !devices.has("gimbal") ? "请在总控连接转台" : "";
        if (mountingCommand && !message) {
            mounting = values;
            send({ type: "gimbalMounting", mounting });
        }
        send({ type: "gimbalResult", requestId, ok: !message, message, action, values });
        break;
    }
    case "capture":
        send({ type: "device", device: "cdl5", phase: "online", holder: "设备控制" });
        send({ type: "captureState", phase: "capturing" });
        break;
    case "stopCapture":
        send({ type: "device", device: "cdl5", phase: "online", holder: null });
        send({ type: "captureState", phase: "idle" });
        break;
    case "createTask":
        tasks.set(id, { kind, frames: 0 });
        send({ type: "taskCreated", id });
        break;
    case "previewTask":
        send({ type: "taskState", id, state: { preview: settings.azimuths.map((pan) => ({ pan, tilt: 30, valid: true })) } });
        break;
    case "startTask": {
        const task = tasks.get(id);
        if (!(devices.has("cdl5") && devices.has("gimbal")) || settings.azimuths.length !== (task.kind === "fixed" ? 1 : 4) ||
            Math.abs(settings.elevation) > 180 || [...tasks.values()].some(({ timer }) => timer)) {
            send({ type: "taskLog", id, message: "设备或波束未准备好" });
            break;
        }
        Object.assign(task, { settings, frames: 0, sessionId: randomBytes(16).toString("hex") });
        for (const device of ["gimbal", "cdl5"]) {
            send({ type: "device", device, phase: "online", holder: taskNames[task.kind], interfaceName: "fixture" });
        }
        publish(task, id);
        task.timer = setInterval(() => publish(task, id), 150);
        break;
    }
    case "stopTask": stop(tasks.get(id), id); break;
    }
});
input.on("close", () => {
    clearInterval(angles);
    for (const task of tasks.values()) clearInterval(task.timer);
});
