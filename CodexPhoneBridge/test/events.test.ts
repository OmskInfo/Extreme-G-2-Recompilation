import test from "node:test";
import assert from "node:assert/strict";
import { mkdtempSync, rmSync } from "node:fs";
import { once } from "node:events";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { createApi } from "../src/api.js";
import { PairingManager } from "../src/auth.js";
import type { TaskAdapter } from "../src/adapters/types.js";
import { EventHub } from "../src/events.js";
import { TaskStore } from "../src/store.js";

const adapter: TaskAdapter = {
  async sendMessage() { return { ok: true, message: "accepted" }; },
  async command() { return { ok: true, message: "accepted" }; }
};

test("SSE sends new events and replays from a cursor", async () => {
  const directory = mkdtempSync(join(tmpdir(), "codex-phone-bridge-"));
  const store = TaskStore.open(join(directory, "bridge.db"));
  const events = new EventHub(store);
  const pairing = new PairingManager(store);
  const task = store.createTask();
  const server = createApi({ store, pairing, adapter, events });
  try {
    server.listen(0, "127.0.0.1");
    await once(server, "listening");
    const address = server.address();
    assert.ok(address && typeof address !== "string");
    const base = `http://127.0.0.1:${address.port}`;
    const pairingState = pairing.beginPairing();
    const pair = await fetch(`${base}/api/v1/pair`, {
      method: "POST",
      headers: { "content-type": "application/json" },
      body: JSON.stringify({ code: pairingState.code, deviceName: "SSE test" })
    });
    const { token } = await pair.json() as { token: string };
    const eventResponsePromise = fetch(`${base}/api/v1/tasks/${task.id}/events`, {
      headers: { authorization: `Bearer ${token}` }
    });
    const event = store.appendEvent(task.id, "completed", { response: "done" }, "sse-1");
    events.publish(event);
    const eventResponse = await eventResponsePromise;
    assert.equal(eventResponse.status, 200);
    const reader = eventResponse.body?.getReader();
    assert.ok(reader);
    const decoder = new TextDecoder();
    let text = "";
    while (!text.includes("event: completed")) {
      const chunk = await reader.read();
      if (chunk.done) {
        break;
      }
      text += decoder.decode(chunk.value);
    }
    assert.match(text, /event: completed/);
    assert.match(text, /"response":"done"/);
    await reader.cancel();
  } finally {
    server.close();
    store.close();
    rmSync(directory, { recursive: true, force: true });
  }
});
