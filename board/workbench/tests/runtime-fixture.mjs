import { readFileSync, writeSync } from "node:fs";
import { createInterface } from "node:readline";

const raw = readFileSync(process.argv[2]);
const tasks = new Map();
const devices = new Set();
const send = (message) => console.log(JSON.stringify(message));

function write(bytes) {
    while (bytes.length) bytes = bytes.subarray(writeSync(3, bytes));
}

function publish(task, id) {
    const state = { running: true, phase: "采集中", beam: "第 1/4 束", delivered: ++task.frames };
    send({ type: "taskState", id, state });
    const data = Buffer.from(JSON.stringify({ sessionId: "9d6c1e360d4743ba8914a83ca347e016",
        frameSeq: task.frames - 1, frameTimeMs: Date.now(), accumSec: 1,
        pose: { azimuthDeg: 10, elevationDeg: 30 }, sync: task.frames % 4 === 0 }));
    const size = Buffer.alloc(4);
    size.writeUInt32LE(data.length);
    write(size);
    write(data);
    write(raw);
}

function stop(task, id) {
    clearInterval(task.timer);
    task.timer = undefined;
    send({ type: "taskState", id, state: { running: false, phase: "空闲" } });
}

const input = createInterface({ input: process.stdin });
input.on("line", (line) => {
    const { type, device, id, kind, settings } = JSON.parse(line);
    switch (type) {
    case "connect":
        devices.add(device);
        send({ type: "device", device, phase: "online", interfaceName: "fixture" });
        if (device === "gimbal") send({ type: "sample", time: Date.now(), interfaceName: "fixture", values: { pan: 160.03, tilt: 5 } });
        if (device === "cdl5") send({ type: "captureState", phase: "idle" });
        break;
    case "disconnect":
        devices.delete(device);
        send({ type: "device", device, phase: "offline" });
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
        if (!(devices.has("cdl5") && devices.has("gimbal")) || settings.azimuths.length !== 4) {
            send({ type: "taskLog", id, message: "设备或波束未准备好" });
            break;
        }
        publish(task, id);
        task.timer = setInterval(() => publish(task, id), 150);
        break;
    }
    case "stopTask": stop(tasks.get(id), id); break;
    case "destroyTask":
        stop(tasks.get(id), id);
        tasks.delete(id);
        send({ type: "taskRemoved", id });
        break;
    }
});
input.on("close", () => {
    for (const task of tasks.values()) clearInterval(task.timer);
});
