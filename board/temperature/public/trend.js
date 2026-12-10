export const clock = new Intl.DateTimeFormat("zh-CN", { hour: "2-digit", minute: "2-digit", second: "2-digit", hour12: false });

export function drawTrend({ canvas, series, unit, step, gap = 1800 }, history) {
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
    for (const [field, color, wraps] of series) {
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
            if (!previous || point.time - previous.time > gap || (wraps && Math.abs(value - previous.value) >= 180)) ctx.moveTo(x, y);
            else ctx.lineTo(x, y);
            previous = { time: point.time, value };
        }
        ctx.stroke();
    }
}
