import { readFileSync } from "node:fs";
import { createServer } from "node:http";
import { extname } from "node:path";
import { WebSocket, WebSocketServer } from "ws";

const mediaTypes = {
    ".html": "text/html; charset=utf-8",
    ".css": "text/css; charset=utf-8",
    ".js": "text/javascript; charset=utf-8",
    ".mjs": "text/javascript; charset=utf-8",
    ".wasm": "application/wasm",
};

export function pageFiles(root, routes) {
    return Object.fromEntries(Object.entries(routes).map(([route, name]) => [route, new URL(name, root)]));
}

export function pages(files) {
    const assets = new Map(Object.entries(files).map(([route, source]) => {
        if (typeof source === "string") return [route, { body: source, type: mediaTypes[".html"] }];
        const type = mediaTypes[extname(source.pathname)];
        if (!type) throw new Error(`Unsupported HTTP asset ${source.pathname}`);
        return [route, { body: readFileSync(source), type }];
    }));
    return createServer((request, response) => {
        const asset = assets.get(request.url?.split("?", 1)[0]);
        if (!asset || !["GET", "HEAD"].includes(request.method)) {
            response.writeHead(404).end();
            return;
        }
        response.writeHead(200, { "Content-Type": asset.type, "Cache-Control": "no-store" });
        response.end(request.method === "HEAD" ? undefined : asset.body);
    });
}

export function readoutPage(createPage, root, files, endpoint, snapshot, onCommand) {
    const server = createPage(root, files);
    const bus = channels(server, {
        [endpoint]: (client) => {
            client.send(JSON.stringify({ type: "snapshot", ...snapshot() }));
            receive(client, onCommand);
        },
    });
    return { server, publish: (message) => bus.broadcast(endpoint, message), close: bus.close };
}

export function channels(server, routes) {
    const sockets = new Map(Object.entries(routes).map(([path, onConnection]) => {
        const endpoint = new WebSocketServer({ noServer: true, maxPayload: 8192, perMessageDeflate: false });
        endpoint.on("connection", (client) => {
            client.on("error", (error) => console.error(error.message));
            onConnection?.(client);
        });
        return [path, endpoint];
    }));
    server.on("upgrade", (request, socket, head) => {
        const { origin, host } = request.headers;
        if (origin && origin !== `http://${host}` && origin !== `https://${host}`) {
            socket.end("HTTP/1.1 403 Forbidden\r\nConnection: close\r\n\r\n");
            return;
        }
        const endpoint = sockets.get(request.url);
        if (!endpoint) {
            socket.end("HTTP/1.1 404 Not Found\r\nConnection: close\r\n\r\n");
            return;
        }
        endpoint.handleUpgrade(request, socket, head, (client) => endpoint.emit("connection", client));
    });
    return {
        broadcast(path, message) {
            const data = typeof message === "object" && ArrayBuffer.isView(message) ? message : JSON.stringify(message);
            for (const client of sockets.get(path).clients) {
                if (client.readyState !== WebSocket.OPEN) continue;
                if (client.bufferedAmount >= Math.max(64 * 1024, data.length)) client.terminate();
                else client.send(data);
            }
        },
        close() {
            for (const endpoint of sockets.values()) {
                for (const client of endpoint.clients) client.terminate();
                endpoint.close();
            }
            if (server.listening) return new Promise((done) => server.close(done));
        },
    };
}

export function listen(server, host, port) {
    return new Promise((resolve, reject) => {
        server.once("error", reject);
        server.listen(port, host, () => {
            server.off("error", reject);
            resolve(server.address().port);
        });
    });
}

export function receive(client, handler) {
    client.on("message", (data, binary) => {
        try {
            const command = binary ? null : JSON.parse(data);
            if (!command || typeof command.type !== "string") throw new Error("无法识别命令");
            handler(command);
        } catch (error) {
            client.send(JSON.stringify({ type: "error", message: error.message }));
        }
    });
}
