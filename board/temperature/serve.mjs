import { spawn } from "node:child_process";
import { readFileSync } from "node:fs";
import { createServer } from "node:http";
import { createInterface } from "node:readline";
import { parseArgs } from "node:util";
import { WebSocket, WebSocketServer } from "ws";
import { createGimbalFeed } from "./gimbal-feed.mjs";

const { values: options } = parseArgs({ options: {
    demo: { type: "boolean" },
    source: { type: "string" },
    serial: { type: "string" },
    "gimbal-source": { type: "string" },
    "gimbal-interface": { type: "string" },
    host: { type: "string", default: "127.0.0.1" },
    port: { type: "string", default: "8770" },
    "gimbal-port": { type: "string", default: "8771" },
} });
if (options.demo ? options.source || options.serial : !options.source || !options.serial)
    throw new Error("Select --demo or provide both --source and --serial");
const gimbalProgram = options["gimbal-source"];
const gimbalInterface = options["gimbal-interface"];
if (Boolean(gimbalProgram) !== Boolean(gimbalInterface))
    throw new Error("Supply both --gimbal-source and --gimbal-interface to enable MCZT readout");
const gimbal = options.demo || gimbalProgram ? createGimbalFeed({
    demo: options.demo, program: gimbalProgram, interfaceName: gimbalInterface,
}) : undefined;

function pageServer(html, script, route, endpoint) {
    const assets = new Map([
        ["/", [html, "text/html"]],
        ["/style.css", ["style.css", "text/css"]],
        [`/${script}`, [script, "text/javascript"]],
        ["/trend.js", ["trend.js", "text/javascript"]],
    ].map(([path, [file, type]]) => [path, {
        body: readFileSync(new URL(`./public/${file}`, import.meta.url)), type,
    }]));
    const server = createServer((request, response) => {
        const asset = assets.get(request.url?.split("?", 1)[0]);
        if (!asset || !["GET", "HEAD"].includes(request.method)) {
            response.writeHead(404).end();
            return;
        }
        response.writeHead(200, { "Content-Type": `${asset.type}; charset=utf-8`, "Cache-Control": "no-store" });
        response.end(request.method === "HEAD" ? undefined : asset.body);
    });
    server.on("upgrade", (request, socket, head) => {
        if (request.url !== route) {
            socket.end("HTTP/1.1 404 Not Found\r\nConnection: close\r\n\r\n");
            return;
        }
        endpoint.handleUpgrade(request, socket, head, (client) => endpoint.emit("connection", client));
    });
    return server;
}
const sockets = new WebSocketServer({ noServer: true });
const server = pageServer("index.html", "app.js", "/temperature", sockets);
const gimbalServer = gimbal && pageServer("gimbal.html", "gimbal.js", "/gimbal", gimbal.sockets);

const capacity = 300;
const samples = [];
let state = { type: "state", phase: "connecting", port: options.serial, reports: {} };
let lastLog = "";

sockets.on("connection", (socket) => {
    socket.on("error", (error) => console.error(error.message));
    socket.send(JSON.stringify({ type: "snapshot", demo: !!options.demo, state, samples, lastLog }));
});

function accept(message) {
    switch (message.type) {
    case "state":
        state = message;
        break;
    case "sample":
        samples.push(message);
        if (samples.length > capacity) samples.shift();
        break;
    case "log":
        lastLog = message.message;
        console.error(lastLog);
        break;
    default:
        return;
    }
    const wire = JSON.stringify(message);
    for (const client of sockets.clients) {
        if (client.readyState !== WebSocket.OPEN) continue;
        if (client.bufferedAmount > 64 * 1024) client.terminate();
        else client.send(wire);
    }
}

function demoSample(time) {
    const tick = time / 1000;
    const values = {
        TCACTTEMP: Number((24.4 + 0.28 * Math.sin(tick / 15) + 0.13 * Math.sin(tick / 5)).toFixed(2)),
        FANACTTEMP: Number((29.6 + 0.7 * Math.sin(tick / 23)).toFixed(2)),
        TCACTCUR: Number((0.68 + 0.12 * Math.sin(tick / 8) + 0.025 * Math.cos(tick / 2)).toFixed(2)),
        TCACTVOL: Number((4.28 + 0.22 * Math.cos(tick / 8) + 0.08 * Math.sin(tick / 3)).toFixed(2)),
    };
    accept({ type: "state", phase: "online", port: "示例串口", reports: {
        SYSMODEL: "TCM232", SYSSN: "DEMO-232", TCADJTEMP: 25, FANSTARTTEMP: 28,
        FANSPEED: Math.round(1550 + 80 * Math.sin(tick / 19)), TCSW: 1, TCOE: 1, TCERRORSTATUS: 127,
        ...values,
    } });
    accept({ type: "sample", time, values });
}

let poll;
let source;
let closing = false;

function startSource() {
    if (options.demo) {
        const now = Date.now();
        for (let age = 89; age >= 0; --age) demoSample(now - age * 1000);
        poll = setInterval(() => demoSample(Date.now()), 1000);
        return;
    }
    source = spawn(options.source, [options.serial], { stdio: ["pipe", "pipe", "inherit"] });
    source.stdin.on("error", (error) => { if (!closing) console.error(error.message); });
    source.on("error", (error) => accept({ type: "log", message: error.message }));
    createInterface({ input: source.stdout }).on("line", (line) => {
        try { accept(JSON.parse(line)); }
        catch (error) { console.error(error.message); }
    });
    source.on("close", () => {
        source = undefined;
        if (!closing) accept({ type: "state", phase: "offline", port: options.serial, reports: {} });
    });
}

function close() {
    if (closing) return;
    closing = true;
    clearInterval(poll);
    source?.stdin.end();
    gimbal?.close();
    for (const client of sockets.clients) client.terminate();
    sockets.close();
    server.close();
    gimbalServer?.close();
}

process.on("SIGINT", close);
process.on("SIGTERM", close);
function listen(page, port) {
    return new Promise((resolve, reject) => {
        page.once("error", reject);
        page.listen(Number(port), options.host, () => {
            page.off("error", reject);
            resolve();
        });
    });
}
const results = await Promise.allSettled([listen(server, options.port),
    ...(gimbalServer ? [listen(gimbalServer, options["gimbal-port"])] : [])]);
const failure = results.find((result) => result.status === "rejected");
if (failure) {
    close();
    throw failure.reason;
}
startSource();
gimbal?.start();
console.log(`http://${options.host}:${server.address().port}/`);
if (gimbalServer) console.log(`http://${options.host}:${gimbalServer.address().port}/`);
