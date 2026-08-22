# Codex Phone Bridge Design

## Goal

Provide a lightweight private Android control surface for a Codex task running on this Windows PC. The user can see task status and completed updates from a phone, receive a notification when work needs attention, and send replies or approval commands back to the task without relying on the ChatGPT mobile Remote screen.

## Scope

This is a separate utility under `C:\Users\pi\game\CodexPhoneBridge`. It must not modify OpenXG2, N64Recomp, RT64, OpenXG2-PC, or OpenXG2-ModLab.

The first milestone is a testable bridge with a fake task source. Once transport and Android behavior are verified, the task adapter can connect to a supported local Codex SDK/app-server thread. The bridge must not scrape the desktop UI or inject into undocumented desktop-app internals.

The first release targets one trusted user, one Windows PC, and one Android phone. It is intended for private sideloading, not public distribution.

## Recommended Architecture

The Windows bridge is a Node.js service. It binds its application server to `127.0.0.1` and exposes it to the private Tailscale network through Tailscale Serve. The phone uses the official Tailscale Android client for routing and a native Kotlin app for the user interface.

```text
Codex SDK/app-server adapter
            |
            v
     Windows bridge
  SQLite + REST + SSE
            |
      Tailscale Serve
            |
     Native Android app
```

Server-Sent Events are used for live status because they work over ordinary HTTPS and reconnect cleanly. REST is used for fetching history, sending replies, and approval commands. Firebase Cloud Messaging is used only to wake the user with a notification when the Android app is backgrounded; the full result is fetched through Tailscale after the user opens the notification.

The bridge owns a configurable Codex task adapter. The supported adapter uses the Codex SDK/local app-server to start, continue, or resume a task. The bridge does not claim to control the currently open desktop conversation unless a supported thread identifier and local app-server connection are explicitly configured.

## Components

### Windows bridge

- `server`: HTTPS-facing REST and SSE endpoints bound to localhost.
- `task-store`: SQLite tables for tasks, turns, events, device pairing, and audit records.
- `task-adapter`: interface for fake testing and Codex SDK integration.
- `auth`: pairing code, device token, expiry, and request validation.
- `notify`: FCM notification sender with no project credentials stored in source control.
- `health`: local and tailnet health endpoint plus structured JSON logs.

The bridge must keep the last known task state so a reconnecting phone can catch up without losing messages. Each event has a monotonic sequence number and an idempotency key.

### Android app

The app uses Kotlin and Jetpack Compose. It stores only the Tailscale service URL, device token, local event cursor, and cached summaries. It provides:

- task list and current state;
- task detail and completed response;
- reply editor;
- `Continue`, `Status`, `Stop`, and `Approve` actions;
- pairing and reconnect screens;
- connection and last-sync indicators.

The app uses exponential backoff for SSE reconnects, never treats a temporary disconnect as task failure, and requests Android notification permission during setup.

## Protocol

All API traffic is HTTPS through Tailscale Serve. The bridge accepts:

- `GET /api/v1/health` for authenticated health status;
- `POST /api/v1/pair` for one-time device pairing;
- `GET /api/v1/tasks` for task summaries;
- `GET /api/v1/tasks/{id}` for task state and recent results;
- `GET /api/v1/tasks/{id}/events` for an SSE stream;
- `POST /api/v1/tasks/{id}/messages` for free-form replies;
- `POST /api/v1/tasks/{id}/commands` for typed commands.

Every authenticated request carries the paired device token. Every command records the device, timestamp, task ID, request ID, and result. Commands are accepted only from the paired device and are rejected after token revocation.

## Security and Privacy

- Tailscale is the only network path; the bridge must not use Tailscale Funnel.
- The bridge listens on localhost, not the LAN interface.
- Pairing uses a short-lived code shown locally on the PC.
- Tokens are stored using Windows protected storage where available and are never logged.
- The Android app uses HTTPS certificate validation and refuses a changed host identity after pairing unless the user explicitly re-pairs.
- The bridge allows exactly one configured phone until multi-device support is intentionally added.
- No project source, secrets, Codex credentials, or complete workspaces are sent to FCM.
- `STOP` must cancel the active task before the bridge reports success.

## Error Handling

The bridge reports separate states for `running`, `waiting_for_input`, `completed`, `failed`, `cancelled`, `disconnected`, and `unknown`. A dropped phone connection does not stop Codex. A dropped Codex connection is retried with bounded backoff and recorded as an event. Duplicate command request IDs return the original result instead of running the command twice.

The Android app displays the last synchronized state while disconnected and clearly marks it as stale. It never retries destructive commands automatically.

## Testing

The first test suite must cover:

1. fake task completion produces an event and Android-compatible JSON;
2. SSE reconnect resumes from the last sequence number;
3. duplicate messages are idempotent;
4. an unpaired or revoked device is rejected;
5. `STOP` and `APPROVE` reach the fake adapter exactly once;
6. Tailscale Serve exposes the service without a router port-forward;
7. FCM payload contains only task ID, status, and a short notification summary;
8. the Android app receives a notification, reconnects, loads the full result, and sends a reply;
9. the Codex adapter resumes a configured local thread and records the returned response;
10. the bridge restarts without losing task history or event sequence numbers.

## Deployment

Development runs the bridge from a terminal on this PC. After transport tests pass, package it as a Windows service with a configuration file outside the repository. Install Tailscale on the PC and phone, authenticate both into the same tailnet, and configure Tailscale Serve for the local bridge port. Build the Android app as a private debug/release APK and sideload it onto the phone.

The VM/server migration is deferred until the PC version is stable. Moving the bridge later must require only copying its configuration and database, installing Tailscale, and changing the Codex workspace path.

## Non-Goals

- SMS or carrier integration in the first milestone;
- public internet exposure;
- multi-user accounts;
- scraping or controlling undocumented ChatGPT desktop UI state;
- automatic approval of arbitrary shell commands;
- changes to any OpenXG2 source or runtime.

## Success Criteria

With the bridge running on this PC, the paired Android app can be opened over Tailscale with no router port-forward. A fake task can finish, notify the phone, display its full result after reconnecting, and accept a reply exactly once. The same flow can then be exercised through the supported Codex SDK adapter.
