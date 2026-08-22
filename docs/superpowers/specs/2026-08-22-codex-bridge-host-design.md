# Codex Bridge Host Design

## Goal

Add a native Windows host window for `CodexPhoneBridge` so the Node bridge can be started, stopped, configured, and monitored without a PowerShell console. The existing Node bridge remains the only implementation of pairing, task storage, adapters, HTTP, and SSE behavior.

## Scope

The host is a separate WinForms executable under `C:\Users\pi\game\CodexPhoneBridge\bridge-host`. It launches the existing bridge with `npm run dev` as a child process, captures stdout and stderr, parses operational facts from those logs, and exposes safe lifecycle controls. The existing desktop monitor remains a separate client window; the Android app and bridge API are unchanged.

The host does not scrape the Codex desktop UI, rewrite the bridge in C#, store API keys, modify OpenXG2 projects, or distribute retail assets, ROMs, or proprietary game files.

## User Experience

The window contains:

- Bridge directory field, defaulting to `C:\Users\pi\game\CodexPhoneBridge`
- Adapter selector with `Fake` and `Codex`
- Port field defaulting to `8787`
- Optional Codex workspace field
- Start, Stop, and Restart buttons
- Status indicators for process, listening URL, adapter, and active task
- Large pairing-code display with expiration text
- Copy pairing code button
- Open Monitor button
- Optional Tailscale Serve button when `tailscale.exe` is available
- Read-only timestamped stdout/stderr log

Controls that require a running process remain disabled until Start succeeds. Start is disabled while a bridge child is running. Restart performs Stop, waits for exit, then starts once. The host never retries a crashing child indefinitely.

## Process Lifecycle

1. Validate that the selected directory contains `package.json` and the bridge's `src` directory.
2. Reject a nonnumeric or out-of-range port before starting.
3. Build an environment block from the UI:
   - `OPENXG2_BRIDGE_HOST=127.0.0.1`
   - `OPENXG2_BRIDGE_PORT=<port>`
   - `OPENXG2_BRIDGE_DB=<bridge directory>\data\bridge.sqlite`
   - `OPENXG2_BRIDGE_ADAPTER=fake` or `codex`
   - `OPENXG2_CODEX_WORKSPACE=<workspace>` only for Codex mode
4. Start the existing bridge entry point directly as `node.exe --import tsx src/index.ts` with the bridge directory as the working directory and `UseShellExecute=false`. Directly owning the Node server avoids leaving an orphan behind the `cmd.exe`/`npm.cmd` wrapper chain.
5. Read stdout and stderr asynchronously and marshal each line to the UI thread.
6. Parse the known bridge lines:
   - `listening on http://...` sets the listening URL.
   - `Pairing code: <six digits> (expires in ... )` sets the pairing code and expiration.
   - `Task id: ...` sets the active task.
   - `error`, `failed`, and nonzero process exit set an error status.
7. On Stop, request graceful process exit, wait briefly, and then terminate only the owned child if it remains alive.
8. Clear pairing-code display and process facts after exit while retaining the log for diagnosis.

The host tracks the exact `Process.Id` it created. It never kills every `node.exe` process and never modifies another bridge instance.

## Configuration and Persistence

Persist only nonsecret host preferences at `%LOCALAPPDATA%\OpenXG2\CodexBridgeHost\settings.json`:

- Bridge directory
- Port
- Adapter mode
- Codex workspace
- Last selected monitor executable path

The host does not persist pairing tokens; the monitor owns its DPAPI-protected token. The host does not persist `OPENAI_API_KEY`, Codex session data, or environment dumps.

## Error Handling

- Missing Node/npm: show the resolved command and a direct installation message.
- Invalid bridge directory: show the missing `package.json`/`src` check.
- Port already bound: show the child output and offer Restart after the conflicting process is closed.
- Bridge startup crash: show exit code and retain the last 2000 log lines.
- Tailscale missing: disable the button and show that local hosting still works.
- Tailscale command failure: append stdout/stderr without stopping the bridge.
- Unexpected child exit: mark the host stopped and never enter an automatic restart loop.

## Tailscale Serve

The optional button runs the existing `tools\serve-bridge.ps1` workflow or the equivalent `tailscale serve` command against the local bridge URL. It displays the command result in the log and does not change router or firewall settings. The bridge remains bound to `127.0.0.1`.

## Testing

- Unit-test bridge-directory validation, port validation, environment construction, log parsing, six-digit pairing-code extraction, exit-code handling, and bounded log retention.
- Use a fake `ProcessRunner` abstraction in tests so lifecycle behavior can be verified without starting Node.
- Start the real fake bridge through the host and confirm the GUI displays listening URL, pairing code, and task ID.
- Open the existing monitor and pair using the displayed code.
- Send a fake task command and confirm its event appears in the monitor.
- Stop and restart the host, confirming the old child is gone and a new pairing code appears.
- Run Codex mode only when explicitly selected and verify the workspace environment is passed without exposing secrets in the log.
- Verify `git status` shows no changes outside the bridge host/bridge documentation files.

## Out of Scope

- Replacing the Node bridge with C# server code
- Controlling the Codex desktop window
- Automatic public exposure or router port forwarding
- Multiple simultaneous bridge children
- Android APK changes
- OpenXG2, ModLab, N64 recomp, retail game, ROM, or asset changes
