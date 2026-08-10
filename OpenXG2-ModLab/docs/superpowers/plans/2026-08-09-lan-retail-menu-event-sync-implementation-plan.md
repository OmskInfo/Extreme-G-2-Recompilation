# OpenXG2 LAN Retail Menu Event Synchronization Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Make the guest PC follow the host through the original retail race-setup menus, preserve independent bike selection, and enter loading only after both players are ready.

**Architecture:** Replace transmitted retail pointers and direct cursor writes with a versioned semantic menu protocol. A pure C synchronization core handles sequence numbers, duplicate suppression, acknowledgments, readiness, and recovery; a separately verified retail adapter maps local screen descriptors and injects proven original menu actions on the game menu thread.

**Tech Stack:** 32-bit C11 DLL and helpers built with MinGW, Win32 shared memory, TCP lobby relay, UDP race relay, .NET Framework 4 C# coordinator, PowerShell build/test scripts.

## Global Constraints

- Work only in `C:\Users\pi\game\OpenXG2-ModLab`.
- Do not modify `xg2pc.exe`, retail assets, or the public `OpenXG2-PC` launcher.
- Do not transmit or execute process pointers.
- Do not write retail screen cursors to synchronize menus.
- Do not guess retail event IDs or input functions; record and prove them first.
- Host owns race setup; bike selection remains independent.
- TCP carries menu/setup state; UDP remains for race input and snapshots.
- Unknown screens and invalid values fail closed and are logged.
- Existing LAN discovery, role assignment, compatibility checks, and UDP relay tests must remain green.

---

## File Structure

- Create `menu_sync.h`: semantic enums, pure state structures, validation API.
- Create `menu_sync.c`: deterministic host/guest protocol state machine.
- Create `MenuSyncSelfTest.c`: no-game tests for sequencing and ready barriers.
- Create `retail_menu_adapter.h`: local-only retail screen/action interface.
- Create `retail_menu_adapter.c`: descriptor mapping, evidence logging, and verified event injection.
- Modify `net_protocol.h`: protocol v2 lobby payload with no retail pointers.
- Modify `LanServer.cs`: matching constants, packet validation, and relay self-tests.
- Modify `mod_test.c`: integrate the synchronization core and retail adapter.
- Modify `build_mod_lab.ps1`: compile and execute the new self-test.
- Modify `Export-LanTestBundle.ps1`: include matching protocol binaries and instructions.
- Modify `README.md`: document the semantic menu sync and two-PC test flow.

### Task 1: Versioned Semantic Lobby Protocol

**Files:**
- Modify: `net_protocol.h`
- Modify: `LanServer.cs`

**Interfaces:**
- Produces: `enum xg2_menu_screen`, `enum xg2_menu_event`, `enum xg2_menu_command_flags`.
- Produces: `xg2_lobby_packet` protocol v2 consumed by all later tasks.

- [x] **Step 1: Define the semantic values and packet layout in `net_protocol.h`**

Use explicit values and retain `#pragma pack(push, 1)`:

```c
#define XG2_NET_VERSION 2u
#define XG2_MOD_BUILD 0x20260809u

enum xg2_menu_screen {
    XG2_MENU_UNKNOWN = 0,
    XG2_MENU_WAITING = 1,
    XG2_MENU_RACE_TYPE = 2,
    XG2_MENU_MODE_VARIANT = 3,
    XG2_MENU_DIFFICULTY_CLASS_LAPS = 4,
    XG2_MENU_TRACK = 5,
    XG2_MENU_ARENA = 6,
    XG2_MENU_ROUTE = 7,
    XG2_MENU_ARENA_ROUTE = 8,
    XG2_MENU_BIKE = 9,
    XG2_MENU_READY = 10,
    XG2_MENU_LOADING = 11
};

enum xg2_menu_event {
    XG2_MENU_EVENT_NONE = 0,
    XG2_MENU_EVENT_LEFT = 1,
    XG2_MENU_EVENT_RIGHT = 2,
    XG2_MENU_EVENT_CONFIRM = 3,
    XG2_MENU_EVENT_BACK = 4
};

enum xg2_menu_command_flags {
    XG2_MENU_COMMAND_NONE = 0,
    XG2_MENU_COMMAND_RESYNC = 1u << 0,
    XG2_MENU_COMMAND_START = 1u << 1
};
```

Replace `phase` with directional semantic fields:

```c
typedef struct xg2_lobby_packet {
    xg2_packet_header header;
    uint32_t host_screen;
    uint32_t host_cursor;
    uint32_t host_event;
    uint32_t host_event_sequence;
    uint32_t guest_screen;
    uint32_t guest_cursor;
    uint32_t guest_ack_sequence;
    uint32_t setup_revision;
    uint32_t command_flags;
    uint32_t race_type;
    uint32_t bike_id;
    uint32_t ready;
    uint32_t track_id;
    uint32_t route_id;
    uint32_t laps;
    uint32_t ai_enabled;
    uint32_t ai_count;
    uint32_t difficulty;
} xg2_lobby_packet;
```

- [x] **Step 2: Update `LanServer.cs` wire constants and self-test packet offsets**

Set `Wire.Version` to `2`, `Wire.ModBuild` to `0x20260809`, and derive lobby offsets with named constants rather than anonymous numbers:

```csharp
internal const int LobbyHostScreenOffset = HeaderSize + 0;
internal const int LobbyHostEventSequenceOffset = HeaderSize + 12;
internal const int LobbyGuestAckSequenceOffset = HeaderSize + 24;
internal const int LobbySize = HeaderSize + (18 * 4);
```

Extend `--self-test` to relay a lobby packet containing Race Type, Right,
sequence 7, and revision 3, then assert the peer receives those exact values.

- [x] **Step 3: Build the coordinator and verify protocol mismatch rejection**

Run:

```powershell
& 'C:\Windows\Microsoft.NET\Framework\v4.0.30319\csc.exe' /nologo /target:winexe /platform:anycpu /optimize+ /warn:4 /reference:System.dll /reference:System.Core.dll /reference:System.Drawing.dll /reference:System.Windows.Forms.dll '/out:bin\OpenXG2 LAN Server.exe' LanServer.cs
& 'bin\OpenXG2 LAN Server.exe' --self-test
```

Expected: exit code `0` and output ending with discovery, build checks, roles,
lobby, and UDP relay working.

- [x] **Step 4: Commit**

```powershell
git add OpenXG2-ModLab/net_protocol.h OpenXG2-ModLab/LanServer.cs
git commit -m "net: version semantic LAN menu protocol"
```

### Task 2: Deterministic Menu Synchronization Core

**Files:**
- Create: `menu_sync.h`
- Create: `menu_sync.c`
- Create: `MenuSyncSelfTest.c`
- Modify: `build_mod_lab.ps1`

**Interfaces:**
- Consumes: protocol enums and `xg2_lobby_packet` from Task 1.
- Produces: `xg2_menu_sync_init`, `xg2_menu_sync_host_event`,
  `xg2_menu_sync_receive`, `xg2_menu_sync_observe`, and
  `xg2_menu_sync_can_start`.

- [ ] **Step 1: Write `MenuSyncSelfTest.c` with failing cases**

Cover duplicate suppression, ordered acknowledgments, desync recovery,
independent bikes, and the ready barrier:

```c
static void duplicate_event_is_not_applied_twice(void)
{
    xg2_menu_sync sync;
    xg2_lobby_packet packet = {0};
    xg2_menu_sync_init(&sync, XG2_ROLE_GUEST);
    packet.host_screen = XG2_MENU_RACE_TYPE;
    packet.host_event = XG2_MENU_EVENT_RIGHT;
    packet.host_event_sequence = 1;
    assert(xg2_menu_sync_receive(&sync, &packet) == XG2_SYNC_APPLY_EVENT);
    assert(xg2_menu_sync_receive(&sync, &packet) == XG2_SYNC_DUPLICATE);
}

static void start_requires_matching_revision_and_both_ready(void)
{
    xg2_menu_sync sync;
    xg2_menu_sync_init(&sync, XG2_ROLE_HOST);
    sync.setup_revision = 4;
    sync.local_ready = 1;
    sync.remote_ready = 1;
    sync.remote_setup_revision = 4;
    assert(xg2_menu_sync_can_start(&sync));
    sync.remote_setup_revision = 3;
    assert(!xg2_menu_sync_can_start(&sync));
}
```

- [ ] **Step 2: Run the self-test build and verify it fails**

Run the compiler command that Task 2 adds to `build_mod_lab.ps1`.

Expected: compilation fails because `menu_sync.h` and its functions do not
exist.

- [ ] **Step 3: Implement the pure state machine**

Define bounded state and explicit outcomes in `menu_sync.h`:

```c
enum xg2_sync_result {
    XG2_SYNC_IGNORED = 0,
    XG2_SYNC_APPLY_EVENT = 1,
    XG2_SYNC_DUPLICATE = 2,
    XG2_SYNC_WAIT_FOR_ACK = 3,
    XG2_SYNC_DESYNC = 4,
    XG2_SYNC_START = 5
};

typedef struct xg2_menu_sync {
    uint32_t role;
    uint32_t local_screen;
    uint32_t local_cursor;
    uint32_t expected_screen;
    uint32_t expected_cursor;
    uint32_t next_event_sequence;
    uint32_t applied_event_sequence;
    uint32_t remote_ack_sequence;
    uint32_t setup_revision;
    uint32_t remote_setup_revision;
    uint32_t local_bike_id;
    uint32_t remote_bike_id;
    uint32_t local_ready;
    uint32_t remote_ready;
    uint32_t desynchronized;
} xg2_menu_sync;

void xg2_menu_sync_init(xg2_menu_sync *sync, uint32_t role);
BOOL xg2_menu_sync_host_event(xg2_menu_sync *sync,
                              uint32_t event,
                              uint32_t expected_screen,
                              uint32_t expected_cursor);
enum xg2_sync_result xg2_menu_sync_receive(
    xg2_menu_sync *sync,
    const xg2_lobby_packet *packet);
void xg2_menu_sync_observe(xg2_menu_sync *sync,
                           uint32_t screen,
                           uint32_t cursor);
BOOL xg2_menu_sync_can_start(const xg2_menu_sync *sync);
void xg2_menu_sync_write_packet(const xg2_menu_sync *sync,
                                xg2_lobby_packet *packet);
```

Validation rejects screens above `XG2_MENU_LOADING`, events above
`XG2_MENU_EVENT_BACK`, cursors at or above 32, bike IDs at or above 26,
AI counts above 6, and laps outside 1 through 99.

- [ ] **Step 4: Add and execute the self-test in `build_mod_lab.ps1`**

Compile `MenuSyncSelfTest.c menu_sync.c` as a console executable, run it, and
throw when its exit code is nonzero. Expected output:

```text
Menu synchronization self-test passed.
```

- [ ] **Step 5: Commit**

```powershell
git add OpenXG2-ModLab/menu_sync.h OpenXG2-ModLab/menu_sync.c OpenXG2-ModLab/MenuSyncSelfTest.c OpenXG2-ModLab/build_mod_lab.ps1
git commit -m "net: add deterministic menu synchronization core"
```

### Task 3: Evidence-Gated Retail Menu Adapter

**Files:**
- Create: `retail_menu_adapter.h`
- Create: `retail_menu_adapter.c`
- Modify: `mod_test.c`
- Modify: `build_mod_lab.ps1`
- Create: `docs/lan-menu-event-evidence.md`

**Interfaces:**
- Produces: `xg2_retail_menu_observation`, `xg2_retail_menu_observe`,
  `xg2_retail_menu_install_probe`, `xg2_retail_menu_apply_event`, and
  `xg2_retail_menu_remove_hooks`.
- `xg2_retail_menu_apply_event` returns false unless the requested semantic
  action has a verified local retail function/event mapping.

- [ ] **Step 1: Add screen mapping with no input injection**

Keep preferred addresses private to `retail_menu_adapter.c`:

```c
static const struct screen_map g_screens[] = {
    { 0x005eab10u, XG2_MENU_RACE_TYPE },
    { 0x005eab70u, XG2_MENU_MODE_VARIANT },
    { 0x005eabc8u, XG2_MENU_DIFFICULTY_CLASS_LAPS },
    { 0x005eaf78u, XG2_MENU_TRACK },
    { 0x005eafe8u, XG2_MENU_ARENA },
    { 0x005eb058u, XG2_MENU_ROUTE },
    { 0x00592b40u, XG2_MENU_ARENA_ROUTE },
    { 0x00606520u, XG2_MENU_BIKE }
};
```

`xg2_retail_menu_observe` reads the local current-screen pointer at preferred
address `0x00653e3c`, maps it locally, and reads cursor `screen + 0x14` only
for a known mapped descriptor.

Expose the observation without a retail pointer:

```c
typedef struct xg2_retail_menu_observation {
    uint32_t screen;
    uint32_t cursor;
} xg2_retail_menu_observation;

BOOL xg2_retail_menu_observe(xg2_retail_menu_observation *observation);
```

- [ ] **Step 2: Install a logging-only probe around setup handlers**

For each known descriptor, save its original handler pointer, validate it lies
inside the supported executable image, and replace it with a local wrapper.
The wrapper records event value, screen, cursor before, cursor after, and
resulting screen before returning the original result. It must call the
original handler exactly once.

Do not classify left/right from numeric event IDs. Classify an action only
when the observed retail result proves it. The existing custom handlers use
`0x0d` for Confirm and `0x0e` for Back; keep these named as candidates and do
not enable their injection until the setup-handler capture proves the same
contract:

```c
enum {
    CANDIDATE_RETAIL_EVENT_CONFIRM = 0x0d,
    CANDIDATE_RETAIL_EVENT_BACK = 0x0e
};

if (after.screen == before.screen && after.cursor + 1 == before.cursor)
    observed = XG2_MENU_EVENT_LEFT;
else if (after.screen == before.screen && after.cursor == before.cursor + 1)
    observed = XG2_MENU_EVENT_RIGHT;
else if (after.screen != before.screen &&
         raw_event == CANDIDATE_RETAIL_EVENT_CONFIRM)
    observed = XG2_MENU_EVENT_CONFIRM;
else if (after.screen != before.screen &&
         raw_event == CANDIDATE_RETAIL_EVENT_BACK)
    observed = XG2_MENU_EVENT_BACK;
```

- [ ] **Step 3: Perform one local evidence capture**

Build and inject ModLab, then visit each setup screen and perform Left, Right,
Confirm, and Back once. Record the resulting log evidence in
`docs/lan-menu-event-evidence.md` with the executable CRC, descriptor address,
original handler address, raw event, before state, and after state.

No two-PC test is required for this step. If any action lacks evidence,
`xg2_retail_menu_apply_event` must continue returning false for that action.

- [ ] **Step 4: Implement verified event injection**

Invoke the proven retail input/menu function only from the retail menu update
thread. Before and after each call, observe semantic state. Return success only
when the resulting screen/cursor matches the expected outcome. Never assign
`screen + 0x14` and never call a screen pointer received from the network.

- [ ] **Step 5: Verify hook restoration**

Add a local self-check that installs the probe, validates every saved handler,
then removes hooks and byte-compares each descriptor handler with its original
value. Expected log ends with:

```text
retail-menu-adapter: hooks restored
```

- [ ] **Step 6: Commit**

```powershell
git add OpenXG2-ModLab/retail_menu_adapter.h OpenXG2-ModLab/retail_menu_adapter.c OpenXG2-ModLab/mod_test.c OpenXG2-ModLab/build_mod_lab.ps1 OpenXG2-ModLab/docs/lan-menu-event-evidence.md
git commit -m "modlab: prove retail setup menu event adapter"
```

### Task 4: Host Event Capture And Guest Replication

**Files:**
- Modify: `mod_test.c`
- Modify: `menu_sync.c`
- Modify: `MenuSyncSelfTest.c`

**Interfaces:**
- Consumes: verified adapter from Task 3 and synchronization core from Task 2.
- Produces: acknowledged host-owned setup replication.

- [ ] **Step 1: Add failing ordered-event tests**

Test Right then Confirm, delayed acknowledgment, duplicate Right, and a
screen/cursor mismatch. Assert that the host cannot emit Confirm before Right
is acknowledged and that a mismatch produces `XG2_MENU_COMMAND_RESYNC`.

- [ ] **Step 2: Replace `sync_online_lobby` pointer synchronization**

Remove these behaviors completely:

```c
outgoing.phase = current_screen;
g_set_menu_screen((void *)(uintptr_t)remote_phase, 0);
*(DWORD *)(uintptr_t)(local_phase + 0x14u) = remote.host_cursor;
```

Host packets contain adapter observations and the pending semantic event.
Guest packets contain adapter observations and the last successfully applied
sequence. The guest calls `xg2_retail_menu_apply_event` only when
`xg2_menu_sync_receive` returns `XG2_SYNC_APPLY_EVENT`.

- [ ] **Step 3: Suppress guest setup input**

At the verified retail input boundary, zero only navigation/confirm/back input
while `role == XG2_ROLE_GUEST` and the semantic screen is host-owned. Do not
suppress pause, focus handling, or input on Bike.

- [ ] **Step 4: Add desync diagnostics and recovery**

Log one line per state change:

```text
menu-sync role=guest seq=7 ack=6 local=TRACK/2 expected=TRACK/3 action=DESYNC
```

On `RESYNC`, stop applying events. Use the verified retail Back action until
Race Type is reached, then replay the host's bounded setup event history.
Limit recovery to one attempt per setup revision; a second mismatch returns
both clients to Waiting.

- [ ] **Step 5: Run all automated tests and build the DLL**

Run:

```powershell
.\build_mod_lab.ps1 -Compiler 'C:\Users\pi\game\openxg2\tools\mingw32\bin\i686-w64-mingw32-gcc.exe'
```

Expected: coordinator and menu synchronization self-tests pass, and all four
ModLab binaries are rebuilt.

- [ ] **Step 6: Commit**

```powershell
git add OpenXG2-ModLab/mod_test.c OpenXG2-ModLab/menu_sync.c OpenXG2-ModLab/MenuSyncSelfTest.c
git commit -m "modlab: replicate host setup through retail menu events"
```

### Task 5: Independent Bike Selection And Ready Barrier

**Files:**
- Modify: `mod_test.c`
- Modify: `menu_sync.c`
- Modify: `MenuSyncSelfTest.c`

**Interfaces:**
- Produces: independent `bike_id`, Ready acknowledgment, and one-shot Start.

- [ ] **Step 1: Add failing bike and start-barrier tests**

Assert that Bike ignores host Left/Right replication, distinct bike IDs are
preserved, one Ready flag cannot start, mismatched revisions cannot start,
and duplicate Start commands enter Loading once.

- [ ] **Step 2: Unlock controls only on Bike**

When both observations equal `XG2_MENU_BIKE`, pause setup event replication
and allow each local retail handler to receive physical input. Publish each
local bike ID from its existing configuration object.

- [ ] **Step 3: Apply the guest bike on the authority**

On the host, validate `remote.bike_id < 26` and assign it to racer slot 1
through the existing remote configuration pointer at preferred global
`0x006ee0dc + 8`. Do not copy any pointer from the packet.

- [ ] **Step 4: Implement Ready and Start**

Each client toggles Ready through a verified retail Confirm action. The host
sets `XG2_MENU_COMMAND_START` only when both Ready flags are true, both clients
observe Bike/Ready, and both setup revisions match. The guest acknowledges the
Start sequence before both sides enter Loading through the verified original
transition.

- [ ] **Step 5: Build and run automated tests**

Run `build_mod_lab.ps1` with the known MinGW compiler. Expected: every self-test
passes and no compiler warnings are emitted under `-Werror`.

- [ ] **Step 6: Commit**

```powershell
git add OpenXG2-ModLab/mod_test.c OpenXG2-ModLab/menu_sync.c OpenXG2-ModLab/MenuSyncSelfTest.c
git commit -m "modlab: synchronize bikes readiness and race start"
```

### Task 6: Bundle, Documentation, And Two-PC Acceptance Test

**Files:**
- Modify: `Export-LanTestBundle.ps1`
- Modify: `README.md`
- Create: `docs/lan-menu-sync-test-checklist.md`

**Interfaces:**
- Produces: matching host/guest test bundle and reproducible playtest record.

- [ ] **Step 1: Update the export bundle**

Require freshly built protocol-v2 binaries and include the checklist. Reject
an export when any binary predates `net_protocol.h`.

- [ ] **Step 2: Document exact two-PC setup and badge states**

Document `MENU WAIT`, `MENU SYNC`, `BIKE P1/P2`, `MENU DESYNC`, and `START`,
plus log locations and firewall ports 27888-27889.

- [ ] **Step 3: Build and export**

Run:

```powershell
.\build_mod_lab.ps1 -Compiler 'C:\Users\pi\game\openxg2\tools\mingw32\bin\i686-w64-mingw32-gcc.exe'
.\Export-LanTestBundle.ps1
```

Expected: `dist\OpenXG2-LAN-Test.zip` contains the matching DLL, injector,
client, coordinator, start script, README, and test checklist, but no retail
file.

- [ ] **Step 4: Execute the two-PC checklist**

Verify Waiting, every host-owned Left/Right/Confirm/Back transition, blocked
guest setup input, independent bikes, two-player Ready, synchronized Loading,
one full-screen camera per PC, and setup disconnect recovery. Attach the two
`openxg2-mod-test.log` files to the checklist result.

- [ ] **Step 5: Commit**

```powershell
git add OpenXG2-ModLab/Export-LanTestBundle.ps1 OpenXG2-ModLab/README.md OpenXG2-ModLab/docs/lan-menu-sync-test-checklist.md
git commit -m "docs: package LAN menu synchronization playtest"
```

## Completion Gate

Do not begin weapon, damage, checkpoint, lap, or finish-state correction until
the two-PC checklist proves that both clients reach Loading from independently
selected bikes with matching setup revisions and no pointer/cursor replication.
