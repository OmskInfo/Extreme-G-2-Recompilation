export type BridgeCommand = "CONTINUE" | "STATUS" | "STOP" | "APPROVE";

export interface AdapterResult {
  ok: boolean;
  message: string;
}

export interface TaskAdapter {
  sendMessage(taskId: string, message: string): Promise<AdapterResult>;
  command(taskId: string, command: BridgeCommand): Promise<AdapterResult>;
}
