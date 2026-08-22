import type { IncomingMessage, Server, ServerResponse } from "node:http";
import { createServer } from "node:http";
import type { BridgeCommand, TaskAdapter } from "./adapters/types.js";
import { PairingManager } from "./auth.js";
import { EventHub } from "./events.js";
import { TaskStore } from "./store.js";

const MAX_BODY_BYTES = 64 * 1024;
const COMMANDS = new Set<BridgeCommand>(["CONTINUE", "STATUS", "STOP", "APPROVE"]);

export interface ApiOptions {
  store: TaskStore;
  pairing: PairingManager;
  adapter: TaskAdapter;
  events?: EventHub;
}

export function createApi(options: ApiOptions): Server {
  return createServer((request, response) => {
    void dispatch(options, request, response).catch((error: unknown) => {
      if (!response.headersSent) {
        sendJson(response, 500, { error: "internal_error" });
      } else {
        response.destroy(error instanceof Error ? error : undefined);
      }
    });
  });
}

async function dispatch(options: ApiOptions, request: IncomingMessage, response: ServerResponse): Promise<void> {
  const url = new URL(request.url ?? "/", "http://127.0.0.1");
  const segments = url.pathname.split("/").filter(Boolean);

  if (request.method === "GET" && url.pathname === "/api/v1/health") {
    sendJson(response, 200, { ok: true, service: "codex-phone-bridge", version: "0.1.0" });
    return;
  }

  if (request.method === "POST" && url.pathname === "/api/v1/pair") {
    const body = await readJson(request);
    const code = readString(body, "code");
    const deviceName = readString(body, "deviceName") || "Android phone";
    try {
      sendJson(response, 200, options.pairing.pair(code, deviceName));
    } catch (error) {
      const reason = error instanceof Error ? error.message : "invalid_pairing";
      sendJson(response, reason === "device_already_paired" ? 409 : 403, { error: reason });
    }
    return;
  }

  const device = options.pairing.authenticate(bearerToken(request));
  if (!device) {
    sendJson(response, 401, { error: "unauthorized" });
    return;
  }

  if (request.method === "GET" && url.pathname === "/api/v1/tasks") {
    sendJson(response, 200, { tasks: options.store.listTasks() });
    return;
  }

  const taskId = segments[3];
  if (segments[0] !== "api" || segments[1] !== "v1" || segments[2] !== "tasks" || !taskId) {
    sendJson(response, 404, { error: "not_found" });
    return;
  }

  if (!options.store.getTask(taskId)) {
    sendJson(response, 404, { error: "task_not_found" });
    return;
  }

  if (request.method === "GET" && segments.length === 4) {
    sendJson(response, 200, {
      task: options.store.getTask(taskId),
      events: options.store.listEventsAfter(taskId, Number(url.searchParams.get("after") ?? "0"))
    });
    return;
  }

  if (request.method === "GET" && segments.length === 5 && segments[4] === "events") {
    if (options.events) {
      options.events.subscribe(taskId, Number(url.searchParams.get("after") ?? "0"), response);
      return;
    }
    sendJson(response, 200, {
      events: options.store.listEventsAfter(taskId, Number(url.searchParams.get("after") ?? "0"))
    });
    return;
  }

  if (request.method !== "POST" || segments.length !== 5) {
    sendJson(response, 404, { error: "not_found" });
    return;
  }

  const body = await readJson(request);
  const requestId = readString(body, "requestId");
  if (!requestId || requestId.length > 120) {
    sendJson(response, 400, { error: "request_id_required" });
    return;
  }
  const previous = options.store.getCommand(requestId);
  if (previous) {
    sendJson(response, 200, previous.result);
    return;
  }

  if (segments[4] === "messages") {
    const message = readString(body, "message");
    if (!message || message.length > 8000) {
      sendJson(response, 400, { error: "message_required" });
      return;
    }
    const result = await options.adapter.sendMessage(taskId, message);
    const recorded = options.store.recordCommand(taskId, requestId, "MESSAGE", result);
    sendJson(response, 200, recorded.result);
    return;
  }

  if (segments[4] === "commands") {
    const command = readString(body, "command") as BridgeCommand;
    if (!COMMANDS.has(command)) {
      sendJson(response, 400, { error: "invalid_command" });
      return;
    }
    const result = await options.adapter.command(taskId, command);
    const recorded = options.store.recordCommand(taskId, requestId, command, result);
    sendJson(response, 200, recorded.result);
    return;
  }

  sendJson(response, 404, { error: "not_found" });
}

function bearerToken(request: IncomingMessage): string {
  const value = request.headers.authorization ?? "";
  return value.startsWith("Bearer ") ? value.slice("Bearer ".length) : "";
}

async function readJson(request: IncomingMessage): Promise<Record<string, unknown>> {
  const chunks: Buffer[] = [];
  let size = 0;
  for await (const chunk of request) {
    const buffer = Buffer.isBuffer(chunk) ? chunk : Buffer.from(chunk);
    size += buffer.length;
    if (size > MAX_BODY_BYTES) {
      throw new Error("request_too_large");
    }
    chunks.push(buffer);
  }
  if (size === 0) {
    return {};
  }
  const parsed = JSON.parse(Buffer.concat(chunks).toString("utf8")) as unknown;
  return parsed && typeof parsed === "object" && !Array.isArray(parsed)
    ? parsed as Record<string, unknown>
    : {};
}

function readString(value: Record<string, unknown>, key: string): string {
  const item = value[key];
  return typeof item === "string" ? item.trim() : "";
}

function sendJson(response: ServerResponse, statusCode: number, value: unknown): void {
  const body = JSON.stringify(value);
  response.writeHead(statusCode, {
    "content-type": "application/json; charset=utf-8",
    "content-length": Buffer.byteLength(body)
  });
  response.end(body);
}
