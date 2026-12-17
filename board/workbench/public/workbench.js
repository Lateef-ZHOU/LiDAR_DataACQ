import { readTaskSettings } from "./task-settings.js";

const byId = (id) => document.getElementById(id);
const labels = { offline: "未连接", connecting: "连接中", online: "已连接", disconnecting: "断开中" };
const taskRows = new Map();
const deviceRows = new Map();
let socket;
const nativeUi = document.documentElement.dataset.nativeUi === "1";
let requestSequence = 0;

function send(message) {
    if (socket?.readyState !== WebSocket.OPEN) {
        byId("error").textContent = "总控未连接，命令未发送";
        return;
    }
    const { type, ...args } = message;
    socket.send(JSON.stringify(nativeUi ? { op: type, id: String(++requestSequence), args } : message));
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

function action(label, message) {
    const button = document.createElement("button");
    button.textContent = label;
    button.addEventListener("click", () => {
        byId("error").textContent = "";
        const command = typeof message === "function" ? message() : message;
        if (command) send(command);
    });
    return button;
}

function renderTasks(tasks) {
    for (const { id, name, path, phase, blocked } of tasks) {
        let row = taskRows.get(id);
        if (!row) {
            const start = action("开始", () => {
                const values = readTaskSettings(id);
                if (!values) {
                    byId("error").textContent = "请先在任务页填写设备绑定和波束参数";
                    return;
                }
                return { ...values, type: "startTask", id };
            });
            const stop = action("结束", { type: "stopTask", id });
            const link = pageLink(undefined, path, "打开任务页");
            const item = entry(name, "", [start, stop, link]);
            row = { status: item.querySelector(".subtext"), link };
            taskRows.set(id, row);
            byId("tasks").append(item);
        }
        row.status.textContent = blocked || phase;
        row.link.href = pageAddress(undefined, path);
    }
}

function render({ devices, tasks, logs }) {
    for (const { id, name, phase, holder, port, path } of devices) {
        let row = deviceRows.get(id);
        if (!row) {
            const link = path ? pageLink(port, path, "打开设备页") : null;
            const item = entry(name, "", [
                action("连接", { type: "connect", device: id }),
                action("断开", { type: "disconnect", device: id }),
                ...(link ? [link] : []),
            ]);
            row = { status: item.querySelector(".subtext"), link };
            deviceRows.set(id, row);
            byId("devices").append(item);
        }
        const label = labels[phase] ?? phase;
        row.status.textContent = holder ? `${label} · ${holder}` : label;
        if (row.link && path) row.link.href = pageAddress(port, path);
    }
    renderTasks(tasks);
    byId("logs").replaceChildren(...logs.slice().reverse().map(({ time, message }) => {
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
        if (nativeUi) send({ type: "getState" });
        byId("connection").textContent = "总控已连接";
    });
    socket.addEventListener("message", ({ data }) => {
        const wire = JSON.parse(data);
        const event = nativeUi && wire.type === "reply" ? wire.body : wire;
        if (event.type === "snapshot") render(event);
        if (event.type === "error") byId("error").textContent = event.message;
    });
    socket.addEventListener("close", () => {
        byId("connection").textContent = "连接中断，正在重连";
        setTimeout(connect, 1500);
    });
}
connect();
