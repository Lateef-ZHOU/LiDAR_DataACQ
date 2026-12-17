import { deviceConnection } from "./device-connection.js";
const bindDeviceConnection = deviceConnection("网卡");
import { createTrend } from "./trend.js";

const byId = (id) => document.getElementById(id);
const drawAngles = createTrend({ plot: byId("mechanical"), unit: "°", range: [0, 360], gap: 250,
    series: Array.from(document.querySelectorAll("[data-angle-series]"), (key) => ({
        field: key.dataset.angleSeries, label: key.textContent, color: key.style.getPropertyValue("--trace"), wraps: true,
    })),
});
const labels = { online: "已连接", offline: "未连接", connecting: "连接中", disconnecting: "断开中", disconnected: "本地服务已断开" };
const history = [];
const speeds = { panSpeed: byId("pan-speed"), tiltSpeed: byId("tilt-speed") };
const controlResult = byId("control-result");
let socket;
let reportedMounting;
let request;

function showSample(sample) {
    for (const name of ["pan", "tilt", "azimuth", "elevation"]) {
        const angle = sample?.values?.[name];
        byId(name).textContent = Number.isFinite(angle) ? `${angle.toFixed(2)}°` : "—";
    }
}

function showControl({ phase = "offline", holder, interfaceName, mounting, detail } = {}) {
    if (mounting && ["azimuth", "elevation", "roll"].every((key) => Number.isFinite(mounting[key]))
        && Object.entries(mounting).some(([key, value]) => reportedMounting?.[key] !== value)) {
        for (const name of ["azimuth", "elevation", "roll"])
            byId("mounting").elements.namedItem(name).value = mounting[name].toFixed(2);
        reportedMounting = mounting;
    }
    const status = byId("link");
    status.dataset.phase = phase;
    status.textContent = labels[phase];
    const connected = byId("interface");
    connected.closest("div").hidden = phase !== "online";
    connected.textContent = phase === "online" ? interfaceName || "—" : "—";
    const hint = byId("control-state");
    hint.textContent = holder ? holder + "占用中，请在任务页操作"
        : detail || (phase === "offline" ? "请连接转台" : "");
    hint.hidden = !hint.textContent;
}

function result(message, outcome) {
    byId("command-feedback").hidden = false;
    controlResult.textContent = message;
    controlResult.dataset.outcome = outcome;
}

function send(action, label, values = {}) {
    if (socket?.readyState !== WebSocket.OPEN) {
        result("控制连接已断开", "error");
        return;
    }
    const requestId = Array.from(crypto.getRandomValues(new Uint8Array(8)),
        (byte) => byte.toString(16).padStart(2, "0")).join("");
    request = { requestId, label };
    socket.send(JSON.stringify({ op: "gimbalCommand", id: requestId, args: { action, values, requestId } }));
    byId("command-feedback").hidden = true;
}

function numericValues(fields) {
    return Object.fromEntries(Array.from(fields, (field) => [field.name, field.valueAsNumber]));
}

for (const input of document.querySelectorAll(".gimbal-positioning input[min][max]")) {
    input.placeholder = input.min + "–" + input.max;
}

for (const [id, action, label] of [
    ["move-mechanical", "moveMechanical", "转台角定位"],
    ["move-world", "moveWorld", "世界角定位"],
]) {
    const group = byId(id);
    const fields = group.querySelectorAll("input");
    group.querySelector("button").addEventListener("click", () => {
        if (![...fields, speeds.panSpeed, speeds.tiltSpeed].every((field) => field.reportValidity())) return;
        send(action, label, { ...numericValues(fields),
            panSpeed: speeds.panSpeed.valueAsNumber, tiltSpeed: speeds.tiltSpeed.valueAsNumber });
    });
}

for (const [id, action, label, speed] of [
    ["mounting", "mount", "安装标定"],
    ["scan-pan", "scanPan", "水平扇扫", "panSpeed"],
    ["scan-tilt", "scanTilt", "俯仰扇扫", "tiltSpeed"],
]) {
    byId(id).addEventListener("submit", (event) => {
        event.preventDefault();
        const params = numericValues(event.currentTarget.querySelectorAll("input"));
        if (action === "scanTilt" && params.from > params.to) {
            result("俯仰下限不能高于上限", "error");
            return;
        }
        if (speed) {
            if (!speeds[speed].reportValidity()) return;
            params.speed = speeds[speed].valueAsNumber;
        }
        send(action, label, params);
    });
}
byId("rotate-pan").addEventListener("click", () => {
    if (speeds.panSpeed.reportValidity()) send("rotatePan", "水平循环", { speed: speeds.panSpeed.valueAsNumber });
});
for (const button of document.querySelectorAll("[data-gimbal-stop]"))
    button.addEventListener("click", () => send("stop", "停止"));
for (const slider of document.querySelectorAll("[data-speed-field]")) {
    const input = byId(slider.dataset.speedField);
    slider.min = input.min;
    slider.max = input.max;
    slider.step = input.step;
    slider.value = input.value;
    slider.addEventListener("input", () => { input.value = slider.value; });
    input.addEventListener("input", () => {
        if (input.validity.valid) slider.value = input.value;
    });
}

function connect() {
    const url = new URL("/control", location.href);
    url.protocol = location.protocol === "https:" ? "wss:" : "ws:";
    socket = new WebSocket(url);
    bindDeviceConnection(socket);
    const initialId = "gimbal-init";
    socket.addEventListener("open", () => {
        history.length = 0;
        showSample();
        drawAngles(history);
        socket.send(JSON.stringify({ op: "getState", id: initialId, args: {} }));
    });
    socket.addEventListener("message", ({ data }) => {
        let wire;
        try { wire = JSON.parse(data); }
        catch { return; }
        const message = wire?.type === "reply" ? wire.body : wire;
        if (!message) return;
        if (wire.type === "reply" && wire.id === initialId && message.control) {
            byId("mode").hidden = !message.demo;
            showControl(message.control);
            return;
        }
        switch (message.type) {
        case "sample":
            history.push(message);
            if (history.length > 300) history.shift();
            showSample(message);
            drawAngles(history);
            break;
        case "controlState":
            showControl(message.control);
            break;
        case "gimbalResult":
            if (request?.requestId === message.requestId) {
                const success = request.label === "安装标定" ? "安装标定已应用" : "已提交 " + request.label;
                result(message.ok ? success : message.message, message.ok ? "ok" : "error");
                request = undefined;
            }
            break;
        case "error":
            if (wire.type !== "reply" || wire.id === request?.requestId || wire.id === initialId) {
                result(message.message ?? message.code ?? "控制请求失败", "error");
                if (wire.id !== initialId) request = undefined;
            }
            break;
        }
    });
    socket.addEventListener("close", () => {
        showControl({ phase: "disconnected" });
        if (request) {
            result("连接中断，未收到命令结果", "error");
            request = undefined;
        }
        setTimeout(connect, 1500);
    });
}

connect();
