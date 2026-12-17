// Shared by all device pages, on the page's existing control socket.
export function deviceConnection(resourceLabel) {
    const summary = [...document.querySelectorAll("details > summary")]
        .find(element => element.textContent.trim() === "设备连接");
    if (!summary) throw new Error("Missing device connection section");
    const form = document.createElement("form");
    form.className = "device-connection";
    form.innerHTML = `<label><span></span> <select aria-label=""></select></label>
        <button type="button" data-op="enumerateConnections">刷新</button>
        <button type="submit">连接</button>
        <button type="button" data-op="disconnect">断开</button>
        <output role="status"></output>`;
    (summary.parentElement.querySelector(".device-section-body") ?? summary.parentElement).append(form);
    const select = form.querySelector("select");
    form.querySelector("span").textContent = resourceLabel;
    select.setAttribute("aria-label", resourceLabel);
    const refresh = form.querySelector('[data-op="enumerateConnections"]');
    const open = form.querySelector('[type="submit"]');
    const close = form.querySelector('[data-op="disconnect"]');
    const feedback = form.querySelector("output");
    let socket, pending, timeout, sequence = 0, phase, holder, choice = "";
    const controls = () => {
        const online = socket?.readyState === WebSocket.OPEN;
        refresh.disabled = !online || !!pending;
        select.disabled = !online || !!pending || phase !== "offline" || select.options.length < 2;
        open.disabled = select.disabled || !select.value;
        close.disabled = !online || !!pending || !!holder || !["online", "connecting"].includes(phase);
    };
    function setOptions(options) {
        select.replaceChildren(new Option("请选择" + resourceLabel, ""));
        for (const { id, label } of options) {
            const option = new Option(label, id);
            option.title = id;
            select.add(option);
        }
        if (options.some(({ id }) => id === choice)) select.value = choice;
        choice = select.value;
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
    select.addEventListener("change", () => { choice = select.value; controls(); });
    form.addEventListener("submit", event => {
        event.preventDefault();
        if (!open.disabled) send("connect", { resource: select.value });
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
