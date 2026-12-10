const byId = (id) => document.getElementById(id);
const clock = new Intl.DateTimeFormat("zh-CN", { hour: "2-digit", minute: "2-digit", second: "2-digit", hour12: false });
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

function draw({ canvas, series, unit, step }) {
    const { width, height } = canvas.getBoundingClientRect();
    if (width < 90 || height < 65) return;
    const dpr = window.devicePixelRatio;
    canvas.width = Math.round(width * dpr);
    canvas.height = Math.round(height * dpr);
    const ctx = canvas.getContext("2d");
    ctx.scale(dpr, dpr);

    const left = 53, right = width - 14, top = 17, bottom = height - 25;
    const latest = history.at(-1)?.time ?? Date.now();
    const earliest = Math.min(history[0]?.time ?? latest, latest - 1000);
    const values = history.flatMap((point) => series.map(([field]) => point.values[field])).filter(Number.isFinite);
    const low = values.length ? Math.min(...values) : 0;
    const high = values.length ? Math.max(...values) : 4 * step;
    const increment = Math.max(step, Math.ceil((high - low) / (step * 3)) * step);
    const start = Math.floor(low / increment) * increment;
    const xAt = (at) => left + (right - left) * (at - earliest) / (latest - earliest);
    const yAt = (value) => bottom - (bottom - top) * (value - start) / (4 * increment);

    ctx.font = "11px 'Segoe UI', 'Microsoft YaHei UI', sans-serif";
    ctx.fillStyle = "#9aabc0";
    ctx.strokeStyle = "#27364b";
    ctx.textAlign = "right";
    ctx.textBaseline = "middle";
    ctx.beginPath();
    for (let row = 0; row <= 4; ++row) {
        const value = start + increment * row;
        const y = yAt(value);
        ctx.moveTo(left, y);
        ctx.lineTo(right, y);
        ctx.fillText(`${Number(value.toFixed(2))} ${unit}`, left - 8, y);
    }
    const columns = width < 400 ? 3 : 6;
    for (let col = 0; col <= columns; ++col) {
        const time = earliest + (latest - earliest) * col / columns;
        const x = xAt(time);
        ctx.moveTo(x, top);
        ctx.lineTo(x, bottom);
        ctx.textAlign = col === 0 ? "left" : col === columns ? "right" : "center";
        if (history.length) ctx.fillText(clock.format(time), x, bottom + 15);
    }
    ctx.stroke();

    if (!values.length) {
        ctx.textAlign = "center";
        ctx.fillText("等待回报", (left + right) / 2, (top + bottom) / 2);
        return;
    }
    ctx.lineWidth = 1.7;
    ctx.lineJoin = "round";
    for (const [field, color] of series) {
        ctx.strokeStyle = color;
        ctx.beginPath();
        let previous;
        for (const point of history) {
            const value = point.values[field];
            if (!Number.isFinite(value)) {
                previous = undefined;
                continue;
            }
            const x = xAt(point.time), y = yAt(value);
            if (previous === undefined || point.time - previous > 1800) ctx.moveTo(x, y);
            else ctx.lineTo(x, y);
            previous = point.time;
        }
        ctx.stroke();
    }
}

let pending = false;
function redraw() {
    if (pending) return;
    pending = true;
    requestAnimationFrame(() => {
        pending = false;
        for (const plot of plots) draw(plot);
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
    const endpoint = new URL("/temperature", location.href);
    endpoint.protocol = location.protocol === "https:" ? "wss:" : "ws:";
    const socket = new WebSocket(endpoint);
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
        case "sample":
            history.push(message);
            if (history.length > 300) history.shift();
            showTime();
            redraw();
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
