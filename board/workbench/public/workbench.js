const byId = (id) => document.getElementById(id);
const labels = { offline: "未连接", connecting: "连接中", online: "已连接", disconnecting: "断开中" };
const form = byId("create");
let socket;
let snapshot = { devices: [], tasks: [], logs: [] };

function send(message) {
    if (socket?.readyState === WebSocket.OPEN) socket.send(JSON.stringify(message));
}

function pageLink(port, path, label) {
    const link = document.createElement("a");
    const url = new URL(path, location.href);
    url.port = port;
    link.href = url;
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
    button.addEventListener("click", () => send(message));
    return button;
}

function render() {
    byId("devices").replaceChildren(...snapshot.devices.map(({ id, name, phase, holder, port, path }) => {
        const connected = phase === "online";
        const status = holder ? `${labels[phase]} · ${holder}` : labels[phase] ?? phase;
        return entry(name, status, [action(connected ? "断开" : "连接", { type: connected ? "disconnect" : "connect", device: id },
            phase === "connecting" || phase === "disconnecting"), pageLink(port, path, "打开设备页")]);
    }));
    byId("tasks").replaceChildren(...snapshot.tasks.map(({ id, name, port, path, phase }) => entry(name,
        `${phase ?? "空闲"} · 端口 ${port}`, [action("销毁", { type: "destroyTask", id }), pageLink(port, path, "打开任务页")])));
    byId("empty").hidden = snapshot.tasks.length > 0;
    byId("logs").replaceChildren(...snapshot.logs.slice().reverse().map(({ time, message }) => {
        const line = document.createElement("li");
        line.textContent = `${new Date(time).toLocaleTimeString("zh-CN", { hour12: false })}  ${message}`;
        return line;
    }));
}

form.addEventListener("submit", (event) => {
    event.preventDefault();
    byId("error").textContent = "";
    send({ type: "createTask", kind: new FormData(form).get("kind") });
});

function connect() {
    const url = new URL("/control", location.href);
    url.protocol = location.protocol === "https:" ? "wss:" : "ws:";
    socket = new WebSocket(url);
    socket.addEventListener("open", () => {
        byId("connection").textContent = "总控已连接";
        form.querySelector("button").disabled = false;
    });
    socket.addEventListener("message", ({ data }) => {
        const event = JSON.parse(data);
        if (event.type === "snapshot") { snapshot = event; render(); }
        if (event.type === "error") byId("error").textContent = event.message;
    });
    socket.addEventListener("close", () => {
        byId("connection").textContent = "连接中断，正在重连";
        form.querySelector("button").disabled = true;
        render();
        setTimeout(connect, 1500);
    });
}
connect();
