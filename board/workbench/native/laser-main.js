import { deviceConnection } from "./device-connection.js";
const bindDeviceConnection = deviceConnection("串口");
import { createTrend } from "./trend.js";

const byId = (id) => document.getElementById(id);
const labels = { offline: "未连接", connecting: "连接中", online: "已连接", disconnecting: "断开中" };
const alarmLabels = ["光频率1", "光功率1", "光频率2", "光功率2", "Seed过流", "PA1过流", "PA2过流", "PA3过流",
    "温度点1", "温度点2", "温度点3", "TEC温度1", "TEC温度2", "TEC温度3", "TEC温度4", "供电电压"];
const graphs = [
    { plot: byId("temperature"), unit: "°C",
        series: [{ field: "laserTemperature", color: "#58daca" }, { field: "mcuTemperature", color: "#f3b77a" }] },
    { plot: byId("current"), unit: "A", digits: 3, series: [
        { field: "sdCurrent", color: "#58daca" }, { field: "pa1Current", color: "#f3b77a" },
        { field: "pa2Current", color: "#94ca77" }, { field: "pa3Current", color: "#c199f9" },
    ] },
    { plot: byId("voltage"), unit: "V", digits: 3,
        series: [{ field: "voltage", color: "#8ca9ff" }, { field: "pztOffset", color: "#f3b77a" }] },
];
for (const { series } of graphs)
    for (const channel of series) {
        const legend = document.querySelector(`[data-series="${channel.field}"]`);
        channel.label = legend.textContent;
        legend.style.setProperty("--trace", channel.color);
    }
const plots = graphs.map(createTrend);

const widthSelect = byId("width");
const powerInput = byId("power");
let socket;
let history = [];
let sequence = 0;
let online = false;

function setControls(enabled) {
    online = enabled;
    for (const id of ["refresh", "stop", "internal", "external", "frequency", "power"])
        byId(id).disabled = !enabled;
    widthSelect.disabled = byId("emit").disabled = !enabled || !widthSelect.options.length;
}

function sendWire(op, args = {}) {
    const id = String(++sequence);
    socket.send(JSON.stringify({ op, id, args }));
}

setControls(false);

const draw = () => { for (const plot of plots) plot(history); };
const readout = (id, value) => { byId(id).textContent = value ?? "—"; };
const format = (value, unit, digits = 0) => Number.isFinite(value) ? `${value.toFixed(digits)} ${unit}` : null;

function notice(text) {
    const element = byId("notice");
    element.textContent = text;
    element.hidden = !text;
}

function state(event) {
    const { phase } = event;
    byId("link").dataset.phase = phase;
    readout("link", labels[phase]);
    readout("port", event.port);
    const options = event.widths ?? [];
    if (options.length !== widthSelect.options.length || options.some(({ index, ns }, i) => {
        const option = widthSelect.options[i];
        return option.value !== String(index) || option.text !== String(ns);
    })) {
        const previous = widthSelect.value;
        widthSelect.replaceChildren(...options.map(({ index, ns }) => new Option(String(ns), String(index))));
        if (options.some(({ index }) => String(index) === previous)) widthSelect.value = previous;
    }
    setControls(phase === "online" && socket?.readyState === WebSocket.OPEN);
    const { model, serial, emission, internal, widthIndex, frequencyKhz, powerPercent, alarms } = event.reports ?? {};
    readout("model", model);
    readout("serial", serial);
    readout("emission", emission === 1 ? "出光" : emission === 0 ? "关光" : null);
    byId("emission").dataset.active = String(emission === 1);
    readout("mode-readback", internal === true ? "内控" : internal === false ? "外控" : null);
    readout("width-readback", format(options.find(({ index }) => index === widthIndex)?.ns, "ns"));
    readout("frequency-readback", format(frequencyKhz, "kHz"));
    readout("power-readback", format(powerPercent, "%", 1));
    readout("alarms", alarms === 0 ? "无" : Number.isInteger(alarms) ?
        alarmLabels.filter((_, bit) => alarms & (1 << bit)).join("、") : null);
    byId("alarms").dataset.active = String(Number.isInteger(alarms) && alarms !== 0);
    if (phase === "connecting") {
        history = [];
        draw();
    }
}

function send(command) {
    if (!online || socket?.readyState !== WebSocket.OPEN) {
        notice("激光控制连接已断开，命令未发送");
        return;
    }
    const { type, ...args } = command;
    sendWire(type, args);
}

byId("refresh").addEventListener("click", () => send({ type: "refreshWidths" }));
byId("stop").addEventListener("click", () => send({ type: "stop" }));
byId("internal").addEventListener("click", () => send({ type: "mode", internal: true }));
byId("external").addEventListener("click", () => send({ type: "mode", internal: false }));
byId("emit").addEventListener("click", () => {
    if (!widthSelect.value || !powerInput.reportValidity()) return;
    send({ type: "emit", widthIndex: Number(widthSelect.value), frequencyKhz: Number(byId("frequency").value),
        powerPercent: powerInput.valueAsNumber });
});

function connect() {
    const url = new URL("/control", location.href);
    url.protocol = location.protocol === "https:" ? "wss:" : "ws:";
    const current = new WebSocket(url);
    bindDeviceConnection(current);
    socket = current;
    current.addEventListener("open", () => {
        if (socket !== current) return;
        setControls(false);
        history = [];
        draw();
        sendWire("getState");
    });
    current.addEventListener("message", ({ data }) => {
        if (socket !== current || typeof data !== "string") return;
        let wire;
        try { wire = JSON.parse(data); }
        catch { notice("服务返回了无效的激光器状态"); return; }
        const event = wire?.type === "reply" ? wire.body : wire;
        if (!event) return;
        if (event.type === "snapshot") {
            notice("");
            if (Array.isArray(event.samples) && event.samples.length)
                history = event.samples.slice(-300);
            state(event.state);
            draw();
        } else if (event.type === "state") {
            state(event);
        } else if (event.type === "sample") {
            history.push(event);
            if (history.length > 300) history.shift();
            draw();
        } else if (event.type === "log" || event.type === "error") {
            notice(event.message ?? event.code ?? "激光器请求失败");
        }
    });
    current.addEventListener("close", () => {
        if (socket !== current) return;
        setControls(false);
        state({ phase: "offline", reports: {}, widths: [] });
        notice("Web 连接中断，正在重连");
        setTimeout(connect, 1500);
    });
}

connect();
