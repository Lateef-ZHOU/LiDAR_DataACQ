import { deviceConnection } from "./device-connection.js";
const bindDeviceConnection = deviceConnection("串口");
import { clock, createTrend } from "./trend.js";

const byId = (id) => document.getElementById(id);
const fields = {
    SYSMODEL: "", SYSSN: "", TCADJTEMP: "°C", TCACTTEMP: "°C", FANSTARTTEMP: "°C", FANACTTEMP: "°C", FANSPEED: "rpm",
};
const statusText = { online: "已连接", offline: "未连接", connecting: "连接中", disconnecting: "断开中" };
const errors = ["外部错误", "过压", "过流", "过温", "温度传感器开路", "负载短路", "负载开路"];
const plots = [
    { plot: byId("temperature"), unit: "°C", minInterval: 1, series: [
        { field: "TCACTTEMP", label: "温控1", color: "#58daca" },
        { field: "FANACTTEMP", label: "风扇1", color: "#f3b77a" },
    ] },
    { plot: byId("current"), unit: "A", minInterval: 0.1, digits: 3,
        series: [{ field: "TCACTCUR", label: "输出电流", color: "#94ca77" }] },
    { plot: byId("voltage"), unit: "V", minInterval: 0.2, digits: 3,
        series: [{ field: "TCACTVOL", label: "输出电压", color: "#8ca9ff" }] },
].map(createTrend);
const history = [];
const buttons = document.querySelectorAll("button[data-parameter]");
let socket;
let sequence = 0;
let online = false;

function setControls(enabled) {
    online = enabled;
    for (const button of buttons) button.disabled = !enabled;
    byId("tc-setting").disabled = !enabled;
    byId("fan-setting").disabled = !enabled;
}

function send(op, args = {}) {
    const id = String(++sequence);
    socket.send(JSON.stringify({ op, id, args }));
}

setControls(false);

function display(value, unit) {
    if (value == null) return "—";
    if (Number.isFinite(value) && unit && unit !== "rpm") return `${value.toFixed(2)} ${unit}`;
    return unit ? `${value} ${unit}` : String(value);
}

function setLink(text, phase) {
    const label = byId("link");
    label.textContent = text;
    label.dataset.phase = phase;
}

function showState(state) {
    setLink(statusText[state.phase] ?? "状态未知", state.phase);
    setControls(state.phase === "online" && socket?.readyState === WebSocket.OPEN);
    const reports = state.reports ?? {};
    byId("port").textContent = state.port || "—";
    for (const [field, unit] of Object.entries(fields)) byId(field).textContent = display(reports[field], unit);
    for (const field of ["TCSW", "TCOE"]) {
        byId(field).textContent = reports[field] === 1 ? "开" : reports[field] === 0 ? "关" : "—";
    }
    const fault = reports.TCERRORSTATUS;
    byId("TCERRORSTATUS").textContent = fault == null ? "—" : errors.filter((_, bit) => !(fault & (1 << bit))).join("、") || "正常";
    byId("chart-current").textContent = display(reports.TCACTCUR, "A");
    byId("chart-voltage").textContent = display(reports.TCACTVOL, "V");
}

function redraw() {
    for (const plot of plots) plot(history);
}

function showLog(message) {
    const notice = byId("notice");
    notice.textContent = message;
    notice.hidden = !message;
}

function showTime() {
    const time = history.at(-1)?.time;
    byId("last").textContent = time ? clock.format(time) : "—";
}

for (const button of buttons) {
    button.addEventListener("click", () => {
        if (!online || socket?.readyState !== WebSocket.OPEN) {
            showLog("温控控制连接已断开，命令未发送");
            return;
        }
        const { parameter, action = "set", input: inputId, value } = button.dataset;
        const args = { parameter };
        if (inputId) {
            const input = byId(inputId);
            if (!input.reportValidity()) return;
            args.value = input.valueAsNumber;
        } else if (action === "set") {
            args.value = Number(value);
        }
        send(action, args);
        showLog(action === "save" ? "已提交保存请求" : "已提交设置请求");
    });
}

function connect() {
    const endpoint = new URL("/control", location.href);
    endpoint.protocol = location.protocol === "https:" ? "wss:" : "ws:";
    const current = new WebSocket(endpoint);
    bindDeviceConnection(current);
    socket = current;
    current.addEventListener("open", () => {
        if (socket !== current) return;
        setControls(false);
        history.length = 0;
        showTime();
        redraw();
        send("getState");
    });
    current.addEventListener("message", ({ data }) => {
        if (socket !== current || typeof data !== "string") return;
        let wire;
        try { wire = JSON.parse(data); }
        catch { showLog("服务返回了无效的温控数据"); return; }
        const message = wire?.type === "reply" ? wire.body : wire;
        if (!message) return;
        switch (message.type) {
        case "snapshot":
            if (Array.isArray(message.samples) && message.samples.length)
                history.splice(0, history.length, ...message.samples.slice(-300));
            byId("mode").hidden = !message.demo;
            showState(message.state);
            showTime();
            showLog(message.lastLog);
            redraw();
            break;
        case "state":
            showState(message);
            break;
        case "round":
            if (message.state) showState(message.state);
            if (!message.sample) break;
            history.push(message.sample);
            if (history.length > 300) history.shift();
            showTime();
            redraw();
            break;
        case "sample":
            history.push(message);
            if (history.length > 300) history.shift();
            showTime();
            redraw();
            break;
        case "log":
        case "error":
            showLog(message.message ?? message.code ?? "温控请求失败");
            break;
        }
    });
    current.addEventListener("close", () => {
        if (socket !== current) return;
        setControls(false);
        setLink("服务已断开", "offline");
        setTimeout(connect, 1500);
    });
}

connect();
