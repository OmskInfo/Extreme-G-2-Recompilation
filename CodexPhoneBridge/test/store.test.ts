import test from "node:test";
import assert from "node:assert/strict";
import { mkdtempSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { TaskStore } from "../src/store.js";

test("task store persists tasks and ordered events", () => {
  const directory = mkdtempSync(join(tmpdir(), "codex-phone-bridge-"));
  const databasePath = join(directory, "bridge.db");
  try {
    const first = TaskStore.open(databasePath);
    const task = first.createTask();
    const firstEvent = first.appendEvent(task.id, "running", { message: "started" }, "event-1");
    const secondEvent = first.appendEvent(task.id, "completed", { response: "finished" }, "event-2");
    assert.equal(firstEvent.sequence, 1);
    assert.equal(secondEvent.sequence, 2);
    assert.equal(first.getTask(task.id)?.latestResponse, "finished");
    first.close();

    const reopened = TaskStore.open(databasePath);
    assert.deepEqual(reopened.listEventsAfter(task.id, 0).map((event) => event.sequence), [1, 2]);
    assert.equal(reopened.listEventsAfter(task.id, 1)[0]?.type, "completed");
    reopened.close();
  } finally {
    rmSync(directory, { recursive: true, force: true });
  }
});

test("commands are idempotent by request ID", () => {
  const directory = mkdtempSync(join(tmpdir(), "codex-phone-bridge-"));
  try {
    const store = TaskStore.open(join(directory, "bridge.db"));
    const task = store.createTask();
    const first = store.recordCommand(task.id, "request-1", "STATUS", { ok: true });
    const duplicate = store.recordCommand(task.id, "request-1", "STOP", { ok: false });
    assert.deepEqual(duplicate, first);
    assert.deepEqual(store.getCommand("request-1"), first);
    store.close();
  } finally {
    rmSync(directory, { recursive: true, force: true });
  }
});
