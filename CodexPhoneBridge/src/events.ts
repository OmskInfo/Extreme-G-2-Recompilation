import type { ServerResponse } from "node:http";
import type { EventRecord } from "./store.js";
import { TaskStore } from "./store.js";

interface Listener {
  taskId: string;
  response: ServerResponse;
}

export class EventHub {
  private readonly listeners = new Set<Listener>();

  constructor(private readonly store: TaskStore) {}

  subscribe(taskId: string, afterSequence: number, response: ServerResponse): () => void {
    response.writeHead(200, {
      "content-type": "text/event-stream; charset=utf-8",
      "cache-control": "no-cache, no-transform",
      connection: "keep-alive",
      "x-accel-buffering": "no"
    });
    response.write(": connected\n\n");
    for (const event of this.store.listEventsAfter(taskId, afterSequence)) {
      response.write(formatEvent(event));
    }

    const listener: Listener = { taskId, response };
    this.listeners.add(listener);
    const remove = (): void => {
      this.listeners.delete(listener);
    };
    response.on("close", remove);
    return remove;
  }

  publish(event: EventRecord): void {
    const frame = formatEvent(event);
    for (const listener of this.listeners) {
      if (listener.taskId !== event.taskId || listener.response.destroyed) {
        continue;
      }
      listener.response.write(frame);
    }
  }
}

function formatEvent(event: EventRecord): string {
  return [
    `id: ${event.sequence}`,
    `event: ${event.type}`,
    `data: ${JSON.stringify(event)}`,
    "",
    ""
  ].join("\n");
}
