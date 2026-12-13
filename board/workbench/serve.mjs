import { readFileSync } from "node:fs";
import { resolve } from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";
import { parseArgs } from "node:util";
import { pages, pageFiles, channels, listen, readoutPage, receive } from "./web.mjs";
import { serialConnection } from "./serial-connection.mjs";
import { startRuntime } from "./runtime.mjs";

const deviceNames = { gimbal: "铭辰转台", cdl5: "国实 CDL5", temperature: "业贤温控", laser: "镭晟激光" };
const taskNames = { fixed: "单轴采集", cycle: "环形四轴", snake: "蛇形四轴" };
const taskDeviceRoles = { gimbal: "gimbal", cdl5: "acquisition" };
const taskDeviceIds = Object.keys(taskDeviceRoles);
const file = (name) => new URL(`./public/${name}`, import.meta.url);
const installedAssets = fileURLToPath(new URL("../../http/", import.meta.url));

function taskBinding(value) {
    const { gimbal, cards } = value ?? {};
    if ((gimbal !== null && gimbal !== "gimbal") || !Array.isArray(cards) ||
        cards.length > 1 || cards.some((id) => id !== "cdl5")) throw new Error("任务设备绑定无效");
    return { gimbal, cards };
}

function taskSettings(kind, value) {
    const { azimuths, elevation, accumSec, settleSec, panSpeed, tiltSpeed } = value ?? {};
    if (!Array.isArray(azimuths) || azimuths.length !== (kind === "fixed" ? 1 : 4) ||
        !azimuths.every(Number.isFinite) || ![elevation, panSpeed, tiltSpeed].every(Number.isFinite) ||
        !Number.isInteger(accumSec) || accumSec < 1 || !Number.isInteger(settleSec) || settleSec < 2 ||
        panSpeed < 0.1 || tiltSpeed < 0.1) throw new Error("波束或采集参数无效");
    return { azimuths, elevation, accumSec, settleSec, panSpeed, tiltSpeed };
}

export async function workbench({ host, ports, assetsRoot = installedAssets, createRuntime, temperatureProgram, serial,
    laserProgram, laserSerial }) {
    const asset = (name) => pathToFileURL(resolve(assetsRoot, name));
    const [
        { deviceFiles, workbenchFiles }, { trendFiles, spectrumFiles },
        { gimbalPage }, { temperaturePage }, { laserPage }, { spectrumPage }, format,
    ] = await Promise.all([
        "ui/assets.mjs", "charts/assets.mjs", "gimbal/page.mjs", "temperature/page.mjs",
        "laser/page.mjs", "cdl5/page.mjs", "cdl5/spectrum-frame.mjs",
    ].map((name) => import(asset(name))));
    const readout = readoutPage.bind(null, (root, routes) =>
        pages({ ...deviceFiles, ...trendFiles, ...pageFiles(root, routes) }));
    const spectrumTransport = {
        createPage: (root, routes) => pages({ ...deviceFiles, ...spectrumFiles, ...pageFiles(root, routes) }),
        channels, receive,
    };
    const devices = new Map(Object.entries(deviceNames).map(([id, name]) => [id, { id, name, phase: "offline" }]));
    const tasks = new Map(Object.entries(taskNames).map(([id, name]) => {
        const path = `/task/${id}`;
        return [id, { updatePath: `${path}/updates`, state: { id, kind: id, name, path, ready: false, running: false,
            phase: "初始化中", logs: [] } }];
    }));
    const logs = [];
    const gimbal = gimbalPage(readout, (command) => {
        if (closing || !runtime) throw new Error("板端业务进程不可用");
        runtime.send(command);
    }, () => devices.get("gimbal"));
    const thermal = temperaturePage(readout, (command) => {
        if (closing || devices.get("temperature").phase !== "online") throw new Error("请在总控连接温控");
        temperature.send(command);
    });
    const optics = laserPage(readout, (command) => {
        if (closing || devices.get("laser").phase !== "online") throw new Error("请在总控连接激光");
        laser.send(command);
    });
    const spectrum = spectrumPage(spectrumTransport, (command) => {
        if (closing || !runtime) throw new Error("板端业务进程不可用");
        const { phase, holder } = devices.get("cdl5");
        if (command.type === "capture") {
            if (phase !== "online") throw new Error("请在总控连接采集卡");
            if (holder) throw new Error(`采集卡已被${holder}占用`);
        } else if (Object.values(taskNames).includes(holder)) {
            throw new Error(`采集卡正在执行${holder}，请在任务页结束任务`);
        }
        runtime.send(command);
    });
    const taskForm = readFileSync(asset("task-ui/form.html"), "utf8");
    const taskPages = Object.fromEntries([...tasks.values()].map(({ state: { id, path } }) => {
        const entry = readFileSync(asset(`${id}/index.html`), "utf8");
        return [path, entry.replace("<!-- TASK_UI -->", () => taskForm.trimEnd())];
    }));
    const total = pages({
        ...workbenchFiles, ...taskPages,
        "/": file("index.html"), "/workbench.js": file("workbench.js"),
        "/task.css": asset("task-ui/task.css"), "/task.js": asset("task-ui/task.js"),
        "/task-settings.js": asset("task-ui/task-settings.js"),
    });
    const serialDevice = (id, program, port, accept) => serialConnection(program, port, (message) => {
        accept(message);
        if (message.type === "state") setDevice(id, { phase: message.phase });
        if (message.type === "log") log(message.message);
    }, deviceNames[id]);
    const temperature = serialDevice("temperature", temperatureProgram, serial, thermal.accept);
    const laser = serialDevice("laser", laserProgram, laserSerial, optics.accept);
    const serialDevices = new Map([["temperature", temperature], ["laser", laser]]);
    let runtime;
    let closing = false;
    let closePromise;

    function deviceIssue() {
        const required = taskDeviceIds.map((id) => devices.get(id));
        if (required.some(({ phase }) => phase !== "online")) return "请在总控连接转台和采集卡";
        if (required.some(({ holder }) => holder)) return "转台或采集卡正在使用";
        return "";
    }

    function snapshot() {
        return { type: "snapshot", devices: [...devices.values()], logs,
            tasks: [...tasks.values()].map(({ state: { id, kind, name, port, path, phase, running, ready } }) =>
                ({ id, kind, name, port, path, phase, running, ready, blocked: ready && !running ? deviceIssue() : "" })) };
    }

    function log(message) {
        if (!message) return;
        logs.push({ time: Date.now(), message });
        if (logs.length > 50) logs.shift();
        rootBus.broadcast("/control", snapshot());
    }

    function setDevice(id, fields) {
        const current = devices.get(id);
        if (!current || Object.entries(fields).every(([key, value]) => current[key] === value)) return false;
        Object.assign(current, fields);
        rootBus.broadcast("/control", snapshot());
        if (taskDeviceIds.includes(id)) for (const task of tasks.values()) publishTask(task);
        return true;
    }

    function taskSnapshot(task) {
        return { type: "state", task: task.state,
            devices: taskDeviceIds.map((id) => ({ ...devices.get(id), role: taskDeviceRoles[id] })) };
    }

    function publishTask(task) {
        rootBus.broadcast(task.updatePath, taskSnapshot(task));
    }

    function taskCommand(task, { type, settings, binding }) {
        if (closing || !task?.state.ready) throw new Error("任务当前不可用");
        const { state } = task;
        const { id, kind } = state;
        if (type === "stop") {
            runtime.send({ type: "stopTask", id });
            return;
        }
        if (type !== "preview" && type !== "start") throw new Error("无法识别任务命令");
        if (state.running) throw new Error("任务正在运行");
        const selected = taskBinding(binding);
        if (type === "preview") {
            if (!selected.gimbal) throw new Error("请先选择转台");
            runtime.send({ type: "previewTask", id, settings: taskSettings(kind, settings) });
            return;
        }
        if (state.running) throw new Error("任务正在运行");
        if (!selected.gimbal || !selected.cards.length) throw new Error("请在任务页选择转台和采集卡");
        const issue = deviceIssue();
        if (issue) throw new Error(issue);
        // The native task registers this board's one gimbal and one acquisition card.
        runtime.send({ type: "startTask", id, settings: taskSettings(kind, settings) });
    }

    const taskRoutes = Object.fromEntries([...tasks.values()].map((task) => [task.updatePath, (client) => {
        client.send(JSON.stringify(taskSnapshot(task)));
        receive(client, (command) => taskCommand(task, command));
    }]));

    const rootBus = channels(total, { ...taskRoutes, "/control": (client) => {
        client.send(JSON.stringify(snapshot()));
        receive(client, (command) => {
            const { type, device, id, binding, settings } = command;
            if (closing) throw new Error("总控服务正在退出");
            if (type === "connect" || type === "disconnect") {
                if (!devices.has(device)) throw new Error("设备不存在");
                const connection = serialDevices.get(device);
                if (connection) {
                    if (type === "connect") connection.open();
                    else connection.close();
                } else runtime.send({ type, device });
            } else if (type === "startTask" || type === "stopTask") {
                taskCommand(tasks.get(id), { type: type === "startTask" ? "start" : "stop", binding, settings });
            } else throw new Error("无法识别总控命令");
        });
    } });

    function updateTask(message) {
        const task = tasks.get(message.id);
        if (!task) return;
        const { ready, running, phase } = task.state;
        if (message.type === "taskCreateFailed") {
            Object.assign(task.state, { ready: false, running: false, phase: "不可用" });
        } else if (message.type === "taskCreated") {
            Object.assign(task.state, { ready: true, phase: "空闲" });
        }
        if (message.state) Object.assign(task.state, message.state);
        if (message.message) {
            task.state.logs.push({ time: Date.now(), message: message.message });
            if (task.state.logs.length > 50) task.state.logs.shift();
        }
        publishTask(task);
        if (message.message && !task.state.running) log(`${task.state.name} · ${message.message}`);
        else if (ready !== task.state.ready || running !== task.state.running || phase !== task.state.phase)
            rootBus.broadcast("/control", snapshot());
    }

    function event(message) {
        switch (message.type) {
        case "device": {
            const { device, phase, holder, interfaceName } = message;
            const fields = device === "gimbal" ? { phase, holder: holder ?? null, interfaceName } : { phase, holder };
            if (setDevice(device, fields) && device === "gimbal") gimbal.publishControl();
            break;
        }
        case "sample":
        case "gimbalResult":
            gimbal.accept(message);
            break;
        case "gimbalMounting":
            gimbal.setMounting(message.mounting);
            break;
        case "captureState": spectrum.state(message); break;
        case "frame": spectrum.frame(message.packet); break;
        case "taskCreated":
        case "taskCreateFailed":
        case "taskState":
        case "taskLog": updateTask(message); break;
        case "log":
        case "error": log(message.message); break;
        case "runtimeClosed":
            if (!closing) {
                for (const task of tasks.values()) {
                    Object.assign(task.state, { ready: false, running: false, phase: "不可用", scope: null });
                    publishTask(task);
                }
            }
            setDevice("gimbal", { phase: "offline", holder: null, interfaceName: undefined });
            setDevice("cdl5", { phase: "offline", holder: null });
            gimbal.setMounting(null);
            spectrum.state({ phase: "offline" });
            if (!closing) log("板端业务进程已停止");
            break;
        }
    }

    function close() {
        if (!closePromise) {
            closing = true;
            closePromise = (async () => {
                await Promise.all([runtime?.close(), temperature.close(), laser.close()]);
                await Promise.all([rootBus.close(), thermal.close(), gimbal.close(), spectrum.close(), optics.close()]);
                tasks.clear();
            })();
        }
        return closePromise;
    }

    try {
        const results = await Promise.allSettled([listen(total, host, ports.total), listen(thermal.server, host, ports.temperature),
            listen(gimbal.server, host, ports.gimbal), listen(spectrum.server, host, ports.spectrum), listen(optics.server, host, ports.laser ?? 0)]);
        const failure = results.find((item) => item.status === "rejected");
        if (failure) throw failure.reason;
        const [totalPort, temperaturePort, gimbalPort, spectrumPort, laserPort] = results.map((item) => item.value);
        Object.assign(devices.get("gimbal"), { port: gimbalPort, path: "/" });
        Object.assign(devices.get("temperature"), { port: temperaturePort, path: "/" });
        Object.assign(devices.get("cdl5"), { port: spectrumPort, path: "/" });
        Object.assign(devices.get("laser"), { port: laserPort, path: "/" });
        for (const task of tasks.values()) task.state.port = totalPort;
        runtime = createRuntime(event, format);
        for (const kind of tasks.keys()) runtime.send({ type: "createTask", id: kind, kind });
        return { ports: { total: totalPort, temperature: temperaturePort, gimbal: gimbalPort, spectrum: spectrumPort,
            laser: laserPort }, close };
    } catch (error) {
        await close();
        throw error;
    }
}

if (process.argv[1] && pathToFileURL(resolve(process.argv[1])).href === import.meta.url) {
    const { values } = parseArgs({ options: {
        native: { type: "string" }, "assets-root": { type: "string" }, "temperature-source": { type: "string" }, serial: { type: "string" },
        "laser-source": { type: "string" }, "laser-serial": { type: "string" },
        interface: { type: "string", default: "eth0" }, dma: { type: "string", default: "/dev/cdl5_dma_proxy" },
        host: { type: "string", default: "127.0.0.1" }, "task-host": { type: "string" },
        port: { type: "string", default: "8780" },
        "telemetry-port": { type: "string", default: "8770" }, "gimbal-port": { type: "string", default: "8771" },
        "spectrum-port": { type: "string", default: "8769" }, "laser-port": { type: "string", default: "8772" },
    } });
    if (!values.native) throw new Error("Specify --native");
    const app = await workbench({ host: values.host, assetsRoot: values["assets-root"],
        ports: { total: Number(values.port), temperature: Number(values["telemetry-port"]),
            gimbal: Number(values["gimbal-port"]), spectrum: Number(values["spectrum-port"]), laser: Number(values["laser-port"]) },
        temperatureProgram: values["temperature-source"], serial: values.serial,
        laserProgram: values["laser-source"], laserSerial: values["laser-serial"],
        createRuntime: (emit, format) => startRuntime(values.native, [values.interface, values.dma], format, emit),
    });
    const stop = () => void app.close().catch((error) => { console.error(error.message); process.exitCode = 1; });
    process.once("SIGINT", stop);
    process.once("SIGTERM", stop);
    console.log(`http://${values.host}:${app.ports.total}/`);
}
