// Shared by all device pages, on the page's existing control socket.
export function deviceConnection(resourceLabel) {
    const summary = [...document.querySelectorAll("details > summary")]
        .find(element => element.textContent.trim() === "设备连接");
    if (!summary) throw new Error("Missing device connection section");
    const stylesheet = document.createElement("link");
    stylesheet.rel = "stylesheet";
    stylesheet.href = new URL("./device-connection.css", import.meta.url).href;
    document.head.append(stylesheet);
    const form = document.createElement("form");
    form.className = "device-connection";
    form.innerHTML = `<div class="device-connection-picker">
            <label><span></span><select></select></label>
            <button type="button" data-op="enumerateConnections">刷新</button>
        </div>
        <div class="device-connection-actions">
            <button type="submit">连接</button>
            <button type="button" data-op="disconnect">断开</button>
        </div>
        <output role="status"></output>`;
    (summary.parentElement.querySelector(".device-section-body") ?? summary.parentElement).append(form);
    const select = form.querySelector("select");
    form.querySelector("span").textContent = resourceLabel;
    const refresh = form.querySelector('[data-op="enumerateConnections"]');
    const open = form.querySelector('[type="submit"]');
    const close = form.querySelector('[data-op="disconnect"]');
    const feedback = form.querySelector("output");
    let socket, pending, timeout, sequence = 0, phase, holder, choice;
    let resources = [];
    const selected = () => resources[select.selectedIndex - 1];
    const syncChoice = () => {
        choice = selected()?.id;
        select.title = selected()?.label ?? "";
    };
    const controls = () => {
        const online = socket?.readyState === WebSocket.OPEN;
        refresh.disabled = !online || !!pending;
        select.disabled = !online || !!pending || phase !== "offline" || select.options.length < 2;
        open.disabled = select.disabled || !selected();
        close.disabled = !online || !!pending || !!holder || !["online", "connecting"].includes(phase);
    };
    function setOptions(options) {
        // Opaque backend IDs live only in this JS model, never in option text, values or tooltips.
        resources = options;
        const previous = choice === undefined ? -1 : resources.findIndex(({ id }) => id === choice);
        select.replaceChildren(new Option("请选择" + resourceLabel, ""));
        resources.forEach(({ label }, index) => {
            const option = new Option(label, String(index + 1));
            option.title = label;
            select.add(option);
        });
        select.selectedIndex = previous + 1;
        syncChoice();
    }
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
            feedback.textContent = "请求超时，请刷新确认设备状态";
            controls();
        }, 5000);
        controls();
    }
    refresh.addEventListener("click", () => send("enumerateConnections"));
    select.addEventListener("change", () => { syncChoice(); controls(); });
    form.addEventListener("submit", event => {
        event.preventDefault();
        if (!open.disabled) send("connect", { resource: selected().id });
    });
    close.addEventListener("click", () => send("disconnect"));
    setOptions([]);
    controls();
    return current => {
        socket = current;
        current.addEventListener("open", () => {
            if (socket === current) send("enumerateConnections");
        });
        current.addEventListener("message", ({ data }) => {
            if (socket !== current || typeof data !== "string") return;
            let wire;
            try { wire = JSON.parse(data); } catch { return; }
            if (wire?.type === "connectionState") {
                ({ phase, holder } = wire);
            } else if (wire?.type === "connectionError") {
                feedback.textContent = wire.message;
            } else if (pending && wire?.type === "reply" && wire.id === pending.id) {
                const { op } = pending;
                complete();
                const body = wire.body ?? {};
                if (body.type === "connectionOptions") {
                    ({ phase, holder } = body);
                    setOptions(body.options);
                    feedback.textContent = body.options.length ? "" : "未发现可用" + resourceLabel;
                } else if (body.type === "accepted") {
                    if (feedback.textContent === "正在提交…") feedback.textContent = "";
                } else {
                    if (op === "enumerateConnections") setOptions([]);
                    feedback.textContent = body.message ?? wire.message ?? "请求未完成";
                }
            } else return;
            controls();
        });
        current.addEventListener("close", () => {
            if (socket !== current) return;
            complete();
            phase = undefined;
            feedback.textContent = "网页连接已断开";
            controls();
        });
    };
}
