import { createInterface } from "node:readline";
import { spawn } from "node:child_process";
import { pages, channels, receive } from "./web.mjs";

function readoutPage(html, script, endpoint, readSnapshot) {
    const file = (name) => new URL(`../temperature/public/${name}`, import.meta.url);
    const server = pages({
        "/": [file(html), "text/html"],
        "/style.css": [file("style.css"), "text/css"],
        [`/${script}`]: [file(script), "text/javascript"],
        "/trend.js": [file("trend.js"), "text/javascript"],
    });
    const bus = channels(server, {
        [endpoint]: (client) => client.send(JSON.stringify({ type: "snapshot", ...readSnapshot() })),
    });
    return { server, publish: (message) => bus.broadcast(endpoint, message), close: bus.close };
}

export function telemetryPages() {
    const temperature = { state: { phase: "offline", reports: {} }, samples: [], lastLog: "" };
    const gimbal = { state: { phase: "waiting" }, samples: [] };
    const temperaturePage = readoutPage("index.html", "app.js", "/temperature", () => temperature);
    const gimbalPage = readoutPage("gimbal.html", "gimbal.js", "/gimbal", () => gimbal);
    let gimbalExpiry;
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
        (device === "gimbal" ? gimbalPage : temperaturePage).publish(message);
    }
    return {
        temperatureServer: temperaturePage.server, gimbalServer: gimbalPage.server, accept,
        close() {
            clearTimeout(gimbalExpiry);
            return Promise.all([temperaturePage.close(), gimbalPage.close()]);
        },
    };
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
