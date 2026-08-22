import { randomUUID } from "node:crypto";
import { DatabaseSync } from "node:sqlite";

export type TaskStatus =
  | "running"
  | "waiting_for_input"
  | "completed"
  | "failed"
  | "cancelled"
  | "disconnected"
  | "unknown";

export interface TaskRecord {
  id: string;
  status: TaskStatus;
  createdAt: number;
  updatedAt: number;
  latestResponse: string | null;
}

export interface EventRecord {
  taskId: string;
  sequence: number;
  type: string;
  payload: unknown;
  idempotencyKey: string;
  createdAt: number;
}

export interface CommandRecord {
  requestId: string;
  taskId: string;
  command: string;
  result: unknown;
  createdAt: number;
}

export interface DeviceRecord {
  id: string;
  name: string;
  tokenHash: string;
  pairedAt: number;
  revokedAt: number | null;
}

interface TaskRow {
  id: string;
  status: TaskStatus;
  created_at: number;
  updated_at: number;
  latest_response: string | null;
}

interface EventRow {
  task_id: string;
  sequence: number;
  type: string;
  payload: string;
  idempotency_key: string;
  created_at: number;
}

interface CommandRow {
  request_id: string;
  task_id: string;
  command: string;
  result: string;
  created_at: number;
}

interface DeviceRow {
  id: string;
  name: string;
  token_hash: string;
  paired_at: number;
  revoked_at: number | null;
}

export class TaskStore {
  private readonly database: DatabaseSync;

  private constructor(database: DatabaseSync) {
    this.database = database;
  }

  static open(path: string): TaskStore {
    const store = new TaskStore(new DatabaseSync(path));
    store.database.exec(`
      PRAGMA journal_mode = WAL;
      PRAGMA foreign_keys = ON;
      CREATE TABLE IF NOT EXISTS tasks (
        id TEXT PRIMARY KEY,
        status TEXT NOT NULL,
        created_at INTEGER NOT NULL,
        updated_at INTEGER NOT NULL,
        latest_response TEXT
      );
      CREATE TABLE IF NOT EXISTS events (
        task_id TEXT NOT NULL REFERENCES tasks(id) ON DELETE CASCADE,
        sequence INTEGER NOT NULL,
        type TEXT NOT NULL,
        payload TEXT NOT NULL,
        idempotency_key TEXT NOT NULL,
        created_at INTEGER NOT NULL,
        PRIMARY KEY (task_id, sequence),
        UNIQUE (task_id, idempotency_key)
      );
      CREATE TABLE IF NOT EXISTS commands (
        request_id TEXT PRIMARY KEY,
        task_id TEXT NOT NULL REFERENCES tasks(id) ON DELETE CASCADE,
        command TEXT NOT NULL,
        result TEXT NOT NULL,
        created_at INTEGER NOT NULL
      );
      CREATE TABLE IF NOT EXISTS devices (
        id TEXT PRIMARY KEY,
        name TEXT NOT NULL,
        token_hash TEXT NOT NULL UNIQUE,
        paired_at INTEGER NOT NULL,
        revoked_at INTEGER
      );
      CREATE INDEX IF NOT EXISTS events_task_sequence
        ON events(task_id, sequence);
    `);
    return store;
  }

  close(): void {
    this.database.close();
  }

  createTask(status: TaskStatus = "running"): TaskRecord {
    const now = Date.now();
    const task: TaskRecord = {
      id: randomUUID(),
      status,
      createdAt: now,
      updatedAt: now,
      latestResponse: null
    };
    this.database.prepare(`
      INSERT INTO tasks(id, status, created_at, updated_at, latest_response)
      VALUES (?, ?, ?, ?, ?)
    `).run(task.id, task.status, task.createdAt, task.updatedAt, task.latestResponse);
    return task;
  }

  getTask(taskId: string): TaskRecord | null {
    const row = this.database.prepare(`
      SELECT id, status, created_at, updated_at, latest_response
      FROM tasks WHERE id = ?
    `).get(taskId) as unknown as TaskRow | undefined;
    return row ? mapTask(row) : null;
  }

  listTasks(): TaskRecord[] {
    const rows = this.database.prepare(`
      SELECT id, status, created_at, updated_at, latest_response
      FROM tasks ORDER BY updated_at DESC
    `).all() as unknown as TaskRow[];
    return rows.map(mapTask);
  }

  updateTask(taskId: string, status: TaskStatus, latestResponse?: string): void {
    this.database.prepare(`
      UPDATE tasks
      SET status = ?, updated_at = ?, latest_response = COALESCE(?, latest_response)
      WHERE id = ?
    `).run(status, Date.now(), latestResponse ?? null, taskId);
  }

  saveDevice(device: DeviceRecord): void {
    this.database.prepare(`
      INSERT INTO devices(id, name, token_hash, paired_at, revoked_at)
      VALUES (?, ?, ?, ?, ?)
    `).run(device.id, device.name, device.tokenHash, device.pairedAt, device.revokedAt);
  }

  revokeActiveDevice(): void {
    this.database.prepare(`
      UPDATE devices SET revoked_at = ? WHERE revoked_at IS NULL
    `).run(Date.now());
  }

  getActiveDevice(): DeviceRecord | null {
    const row = this.database.prepare(`
      SELECT id, name, token_hash, paired_at, revoked_at
      FROM devices WHERE revoked_at IS NULL ORDER BY paired_at DESC LIMIT 1
    `).get() as unknown as DeviceRow | undefined;
    return row ? mapDevice(row) : null;
  }

  getDeviceByTokenHash(tokenHash: string): DeviceRecord | null {
    const row = this.database.prepare(`
      SELECT id, name, token_hash, paired_at, revoked_at
      FROM devices WHERE token_hash = ?
    `).get(tokenHash) as unknown as DeviceRow | undefined;
    return row ? mapDevice(row) : null;
  }

  appendEvent(taskId: string, type: string, payload: unknown, idempotencyKey: string): EventRecord {
    const now = Date.now();
    this.database.exec("BEGIN IMMEDIATE");
    try {
      const existing = this.database.prepare(`
        SELECT task_id, sequence, type, payload, idempotency_key, created_at
        FROM events WHERE task_id = ? AND idempotency_key = ?
      `).get(taskId, idempotencyKey) as unknown as EventRow | undefined;
      if (existing) {
        this.database.exec("COMMIT");
        return mapEvent(existing);
      }

      const next = this.database.prepare(`
        SELECT COALESCE(MAX(sequence), 0) + 1 AS next_sequence
        FROM events WHERE task_id = ?
      `).get(taskId) as unknown as { next_sequence: number };
      const sequence = Number(next.next_sequence);
      const encodedPayload = JSON.stringify(payload ?? null);
      this.database.prepare(`
        INSERT INTO events(task_id, sequence, type, payload, idempotency_key, created_at)
        VALUES (?, ?, ?, ?, ?, ?)
      `).run(taskId, sequence, type, encodedPayload, idempotencyKey, now);

      const status = statusForEvent(type);
      const response = responseForPayload(payload);
      this.database.prepare(`
        UPDATE tasks
        SET status = COALESCE(?, status),
            latest_response = COALESCE(?, latest_response),
            updated_at = ?
        WHERE id = ?
      `).run(status, response, now, taskId);
      this.database.exec("COMMIT");
      return { taskId, sequence, type, payload, idempotencyKey, createdAt: now };
    } catch (error) {
      this.database.exec("ROLLBACK");
      throw error;
    }
  }

  listEventsAfter(taskId: string, sequence: number): EventRecord[] {
    const rows = this.database.prepare(`
      SELECT task_id, sequence, type, payload, idempotency_key, created_at
      FROM events WHERE task_id = ? AND sequence > ? ORDER BY sequence ASC
    `).all(taskId, sequence) as unknown as EventRow[];
    return rows.map(mapEvent);
  }

  recordCommand(taskId: string, requestId: string, command: string, result: unknown): CommandRecord {
    const now = Date.now();
    const encodedResult = JSON.stringify(result ?? null);
    this.database.prepare(`
      INSERT OR IGNORE INTO commands(request_id, task_id, command, result, created_at)
      VALUES (?, ?, ?, ?, ?)
    `).run(requestId, taskId, command, encodedResult, now);
    const row = this.database.prepare(`
      SELECT request_id, task_id, command, result, created_at
      FROM commands WHERE request_id = ?
    `).get(requestId) as unknown as CommandRow;
    return mapCommand(row);
  }

  getCommand(requestId: string): CommandRecord | null {
    const row = this.database.prepare(`
      SELECT request_id, task_id, command, result, created_at
      FROM commands WHERE request_id = ?
    `).get(requestId) as unknown as CommandRow | undefined;
    return row ? mapCommand(row) : null;
  }
}

function mapTask(row: TaskRow): TaskRecord {
  return {
    id: row.id,
    status: row.status,
    createdAt: row.created_at,
    updatedAt: row.updated_at,
    latestResponse: row.latest_response
  };
}

function mapEvent(row: EventRow): EventRecord {
  return {
    taskId: row.task_id,
    sequence: row.sequence,
    type: row.type,
    payload: JSON.parse(row.payload) as unknown,
    idempotencyKey: row.idempotency_key,
    createdAt: row.created_at
  };
}

function mapCommand(row: CommandRow): CommandRecord {
  return {
    requestId: row.request_id,
    taskId: row.task_id,
    command: row.command,
    result: JSON.parse(row.result) as unknown,
    createdAt: row.created_at
  };
}

function mapDevice(row: DeviceRow): DeviceRecord {
  return {
    id: row.id,
    name: row.name,
    tokenHash: row.token_hash,
    pairedAt: row.paired_at,
    revokedAt: row.revoked_at
  };
}

function statusForEvent(type: string): TaskStatus | null {
  const statuses = new Set<TaskStatus>([
    "running",
    "waiting_for_input",
    "completed",
    "failed",
    "cancelled",
    "disconnected",
    "unknown"
  ]);
  return statuses.has(type as TaskStatus) ? type as TaskStatus : null;
}

function responseForPayload(payload: unknown): string | null {
  if (!payload || typeof payload !== "object" || !("response" in payload)) {
    return null;
  }
  const response = (payload as { response?: unknown }).response;
  return typeof response === "string" ? response : null;
}
