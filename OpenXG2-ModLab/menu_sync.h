#ifndef OPENXG2_MENU_SYNC_H
#define OPENXG2_MENU_SYNC_H

#include <windows.h>

#include "net_protocol.h"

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

    uint32_t pending_event;
    uint32_t pending_event_sequence;
    uint32_t command_flags;
    uint32_t start_received;

    uint32_t race_type;
    uint32_t track_id;
    uint32_t route_id;
    uint32_t laps;
    uint32_t ai_enabled;
    uint32_t ai_count;
    uint32_t difficulty;
} xg2_menu_sync;

void xg2_menu_sync_init(xg2_menu_sync *sync, uint32_t role);
BOOL xg2_menu_sync_packet_valid(const xg2_lobby_packet *packet,
                                uint32_t sender_role);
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

#endif
