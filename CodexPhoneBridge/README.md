# Codex Phone Bridge

Private Windows bridge for monitoring and replying to a Codex task from a paired Android phone over Tailscale.

The project is intentionally separate from all OpenXG2 projects. The first milestone uses a fake task adapter so the bridge, phone protocol, reconnect behavior, and security can be tested before Codex integration is enabled.

## Development

Requirements:

- Node.js 24 or newer
- Tailscale, only when testing phone access

Install dependencies and run the initial checks:

```powershell
npm install
npm test
npm run build
```

Start the local bridge:

```powershell
npm run dev
```

The first endpoint is available only on the local machine at `http://127.0.0.1:8787/api/v1/health`.

## Android client

The native Android client lives in `android/`. It pairs with the bridge, displays task history and live events, and sends replies and commands. Set its bridge URL to the HTTPS address printed by Tailscale Serve after starting the bridge. During local testing, use `http://127.0.0.1:8787` from an emulator.

The APK contains no credentials and the bridge remains private. The production setup will use Tailscale Serve rather than a router port-forward.

## First phone test

1. From this directory, run `.\tools\start-bridge.ps1`.
2. Install [app-debug.apk](android/app/build/outputs/apk/debug/app-debug.apk) on the Android phone.
3. Install and sign in to Tailscale on both devices. The bridge still binds only to `127.0.0.1`.
4. In another PowerShell window, run `.\tools\serve-bridge.ps1` and copy the HTTPS URL shown by `tailscale serve status` into the app.
5. Enter the six-digit pairing code printed by the bridge, then tap **Pair / Refresh tasks**.

The current APK intentionally uses the fake task adapter to validate the phone protocol. It is not yet connected to the desktop Codex conversation; the next adapter will use the supported Codex SDK/local app-server path and keep API credentials on the PC.

If the app reports `HTTP 401` or "Authorization expired", enter the current six-digit code and tap **Pair / Refresh tasks**. The app clears its stale token and pairs again automatically. Pairing with a fresh code revokes the previous phone token and keeps exactly one active device.

## Real Codex adapter

The real adapter is opt-in. It starts or resumes a Codex SDK thread on the PC and streams its structured events to the phone:

```powershell
$env:OPENXG2_BRIDGE_ADAPTER = 'codex'
$env:OPENXG2_CODEX_WORKSPACE = 'C:\Users\pi\game\OpenXG2-Recomp'
.\tools\start-bridge.ps1
```

Set `OPENXG2_CODEX_THREAD_ID` to resume an existing Codex session, or omit it to start a new one. The Codex CLI must already be authenticated on the PC. The phone bridge does not control the current desktop Codex window; it uses the supported SDK thread path.

## Windows monitor window

The native WinForms monitor is a separate desktop companion. It uses the same bridge API as the Android client, so it does not scrape or inject into the Codex desktop UI. It is useful when the console or phone view hides the real `thread.started` event and thread ID.

Build and launch it from this directory:

```powershell
.\tools\build-monitor.ps1
.\tools\run-monitor.ps1 -BridgeUrl http://127.0.0.1:8787
```

The window checks health, pairs with the six-digit code, lists tasks, replays task history, and follows `/events` with an automatic reconnect cursor. When the real Codex adapter emits `thread.started`, its `thread_id` is shown in the read-only thread field and can be copied. The default fake adapter emits `fake task started` and is safe for testing the UI.

The monitor stores only the bridge URL and a Windows-user DPAPI-protected device token at `%LOCALAPPDATA%\OpenXG2\CodexBridgeMonitor\settings.json`. It never stores an OpenAI key, Codex session secret, retail game file, or ROM.

The dependency-free monitor checks can be run with:

```powershell
dotnet run --project .\desktop-monitor-tests\desktop-monitor-tests.csproj
```

## Windows bridge host

The native host window starts and supervises the existing Node bridge. It is the easiest way to run the bridge without leaving a PowerShell console open:

```powershell
.\tools\run-bridge-host.ps1
```

In the host window, choose `Fake` for a safe protocol test or `Codex` when intentionally connecting the bridge to a Codex workspace. Press **Start**, then copy the displayed six-digit pairing code into the desktop monitor or Android app. In Codex mode, the host automatically passes the first codex.exe found on its PATH as OPENXG2_CODEX_PATH. The host shows the listening URL, task ID, adapter, stdout/stderr, and child-process exit status.

If the host finds an already-running healthy bridge on the selected port, it attaches to it instead of starting a duplicate. **Stop** then stops that existing Node bridge as well, using its bridge PID file or a guarded port-owner lookup, so the port is free for the next start.

The **Tailscale Serve** button is optional and enabled only when `tailscale.exe` is available. The bridge remains bound to `127.0.0.1`; Tailscale provides the private route without router port forwarding. The original `tools\start-bridge.ps1` script remains available for console use.

Host checks can be run with:

```powershell
dotnet run --project .\bridge-host-tests\bridge-host-tests.csproj
```
