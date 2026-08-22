# Codex Phone Bridge Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use task-by-task execution with a review after each task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build a private Windows bridge and native Android APK that let one paired phone monitor and reply to a Codex task through Tailscale.

**Architecture:** A Node.js 24 bridge binds to `127.0.0.1`, stores task state in SQLite, exposes authenticated REST and Server-Sent Events endpoints, and adapts to a fake task first and the Codex SDK second. A Kotlin/Jetpack Compose Android app uses the official Tailscale client for routing, SSE for live updates, REST for commands, and Firebase Cloud Messaging only for background notifications.

**Tech Stack:** Node.js 24, TypeScript, `node:sqlite`, Node built-in `http`, `node:test`, Codex SDK, Kotlin, Jetpack Compose, Android Gradle Plugin, Tailscale Serve, Firebase Cloud Messaging.

## Global Constraints

- Keep all bridge files under `C:\Users\pi\game\CodexPhoneBridge`.
- Do not modify OpenXG2, N64Recomp, RT64, OpenXG2-PC, or OpenXG2-ModLab.
- Bind the bridge to `127.0.0.1`; never bind it to `0.0.0.0`.
- Use Tailscale Serve only; do not use Tailscale Funnel or router port forwarding.
- Support exactly one paired Android device in the first release.
- Do not store Codex credentials, FCM private keys, or tokens in the repository.
- Do not scrape the ChatGPT desktop UI or inject into undocumented desktop-app internals.
- Destructive commands are never retried automatically.
- Every server event has a monotonic sequence number and an idempotency key.

---

### Task 1: Scaffold the bridge workspace

**Files:**
- Create: `CodexPhoneBridge/package.json`
- Create: `CodexPhoneBridge/tsconfig.json`
- Create: `CodexPhoneBridge/.gitignore`
- Create: `CodexPhoneBridge/src/index.ts`
- Create: `CodexPhoneBridge/test/smoke.test.ts`
- Create: `CodexPhoneBridge/README.md`

**Interfaces:**
- Produces an npm project with `npm test`, `npm run dev`, and `npm run build` commands.
- `src/index.ts` exports `createBridgeServer(options)` and starts the server only when run as the main module.

- [ ] **Step 1: Write the failing smoke test**

```ts
import test from "node:test";
import assert from "node:assert/strict";

test("bridge package exposes a test command", () => {
  assert.equal(typeof "codex-phone-bridge", "string");
});
```

- [ ] **Step 2: Run the smoke test**

Run: `npm test`

Expected: the test command exists and the smoke test passes after the package scripts are created.

- [ ] **Step 3: Create the package configuration**

Use Node 24, TypeScript, `tsx`, and `@openai/codex-sdk` as dependencies. Configure `npm test` as `node --import tsx --test test/**/*.test.ts`, `npm run dev` as `node --import tsx src/index.ts`, and `npm run build` as `tsc --noEmit`.

- [ ] **Step 4: Run the bridge checks**

Run: `npm install; npm test; npm run build`

Expected: install completes, the smoke test passes, and TypeScript reports no errors.

- [ ] **Step 5: Commit**

```powershell
git add -- CodexPhoneBridge
git commit -m "feat: scaffold Codex phone bridge"
```

### Task 2: Add the SQLite task store

**Files:**
- Create: `CodexPhoneBridge/src/store.ts`
- Create: `CodexPhoneBridge/test/store.test.ts`
- Modify: `CodexPhoneBridge/src/index.ts`

**Interfaces:**
- `TaskStore.open(path: string): TaskStore`
- `TaskStore.createTask(input): TaskRecord`
- `TaskStore.appendEvent(taskId, type, payload, idempotencyKey): EventRecord`
- `TaskStore.listEventsAfter(taskId, sequence): EventRecord[]`
- `TaskStore.getTask(taskId): TaskRecord | null`
- `TaskStore.recordCommand(taskId, requestId, command, result): CommandRecord`
- `TaskStore.getCommand(requestId): CommandRecord | null`

- [ ] **Step 1: Write tests for task and event persistence**

Test that task creation returns a stable ID, event sequence numbers start at one and increase by one, reopening the database preserves events, and repeating one request ID returns the original command result.

- [ ] **Step 2: Run the store tests**

Run: `npm test -- test/store.test.ts`

Expected: FAIL because `TaskStore` is not implemented.

- [ ] **Step 3: Implement the schema and store**

Create `tasks`, `events`, `commands`, and `devices` tables using `node:sqlite`. Use prepared statements for all values. Store event payloads as JSON and enforce unique `(task_id, idempotency_key)` and unique `request_id` constraints.

- [ ] **Step 4: Run the store tests**

Run: `npm test -- test/store.test.ts`

Expected: PASS with persistence and idempotency covered.

- [ ] **Step 5: Commit**

```powershell
git add -- CodexPhoneBridge/src/store.ts CodexPhoneBridge/test/store.test.ts CodexPhoneBridge/src/index.ts
git commit -m "feat: add persistent task event store"
```

### Task 3: Implement pairing and authenticated HTTP APIs

**Files:**
- Create: `CodexPhoneBridge/src/auth.ts`
- Create: `CodexPhoneBridge/src/api.ts`
- Create: `CodexPhoneBridge/test/api.test.ts`
- Modify: `CodexPhoneBridge/src/index.ts`

**Interfaces:**
- `PairingManager.beginPairing(): { code: string; expiresAt: number }`
- `PairingManager.pair(code, deviceName): { deviceId: string; token: string }`
- `PairingManager.authenticate(token): DeviceRecord | null`
- `createApi(store, pairing, adapter): http.Server`

- [ ] **Step 1: Write API tests**

Test health, one-time pairing, rejection of a bad token, task listing, event history, free-form messages, typed commands, and duplicate request IDs.

- [ ] **Step 2: Run the API tests**

Run: `npm test -- test/api.test.ts`

Expected: FAIL because the API and pairing manager are not implemented.

- [ ] **Step 3: Implement pairing**

Generate six-digit pairing codes with `crypto.randomInt`, expire them after ten minutes, hash device tokens before storage, and allow only one active device. Return generic errors for invalid pairing attempts.

- [ ] **Step 4: Implement REST endpoints**

Implement:

```text
GET  /api/v1/health
POST /api/v1/pair
GET  /api/v1/tasks
GET  /api/v1/tasks/{id}
GET  /api/v1/tasks/{id}/events
POST /api/v1/tasks/{id}/messages
POST /api/v1/tasks/{id}/commands
```

Require the bearer token on every endpoint except pairing. Validate JSON body sizes, task IDs, command names, and request IDs before touching the adapter.

- [ ] **Step 5: Run API tests**

Run: `npm test -- test/api.test.ts`

Expected: PASS, including exactly-once command behavior.

- [ ] **Step 6: Commit**

```powershell
git add -- CodexPhoneBridge/src/auth.ts CodexPhoneBridge/src/api.ts CodexPhoneBridge/test/api.test.ts CodexPhoneBridge/src/index.ts
git commit -m "feat: add paired task API"
```

### Task 4: Add Server-Sent Events and the fake task adapter

**Files:**
- Create: `CodexPhoneBridge/src/events.ts`
- Create: `CodexPhoneBridge/src/adapters/fake.ts`
- Create: `CodexPhoneBridge/test/events.test.ts`
- Modify: `CodexPhoneBridge/src/api.ts`

**Interfaces:**
- `EventHub.subscribe(taskId, afterSequence, response): () => void`
- `TaskAdapter.sendMessage(taskId, message): Promise<AdapterResult>`
- `TaskAdapter.command(taskId, command): Promise<AdapterResult>`
- `FakeTaskAdapter.finish(taskId, text): void`

- [ ] **Step 1: Write SSE tests**

Test that a connected client receives new events, a reconnecting client receives only events after its cursor, and a client disconnect removes its listener.

- [ ] **Step 2: Run SSE tests**

Run: `npm test -- test/events.test.ts`

Expected: FAIL because `EventHub` and the fake adapter are not implemented.

- [ ] **Step 3: Implement the event hub**

Use one in-memory listener set per task. Send SSE frames with `id`, `event`, and JSON `data`. Replay persisted events before subscribing to live events, closing the listener if the response errors.

- [ ] **Step 4: Implement the fake adapter**

Create one task at startup, emit `running`, `waiting_for_input`, and `completed` events, and echo replies as assistant results. Implement `STOP` as an idempotent cancellation.

- [ ] **Step 5: Run tests and a manual fake flow**

Run: `npm test; npm run dev`

Expected: the bridge starts on localhost, pairing prints a code, and a test client can receive a completion event and send a reply.

- [ ] **Step 6: Commit**

```powershell
git add -- CodexPhoneBridge/src/events.ts CodexPhoneBridge/src/adapters/fake.ts CodexPhoneBridge/test/events.test.ts CodexPhoneBridge/src/api.ts
git commit -m "feat: add reconnectable task events"
```

### Task 5: Create the native Android APK

**Files:**
- Create: `CodexPhoneBridge/android/settings.gradle.kts`
- Create: `CodexPhoneBridge/android/build.gradle.kts`
- Create: `CodexPhoneBridge/android/app/build.gradle.kts`
- Create: `CodexPhoneBridge/android/app/src/main/AndroidManifest.xml`
- Create: `CodexPhoneBridge/android/app/src/main/java/.../MainActivity.kt`
- Create: `CodexPhoneBridge/android/app/src/main/java/.../BridgeClient.kt`
- Create: `CodexPhoneBridge/android/app/src/main/java/.../BridgeViewModel.kt`
- Create: `CodexPhoneBridge/android/app/src/main/res/values/strings.xml`
- Create: `CodexPhoneBridge/android/app/src/main/res/xml/network_security_config.xml`
- Create: `CodexPhoneBridge/android/gradlew` and `gradlew.bat`

**Interfaces:**
- `BridgeClient.observeEvents(taskId, afterSequence): Flow<BridgeEvent>`
- `BridgeClient.sendMessage(taskId, text): Result<Unit>`
- `BridgeClient.sendCommand(taskId, command): Result<Unit>`
- `BridgeViewModel.uiState: StateFlow<PhoneUiState>`

- [ ] **Step 1: Install the Android build prerequisites**

Install a supported JDK 17, Android SDK platform/build tools, and the Gradle wrapper. Keep the existing Java 8 installation unchanged. Record the selected SDK versions in `android/README.md`.

- [ ] **Step 2: Create the Android project**

Use Kotlin, Jetpack Compose, Android notification permission, Android Keystore storage for the device token, and HTTPS-only networking. The app must target Android 8.0 or newer.

- [ ] **Step 3: Implement the pairing screen**

Accept the Tailscale HTTPS URL and six-digit pairing code, call `/api/v1/pair`, store the returned token in Android Keystore, and show the current connection state.

- [ ] **Step 4: Implement the task screen**

Show status, timestamp, latest response, stale-state warning, reply editor, and `Continue`, `Status`, `Stop`, and `Approve` buttons. Use exponential SSE reconnect delays of 1, 2, 4, 8, 16, and 30 seconds.

- [ ] **Step 5: Build the APK**

Run: `cd android; .\gradlew.bat assembleDebug`

Expected: `app/build/outputs/apk/debug/app-debug.apk` exists and installs on the test phone.

- [ ] **Step 6: Commit**

```powershell
git add -- CodexPhoneBridge/android
git commit -m "feat: add Android task control app"
```

### Task 6: Add background notifications

**Files:**
- Create: `CodexPhoneBridge/src/notify/fcm.ts`
- Create: `CodexPhoneBridge/android/app/src/main/java/.../BridgeMessagingService.kt`
- Create: `CodexPhoneBridge/android/app/src/main/res/values/notification_channels.xml`
- Create: `CodexPhoneBridge/docs/FCM_SETUP.md`
- Create: `CodexPhoneBridge/test/fcm-payload.test.ts`

**Interfaces:**
- `FcmNotifier.sendTaskAttention(taskId, status, summary): Promise<void>`
- `BridgeMessagingService.onMessageReceived(message): void`

- [ ] **Step 1: Write payload tests**

Assert that notification payloads contain only task ID, status, and a bounded summary; reject source paths, credentials, source code, and full responses.

- [ ] **Step 2: Implement the notifier**

Read the FCM service credential path from an environment variable. Refuse to start notification delivery if the variable is absent. Never log the credential or registration token.

- [ ] **Step 3: Implement Android notification handling**

Display a system notification when the app is backgrounded, store the task ID in the intent, and load the full result from the bridge after the user taps it. Do not perform long work inside the message callback.

- [ ] **Step 4: Run notification tests**

Run: `npm test -- test/fcm-payload.test.ts`

Expected: PASS with no sensitive data in the payload.

- [ ] **Step 5: Commit**

```powershell
git add -- CodexPhoneBridge/src/notify CodexPhoneBridge/android CodexPhoneBridge/docs CodexPhoneBridge/test/fcm-payload.test.ts
git commit -m "feat: add background task notifications"
```

### Task 7: Add the Codex SDK adapter

**Files:**
- Create: `CodexPhoneBridge/src/adapters/codex.ts`
- Create: `CodexPhoneBridge/src/config.ts`
- Create: `CodexPhoneBridge/test/codex-adapter.test.ts`
- Modify: `CodexPhoneBridge/src/index.ts`
- Modify: `CodexPhoneBridge/README.md`

**Interfaces:**
- `CodexTaskAdapter.start(config): Promise<TaskRecord>`
- `CodexTaskAdapter.sendMessage(taskId, message): Promise<AdapterResult>`
- `CodexTaskAdapter.command(taskId, command): Promise<AdapterResult>`
- `CodexTaskAdapter.resume(taskId): Promise<void>`

- [ ] **Step 1: Write adapter tests with a fake Codex SDK client**

Test that the adapter maps running, waiting, completed, failed, and cancelled results into bridge events; resumes the configured thread ID; and never executes commands without an explicit adapter response.

- [ ] **Step 2: Run adapter tests**

Run: `npm test -- test/codex-adapter.test.ts`

Expected: FAIL because the adapter is not implemented.

- [ ] **Step 3: Implement configuration loading**

Load the workspace path, optional thread ID, adapter mode, and database path from a local JSON configuration file outside the repository. Require explicit `fake` or `codex` mode and reject unknown modes.

- [ ] **Step 4: Implement the Codex adapter**

Use the official SDK to start or resume a local thread, forward user messages, map final responses into events, and record failures. Require the configured workspace path to exist before starting.

- [ ] **Step 5: Run tests**

Run: `npm test -- test/codex-adapter.test.ts; npm run build`

Expected: PASS with the fake client and no TypeScript errors.

- [ ] **Step 6: Commit**

```powershell
git add -- CodexPhoneBridge/src/adapters/codex.ts CodexPhoneBridge/src/config.ts CodexPhoneBridge/test/codex-adapter.test.ts CodexPhoneBridge/src/index.ts CodexPhoneBridge/README.md
git commit -m "feat: connect bridge to Codex SDK"
```

### Task 8: Connect Tailscale, package, and verify end to end

**Files:**
- Create: `CodexPhoneBridge/config.example.json`
- Create: `CodexPhoneBridge/start-bridge.ps1`
- Create: `CodexPhoneBridge/setup-tailscale-serve.ps1`
- Create: `CodexPhoneBridge/Pair-CodexPhone.ps1`
- Create: `CodexPhoneBridge/test/e2e.test.ts`
- Modify: `CodexPhoneBridge/README.md`

**Interfaces:**
- `start-bridge.ps1` starts the configured adapter and local server.
- `setup-tailscale-serve.ps1` configures background Serve for the chosen localhost port.
- `Pair-CodexPhone.ps1` prints the short-lived pairing code and service URL.

- [ ] **Step 1: Add the local configuration template**

Create a template with `host: "127.0.0.1"`, `port: 8787`, `adapter: "fake"`, a database path under `%LOCALAPPDATA%`, and an empty Codex thread field. The real configuration must be outside the repository.

- [ ] **Step 2: Add Tailscale setup scripts**

Run `tailscale serve --bg localhost:8787`, display the resulting tailnet URL, and verify with `tailscale serve status --json`. The script must refuse to configure Funnel and must print a warning if Tailscale is not logged in.

- [ ] **Step 3: Write the end-to-end test**

Start the fake adapter, pair one simulated device, receive a completion event, reconnect after losing the SSE stream, fetch the full result, send a reply, and assert exactly one adapter call.

- [ ] **Step 4: Run the end-to-end checks**

Run: `npm test; npm run build; .\start-bridge.ps1`

Expected: all tests pass, the bridge listens only on localhost, and the pairing script prints a Tailscale URL and code.

- [ ] **Step 5: Install and test the APK**

Run: `adb install -r android/app/build/outputs/apk/debug/app-debug.apk`

Expected: the phone pairs, shows the fake task, receives a notification, reconnects through Tailscale, and sends a reply.

- [ ] **Step 6: Commit**

```powershell
git add -- CodexPhoneBridge
git commit -m "feat: package Codex phone bridge MVP"
```

## Plan Self-Review

- The plan covers the approved bridge, Android APK, Tailscale route, notifications, replies, security, fake test adapter, and Codex SDK adapter.
- No task modifies an OpenXG2 project.
- No task exposes a public endpoint or stores secrets in source control.
- Interfaces use consistent task IDs, event sequence numbers, request IDs, and adapter methods.
- The fake adapter is completed before network and Codex integration, so phone transport can be tested independently.
- The APK is built and installed before Codex integration is treated as complete.
