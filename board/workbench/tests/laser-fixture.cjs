const { createInterface } = require("node:readline");

const publish = (event) => process.stdout.write(JSON.stringify(event) + "\n");
publish({ type: "state", phase: "online", port: "/dev/ttyUSB1",
    reports: { model: "RS-1550-300-MINI", emission: 0, frequencyKhz: 10 },
    widths: [{ index: 4, ns: 200 }] });
publish({ type: "sample", time: Date.now(), values: { laserTemperature: 24.5 } });
createInterface({ input: process.stdin }).on("line", (message) => publish({ type: "log", message }));
