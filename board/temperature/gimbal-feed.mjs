import { spawn } from "node:child_process";
import { createInterface } from "node:readline";
import { WebSocket, WebSocketServer } from "ws";

export function createGimbalFeed({ demo, program, interfaceName, mounting }) {
    const sockets = new WebSocketServer({ noServer: true });
    const capacity = 300;
    const interval = 100;
    const samples = [];
    const state = { phase: "waiting", interfaceName: demo ? "示例网卡" : interfaceName, mounting };
    let child;
    let timer;
    let expiry;
    let closing = false;

    sockets.on("connection", (client) => {
        client.on("error", (error) => console.error(error.message));
        client.send(JSON.stringify({ type: "snapshot", demo: !!demo, state, samples }));
    });

    function send(message) {
        const wire = JSON.stringify(message);
        for (const client of sockets.clients) {
            if (client.readyState !== WebSocket.OPEN) continue;
            if (client.bufferedAmount > 64 * 1024) client.terminate();
            else client.send(wire);
        }
    }

    function setPhase(phase) {
        if (state.phase === phase) return;
        state.phase = phase;
        send({ type: "state", state });
    }

    function append(sample) {
        samples.push(sample);
        if (samples.length > capacity) samples.shift();
        setPhase("online");
        send(sample);
        clearTimeout(expiry);
        expiry = setTimeout(() => setPhase("offline"), 1500);
    }

    function demoSample(time) {
        const pan = 158 + 4 * Math.sin(time / 3800);
        const tilt = 5 + 1.2 * Math.sin(time / 3100);
        append({ type: "sample", time, values: { pan, tilt, azimuth: pan, elevation: tilt } });
    }

    function start() {
        if (demo) {
            const now = Date.now();
            for (let age = capacity - 1; age >= 0; --age) demoSample(now - age * interval);
            timer = setInterval(() => demoSample(Date.now()), interval);
            return;
        }
        child = spawn(program, [interfaceName, ...(mounting ?? [])], { stdio: ["pipe", "pipe", "inherit"] });
        child.stdin.on("error", (error) => { if (!closing) console.error(error.message); });
        child.on("error", (error) => console.error(error.message));
        createInterface({ input: child.stdout }).on("line", (line) => {
            try {
                const sample = JSON.parse(line);
                if (sample.type === "sample") append(sample);
            } catch (error) { console.error(error.message); }
        });
        child.on("close", () => {
            child = undefined;
            clearTimeout(expiry);
            if (!closing) setPhase("offline");
        });
    }

    function close() {
        closing = true;
        clearInterval(timer);
        clearTimeout(expiry);
        child?.stdin.end();
        for (const client of sockets.clients) client.terminate();
        sockets.close();
    }

    return { sockets, start, close };
}
