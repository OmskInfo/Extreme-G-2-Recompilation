import test from "node:test";
import assert from "node:assert/strict";
import { once } from "node:events";
import { createBridgeServer } from "../src/index.js";

test("health endpoint reports the bridge service", async () => {
  const server = createBridgeServer({ port: 0 });
  try {
    await once(server, "listening");
    const address = server.address();
    assert.ok(address && typeof address !== "string");

    const response = await fetch(`http://127.0.0.1:${address.port}/api/v1/health`);
    assert.equal(response.status, 200);
    assert.deepEqual(await response.json(), {
      ok: true,
      service: "codex-phone-bridge",
      version: "0.1.0"
    });
  } finally {
    server.close();
  }
});
