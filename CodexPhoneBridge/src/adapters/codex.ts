import { Codex, type Thread, type ThreadEvent } from "@openai/codex-sdk";
import { randomUUID } from "node:crypto";
import type { BridgeCommand, AdapterResult, TaskAdapter } from "./types.js";
import { EventHub } from "../events.js";
import { TaskStore, type TaskRecord, type TaskStatus } from "../store.js";

/**
 * Optional real Codex adapter. The default bridge remains the fake adapter so
 * a fresh install never starts an agent unexpectedly.
 */
export class CodexTaskAdapter implements TaskAdapter {
  readonly task: TaskRecord;
  private readonly codex: Codex;
  private readonly thread: Thread;
  private activeTurn: AbortController | null = null;

  constructor(private readonly store: TaskStore, private readonly events: EventHub) {
    this.codex = new Codex({
      codexPathOverride: process.env.OPENXG2_CODEX_PATH,
      apiKey: process.env.OPENAI_API_KEY,
    });
    const threadId = process.env.OPENXG2_CODEX_THREAD_ID;
    const workspace = process.env.OPENXG2_CODEX_WORKSPACE ?? process.cwd();
    this.thread = threadId
      ? this.codex.resumeThread(threadId, { workingDirectory: workspace, skipGitRepoCheck: true })
      : this.codex.startThread({
          workingDirectory: workspace,
          skipGitRepoCheck: true,
          approvalPolicy: (process.env.OPENXG2_CODEX_APPROVAL_POLICY as "never" | "on-request" | "on-failure" | "untrusted" | undefined) ?? "on-request",
        });
    this.task = store.createTask("waiting_for_input");
    this.publish("codex_ready", {
      message: "Codex adapter ready",
      threadId: this.thread.id,
      workspace,
    });
  }

  async sendMessage(taskId: string, message: string): Promise<AdapterResult> {
    if (taskId !== this.task.id) return { ok: false, message: "task not found" };
    if (this.activeTurn) return { ok: false, message: "a Codex turn is already running" };
    this.activeTurn = new AbortController();
    void this.runTurn(message, this.activeTurn).catch((error: unknown) => {
      if (this.activeTurn?.signal.aborted) return;
      this.store.updateTask(this.task.id, "failed", errorMessage(error));
      this.publish("turn_failed", { message: errorMessage(error) });
    }).finally(() => { this.activeTurn = null; });
    return { ok: true, message: "Codex turn started" };
  }

  async command(taskId: string, command: BridgeCommand): Promise<AdapterResult> {
    if (taskId !== this.task.id) return { ok: false, message: "task not found" };
    if (command === "STOP") {
      this.activeTurn?.abort();
      this.store.updateTask(this.task.id, "cancelled");
      this.publish("cancelled", { message: "Codex turn interrupted" });
      return { ok: true, message: "Codex turn interrupted" };
    }
    if (command === "CONTINUE" && !this.activeTurn) {
      return this.sendMessage(taskId, "Continue from the current task state.");
    }
    if (command === "APPROVE") {
      return { ok: false, message: "Approval forwarding is not enabled in the first Codex adapter." };
    }
    return { ok: true, message: `${command.toLowerCase()} accepted` };
  }

  private async runTurn(message: string, controller: AbortController): Promise<void> {
    this.store.updateTask(this.task.id, "running");
    this.publish("turn_started", { message });
    const streamed = await this.thread.runStreamed(message, { signal: controller.signal });
    let finalResponse = "";
    for await (const event of streamed.events) {
      if (event.type === "item.completed" && event.item.type === "agent_message") {
        finalResponse = event.item.text;
      }
      this.publish(event.type, event);
      if (event.type === "turn.failed") {
        throw new Error(event.error.message);
      }
    }
    this.store.updateTask(this.task.id, "waiting_for_input", finalResponse || undefined);
    this.publish("turn_completed", { response: finalResponse, threadId: this.thread.id });
  }

  private publish(type: string, payload: unknown): void {
    const event = this.store.appendEvent(this.task.id, type, payload, `${type}-${randomUUID()}`);
    this.events.publish(event);
  }
}

function errorMessage(error: unknown): string {
  return error instanceof Error ? error.message : String(error);
}
