# Codex Bridge Monitor Design

## Goal

Create a lightweight native Windows companion window for `CodexPhoneBridge`. Its first job is to make bridge state visible while the phone client remains available for remote control. The monitor must show the real Codex thread ID when the SDK emits it, eliminating dependence on console output.

The monitor is a separate utility. It must not modify OpenXG2 projects, retail files, Android sources, or the bridge's task protocol.

## Approach

Use C# WinForms as a small Windows executable. It uses the existing bridge HTTP API and Server-Sent Events stream; it does not embed a browser, inject into Codex, scrape the desktop UI, or duplicate bridge storage. The first build targets the installed Windows .NET runtime/toolchain and produces a self-contained executable only if the local SDK supports that publish mode.

## Window

The main window contains:

- Bridge URL field and Connect button.
- Connection indicator with the last successful health check.
- Pairing-code field and Pair button for first-time/recovery pairing.
- Adapter label showing `fake` or `codex` from the latest task/event data.
- Task selector showing task ID, status, and last update.
- Codex thread ID field with Copy button; it starts blank and updates when `thread.started` arrives.
- Read-only event log with sequence, event type, and compact payload text.
- Reply field and Send button.
- Continue, Status, Stop, and Approve command buttons.

Controls are disabled until the bridge is authenticated. The monitor persists only the bridge URL and token in the Windows user's protected settings store; it never writes an API key or Codex session secret.

## Data Flow

1. Connect calls `GET /api/v1/health`.
2. Pair calls `POST /api/v1/pair` with the six-digit code and stores the returned bearer token locally.
3. Refresh calls `GET /api/v1/tasks`, selects the newest task, and loads `GET /api/v1/tasks/{id}` for history.
4. The monitor opens `GET /api/v1/tasks/{id}/events?after={sequence}` and parses SSE frames without blocking the UI thread.
5. Each event is appended to the log. `thread.started` extracts `thread_id` and updates the thread field.
6. Replies and commands call the existing authenticated endpoints with a fresh request ID for idempotency.

Reconnect uses exponential delays up to 30 seconds and resumes from the last received sequence. A 401 clears the token and returns the window to the pairing state. A 409/403 is displayed as an actionable pairing error.

## Bridge Changes

No new protocol is required. The Codex adapter already emits structured SDK events. A small bridge health response extension may expose the selected adapter, but the monitor must continue working if that field is absent. The existing fake adapter remains the default.

## Packaging

Add a `desktop-monitor` project under `CodexPhoneBridge`. Provide `build-monitor.ps1` and `run-monitor.ps1`. Keep generated `bin/`, `obj/`, and published artifacts ignored. Do not commit secrets or a user-specific URL/token.

## Testing

- Unit-test SSE parsing, reconnect cursor handling, thread ID extraction, and JSON error responses.
- Run the monitor against the existing Node bridge fake adapter and verify pairing, history, live events, reply, and each command.
- Run it against the Codex adapter and verify the `thread.started` ID becomes visible and copyable.
- Confirm an expired token returns to pairing without crashing.
- Build the Windows executable on the current machine and launch it while the Android client remains connected.

## Out of Scope

- Controlling or scraping the current Codex desktop window.
- Replacing Codex Remote or the Android client.
- Push notifications, public internet access, router port forwarding, or multi-phone support.
- Any OpenXG2 game, launcher, ModLab, recompilation, or retail asset changes.
