import { createInterface } from "node:readline";
import { spawn } from "node:child_process";

export function serialConnection(program, port, publish, label) {
    let current;
    const setPhase = (phase) => publish({ type: "state", phase, port, reports: {} });
    function open() {
        if (current) return;
        if (!program || !port) throw new Error(`尚未配置${label}串口`);
        const child = spawn(program, [port], { stdio: ["pipe", "pipe", "inherit"] });
        const record = current = { child, stopping: false };
        setPhase("connecting");
        child.stdin.on("error", (error) => { if (!record.stopping) console.error(error.message); });
        child.on("error", (error) => publish({ type: "log", message: error.message }));
        createInterface({ input: child.stdout }).on("line", (line) => {
            try { if (!record.stopping) publish(JSON.parse(line)); }
            catch (error) { console.error(error.message); }
        });
        record.done = new Promise((resolve) => child.once("close", () => {
            current = undefined;
            setPhase("offline");
            resolve();
        }));
    }
    function close() {
        if (!current) return;
        if (!current.stopping) {
            current.stopping = true;
            current.child.stdin.end();
            setPhase("disconnecting");
        }
        return current.done;
    }
    function send(command) {
        if (!current?.child.stdin.writable || current.stopping) throw new Error(`请在总控连接${label}`);
        current.child.stdin.write(JSON.stringify(command) + "\n");
    }
    return { open, close, send };
}
