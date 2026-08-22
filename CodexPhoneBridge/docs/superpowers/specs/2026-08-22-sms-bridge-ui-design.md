# Codex Phone Bridge SMS UI

## Goal

Turn the working Android bridge screen into a dark, SMS-style control surface for monitoring Codex tasks and sending replies from a phone. The redesign is presentation-only: pairing, task discovery, event streaming, commands, and token persistence keep their current behavior.

## Visual Design

- Use a near-black blue background with restrained cyan and violet accents.
- Present the app as a conversation rather than a form.
- Bridge/system events appear as left-aligned dark bubbles with a small event label and sequence number.
- User replies and command confirmations appear as right-aligned cyan bubbles.
- Keep the connection controls in a compact header card, with a colored dot and plain-language state such as `Not paired`, `Connected`, or `Pairing expired`.
- Use rounded cards and bubbles with comfortable touch targets, high-contrast text, and no decorative animation that could distract during remote monitoring.

## Screen Structure

1. Header: app name, connection state, and a compact refresh action.
2. Bridge setup card: URL, pairing code, Pair / Refresh, and Clear pairing.
3. Conversation feed: task events in chronological order, scrollable and visually separated from controls.
4. Composer: multiline reply field and Send button.
5. Command rail: Continue, Status, Stop, and Approve as explicit actions, with destructive Stop visually distinct.
6. Task context: task ID and latest task state shown near the conversation header.

## Behavior

- Preserve the saved bridge URL and token behavior.
- Keep the current expired-token recovery flow and six-digit pairing requirement.
- Show request failures as readable error bubbles instead of raw exceptions.
- Add a clear-pairing action that removes the saved token locally and returns the UI to `Not paired`.
- Avoid changing the HTTP endpoints or event payload parsing.
- Ensure the conversation remains usable with the soft keyboard open and on narrow phone screens.

## Implementation Constraints

- Use existing AndroidX AppCompat and platform widgets; do not add a UI framework dependency for this pass.
- Keep the UI built in `MainActivity.kt` to match the existing project structure, using small helper functions for colors, cards, bubbles, and buttons.
- Keep networking on the existing worker executor and update views only on the main thread.
- Verify with a debug APK build, installation on the connected Android device, and a bridge smoke test for pairing, event display, command send, and reply send.

## Out Of Scope

- Protocol, bridge host, or server changes.
- Photo and other file attachments; reserve these for the version 3 message composer so the first SMS UI release remains text-only and low-risk.
- Push notifications, background service behavior, or account/auth redesign.
- Changes to the desktop monitor or Codex task execution.
