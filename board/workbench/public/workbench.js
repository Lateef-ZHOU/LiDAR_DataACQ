import { readTaskSettings } from "./task-settings.js";

const byId = (id) => document.getElementById(id);
const labels = { offline: "未连接", connecting: "连接中", online: "已连接", disconnecting: "断开中" };
const taskRows = new Map();
let socket;
let snapshot = { devices: [], tasks: [], logs: [] };

function send(message) {
    if (socket?.readyState === WebSocket.OPEN) socket.send(JSON.stringify(message));
}

function pageAddress(port, path) {
    const url = new URL(path, location.href);
    if (port !== undefined) url.port = port;
    return url.href;
}

function pageLink(port, path, label) {
    const link = document.createElement("a");
    link.href = pageAddress(port, path);
    link.target = "_blank";
    link.rel = "noopener";
    link.textContent = label;
    return link;
}

function entry(name, status, actions) {
    const label = document.createElement("strong");
    label.textContent = name;
    const text = document.createElement("span");
    text.textContent = status;
    text.className = "subtext";
    const summary = document.createElement("div");
    summary.append(label, text);
    const buttons = document.createElement("div");
    buttons.className = "actions";
    buttons.append(...actions);
    const item = document.createElement("li");
    item.append(summary, buttons);
    return item;
}

function action(label, message, disabled = false) {
    const button = document.createElement("button");
    button.textContent = label;
    button.disabled = disabled || socket?.readyState !== WebSocket.OPEN;
    button.addEventListener("click", () => {
        byId("error").textContent = "";
        const command = typeof message === "function" ? message() : message;
        if (command) send(command);
    });
    return button;
}

function renderTasks() {
    const online = socket?.readyState === WebSocket.OPEN;
    for (const { id, name, path, phase, ready, running, blocked } of snapshot.tasks) {
        let row = taskRows.get(id);
        if (!row) {
            const start = action("开始", () => {
                const values = readTaskSettings(id);
                if (values) return { binding: values.binding, settings: values.settings, type: "startTask", id };
            });
            const stop = action("结束", { type: "stopTask", id });
            const link = pageLink(undefined, path, "打开任务页");
            const item = entry(name, "", [start, stop, link]);
            row = { status: item.querySelector(".subtext"), start, stop, link };
            taskRows.set(id, row);
            byId("tasks").append(item);
        }
        const binding = readTaskSettings(id)?.binding;
        const needsSelection = ready && !running && (!binding?.gimbal || !binding.cards.length);
        const issue = needsSelection ? "请在任务页选择转台和采集卡" : blocked;
        row.status.textContent = issue || phase;
        row.start.disabled = !online || !ready || running || !!issue;
        row.stop.disabled = !online || !ready || !running;
        row.link.href = pageAddress(undefined, path);
    }
}

function render() {
    byId("devices").replaceChildren(...snapshot.devices.map(({ id, name, phase, holder, port, path }) => {
        const connected = phase === "online";
        const status = holder ? `${labels[phase]} · ${holder}` : labels[phase] ?? phase;
        return entry(name, status, [action(connected ? "断开" : "连接", { type: connected ? "disconnect" : "connect", device: id },
            phase === "connecting" || phase === "disconnecting"), pageLink(port, path, "打开设备页")]);
    }));
    renderTasks();
    byId("logs").replaceChildren(...snapshot.logs.slice().reverse().map(({ time, message }) => {
        const line = document.createElement("li");
        line.textContent = `${new Date(time).toLocaleTimeString("zh-CN", { hour12: false })}  ${message}`;
        return line;
    }));
}

function connect() {
    const url = new URL("/control", location.href);
    url.protocol = location.protocol === "https:" ? "wss:" : "ws:";
    socket = new WebSocket(url);
    socket.addEventListener("open", () => {
        byId("connection").textContent = "总控已连接";
    });
    socket.addEventListener("message", ({ data }) => {
        const event = JSON.parse(data);
        if (event.type === "snapshot") { snapshot = event; render(); }
        if (event.type === "error") byId("error").textContent = event.message;
    });
    socket.addEventListener("close", () => {
        byId("connection").textContent = "连接中断，正在重连";
        render();
        setTimeout(connect, 1500);
    });
}
window.addEventListener("storage", renderTasks);
connect();
