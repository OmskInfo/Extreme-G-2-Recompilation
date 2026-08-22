import { existsSync, mkdirSync, readFileSync, unlinkSync, writeFileSync } from "node:fs";
import { dirname, join } from "node:path";
import type { Server } from "node:http";
import { fileURLToPath } from "node:url";
import { createApi } from "./api.js";
import { PairingManager } from "./auth.js";
import { FakeTaskAdapter } from "./adapters/fake.js";
import { CodexTaskAdapter } from "./adapters/codex.js";
import { EventHub } from "./events.js";
import { TaskStore } from "./store.js";

export { TaskStore } from "./store.js";
export type { CommandRecord, DeviceRecord, EventRecord, TaskRecord, TaskStatus } from "./store.js";
export { EventHub } from "./events.js";

export interface BridgeServerOptions {
  host?: string;
  port?: number;
  databasePath?: string;
}

export function createBridgeServer(options: BridgeServerOptions = {}): Server {
  const databasePath = options.databasePath ?? process.env.OPENXG2_BRIDGE_DB ?? join(dirname(fileURLToPath(import.meta.url)), "..", ".data", "bridge.sqlite");
  mkdirSync(dirname(databasePath), { recursive: true });
  const store = TaskStore.open(databasePath);
  const events = new EventHub(store);
  const adapter = process.env.OPENXG2_BRIDGE_ADAPTER === "codex"
    ? new CodexTaskAdapter(store, events)
    : new FakeTaskAdapter(store, events);
  const pairing = new PairingManager(store);
  const server = createApi({ store, pairing, adapter, events });
  const host = options.host ?? process.env.OPENXG2_BRIDGE_HOST ?? "127.0.0.1";
  const port = options.port ?? Number(process.env.OPENXG2_BRIDGE_PORT ?? 8787);
  const pidPath = process.env.OPENXG2_BRIDGE_PID ?? join(dirname(databasePath), "bridge.pid");

  const clearPidFile = (): void => {
    try {
      if (existsSync(pidPath) && readFileSync(pidPath, "utf8").trim() === String(process.pid)) {
        unlinkSync(pidPath);
      }
    } catch {
      // The bridge is already shutting down; a stale pid file is harmless.
    }
  };

  server.on("listening", () => {
    writeFileSync(pidPath, `${process.pid}\n`, "utf8");
    const address = server.address();
    if (address && typeof address !== "string") {
      const pairingCode = pairing.beginPairing();
      console.log(`Codex Phone Bridge listening on http://${host}:${address.port}`);
      console.log(`Pairing code: ${pairingCode.code} (expires in 10 minutes)`);
      console.log(`Task id: ${adapter.task.id}`);
    }
  });
  server.on("close", () => {
    clearPidFile();
    store.close();
  });
  server.listen(port, host);
  return server;
}

const entryPoint = process.argv[1] ? fileURLToPath(import.meta.url) === process.argv[1] : false;
if (entryPoint) {
  createBridgeServer();
}
