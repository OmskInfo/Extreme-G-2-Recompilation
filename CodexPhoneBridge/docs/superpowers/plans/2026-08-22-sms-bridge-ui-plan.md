# Codex Phone Bridge SMS UI Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Replace the working Android bridge form with a dark SMS-style conversation UI without changing bridge endpoints or task behavior.

**Architecture:** Keep the existing single-activity Android app and `BridgeClient` protocol layer. Rebuild `MainActivity` from small programmatic UI helpers: a header/status strip, setup card, task context, bubble feed, command rail, and reply composer. Events and results continue to flow through the current worker executor and main-thread UI updates.

**Tech Stack:** Kotlin, AndroidX AppCompat 1.7.0, Android platform widgets and drawables, Gradle Android plugin, ADB.

## Global Constraints

- Use existing AndroidX AppCompat and platform widgets; do not add a UI framework dependency.
- Keep the HTTP endpoints and event payload parsing unchanged.
- Preserve saved bridge URL/token behavior and expired-token recovery.
- Photo/file attachments are deferred to version 3; version 1 remains text-only.
- Verify with a debug APK build, install on the connected Android device, and run the existing bridge smoke test.

---

### Task 1: Create the SMS visual primitives

**Files:**
- Modify: `C:/Users/pi/game/CodexPhoneBridge/android/app/src/main/java/com/openxg2/codexbridge/MainActivity.kt`
- Modify: `C:/Users/pi/game/CodexPhoneBridge/android/app/src/main/res/values/themes.xml`

**Interfaces:**
- Produces private `MainActivity` helpers named `dp`, `text`, `card`, `pill`, `actionButton`, and `bubble` for the screen assembly task.

- [ ] **Step 1: Set the activity window palette**

Set the AppCompat theme to a dark no-action-bar theme with `#090D14` window background, `#0D1420` status bar, `#070A10` navigation bar, and cyan `#6BE7E1` accent. Keep the existing application id and dependency set.

- [ ] **Step 2: Add reusable programmatic drawables**

In `MainActivity.kt`, define fixed colors and helpers that create `GradientDrawable` backgrounds with 12dp cards, 18dp message bubbles, 1dp outlines, and state-specific button colors. Use `dp(value: Int)` for density-safe dimensions.

- [ ] **Step 3: Add readable text helpers**

Create a helper that sets text, size, color, typeface, padding, and layout parameters in one place. Keep primary labels 16-20sp, metadata 11-12sp, body text 14sp, and command labels 12-13sp.

- [ ] **Step 4: Compile the primitives**

Run:

```powershell
cd C:\Users\pi\game\CodexPhoneBridge\android
$env:JAVA_HOME='C:\Program Files\Microsoft\jdk-17.0.20.101-hotspot'
$env:ANDROID_HOME='C:\Users\pi\AppData\Local\Android\Sdk'
$env:ANDROID_SDK_ROOT=$env:ANDROID_HOME
.\gradlew.bat --no-daemon :app:compileDebugKotlin
```

Expected: `BUILD SUCCESSFUL`.

### Task 2: Assemble the dark SMS screen

**Files:**
- Modify: `C:/Users/pi/game/CodexPhoneBridge/android/app/src/main/java/com/openxg2/codexbridge/MainActivity.kt`

**Interfaces:**
- Consumes the visual helpers from Task 1.
- Preserves the existing fields `baseUrl`, `pairCode`, `taskId`, `message`, and `output` so networking methods do not change their contracts.

- [ ] **Step 1: Build a scroll-safe root layout**

Use a dark `ScrollView` containing a vertical content column with 20dp side margins and 16dp section spacing. Set `windowSoftInputMode` behavior so the composer remains usable when the keyboard is open.

- [ ] **Step 2: Add the header card**

Show `CODEX PHONE BRIDGE`, a short subtitle, a colored connection dot, a connection label initialized to `Not paired`, and a compact `Refresh` action. Store the connection label and dot as fields so pairing and authorization failures can update them.

- [ ] **Step 3: Add the bridge setup card**

Place the URL and pairing code inputs inside a card, followed by `Pair / Refresh` and `Clear pairing`. Preserve the saved URL default and existing pairing retry behavior. Clearing pairing must call `client.clearToken()`, remove the saved token, clear the code field, and update the status label.

- [ ] **Step 4: Add task context and command rail**

Show the task ID and a task status label above a two-column command grid. Keep `CONTINUE`, `STATUS`, `STOP`, and `APPROVE` wired to the existing `runAction` calls; use cyan for normal actions and red/coral for `STOP`.

- [ ] **Step 5: Add the conversation feed**

Keep the existing `output` TextView as the feed target but style each appended event as a left-aligned dark bubble containing the event type, sequence, and payload. Add a placeholder bubble reading `No events yet. Pair with the bridge to start listening.` before the first event. Ensure history and live stream events append in order.

- [ ] **Step 6: Add the reply composer**

Use a multi-line `EditText` with a three-line minimum, a `Reply to this task...` hint, and a right-aligned `Send` button. Keep the existing non-empty guard and call `client.sendMessage(url(), task(), text)`. Clear the field and append a right-aligned outgoing bubble after a successful send.

### Task 3: Wire state and error presentation

**Files:**
- Modify: `C:/Users/pi/game/CodexPhoneBridge/android/app/src/main/java/com/openxg2/codexbridge/MainActivity.kt`

**Interfaces:**
- `showEvent(event: BridgeEvent)` remains the stream callback.
- `showText(text: String)` remains the worker result callback.
- Add `showIncomingBubble`, `showOutgoingBubble`, `setConnectionState`, and `setTaskState` as main-thread UI helpers.

- [ ] **Step 1: Update connection state at each network boundary**

Set `Connecting...` before pair/list operations, `Connected` after task loading, and `Pairing expired` for HTTP 401. Keep the current automatic token clear and six-digit pairing message unchanged.

- [ ] **Step 2: Render task status from loaded tasks and events**

When the first task is loaded, set the task ID and display its status. When an event type matches a known task status, update the task status label; otherwise leave the last status unchanged.

- [ ] **Step 3: Render failures as bubbles**

Replace raw output-only errors with a compact incoming error bubble while retaining the full error text. Do not swallow exceptions or change HTTP status handling.

- [ ] **Step 4: Run Kotlin lint-level compilation**

Run the same `compileDebugKotlin` command from Task 1 and confirm no new compilation errors.

### Task 4: Build, install, and smoke test

**Files:**
- Verify: `C:/Users/pi/game/CodexPhoneBridge/android/app/build/outputs/apk/debug/app-debug.apk`
- No bridge source changes.

**Interfaces:**
- Consumes the existing running bridge at `http://127.0.0.1:8787` or its Tailscale URL.

- [ ] **Step 1: Build the debug APK**

Run:

```powershell
cd C:\Users\pi\game\CodexPhoneBridge\android
$env:JAVA_HOME='C:\Program Files\Microsoft\jdk-17.0.20.101-hotspot'
$env:ANDROID_HOME='C:\Users\pi\AppData\Local\Android\Sdk'
$env:ANDROID_SDK_ROOT=$env:ANDROID_HOME
.\gradlew.bat --no-daemon :app:assembleDebug
```

Expected: `BUILD SUCCESSFUL` and a non-empty `app-debug.apk`.

- [ ] **Step 2: Install and launch on the physical phone**

Run:

```powershell
adb -s R5CY23ZYRZY install -r C:\Users\pi\game\CodexPhoneBridge\android\app\build\outputs\apk\debug\app-debug.apk
adb -s R5CY23ZYRZY shell monkey -p com.openxg2.codexbridge 1
```

Expected: the SMS-style screen opens without a crash.

- [ ] **Step 3: Verify bridge behavior**

Pair or reconnect, confirm the URL and token remain saved, load the task, verify history and live events appear as bubbles, send a text reply, press `STATUS`, and confirm an expired token still produces the pairing recovery message.

- [ ] **Step 4: Run project tests and inspect the scoped diff**

Run:

```powershell
cd C:\Users\pi\game\CodexPhoneBridge
npm test
git diff -- android/app/src/main/java/com/openxg2/codexbridge/MainActivity.kt android/app/src/main/res/values/themes.xml
```

Expected: existing tests pass and the diff contains only the Android UI/theme work plus this plan/spec documentation.

- [ ] **Step 5: Commit the implementation**

```powershell
git add -- CodexPhoneBridge/android/app/src/main/java/com/openxg2/codexbridge/MainActivity.kt CodexPhoneBridge/android/app/src/main/res/values/themes.xml CodexPhoneBridge/docs/superpowers/plans/2026-08-22-sms-bridge-ui-plan.md
git commit -m "feat: refresh phone bridge with SMS UI"
```
