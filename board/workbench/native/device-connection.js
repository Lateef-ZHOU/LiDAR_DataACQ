import { comboBox } from "./combo-box.js";

// Shared by all device pages, on the page's existing control socket.
export function deviceConnection(resourceLabel = "") {
    const summary = [...document.querySelectorAll("details > summary")]
        .find(element => element.textContent.trim() === "设备连接");
    if (!summary) throw new Error("Missing device connection section");
    const stylesheet = document.createElement("link");
    stylesheet.rel = "stylesheet";
    stylesheet.href = new URL("./device-connection.css", import.meta.url).href;
    document.head.append(stylesheet);
    const form = document.createElement("form");
    form.className = "device-connection";
    const picker = resourceLabel ? `<div class="device-connection-picker">
            <label><span></span><select></select></label>
            <button type="button" data-op="enumerateConnections">刷新</button>
        </div>` : "";
    form.innerHTML = `${picker}<div class="device-connection-actions">
            <button type="submit">连接</button>
            <button type="button" data-op="disconnect">断开</button>
        </div>
        <output role="status"></output>`;
    (summary.parentElement.querySelector(".device-section-body") ?? summary.parentElement).append(form);
    const select = form.querySelector("select");
    const combo = select ? comboBox(select, { opaque: true }) : null;
    if (select) form.querySelector("span").textContent = resourceLabel;
    const refresh = form.querySelector('[data-op="enumerateConnections"]');
    const open = form.querySelector('[type="submit"]');
    const close = form.querySelector('[data-op="disconnect"]');
    const feedback = form.querySelector("output");
    let socket, pending, timeout, sequence = 0;
    const controls = () => {
        const online = socket?.readyState === WebSocket.OPEN;
        if (refresh) refresh.disabled = !online || !!pending;
        if (select) select.disabled = !select.options.length;
        open.disabled = !online || !!pending || (combo !== null && !combo.selected());
        close.disabled = !online || !!pending;
    };
    function complete() {
        clearTimeout(timeout);
        pending = undefined;
    }
    function send(op, args = {}) {
        if (socket?.readyState !== WebSocket.OPEN || pending) return;
        pending = { id: "device-connection-" + ++sequence, op };
        feedback.textContent = op === "enumerateConnections" ? "正在枚举…" : "正在提交…";
        socket.send(JSON.stringify({ op, id: pending.id, args }));
        timeout = setTimeout(() => {
            complete();
            feedback.textContent = "请求超时，请确认设备状态";
            controls();
        }, 5000);
        controls();
    }
    refresh?.addEventListener("click", () => send("enumerateConnections"));
    select?.addEventListener("change", controls);
    form.addEventListener("submit", event => {
        event.preventDefault();
        if (!open.disabled) send("connect", combo ? { resource: combo.selected().id } : {});
    });
    close.addEventListener("click", () => send("disconnect"));
    combo?.setOptions([]);
    controls();
    return current => {
        socket = current;
        current.addEventListener("open", () => {
            if (socket !== current) return;
            if (combo) send("enumerateConnections");
            else controls();
        });
        current.addEventListener("message", ({ data }) => {
            if (socket !== current || typeof data !== "string") return;
            let wire;
            try { wire = JSON.parse(data); } catch { return; }
            if (wire?.type === "connectionError") {
                feedback.textContent = wire.message;
            } else if (pending && wire?.type === "reply" && wire.id === pending.id) {
                const { op } = pending;
                complete();
                const body = wire.body ?? {};
                if (body.type === "connectionOptions") {
                    combo?.setOptions(body.options);
                    feedback.textContent = body.options.length ? "" : "未发现可用" + resourceLabel;
                } else if (body.type === "accepted") {
                    if (feedback.textContent === "正在提交…") feedback.textContent = "";
                } else {
                    if (op === "enumerateConnections") combo?.setOptions([]);
                    feedback.textContent = body.message ?? wire.message ?? "请求未完成";
                }
            } else return;
            controls();
        });
        current.addEventListener("close", () => {
            if (socket !== current) return;
            complete();
            feedback.textContent = "网页连接已断开";
            controls();
        });
    };
}
