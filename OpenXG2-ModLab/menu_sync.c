#include "menu_sync.h"

#include <limits.h>
#include <string.h>

static BOOL owned_screen_valid(uint32_t screen)
{
    return screen >= XG2_MENU_WAITING && screen <= XG2_MENU_LOADING;
}

static BOOL cursor_valid(uint32_t cursor)
{
    return cursor < 32u;
}

static enum xg2_sync_result mark_desynchronized(xg2_menu_sync *sync)
{
    sync->desynchronized = 1u;
    return XG2_SYNC_DESYNC;
}

void xg2_menu_sync_init(xg2_menu_sync *sync, uint32_t role)
{
    if (sync == NULL) {
        return;
    }

    memset(sync, 0, sizeof(*sync));
    sync->role = role;
    sync->local_screen = XG2_MENU_WAITING;
    sync->next_event_sequence = 1u;
    sync->laps = 1u;
}

BOOL xg2_menu_sync_packet_valid(const xg2_lobby_packet *packet,
                                uint32_t sender_role)
{
    const uint32_t valid_commands =
        XG2_MENU_COMMAND_RESYNC | XG2_MENU_COMMAND_START;

    if (packet == NULL || packet->bike_id >= 26u || packet->ready > 1u) {
        return FALSE;
    }

    if (sender_role == XG2_ROLE_HOST) {
        return owned_screen_valid(packet->host_screen) &&
               packet->guest_screen == XG2_MENU_UNKNOWN &&
               packet->guest_cursor == 0u &&
               packet->guest_ack_sequence == 0u &&
               cursor_valid(packet->host_cursor) &&
               packet->host_event <= XG2_MENU_EVENT_BACK &&
               ((packet->host_event == XG2_MENU_EVENT_NONE) ==
                (packet->host_event_sequence == 0u)) &&
               (packet->command_flags & ~valid_commands) == 0u &&
               packet->race_type <= 15u &&
               packet->track_id <= 63u &&
               packet->route_id <= 15u &&
               packet->laps >= 1u && packet->laps <= 99u &&
               packet->ai_enabled <= 1u &&
               packet->ai_count <= 6u &&
               packet->difficulty <= 15u &&
               (((packet->command_flags & XG2_MENU_COMMAND_START) == 0u) ||
                (packet->host_event == XG2_MENU_EVENT_NONE &&
                 packet->host_event_sequence == 0u));
    }

    if (sender_role == XG2_ROLE_GUEST) {
        return owned_screen_valid(packet->guest_screen) &&
               packet->host_screen == XG2_MENU_UNKNOWN &&
               packet->host_cursor == 0u &&
               packet->host_event == XG2_MENU_EVENT_NONE &&
               packet->host_event_sequence == 0u &&
               packet->command_flags == XG2_MENU_COMMAND_NONE &&
               packet->race_type == 0u &&
               packet->track_id == 0u &&
               packet->route_id == 0u &&
               packet->laps == 0u &&
               packet->ai_enabled == 0u &&
               packet->ai_count == 0u &&
               packet->difficulty == 0u &&
               cursor_valid(packet->guest_cursor);
    }

    return FALSE;
}

BOOL xg2_menu_sync_host_event(xg2_menu_sync *sync,
                              uint32_t event,
                              uint32_t expected_screen,
                              uint32_t expected_cursor)
{
    if (sync == NULL || sync->role != XG2_ROLE_HOST ||
        sync->desynchronized || sync->pending_event_sequence != 0u ||
        event == XG2_MENU_EVENT_NONE || event > XG2_MENU_EVENT_BACK ||
        !owned_screen_valid(expected_screen) ||
        !cursor_valid(expected_cursor) ||
        sync->next_event_sequence == 0u ||
        sync->next_event_sequence == UINT32_MAX) {
        return FALSE;
    }

    sync->pending_event = event;
    sync->pending_event_sequence = sync->next_event_sequence;
    sync->next_event_sequence++;
    sync->expected_screen = expected_screen;
    sync->expected_cursor = expected_cursor;
    return TRUE;
}

static void receive_peer_state(xg2_menu_sync *sync,
                               const xg2_lobby_packet *packet)
{
    sync->remote_setup_revision = packet->setup_revision;
    sync->remote_bike_id = packet->bike_id;
    sync->remote_ready = packet->ready;
}

static enum xg2_sync_result receive_as_host(
    xg2_menu_sync *sync,
    const xg2_lobby_packet *packet)
{
    const uint32_t ack = packet->guest_ack_sequence;

    if (sync->pending_event_sequence == 0u) {
        if (ack == sync->remote_ack_sequence) {
            return XG2_SYNC_IGNORED;
        }
        if (ack < sync->remote_ack_sequence) {
            return XG2_SYNC_DUPLICATE;
        }
        return mark_desynchronized(sync);
    }

    if (ack < sync->pending_event_sequence) {
        return XG2_SYNC_WAIT_FOR_ACK;
    }
    if (ack > sync->pending_event_sequence ||
        packet->guest_screen != sync->expected_screen ||
        packet->guest_cursor != sync->expected_cursor) {
        return mark_desynchronized(sync);
    }

    sync->remote_ack_sequence = ack;
    sync->pending_event = XG2_MENU_EVENT_NONE;
    sync->pending_event_sequence = 0u;
    return XG2_SYNC_IGNORED;
}

static enum xg2_sync_result receive_as_guest(
    xg2_menu_sync *sync,
    const xg2_lobby_packet *packet)
{
    const uint32_t sequence = packet->host_event_sequence;

    if ((packet->command_flags & XG2_MENU_COMMAND_START) != 0u) {
        if (sync->start_received) {
            return XG2_SYNC_DUPLICATE;
        }
        if (!xg2_menu_sync_can_start(sync)) {
            return mark_desynchronized(sync);
        }
        sync->start_received = 1u;
        return XG2_SYNC_START;
    }

    if (sequence == 0u && packet->host_event == XG2_MENU_EVENT_NONE) {
        return XG2_SYNC_IGNORED;
    }
    if (sequence <= sync->applied_event_sequence ||
        sequence == sync->pending_event_sequence) {
        return XG2_SYNC_DUPLICATE;
    }
    if (sync->pending_event_sequence != 0u ||
        sequence != sync->applied_event_sequence + 1u ||
        packet->host_event == XG2_MENU_EVENT_NONE) {
        return mark_desynchronized(sync);
    }

    sync->pending_event = packet->host_event;
    sync->pending_event_sequence = sequence;
    sync->expected_screen = packet->host_screen;
    sync->expected_cursor = packet->host_cursor;
    return XG2_SYNC_APPLY_EVENT;
}

enum xg2_sync_result xg2_menu_sync_receive(
    xg2_menu_sync *sync,
    const xg2_lobby_packet *packet)
{
    if (sync == NULL) {
        return XG2_SYNC_DESYNC;
    }
    if (sync->desynchronized) {
        return XG2_SYNC_DESYNC;
    }
    if ((sync->role != XG2_ROLE_HOST && sync->role != XG2_ROLE_GUEST) ||
        !xg2_menu_sync_packet_valid(
            packet,
            sync->role == XG2_ROLE_HOST ? XG2_ROLE_GUEST : XG2_ROLE_HOST)) {
        return mark_desynchronized(sync);
    }

    receive_peer_state(sync, packet);
    if ((packet->command_flags & XG2_MENU_COMMAND_RESYNC) != 0u) {
        return mark_desynchronized(sync);
    }

    if (sync->role == XG2_ROLE_HOST) {
        return receive_as_host(sync, packet);
    }
    return receive_as_guest(sync, packet);
}

void xg2_menu_sync_observe(xg2_menu_sync *sync,
                           uint32_t screen,
                           uint32_t cursor)
{
    if (sync == NULL) {
        return;
    }

    if (!owned_screen_valid(screen) || !cursor_valid(cursor)) {
        sync->desynchronized = 1u;
        return;
    }

    sync->local_screen = screen;
    sync->local_cursor = cursor;
    if (sync->role != XG2_ROLE_GUEST ||
        sync->pending_event_sequence == 0u) {
        return;
    }

    if (screen != sync->expected_screen || cursor != sync->expected_cursor) {
        sync->desynchronized = 1u;
        return;
    }

    sync->applied_event_sequence = sync->pending_event_sequence;
    sync->pending_event = XG2_MENU_EVENT_NONE;
    sync->pending_event_sequence = 0u;
}

BOOL xg2_menu_sync_can_start(const xg2_menu_sync *sync)
{
    return sync != NULL && !sync->desynchronized &&
           sync->pending_event_sequence == 0u &&
           sync->local_ready == 1u && sync->remote_ready == 1u &&
           sync->setup_revision == sync->remote_setup_revision;
}

void xg2_menu_sync_write_packet(const xg2_menu_sync *sync,
                                xg2_lobby_packet *packet)
{
    if (sync == NULL || packet == NULL) {
        return;
    }

    packet->host_screen = XG2_MENU_UNKNOWN;
    packet->host_cursor = 0u;
    packet->host_event = XG2_MENU_EVENT_NONE;
    packet->host_event_sequence = 0u;
    packet->guest_screen = XG2_MENU_UNKNOWN;
    packet->guest_cursor = 0u;
    packet->guest_ack_sequence = 0u;
    packet->setup_revision = sync->setup_revision;
    packet->command_flags = XG2_MENU_COMMAND_NONE;
    packet->race_type = 0u;
    packet->bike_id = sync->local_bike_id;
    packet->ready = sync->local_ready;
    packet->track_id = 0u;
    packet->route_id = 0u;
    packet->laps = 0u;
    packet->ai_enabled = 0u;
    packet->ai_count = 0u;
    packet->difficulty = 0u;

    if (sync->role == XG2_ROLE_HOST) {
        packet->host_screen = sync->pending_event_sequence != 0u
                                  ? sync->expected_screen
                                  : sync->local_screen;
        packet->host_cursor = sync->pending_event_sequence != 0u
                                  ? sync->expected_cursor
                                  : sync->local_cursor;
        packet->host_event = sync->pending_event;
        packet->host_event_sequence = sync->pending_event_sequence;
        if (sync->pending_event_sequence == 0u) {
            packet->command_flags = sync->command_flags;
        }
        packet->race_type = sync->race_type;
        packet->track_id = sync->track_id;
        packet->route_id = sync->route_id;
        packet->laps = sync->laps;
        packet->ai_enabled = sync->ai_enabled;
        packet->ai_count = sync->ai_count;
        packet->difficulty = sync->difficulty;
    } else if (sync->role == XG2_ROLE_GUEST) {
        packet->guest_screen = sync->local_screen;
        packet->guest_cursor = sync->local_cursor;
        packet->guest_ack_sequence = sync->applied_event_sequence;
    }

}
