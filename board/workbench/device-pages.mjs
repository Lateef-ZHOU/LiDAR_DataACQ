import { createInterface } from "node:readline";
import { spawn } from "node:child_process";
import { pages, channels, receive } from "./web.mjs";

export function telemetryPages() {
    const file = (name) => new URL(`../temperature/public/${name}`, import.meta.url);
    const server = pages({
        "/": [file("index.html"), "text/html"],
        "/gimbal": [file("gimbal.html"), "text/html"],
        "/style.css": [file("style.css"), "text/css"],
        "/app.js": [file("app.js"), "text/javascript"],
        "/gimbal.js": [file("gimbal.js"), "text/javascript"],
        "/trend.js": [file("trend.js"), "text/javascript"],
    });
    const temperature = { state: { phase: "offline", reports: {} }, samples: [], lastLog: "" };
    const gimbal = { state: { phase: "waiting" }, samples: [] };
    let gimbalExpiry;
    const bus = channels(server, {
        "/temperature": (client) => client.send(JSON.stringify({ type: "snapshot", gimbal: true, ...temperature })),
        "/gimbal": (client) => client.send(JSON.stringify({ type: "snapshot", ...gimbal })),
    });
    function accept(device, message) {
        const page = device === "gimbal" ? gimbal : temperature;
        if (message.type === "sample") {
            if (device === "gimbal") {
                clearTimeout(gimbalExpiry);
                gimbalExpiry = setTimeout(() => accept("gimbal", { type: "state", state: {
                    phase: "offline", interfaceName: gimbal.state.interfaceName,
                } }), 1500);
                if (gimbal.state.phase !== "online") accept("gimbal", { type: "state", state: {
                    phase: "online", interfaceName: message.interfaceName,
                } });
            }
            page.samples.push(message);
            if (page.samples.length > 300) page.samples.shift();
        } else if (message.type === "state") {
            page.state = device === "gimbal" ? message.state : message;
        } else if (device === "temperature" && message.type === "log") {
            page.lastLog = message.message;
        }
        bus.broadcast(`/${device}`, message);
    }
    return { server, accept, close() { clearTimeout(gimbalExpiry); return bus.close(); } };
}

export function temperatureConnection(program, port, publish) {
    let current;
    const setPhase = (phase) => publish({ type: "state", phase, port, reports: {} });
    function open() {
        if (current) return;
        if (!program || !port) throw new Error("尚未配置温控串口");
        const child = spawn(program, [port], { stdio: ["pipe", "pipe", "inherit"] });
        const record = current = { child, stopping: false };
        setPhase("connecting");
        child.stdin.on("error", (error) => { if (!record.stopping) console.error(error.message); });
        child.on("error", (error) => publish({ type: "log", message: error.message }));
        createInterface({ input: child.stdout }).on("line", (line) => {
            try { if (!record.stopping) publish(JSON.parse(line)); }
            catch (error) { console.error(error.message); }
        });
        record.done = new Promise((resolve) => child.once("close", () => {
            current = undefined;
            setPhase("offline");
            resolve();
        }));
    }
    function close() {
        if (!current) return;
        if (!current.stopping) {
            current.stopping = true;
            current.child.stdin.end();
            setPhase("disconnecting");
        }
        return current.done;
    }
    return { open, close };
}

export function spectrumPage(server, send) {
    let state = { type: "state", phase: "offline" };
    const bus = channels(server, {
        "/spectra": undefined,
        "/control": (client) => {
            client.send(JSON.stringify(state));
            receive(client, ({ type }) => {
                if (type !== "start" && type !== "stop") throw new Error("无法识别采集命令");
                send({ type: type === "start" ? "capture" : "stopCapture" });
            });
        },
    });
    return {
        state(message) {
            state = { ...message, type: "state" };
            bus.broadcast("/control", state);
        },
        frame(packet) { bus.broadcast("/spectra", packet); },
        close() { return bus.close(); },
    };
}
