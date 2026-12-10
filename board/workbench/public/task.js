const byId = (id) => document.getElementById(id);
const form = byId("settings");
let socket;

function initialize(task) {
    byId("name").textContent = task.name;
    document.title = `${task.name} · LiDAR`;
    const count = task.kind === "fixed" ? 1 : 4;
    for (let i = 0; i < count; ++i) {
        const label = document.createElement("label");
        label.textContent = `第 ${i + 1} 束世界方位角（°）`;
        const input = document.createElement("input");
        input.type = "number";
        input.name = "azimuth";
        input.step = "any";
        input.required = true;
        input.value = i * 90;
        label.append(input);
        byId("beams").append(label);
    }
}

function show(task) {
    if (!byId("beams").childElementCount) initialize(task);
    byId("phase").textContent = task.phase ?? "空闲";
    byId("beam").textContent = task.beam ?? "—";
    byId("delivered").textContent = task.delivered ?? "—";
    byId("scope").textContent = task.scope ?? "—";
    byId("preview").hidden = !task.preview?.length;
    byId("preview-beams").replaceChildren(...(task.preview ?? []).map(({ pan, tilt, valid }) => {
        const beam = document.createElement("li");
        beam.textContent = `水平 ${pan.toFixed(2)}°，俯仰 ${tilt.toFixed(2)}°${valid ? "" : "，超出范围"}`;
        return beam;
    }));
    form.querySelector("fieldset").disabled = !!task.running;
    byId("stop").disabled = !task.running;
    byId("logs").replaceChildren(...task.logs.slice().reverse().map(({ time, message }) => {
        const line = document.createElement("li");
        line.textContent = `${new Date(time).toLocaleTimeString("zh-CN", { hour12: false })}  ${message}`;
        return line;
    }));
}

function send(command) {
    if (socket?.readyState === WebSocket.OPEN) socket.send(JSON.stringify(command));
}
form.addEventListener("submit", (event) => {
    event.preventDefault();
    byId("error").textContent = "";
    const formData = new FormData(form);
    send({ type: event.submitter?.value === "preview" ? "preview" : "start", settings: {
        azimuths: formData.getAll("azimuth").map(Number), elevation: Number(formData.get("elevation")),
        accumSec: Number(formData.get("accum")), settleSec: Number(formData.get("settle")),
        panSpeed: Number(formData.get("panSpeed")), tiltSpeed: Number(formData.get("tiltSpeed")),
    } });
});
byId("stop").addEventListener("click", () => send({ type: "stop" }));

function connect() {
    const url = new URL(`${location.pathname}/updates`, location.href);
    url.protocol = location.protocol === "https:" ? "wss:" : "ws:";
    socket = new WebSocket(url);
    socket.addEventListener("open", () => { byId("connection").textContent = "任务页在线"; });
    socket.addEventListener("message", ({ data }) => {
        const message = JSON.parse(data);
        if (message.type === "state") show(message.task);
        if (message.type === "error") byId("error").textContent = message.message;
    });
    socket.addEventListener("close", () => {
        byId("connection").textContent = "任务页连接中断";
        form.querySelector("fieldset").disabled = byId("stop").disabled = true;
        setTimeout(connect, 1500);
    });
}
connect();
