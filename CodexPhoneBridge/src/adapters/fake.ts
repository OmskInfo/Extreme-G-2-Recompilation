import type { BridgeCommand, AdapterResult, TaskAdapter } from "./types.js";
import { EventHub } from "../events.js";
import { TaskStore, type TaskRecord } from "../store.js";

export class FakeTaskAdapter implements TaskAdapter {
  readonly task: TaskRecord;

  constructor(private readonly store: TaskStore, private readonly events: EventHub) {
    this.task = store.createTask("running");
    this.publish("running", { message: "fake task started" }, "fake-start");
  }

  finish(response: string): void {
    this.publish("completed", { response }, `fake-completed-${response}`);
  }

  async sendMessage(taskId: string, message: string): Promise<AdapterResult> {
    if (taskId !== this.task.id) {
      return { ok: false, message: "task not found" };
    }
    this.publish("waiting_for_input", { response: `received: ${message}` }, `fake-message-${message}`);
    return { ok: true, message: "message accepted" };
  }

  async command(taskId: string, command: BridgeCommand): Promise<AdapterResult> {
    if (taskId !== this.task.id) {
      return { ok: false, message: "task not found" };
    }
    if (command === "STOP") {
      this.publish("cancelled", { message: "fake task cancelled" }, "fake-cancelled");
      return { ok: true, message: "task cancelled" };
    }
    if (command === "CONTINUE") {
      this.publish("running", { message: "fake task continued" }, `fake-continue-${Date.now()}`);
    }
    return { ok: true, message: `${command.toLowerCase()} accepted` };
  }

  private publish(type: string, payload: unknown, idempotencyKey: string): void {
    const event = this.store.appendEvent(this.task.id, type, payload, idempotencyKey);
    this.events.publish(event);
  }
}
