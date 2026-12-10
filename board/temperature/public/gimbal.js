import { clock, drawTrend } from "./trend.js";

const byId = (id) => document.getElementById(id);
const teal = "#58daca", amber = "#f3b77a";
const charts = [
    { canvas: byId("mechanical"), unit: "°", step: 0.5, gap: 250, series: [["pan", teal, true], ["tilt", amber, true]] },
    { canvas: byId("world"), unit: "°", step: 0.5, gap: 250, series: [["azimuth", teal, true], ["elevation", amber, true]] },
];
const labels = { online: "已收到回报", offline: "回报中断", waiting: "等待回报", disconnected: "服务已断开" };
const history = [];
let pending = false;

function redraw() {
    if (pending) return;
    pending = true;
    requestAnimationFrame(() => {
        pending = false;
        for (const chart of charts) drawTrend(chart, history);
    });
}

new ResizeObserver(redraw).observe(document.querySelector(".trends"));

function showSample(sample) {
    for (const name of ["pan", "tilt", "azimuth", "elevation"]) {
        const angle = sample?.values[name];
        byId(name).textContent = Number.isFinite(angle) ? `${angle.toFixed(2)}°` : "—";
    }
    byId("last").textContent = sample ? `最近回报 ${clock.format(sample.time)}` : "等待回报";
}

function showPhase(phase) {
    const label = byId("link");
    label.dataset.phase = phase;
    label.textContent = labels[phase];
}

function connect() {
    const url = new URL("/gimbal", location.href);
    url.protocol = location.protocol === "https:" ? "wss:" : "ws:";
    const socket = new WebSocket(url);
    socket.addEventListener("message", ({ data }) => {
        const message = JSON.parse(data);
        switch (message.type) {
        case "snapshot":
            history.splice(0, history.length, ...message.samples);
            byId("mode").hidden = !message.demo;
            byId("interface").textContent = message.state.interfaceName;
            byId("mounting").textContent = message.state.mounting
                ? message.state.mounting.map((angle) => `${angle}°`).join(" / ") : "未录入";
            showPhase(message.state.phase);
            showSample(history.at(-1));
            redraw();
            break;
        case "state":
            showPhase(message.state.phase);
            break;
        case "sample":
            history.push(message);
            if (history.length > 300) history.shift();
            showSample(message);
            redraw();
            break;
        }
    });
    socket.addEventListener("close", () => {
        showPhase("disconnected");
        setTimeout(connect, 1500);
    });
}

connect();
