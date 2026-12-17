import { clock, drawTrend } from "./trend.js";

const byId = (id) => document.getElementById(id);
const fields = {
    SYSMODEL: "", SYSSN: "", TCADJTEMP: "°C", TCACTTEMP: "°C", FANSTARTTEMP: "°C", FANACTTEMP: "°C", FANSPEED: "rpm",
};
const statusText = { online: "串口已连接", offline: "串口未连接", connecting: "正在打开串口" };
const errors = ["外部错误", "过压", "过流", "过温", "温度传感器开路", "负载短路", "负载开路"];
const plots = [
    { canvas: byId("temperature"), unit: "°C", step: 1, series: [["TCACTTEMP", "#58daca"], ["FANACTTEMP", "#f3b77a"]] },
    { canvas: byId("current"), unit: "A", step: 0.1, series: [["TCACTCUR", "#94ca77"]] },
    { canvas: byId("voltage"), unit: "V", step: 0.2, series: [["TCACTVOL", "#8ca9ff"]] },
];
const history = [];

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
    setLink(statusText[state.phase] ?? "等待串口", state.phase);
    const reports = state.reports;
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

let pending = false;
function redraw() {
    if (pending) return;
    pending = true;
    requestAnimationFrame(() => {
        pending = false;
        for (const plot of plots) drawTrend(plot, history);
    });
}

new ResizeObserver(redraw).observe(document.querySelector(".trends"));

function showLog(message) {
    const notice = byId("notice");
    notice.textContent = message;
    notice.hidden = !message;
}

function showTime() {
    const time = history.at(-1)?.time;
    byId("last").textContent = time ? `最近回报 ${clock.format(time)}` : "等待回报";
}

function connect() {
    const native = document.documentElement.dataset.nativeUi === "1";
    const endpoint = new URL(native ? "/control" : "/temperature", location.href);
    endpoint.protocol = location.protocol === "https:" ? "wss:" : "ws:";
    const socket = new WebSocket(endpoint);
    const requestId = "temperature-init";
    const append = (sample) => {
        history.push(sample);
        if (history.length > 300) history.shift();
        showTime();
        redraw();
    };
    if (native) socket.addEventListener("open", () => {
        history.length = 0;
        showTime();
        redraw();
        socket.send(JSON.stringify({ op: "getState", id: requestId, args: {} }));
    });
    socket.addEventListener("message", ({ data }) => {
        const message = JSON.parse(data);
        switch (message.type) {
        case "snapshot":
            history.splice(0, history.length, ...message.samples);
            byId("mode").hidden = !message.demo;
            showState(message.state);
            showTime();
            showLog(message.lastLog);
            redraw();
            break;
        case "state":
            showState(message);
            break;
        case "reply":
            if (native && message.id === requestId && message.body?.type === "state") {
                showState(message.body);
            }
            break;
        case "round":
            if (native && message.state) showState(message.state);
            if (native && message.sample) append(message.sample);
            break;
        case "sample":
            append(message);
            break;
        case "log":
            showLog(message.message);
            break;
        }
    });
    socket.addEventListener("close", () => {
        setLink("服务已断开", "offline");
        setTimeout(connect, 1500);
    });
}

connect();
