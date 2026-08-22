import { createServer, type IncomingMessage, type Server, type ServerResponse } from "node:http";
import { fileURLToPath } from "node:url";

export { TaskStore } from "./store.js";
export type { CommandRecord, DeviceRecord, EventRecord, TaskRecord, TaskStatus } from "./store.js";
export { EventHub } from "./events.js";

export interface BridgeServerOptions {
  host?: string;
  port?: number;
}

function sendJson(response: ServerResponse, statusCode: number, value: unknown): void {
  const body = JSON.stringify(value);
  response.writeHead(statusCode, {
    "content-type": "application/json; charset=utf-8",
    "content-length": Buffer.byteLength(body)
  });
  response.end(body);
}

function handleRequest(request: IncomingMessage, response: ServerResponse): void {
  if (request.method === "GET" && request.url === "/api/v1/health") {
    sendJson(response, 200, { ok: true, service: "codex-phone-bridge", version: "0.1.0" });
    return;
  }

  sendJson(response, 404, { error: "not_found" });
}

export function createBridgeServer(options: BridgeServerOptions = {}): Server {
  const server = createServer(handleRequest);
  const host = options.host ?? "127.0.0.1";
  const port = options.port ?? 8787;

  server.on("listening", () => {
    const address = server.address();
    if (address && typeof address !== "string") {
      console.log(`Codex Phone Bridge listening on http://${host}:${address.port}`);
    }
  });

  server.on("error", (error) => {
    console.error("Codex Phone Bridge server error:", error);
  });

  server.listen(port, host);
  return server;
}

const entryPoint = process.argv[1] ? fileURLToPath(import.meta.url) === process.argv[1] : false;
if (entryPoint) {
  createBridgeServer();
}
