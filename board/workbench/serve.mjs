import { randomUUID } from "node:crypto";
import { resolve } from "node:path";
import { pathToFileURL } from "node:url";
import { parseArgs } from "node:util";
import { pages, channels, listen, receive } from "./web.mjs";
import { spectrumPage, telemetryPages, temperatureConnection } from "./device-pages.mjs";
import { startRuntime } from "./runtime.mjs";

const deviceNames = { gimbal: "铭辰转台", cdl5: "国实 CDL5", temperature: "业贤温控" };
const taskNames = { fixed: "单轴采集", cycle: "环形四轴", snake: "蛇形四轴" };
const file = (name) => new URL(`./public/${name}`, import.meta.url);
const style = [file("style.css"), "text/css"];

export async function workbench({ host, ports, chartServer, createRuntime, temperatureProgram, serial }) {
    const devices = new Map(Object.entries(deviceNames).map(([id, name]) => [id, { id, name, phase: "offline" }]));
    const tasks = new Map();
    const logs = [];
    const telemetry = telemetryPages();
    const spectrum = spectrumPage(chartServer, (command) => runtime.send(command));
    const total = pages({ "/": [file("index.html"), "text/html"], "/style.css": style,
        "/workbench.js": [file("workbench.js"), "text/javascript"] });
    const temperature = temperatureConnection(temperatureProgram, serial, (message) => {
        telemetry.accept("temperature", message);
        if (message.type === "state") setDevice("temperature", { phase: message.phase });
        if (message.type === "log") log(message.message);
    });
    let runtime;
    let closing = false;
    let closePromise;

    function snapshot() {
        return { type: "snapshot", devices: [...devices.values()], logs,
            tasks: [...tasks.values()].filter((task) => task.ready).map(({ state: { id, kind, name, port, path, phase, running } }) =>
                ({ id, kind, name, port, path, phase, running })) };
    }

    function log(message) {
        if (!message) return;
        logs.push({ time: Date.now(), message });
        if (logs.length > 50) logs.shift();
        rootBus.broadcast("/control", snapshot());
    }

    function setDevice(id, fields) {
        const current = devices.get(id);
        if (!current || Object.entries(fields).every(([key, value]) => current[key] === value)) return;
        Object.assign(current, fields);
        rootBus.broadcast("/control", snapshot());
    }

    async function createTask(kind) {
        if (!Object.hasOwn(taskNames, kind)) throw new Error("未知任务类型");
        const id = randomUUID();
        const path = `/task/${id}`;
        const updatePath = `${path}/updates`;
        const page = pages({ [path]: [file("task.html"), "text/html"], "/style.css": style,
            "/task.js": [file("task.js"), "text/javascript"] });
        const task = { ready: false, updatePath, state: { id, kind, name: taskNames[kind], path, logs: [] } };
        task.web = channels(page, { [updatePath]: (client) => {
            client.send(JSON.stringify({ type: "state", task: task.state }));
            receive(client, ({ type, settings }) => {
                if (!task.ready) throw new Error("任务还在创建");
                const command = { preview: "previewTask", start: "startTask", stop: "stopTask" };
                if (!Object.hasOwn(command, type)) throw new Error("无法识别任务命令");
                runtime.send({ type: command[type], id, settings });
            });
        } });
        try {
            task.state.port = await listen(page, host, 0);
            if (closing) throw new Error("总控服务正在退出");
            tasks.set(id, task);
            runtime.send({ type: "createTask", id, kind });
        } catch (error) {
            tasks.delete(id);
            await task.web.close();
            throw error;
        }
    }

    const rootBus = channels(total, { "/control": (client) => {
        client.send(JSON.stringify(snapshot()));
        receive(client, (command) => {
            const { type, device, kind, id } = command;
            if (closing) throw new Error("总控服务正在退出");
            if (type === "connect" || type === "disconnect") {
                if (!devices.has(device)) throw new Error("设备不存在");
                if (device === "temperature") {
                    if (type === "connect") temperature.open();
                    else temperature.close();
                } else runtime.send({ type, device });
            } else if (type === "createTask") {
                void createTask(kind).catch((error) => log(error.message));
            } else if (type === "destroyTask") {
                if (!tasks.get(id)?.ready) throw new Error("任务不存在");
                runtime.send({ type, id });
            } else throw new Error("无法识别总控命令");
        });
    } });

    function updateTask(message) {
        const task = tasks.get(message.id);
        if (!task) return;
        if (message.type === "taskRemoved" || message.type === "taskCreateFailed") {
            tasks.delete(message.id);
            void task.web.close();
            if (message.message) log(message.message);
        } else {
            if (message.type === "taskCreated") task.ready = true;
            if (message.state) Object.assign(task.state, message.state);
            if (message.message) {
                task.state.logs.push({ time: Date.now(), message: message.message });
                if (task.state.logs.length > 50) task.state.logs.shift();
            }
            task.web.broadcast(task.updatePath, { type: "state", task: task.state });
        }
        rootBus.broadcast("/control", snapshot());
    }

    function event(message) {
        switch (message.type) {
        case "device": {
            const oldPhase = devices.get(message.device)?.phase;
            setDevice(message.device, { phase: message.phase, holder: message.holder });
            if (message.device === "gimbal" && oldPhase !== message.phase) telemetry.accept("gimbal", { type: "state", state: {
                phase: message.phase === "online" ? "waiting" : "offline", interfaceName: message.interfaceName,
            } });
            break;
        }
        case "sample":
            telemetry.accept("gimbal", message);
            break;
        case "captureState": spectrum.state(message); break;
        case "frame": spectrum.frame(message.packet); break;
        case "taskCreated":
        case "taskCreateFailed":
        case "taskState":
        case "taskLog":
        case "taskRemoved": updateTask(message); break;
        case "log":
        case "error": log(message.message); break;
        case "runtimeClosed":
            if (!closing) {
                for (const task of tasks.values()) void task.web.close();
                tasks.clear();
            }
            setDevice("gimbal", { phase: "offline", holder: null });
            setDevice("cdl5", { phase: "offline", holder: null });
            telemetry.accept("gimbal", { type: "state", state: { phase: "offline" } });
            spectrum.state({ phase: "offline" });
            if (!closing) log("板端业务进程已停止");
            break;
        }
    }

    function close() {
        if (!closePromise) {
            closing = true;
            closePromise = (async () => {
                await Promise.all([runtime?.close(), temperature.close()]);
                await Promise.all([rootBus.close(), telemetry.close(), spectrum.close(),
                    ...[...tasks.values()].map((task) => task.web.close())]);
                tasks.clear();
            })();
        }
        return closePromise;
    }

    try {
        const results = await Promise.allSettled([listen(total, host, ports.total),
            listen(telemetry.temperatureServer, host, ports.temperature), listen(telemetry.gimbalServer, host, ports.gimbal),
            listen(chartServer, host, ports.spectrum)]);
        const failure = results.find((item) => item.status === "rejected");
        if (failure) throw failure.reason;
        const [totalPort, temperaturePort, gimbalPort, spectrumPort] = results.map((item) => item.value);
        Object.assign(devices.get("gimbal"), { port: gimbalPort, path: "/" });
        Object.assign(devices.get("temperature"), { port: temperaturePort, path: "/" });
        Object.assign(devices.get("cdl5"), { port: spectrumPort, path: "/" });
        runtime = createRuntime(event);
        return { ports: { total: totalPort, temperature: temperaturePort, gimbal: gimbalPort, spectrum: spectrumPort }, close };
    } catch (error) {
        await close();
        throw error;
    }
}

if (process.argv[1] && pathToFileURL(resolve(process.argv[1])).href === import.meta.url) {
    const { values } = parseArgs({ options: {
        native: { type: "string" }, "assets-root": { type: "string" }, "temperature-source": { type: "string" }, serial: { type: "string" },
        interface: { type: "string", default: "eth0" }, dma: { type: "string", default: "/dev/cdl5_dma_proxy" },
        host: { type: "string", default: "127.0.0.1" }, port: { type: "string", default: "8780" },
        "telemetry-port": { type: "string", default: "8770" }, "gimbal-port": { type: "string", default: "8771" },
        "spectrum-port": { type: "string", default: "8769" },
    } });
    if (!values.native || !values["assets-root"]) throw new Error("Specify --native and --assets-root");
    const asset = (path) => pathToFileURL(resolve(values["assets-root"], path));
    const { createChartServer } = await import(asset("WebChartPrototype/chart-server.mjs"));
    const format = await import(asset("Cdl5WasmValidation/spectrum-frame.mjs"));
    const app = await workbench({ host: values.host,
        ports: { total: Number(values.port), temperature: Number(values["telemetry-port"]),
            gimbal: Number(values["gimbal-port"]), spectrum: Number(values["spectrum-port"]) },
        chartServer: createChartServer(true, true), temperatureProgram: values["temperature-source"], serial: values.serial,
        createRuntime: (emit) => startRuntime(values.native, [values.interface, values.dma], format, emit),
    });
    const stop = () => void app.close().catch((error) => { console.error(error.message); process.exitCode = 1; });
    process.once("SIGINT", stop);
    process.once("SIGTERM", stop);
    console.log(`http://${values.host}:${app.ports.total}/`);
}
