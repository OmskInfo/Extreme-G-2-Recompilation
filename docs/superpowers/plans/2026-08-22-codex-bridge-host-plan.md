# Codex Bridge Host Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** Add a native WinForms host window that supervises the existing Node CodexPhoneBridge process and exposes its pairing code, configuration, logs, and lifecycle without changing the bridge API.

**Architecture:** The host is a separate C# process under `CodexPhoneBridge/bridge-host`. It launches the existing bridge entry point as `node.exe --import tsx src/index.ts` with a controlled environment, reads stdout/stderr asynchronously, parses known bridge facts, and owns only the child process it started. It does not reimplement the bridge or share secrets with the monitor.

**Tech Stack:** C# 12, .NET 8 Windows Forms, `System.Diagnostics.Process`, `System.Text.Json`, Windows DPAPI-free preference storage, PowerShell scripts.

## Global Constraints

- Keep `CodexPhoneBridge` as the bridge runtime and preserve its tested Node API.
- Keep the host under `C:\Users\pi\game\CodexPhoneBridge\bridge-host`.
- Never kill arbitrary `node.exe` processes; track and stop only the child process created by the host.
- Never persist pairing tokens, API keys, Codex session secrets, retail assets, ROMs, or OpenXG2 files.
- Default host binding is `127.0.0.1`; Tailscale Serve remains optional and does not change binding.
- Do not modify the Android client or any OpenXG2 project.

---

### Task 1: Add tested host contracts and log parser

**Files:**
- Create: `C:\Users\pi\game\CodexPhoneBridge\bridge-host\HostModels.cs`
- Create: `C:\Users\pi\game\CodexPhoneBridge\bridge-host\BridgeLogParser.cs`
- Create: `C:\Users\pi\game\CodexPhoneBridge\bridge-host-tests\Program.cs`
- Create: `C:\Users\pi\game\CodexPhoneBridge\bridge-host-tests\bridge-host-tests.csproj`

**Interfaces:**
- `HostSettings(string BridgeDirectory, int Port, string Adapter, string CodexWorkspace, string MonitorPath)`.
- `BridgeFacts(string? ListeningUrl, string? PairingCode, string? PairingExpiry, string? TaskId, string Adapter)`.
- `BridgeLogParser.Parse(string line, BridgeFacts current)` returns updated facts and a severity.
- `BridgeLogParser.IsOperationalError(string line)` detects `error`, `failed`, and nonzero-exit text case-insensitively.

- [ ] **Step 1: Write the failing dependency-free tests**

```csharp
var facts = BridgeLogParser.Parse(
    "Pairing code: 267641 (expires in 10 minutes)",
    BridgeFacts.Empty("fake")).Facts;
Assert(facts.PairingCode == "267641", "pairing code should be parsed");
Assert(facts.PairingExpiry == "expires in 10 minutes", "expiry should be parsed");

var listening = BridgeLogParser.Parse(
    "Codex Phone Bridge listening on http://127.0.0.1:8787",
    facts).Facts;
Assert(listening.ListeningUrl == "http://127.0.0.1:8787", "listening URL should be parsed");
```

- [ ] **Step 2: Run the harness and verify the parser is absent**

Run: `dotnet run --project C:\Users\pi\game\CodexPhoneBridge\bridge-host-tests\bridge-host-tests.csproj`

Expected: compilation fails because `BridgeFacts` and `BridgeLogParser` do not exist.

- [ ] **Step 3: Implement parser and models**

Parse only the bridge's exact startup forms: `listening on`, `Pairing code:`, and `Task id:`. Retain the previous fact values for unrelated lines. Return `Info`, `Warning`, or `Error` severity without throwing for arbitrary log text.

- [ ] **Step 4: Run tests and commit**

Run: `dotnet run --project C:\Users\pi\game\CodexPhoneBridge\bridge-host-tests\bridge-host-tests.csproj`

Expected: parser, invalid-pairing, and error-severity checks pass.

Commit: `git add CodexPhoneBridge/bridge-host CodexPhoneBridge/bridge-host-tests; git commit -m "feat: add bridge host log contracts"`

### Task 2: Implement child-process supervision and settings

**Files:**
- Create: `C:\Users\pi\game\CodexPhoneBridge\bridge-host\BridgeProcessRunner.cs`
- Create: `C:\Users\pi\game\CodexPhoneBridge\bridge-host\HostSettingsStore.cs`
- Modify: `C:\Users\pi\game\CodexPhoneBridge\bridge-host\HostModels.cs`
- Test: `C:\Users\pi\game\CodexPhoneBridge\bridge-host-tests\Program.cs`

**Interfaces:**
- `BridgeProcessRunner.StartAsync(HostSettings, Action<string>, Action<string>, Action<int?>, CancellationToken)` returns the owned `Process`.
- `BridgeProcessRunner.StopAsync()` exits the owned child and waits before killing only that child.
- `BridgeProcessRunner.BuildEnvironment(HostSettings)` returns the exact environment dictionary.
- `HostSettingsStore.Load()` and `Save(HostSettings)` use `%LOCALAPPDATA%\OpenXG2\CodexBridgeHost\settings.json`.

- [ ] **Step 1: Add tests for validation and environment construction**

Assert that ports outside `1..65535`, missing bridge directories, and adapters other than `fake`/`codex` are rejected. Assert that fake mode sets `OPENXG2_BRIDGE_ADAPTER=fake`, port and DB path are correct, and Codex workspace is omitted in fake mode.

- [ ] **Step 2: Implement `BridgeProcessRunner`**

Validate `package.json` and `src` before creating `ProcessStartInfo`. Start `node.exe` with arguments `--import tsx src/index.ts`, `WorkingDirectory` set to the bridge directory, `UseShellExecute=false`, `RedirectStandardOutput=true`, `RedirectStandardError=true`, and `CreateNoWindow=true`. Set host, port, DB, and adapter variables exactly as described in the design. Expose async stdout/stderr readers and process exit once.

- [ ] **Step 3: Implement settings persistence**

Serialize only the five nonsecret host preference fields. Write to a `.tmp` file and replace the settings file atomically. On malformed settings, return defaults rather than failing startup.

- [ ] **Step 4: Run tests and commit**

Run: `dotnet run --project C:\Users\pi\game\CodexPhoneBridge\bridge-host-tests\bridge-host-tests.csproj`

Expected: parser, validation, environment, and settings tests pass.

Commit: `git add CodexPhoneBridge/bridge-host CodexPhoneBridge/bridge-host-tests; git commit -m "feat: supervise bridge child process"`

### Task 3: Create the native host window

**Files:**
- Create: `C:\Users\pi\game\CodexPhoneBridge\bridge-host\CodexBridgeHost.csproj`
- Create: `C:\Users\pi\game\CodexPhoneBridge\bridge-host\Program.cs`
- Create: `C:\Users\pi\game\CodexPhoneBridge\bridge-host\MainForm.cs`
- Modify: `C:\Users\pi\game\CodexPhoneBridge\bridge-host\BridgeProcessRunner.cs`

**Interfaces:**
- `MainForm` owns one `BridgeProcessRunner`, one settings snapshot, and one cancellation source.
- Start/Stop/Restart buttons map to `StartAsync`, `StopAsync`, and one bounded restart sequence.
- Every stdout/stderr line is appended to the read-only log and passed through `BridgeLogParser`.

- [ ] **Step 1: Create the project and entry point**

Target `net8.0-windows`, set `UseWindowsForms=true`, enable nullable and implicit usings, and produce `CodexBridgeHost.exe` without external UI packages.

- [ ] **Step 2: Build the layout**

Create a resizable window with directory and workspace text fields, adapter combo box, port field, Start/Stop/Restart buttons, status labels, pairing code field, Copy button, Open Monitor button, Tailscale button, and a read-only expanding log. Keep controls stable when long paths or errors are displayed.

- [ ] **Step 3: Wire lifecycle and parsed facts**

Start validates and saves settings, launches the child, disables Start, and updates status. Stop cancels readers and stops the owned child. Restart performs one Stop followed by one Start. Parsed listening URL, code, expiry, task ID, and adapter update the status fields. Process exit records the exit code and re-enables Start without automatic restart.

- [ ] **Step 4: Wire utility buttons**

Copy writes only the visible pairing code to the clipboard. Open Monitor launches the existing monitor executable if configured. Tailscale runs the existing `tools\serve-bridge.ps1` workflow only when `tailscale.exe` is found; all output goes to the log.

- [ ] **Step 5: Build and commit**

Run: `dotnet build C:\Users\pi\game\CodexPhoneBridge\bridge-host\CodexBridgeHost.csproj -c Release`

Expected: build succeeds with zero warnings and writes `bridge-host\bin\Release\net8.0-windows\CodexBridgeHost.exe`.

Commit: `git add CodexPhoneBridge/bridge-host; git commit -m "feat: add native bridge host window"`

### Task 4: Add scripts, documentation, and live verification

**Files:**
- Create: `C:\Users\pi\game\CodexPhoneBridge\tools\build-bridge-host.ps1`
- Create: `C:\Users\pi\game\CodexPhoneBridge\tools\run-bridge-host.ps1`
- Modify: `C:\Users\pi\game\CodexPhoneBridge\.gitignore`
- Modify: `C:\Users\pi\game\CodexPhoneBridge\README.md`

- [ ] **Step 1: Add build/run scripts**

The build script checks `dotnet --list-sdks`, builds Release, and prints the executable path. The run script builds when missing and starts the host visibly. Neither script sets credentials.

- [ ] **Step 2: Document the new workflow**

Document: run `tools\run-bridge-host.ps1`, select Fake, press Start, copy the displayed pairing code into the monitor or phone, select Codex only when intentionally connecting to a Codex workspace, and use Stop before closing. State that the existing PowerShell script remains supported.

- [ ] **Step 3: Run automated checks**

Run:

```powershell
dotnet run --project C:\Users\pi\game\CodexPhoneBridge\bridge-host-tests\bridge-host-tests.csproj
dotnet build C:\Users\pi\game\CodexPhoneBridge\bridge-host\CodexBridgeHost.csproj -c Release
```

Expected: all harness checks pass and the host builds with zero warnings.

- [ ] **Step 4: Run the real fake-bridge smoke test**

Launch the host, select Fake, press Start, confirm the listening URL, six-digit pairing code, and task ID appear, then pair the existing monitor and send a fake task command. Press Stop and Restart once; confirm the old process exits and the new process receives a new pairing code without changing any OpenXG2 file.

- [ ] **Step 5: Commit and inspect scope**

Run `git status --short` and confirm only `CodexPhoneBridge` host files, documentation, and the host plan/spec are part of the feature commits. Commit: `git add CodexPhoneBridge/tools CodexPhoneBridge/README.md CodexPhoneBridge/.gitignore; git commit -m "docs: add bridge host workflow"`.
