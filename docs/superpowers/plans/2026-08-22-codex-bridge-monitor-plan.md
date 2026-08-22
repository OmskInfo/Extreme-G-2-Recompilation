# Codex Bridge Monitor Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** Build a small native WinForms companion window that connects to CodexPhoneBridge, shows live task events including the real `thread.started` ID, and sends replies and control commands without touching the OpenXG2 projects.

**Architecture:** Keep the existing Node bridge as the single source of truth. The desktop app is a thin HTTP/SSE client: it checks health, pairs once, lists tasks, replays history, subscribes from the last event cursor, and renders the bridge's event records. It stores only the bridge URL and a DPAPI-protected device token in the user's local app-data directory.

**Tech Stack:** C# 12, .NET 8 Windows Forms, `HttpClient`, `System.Text.Json`, Server-Sent Events, Windows DPAPI, PowerShell build/run scripts.

## Global Constraints

- The monitor lives under `C:\Users\pi\game\CodexPhoneBridge\desktop-monitor` and is independent of OpenXG2, Android, and bridge runtime source.
- The bridge API remains unchanged: `/health`, `/api/v1/pair`, `/api/v1/tasks`, `/api/v1/tasks/{id}`, `/api/v1/tasks/{id}/events`, `/api/v1/tasks/{id}/messages`, and `/api/v1/tasks/{id}/commands`.
- The fake adapter remains the default; the real Codex adapter is selected only by `OPENXG2_BRIDGE_ADAPTER=codex`.
- The window must never scrape the Codex desktop UI, store API keys, or write files outside its own app-data settings directory and build output.
- A lost or revoked token must clear local authentication and require a fresh pairing code; SSE reconnects must resume from the last received event ID.
- No OpenXG2 source, generated binaries, retail assets, ROMs, or proprietary executables are copied into this project.

---

### Task 1: Lock the bridge contract and parser test surface

**Files:**
- Create: `C:\Users\pi\game\CodexPhoneBridge\desktop-monitor\README.md`
- Create: `C:\Users\pi\game\CodexPhoneBridge\desktop-monitor\BridgeModels.cs`
- Create: `C:\Users\pi\game\CodexPhoneBridge\desktop-monitor\SseParser.cs`
- Create: `C:\Users\pi\game\CodexPhoneBridge\desktop-monitor-tests\Program.cs`
- Create: `C:\Users\pi\game\CodexPhoneBridge\desktop-monitor-tests\desktop-monitor-tests.csproj`

**Interfaces:**
- `BridgeTask`: `Id`, `Status`, `CreatedAt`, `UpdatedAt`, `LatestResponse`.
- `BridgeEvent`: `Sequence`, `TaskId`, `Type`, `Payload`, `IdempotencyKey`, `CreatedAt`.
- `SseParser.ParseAsync(Stream, Action<SseRecord>, CancellationToken)` reads `id`, `event`, and one or more `data` lines until a blank line.
- `SseParser.TryGetThreadId(BridgeEvent, out string threadId)` accepts either a top-level `thread.started` record or a nested SDK payload with `{ "type":"thread.started", "thread_id":"..." }`.

- [ ] **Step 1: Write the failing parser tests**

```csharp
[Fact]
public void ExtractsThreadIdFromNestedSdkPayload()
{
    var e = BridgeEvent.FromJson("{\"sequence\":7,\"taskId\":\"t\",\"type\":\"sdk_event\",\"payload\":{\"type\":\"thread.started\",\"thread_id\":\"thread-123\"}}");
    Assert.True(SseParser.TryGetThreadId(e, out var id));
    Assert.Equal("thread-123", id);
}

[Fact]
public async Task JoinsMultilineDataUntilBlankLine()
{
    using var stream = new MemoryStream(Encoding.UTF8.GetBytes("id: 4\nevent: task_event\ndata: {\"a\":\ndata: 1}\n\n"));
    var records = new List<SseRecord>();
    await SseParser.ParseAsync(stream, records.Add, CancellationToken.None);
    Assert.Single(records);
    Assert.Equal("4", records[0].Id);
    Assert.Equal("{\"a\":\n1}", records[0].Data);
}
```

- [ ] **Step 2: Run the focused tests and verify the parser is absent**

Run: `dotnet run --project C:\Users\pi\game\CodexPhoneBridge\desktop-monitor-tests\desktop-monitor-tests.csproj`

Expected: the command fails to compile because `BridgeEvent`, `SseParser`, and `SseRecord` do not exist yet.

- [ ] **Step 3: Implement the models and parser**

Use `System.Text.Json.JsonDocument` for thread ID extraction. Treat malformed JSON as a non-thread event and keep parsing subsequent SSE records. Ignore comment lines and dispatch a record at end-of-stream when it has data.

- [ ] **Step 4: Run the focused tests and commit**

Run: `dotnet run --project C:\Users\pi\game\CodexPhoneBridge\desktop-monitor-tests\desktop-monitor-tests.csproj`

Expected: all parser tests pass.

Commit: `git add docs/superpowers/plans/2026-08-22-codex-bridge-monitor-plan.md CodexPhoneBridge/desktop-monitor CodexPhoneBridge/desktop-monitor-tests; git commit -m "feat: add bridge monitor event parser"`

### Task 2: Build the authenticated bridge client

**Files:**
- Create: `C:\Users\pi\game\CodexPhoneBridge\desktop-monitor\BridgeClient.cs`
- Create: `C:\Users\pi\game\CodexPhoneBridge\desktop-monitor\ProtectedSettings.cs`
- Modify: `C:\Users\pi\game\CodexPhoneBridge\desktop-monitor\BridgeModels.cs`
- Test: `C:\Users\pi\game\CodexPhoneBridge\desktop-monitor-tests\BridgeClientTests.cs`

**Interfaces:**
- `BridgeClient.CheckHealthAsync()` returns `BridgeHealth` with `Status`, `Version`, and `Adapter`.
- `BridgeClient.PairAsync(string code)` returns `PairResult` and persists the token through `ProtectedSettings`.
- `BridgeClient.ListTasksAsync()` and `GetTaskAsync(string taskId)` return bridge task data.
- `BridgeClient.StreamEventsAsync(string taskId, string? after, Action<BridgeEvent>, CancellationToken)` reconnects with exponential delays `1, 2, 4, 8, 16, 30` seconds and updates the cursor from every `id:` field.
- `BridgeClient.SendMessageAsync(string taskId, string message)` and `SendCommandAsync(string taskId, string command)` create a GUID request ID and send the exact bridge JSON contracts.

- [ ] **Step 1: Add failing HTTP contract tests**

Use an in-process `HttpMessageHandler` that returns JSON for health/pair and a short SSE body for events. Assert that pair sends `{ "code": "123456" }`, authenticated requests include `Authorization: Bearer`, and the event stream sends `Last-Event-ID` when resuming.

- [ ] **Step 2: Implement `BridgeClient` and DPAPI settings**

Use Windows DPAPI through `CryptProtectData` and `CryptUnprotectData` with the current Windows user. Store settings at `%LOCALAPPDATA%\OpenXG2\CodexBridgeMonitor\settings.json`; write URL and encrypted token atomically through a temporary file and `File.Move(..., overwrite: true)`. A 401 clears the token, while 403 and 409 become actionable exceptions for the form.

- [ ] **Step 3: Run client tests and commit**

Run: `dotnet run --project C:\Users\pi\game\CodexPhoneBridge\desktop-monitor-tests\desktop-monitor-tests.csproj`

Expected: parser and client contract tests pass.

Commit: `git add CodexPhoneBridge/desktop-monitor CodexPhoneBridge/desktop-monitor-tests; git commit -m "feat: add authenticated bridge client"`

### Task 3: Create the native WinForms window

**Files:**
- Create: `C:\Users\pi\game\CodexPhoneBridge\desktop-monitor\CodexBridgeMonitor.csproj`
- Create: `C:\Users\pi\game\CodexPhoneBridge\desktop-monitor\Program.cs`
- Create: `C:\Users\pi\game\CodexPhoneBridge\desktop-monitor\MainForm.cs`
- Modify: `C:\Users\pi\game\CodexPhoneBridge\desktop-monitor\BridgeClient.cs`

**Interfaces:**
- `MainForm` owns connection state and a single active SSE cancellation source.
- Pairing controls are disabled after authentication; task controls are disabled until a task is selected.
- `AppendEvent(BridgeEvent)` appends a timestamped compact line and updates the thread ID when `SseParser.TryGetThreadId` succeeds.

- [ ] **Step 1: Create the project and entry point**

The project targets `net8.0-windows`, sets `UseWindowsForms=true`, enables nullable reference types, and has no third-party UI package. `Program.Main` enables visual styles and opens `MainForm`.

- [ ] **Step 2: Build the layout in code**

Create a real resizable window with: URL text box and Connect button; health/adapter labels; pairing code and Pair button; task combo box and Refresh button; read-only thread ID field and Copy button; read-only multiline event log; reply field and Send button; Continue, Status, Stop, and Approve buttons. Use a `TableLayoutPanel`/`SplitContainer` so the event log expands instead of clipping. Use `BeginInvoke` for SSE callbacks.

- [ ] **Step 3: Wire the workflow**

Connect checks health and loads saved token. Pair refreshes tasks. Selecting a task loads history, resets the log, and starts one event stream from the last sequence. Refreshing or switching tasks cancels the previous stream first. Send and command buttons report HTTP errors in the status label and keep the event log intact.

- [ ] **Step 4: Build the monitor and commit**

Run: `dotnet build C:\Users\pi\game\CodexPhoneBridge\desktop-monitor\CodexBridgeMonitor.csproj -c Release`

Expected: `Build succeeded` and a Windows executable under `desktop-monitor\bin\Release\net8.0-windows\`.

Commit: `git add CodexPhoneBridge/desktop-monitor; git commit -m "feat: add native bridge monitor window"`

### Task 4: Add reproducible build, run, and repository guidance

**Files:**
- Create: `C:\Users\pi\game\CodexPhoneBridge\tools\build-monitor.ps1`
- Create: `C:\Users\pi\game\CodexPhoneBridge\tools\run-monitor.ps1`
- Modify: `C:\Users\pi\game\CodexPhoneBridge\.gitignore`
- Modify: `C:\Users\pi\game\CodexPhoneBridge\README.md`

**Interfaces:**
- `build-monitor.ps1` fails clearly when `dotnet --version` reports no SDK and otherwise builds Release.
- `run-monitor.ps1` launches the built executable and accepts `-BridgeUrl` to prefill the URL.

- [ ] **Step 1: Add scripts**

`build-monitor.ps1` must check `dotnet --list-sdks`, run `dotnet build`, and print the exact executable path. `run-monitor.ps1` must build only when the executable is missing, set no bridge secrets, and pass the URL through an environment variable or command-line option.

- [ ] **Step 2: Update ignore rules and README**

Ignore `desktop-monitor/**/bin/`, `desktop-monitor/**/obj/`, `desktop-monitor/**/publish/`, and local settings. Document fake mode, real Codex mode, pairing, `thread.started` behavior, and the fact that the desktop monitor is not the Codex desktop UI.

- [ ] **Step 3: Commit documentation and scripts**

Run: `git add CodexPhoneBridge/tools/build-monitor.ps1 CodexPhoneBridge/tools/run-monitor.ps1 CodexPhoneBridge/.gitignore CodexPhoneBridge/README.md; git commit -m "docs: add bridge monitor build and run workflow"`

### Task 5: Verify end to end against the fake bridge

**Files:**
- Modify: `C:\Users\pi\game\CodexPhoneBridge\desktop-monitor\README.md`
- Test: built monitor executable and existing bridge tests

- [ ] **Step 1: Build the bridge and start fake mode**

Run:

```powershell
Set-Location C:\Users\pi\game\CodexPhoneBridge
npm run build
npm test
.\tools\start-bridge.ps1
```

Expected: the bridge prints a pairing code and listens on `http://127.0.0.1:8787`.

- [ ] **Step 2: Start the monitor and pair**

Run: `.\tools\run-monitor.ps1 -BridgeUrl http://127.0.0.1:8787`

Enter the printed pairing code. Expected: health changes to connected, the task list contains the default fake task, and the event log shows `fake task started`.

- [ ] **Step 3: Verify live task controls**

Select the fake task, send a reply, press Continue, Status, and Stop, and confirm each operation creates one event without duplicate requests. Pairing again after deleting the app-data settings must recover cleanly.

- [ ] **Step 4: Verify the real adapter path when configured**

With `OPENXG2_BRIDGE_ADAPTER=codex` and the existing Codex SDK configuration, send one message. Expected: the event log displays the SDK event and the actual `thread.started` payload populates the thread ID field. The fake adapter remains the default when the variable is absent.

- [ ] **Step 5: Record the verification result and commit**

Append the exact build/test commands and observed fake/real adapter results to the monitor README, then run `git status --short` and verify only the companion project files are staged.

## Self-Review Checklist

- The design's WinForms choice, bridge-only data flow, DPAPI token storage, SSE cursor recovery, thread ID extraction, fake/real adapter behavior, controls, and packaging are covered by Tasks 1 through 5.
- No retail assets, OpenXG2 files, Codex desktop UI scraping, API keys, or public networking are introduced.
- The plan has no placeholder task wording; every planned path, API shape, test command, and expected result is concrete.
- `BridgeEvent`, `SseRecord`, `SseParser`, `BridgeClient`, `ProtectedSettings`, `MainForm`, and script responsibilities are consistent across tasks.
