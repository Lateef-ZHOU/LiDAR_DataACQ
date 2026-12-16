import { once } from "node:events";
import { isAbsolute } from "node:path";
import { pathToFileURL } from "node:url";
import { parseArgs } from "node:util";

// A foreground stdin-EOF adapter, not another HTTP or device implementation.
const { values: { serve, native, config, "port-base": base } } = parseArgs({
    options: {
        serve: { type: "string" },
        native: { type: "string" },
        config: { type: "string" },
        "port-base": { type: "string" },
    },
});
if (![serve, native, ...(config === undefined ? [] : [config])].every(p => p && isAbsolute(p))) {
    throw new Error("Specify absolute --serve and --native paths; optional --config must also be absolute.");
}
// Without an override keep the existing desktop launcher ports. An override
// reserves five consecutive ports in the order total/spectrum/temperature/gimbal/laser.
if (base !== undefined && (!/^\d+$/.test(base) || Number(base) < 1024 || Number(base) > 65531)) {
    throw new Error("--port-base must be an integer between 1024 and 65531.");
}
const n = Number(base);
const ports = base === undefined
    ? { total: 8780, spectrum: 8769, temperature: 8770, gimbal: 8771, laser: 8772 }
    : { total: n, spectrum: n + 1, temperature: n + 2, gimbal: n + 3, laser: n + 4 };
const eof = once(process.stdin, "end").then(() => true, () => false);
process.stdin.resume();
const { workbench } = await import(pathToFileURL(serve).href);
const app = await workbench({ host: "127.0.0.1", ports, windowsNative: native, config });
console.log("Windows Workbench HTTP ready at http://127.0.0.1:" + app.ports.total + "/");
const cleanInput = await eof;
const status = await app.close();
if (!cleanInput || status?.code !== 0) process.exitCode = 1;
