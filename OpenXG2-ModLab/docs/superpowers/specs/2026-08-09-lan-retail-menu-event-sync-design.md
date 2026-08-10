# OpenXG2 LAN Retail Menu Event Synchronization

## Objective

Make the guest PC visibly follow the host through the original Extreme-G 2
race setup flow while preserving retail menu handlers, transitions, sounds,
and animations. Host-owned setup ends at bike selection, where both players
choose independently before a synchronized ready barrier.

This change is limited to the isolated `OpenXG2-ModLab` experiment. It does
not modify the retail executable, retail assets, or the public OpenXG2
launcher release.

## Current Problem

The coordinator successfully assigns host and guest roles, and lobby packets
are transmitted and received. The current guest synchronization path copies
host configuration values into retail globals, writes the host cursor into a
screen object, and calls the retail screen setter with a transmitted process
address. This can update data without executing the original navigation and
transition behavior, so the guest can remain on the wrong visible screen.

Process addresses and mutable screen memory are implementation details, not a
stable network protocol. They must not be used as authoritative multiplayer
state.

## Architecture

### Semantic Menu Protocol

Replace transmitted screen pointers with stable protocol values:

- `menu_screen`: a versioned enum for Waiting, Race Type, Mode Variant,
  Difficulty/Class/Laps, Track, Arena, Route, Arena Route, Bike, Ready, and
  Loading.
- `menu_event`: None, Left, Right, Confirm, or Back.
- `menu_event_sequence`: a monotonically increasing host event number.
- `setup_revision`: a monotonically increasing revision for the selected race
  configuration.
- `observed_screen` and `observed_cursor`: the receiver's semantic result
  after applying an event.
- `ack_event_sequence`: the last host event successfully applied by the
  receiver.
- Existing race type, difficulty, AI, track, route, laps, bike, and ready
  values remain semantic fields.

The protocol version and ModLab build number change when these fields are
introduced so incompatible clients are rejected before setup begins.

### Retail Menu Adapter

A menu adapter maps between proven retail screen descriptors and the semantic
`menu_screen` enum. It also owns event injection into the original retail menu
handler. Raw screen addresses remain local to the adapter and never cross the
network.

Host navigation is captured at the retail handler boundary after the game has
accepted the physical input. The adapter emits the corresponding semantic
event and expected resulting state. The guest applies that event from the
retail menu update thread, allowing the original handler to perform cursor
changes, sounds, transitions, and animation setup.

Direct writes to screen cursors and calls using a remotely supplied screen
pointer are removed from the synchronization path. Configuration globals may
be compared for diagnostics, but normal replication must be produced by the
retail event path.

### Ownership Rules

The host owns:

- Race type and mode variant.
- Difficulty or class selection.
- AI enablement and AI count.
- Track, arena, route, and lap settings.
- Advancing from synchronized bike selection into loading.

The guest's physical navigation input is suppressed on host-owned setup
screens. Back navigation is also host-owned so both games unwind together.

Bike selection is independently owned. Each client uses its original bike
selection screen and sends its chosen `bike_id`. Neither client replicates
left/right bike-selection events to the other. The host assigns the guest bike
to racer slot 1 through the already identified retail configuration object.

### Synchronization State Machine

1. Both clients remain on the native LAN waiting screen until the coordinator
   reports a peer.
2. The host enters Race Type and publishes the initial semantic state.
3. For each host navigation event, the guest applies exactly one event and
   acknowledges the resulting semantic screen and cursor.
4. The host does not publish the next transition event until the preceding
   event is acknowledged. Repeated state packets may retransmit an unacknowledged
   event without applying it twice.
5. On Bike, event replication pauses and both clients unlock local controls.
6. Each client publishes its bike and Ready state.
7. When both clients are Ready and the setup revisions match, the host emits a
   one-time Start command.
8. Both clients enter Loading through their original retail transition path.

## Data Flow

Reliable TCP lobby packets carry menu events, acknowledgments, configuration,
and readiness. UDP remains reserved for in-race controller input and racer
snapshots.

The injected DLL communicates only with the existing external LAN client over
shared memory. Winsock remains outside the retail process. The coordinator
continues to relay state and does not simulate menus or gameplay.

## Recovery And Safety

Every received enum, cursor, bike ID, race setting, and sequence number is
range-checked before use. Unknown screens fail closed and are logged without
calling a retail function.

If observed guest state differs from the host's expected state:

- Event injection pauses.
- Both semantic states and sequence numbers are written to the ModLab log.
- The host republishes a full semantic setup snapshot.
- The guest returns through a known retail Back path or restarts the online
  setup flow from Race Type; it never jumps to a received address.

Disconnects before loading return both clients to the LAN waiting screen.
Disconnects during a race retain the existing policy of returning to the
lobby. Runtime hooks and input suppression are restored on exit.

## Diagnostics

The ModLab badge and log report compact synchronization states:

- `MENU WAIT event/ack`
- `MENU SYNC screen cursor`
- `BIKE P1/P2 ready`
- `MENU DESYNC local/expected`
- `START revision`

The log records every emitted event, duplicate packet, acknowledgment,
semantic transition, rejected value, and recovery attempt. It does not log on
every render frame.

## Testing

### Automated

- Encode/decode every semantic menu enum and event.
- Reject protocol/build mismatches and out-of-range values.
- Apply an event sequence once even when packets are duplicated.
- Hold later events until the previous sequence is acknowledged.
- Detect screen/cursor disagreement and enter recovery.
- Preserve independent bike IDs and require matching setup revisions.
- Require both Ready flags before accepting Start.
- Keep existing discovery, host/guest assignment, TCP lobby, and UDP relay
  self-tests passing.

### Two-PC Playtest

1. Connect both PCs and verify both remain at Waiting until paired.
2. Navigate left and right on every host-owned setup screen.
3. Confirm that the guest shows the same cursor, transition, sound, and screen.
4. Confirm guest controls cannot alter host-owned setup.
5. Navigate Back and forward across every supported transition.
6. Select bikes independently and verify both selections reach the host.
7. Ready one player at a time and verify loading cannot begin early.
8. Start the race and verify each PC retains one full-screen local camera.
9. Disconnect during setup and confirm both clients recover to Waiting.

## Out Of Scope

- Public matchmaking, NAT traversal, internet relay, or anti-cheat.
- More than two game clients.
- Mid-race joining.
- Weapon, damage, checkpoint, lap, and finish correction beyond preserving the
  existing packet fields; those are the next race-synchronization milestone.
- Replacement frontend menus or an external lobby UI.
- Changes to the public OpenXG2 launcher or retail files.

## Acceptance Criteria

The feature is complete when two matching retail clients can connect, the
guest visibly follows the host through every host-owned setup screen using
retail menu behavior, both clients select bikes independently, and loading
begins only after both players are ready, with no remotely supplied pointers
or direct cursor writes in the synchronization path.
