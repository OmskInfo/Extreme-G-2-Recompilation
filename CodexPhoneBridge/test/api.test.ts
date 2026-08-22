import test from "node:test";
import assert from "node:assert/strict";
import { mkdtempSync, rmSync } from "node:fs";
import { once } from "node:events";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { createApi } from "../src/api.js";
import { PairingManager } from "../src/auth.js";
import type { BridgeCommand, TaskAdapter } from "../src/adapters/types.js";
import { TaskStore } from "../src/store.js";

test("paired clients can list a task and send exactly-once commands", async () => {
  const directory = mkdtempSync(join(tmpdir(), "codex-phone-bridge-"));
  const store = TaskStore.open(join(directory, "bridge.db"));
  const pairing = new PairingManager(store);
  const task = store.createTask();
  const calls: string[] = [];
  const adapter: TaskAdapter = {
    async sendMessage(taskId, message) {
      calls.push(`message:${taskId}:${message}`);
      return { ok: true, message: "message accepted" };
    },
    async command(taskId, command: BridgeCommand) {
      calls.push(`command:${taskId}:${command}`);
      return { ok: true, message: `${command} accepted` };
    }
  };
  const server = createApi({ store, pairing, adapter });
  try {
    server.listen(0, "127.0.0.1");
    await once(server, "listening");
    const address = server.address();
    assert.ok(address && typeof address !== "string");
    const base = `http://127.0.0.1:${address.port}`;
    const pairingState = pairing.beginPairing();
    const pairResponse = await fetch(`${base}/api/v1/pair`, {
      method: "POST",
      headers: { "content-type": "application/json" },
      body: JSON.stringify({ code: pairingState.code, deviceName: "test phone" })
    });
    assert.equal(pairResponse.status, 200);
    const paired = await pairResponse.json() as { token: string };

    const listResponse = await fetch(`${base}/api/v1/tasks`, {
      headers: { authorization: `Bearer ${paired.token}` }
    });
    assert.equal(listResponse.status, 200);
    assert.equal((await listResponse.json() as { tasks: Array<{ id: string }> }).tasks[0]?.id, task.id);

    const commandBody = {
      requestId: "request-1",
      command: "STATUS"
    };
    const first = await fetch(`${base}/api/v1/tasks/${task.id}/commands`, {
      method: "POST",
      headers: { authorization: `Bearer ${paired.token}`, "content-type": "application/json" },
      body: JSON.stringify(commandBody)
    });
    const duplicate = await fetch(`${base}/api/v1/tasks/${task.id}/commands`, {
      method: "POST",
      headers: { authorization: `Bearer ${paired.token}`, "content-type": "application/json" },
      body: JSON.stringify(commandBody)
    });
    assert.deepEqual(await first.json(), await duplicate.json());
    assert.equal(calls.length, 1);
  } finally {
    server.close();
    store.close();
    rmSync(directory, { recursive: true, force: true });
  }
});

test("unpaired requests are rejected", async () => {
  const directory = mkdtempSync(join(tmpdir(), "codex-phone-bridge-"));
  const store = TaskStore.open(join(directory, "bridge.db"));
  const server = createApi({
    store,
    pairing: new PairingManager(store),
    adapter: {
      async sendMessage() { return { ok: true, message: "ok" }; },
      async command() { return { ok: true, message: "ok" }; }
    }
  });
  try {
    server.listen(0, "127.0.0.1");
    await once(server, "listening");
    const address = server.address();
    assert.ok(address && typeof address !== "string");
    const response = await fetch(`http://127.0.0.1:${address.port}/api/v1/tasks`);
    assert.equal(response.status, 401);
  } finally {
    server.close();
    store.close();
    rmSync(directory, { recursive: true, force: true });
  }
});

test("a fresh pairing code replaces a lost phone token", () => {
  const directory = mkdtempSync(join(tmpdir(), "codex-phone-bridge-"));
  const store = TaskStore.open(join(directory, "bridge.db"));
  try {
    const pairing = new PairingManager(store);
    const first = pairing.beginPairing();
    const firstToken = pairing.pair(first.code, "old phone").token;
    const second = pairing.beginPairing();
    const secondToken = pairing.pair(second.code, "new phone").token;
    assert.notEqual(firstToken, secondToken);
    assert.equal(pairing.authenticate(firstToken), null);
    assert.equal(pairing.authenticate(secondToken)?.name, "new phone");
  } finally {
    store.close();
    rmSync(directory, { recursive: true, force: true });
  }
});
