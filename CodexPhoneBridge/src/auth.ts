import { createHash, randomBytes, randomInt } from "node:crypto";
import { TaskStore, type DeviceRecord } from "./store.js";

export interface PairingResult {
  deviceId: string;
  token: string;
}

export class PairingManager {
  private pending: { code: string; expiresAt: number } | null = null;

  constructor(private readonly store: TaskStore) {}

  beginPairing(): { code: string; expiresAt: number } {
    const expiresAt = Date.now() + 10 * 60 * 1000;
    const pairing = { code: randomInt(100000, 1000000).toString(), expiresAt };
    this.pending = pairing;
    return pairing;
  }

  pair(code: string, deviceName: string): PairingResult {
    const pending = this.pending;
    if (!pending || pending.expiresAt < Date.now() || pending.code !== code) {
      throw new Error("invalid_pairing");
    }
    // A fresh code is displayed locally by the bridge, so it is the explicit
    // recovery path when the phone lost its saved token.
    this.store.revokeActiveDevice();

    const token = randomBytes(32).toString("base64url");
    const device: DeviceRecord = {
      id: randomBytes(12).toString("hex"),
      name: deviceName.slice(0, 80),
      tokenHash: hashToken(token),
      pairedAt: Date.now(),
      revokedAt: null
    };
    this.store.saveDevice(device);
    this.pending = null;
    return { deviceId: device.id, token };
  }

  authenticate(token: string): DeviceRecord | null {
    if (!token) {
      return null;
    }
    const device = this.store.getDeviceByTokenHash(hashToken(token));
    return device && !device.revokedAt ? device : null;
  }
}

function hashToken(token: string): string {
  return createHash("sha256").update(token, "utf8").digest("hex");
}
