const readline = require("node:readline");

const report = { SYSMODEL: "TCM232", SYSSN: "FIXTURE-232", TCACTTEMP: 24.75, FANACTTEMP: 29.5,
    TCACTVOL: 4.25, TCACTCUR: 0.68, TCOE: 1, FANSPEED: 1570 };
console.log(JSON.stringify({ type: "state", phase: "online", port: "fixture", reports: report }));
const poll = setInterval(() => console.log(JSON.stringify({ type: "sample", time: Date.now(), values: report })), 100);
readline.createInterface({ input: process.stdin }).on("close", () => clearInterval(poll));
