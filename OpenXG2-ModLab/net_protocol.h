#ifndef OPENXG2_NET_PROTOCOL_H
#define OPENXG2_NET_PROTOCOL_H

#include <stdint.h>
#include <stddef.h>

#define XG2_NET_MAGIC 0x3247584fu
#define XG2_NET_VERSION 2u
#define XG2_DISCOVERY_PORT 27888u
#define XG2_STATE_PORT 27889u
#define XG2_MAX_RACERS 8u
#define XG2_MOD_BUILD 0x20260809u

enum xg2_packet_type {
    XG2_PACKET_DISCOVER = 1,
    XG2_PACKET_OFFER = 2,
    XG2_PACKET_HELLO = 3,
    XG2_PACKET_WELCOME = 4,
    XG2_PACKET_LOBBY = 5,
    XG2_PACKET_INPUT = 6,
    XG2_PACKET_SNAPSHOT = 7,
    XG2_PACKET_PING = 8,
    XG2_PACKET_ERROR = 9
};

enum xg2_client_role {
    XG2_ROLE_NONE = 0,
    XG2_ROLE_HOST = 1,
    XG2_ROLE_GUEST = 2
};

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

#pragma pack(push, 1)
typedef struct xg2_packet_header {
    uint32_t magic;
    uint16_t version;
    uint16_t type;
    uint32_t size;
    uint32_t session_id;
    uint32_t sequence;
    uint32_t client_id;
} xg2_packet_header;

typedef struct xg2_discover_packet {
    xg2_packet_header header;
    uint32_t executable_crc;
    uint32_t mod_build;
} xg2_discover_packet;

typedef struct xg2_offer_packet {
    xg2_packet_header header;
    char server_name[32];
    uint32_t player_count;
    uint32_t capacity;
} xg2_offer_packet;

typedef struct xg2_hello_packet {
    xg2_packet_header header;
    uint32_t executable_crc;
    uint32_t mod_build;
    char player_name[24];
} xg2_hello_packet;

typedef struct xg2_welcome_packet {
    xg2_packet_header header;
    uint32_t role;
    uint32_t player_count;
} xg2_welcome_packet;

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

#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
_Static_assert(sizeof(xg2_lobby_packet) == 96, "xg2_lobby_packet wire size");
_Static_assert(offsetof(xg2_lobby_packet, header) == 0,
               "xg2_lobby_packet header offset");
_Static_assert(offsetof(xg2_lobby_packet, host_screen) == 24,
               "xg2_lobby_packet host_screen offset");
_Static_assert(offsetof(xg2_lobby_packet, host_cursor) == 28,
               "xg2_lobby_packet host_cursor offset");
_Static_assert(offsetof(xg2_lobby_packet, host_event) == 32,
               "xg2_lobby_packet host_event offset");
_Static_assert(offsetof(xg2_lobby_packet, host_event_sequence) == 36,
               "xg2_lobby_packet host_event_sequence offset");
_Static_assert(offsetof(xg2_lobby_packet, guest_screen) == 40,
               "xg2_lobby_packet guest_screen offset");
_Static_assert(offsetof(xg2_lobby_packet, guest_cursor) == 44,
               "xg2_lobby_packet guest_cursor offset");
_Static_assert(offsetof(xg2_lobby_packet, guest_ack_sequence) == 48,
               "xg2_lobby_packet guest_ack_sequence offset");
_Static_assert(offsetof(xg2_lobby_packet, setup_revision) == 52,
               "xg2_lobby_packet setup_revision offset");
_Static_assert(offsetof(xg2_lobby_packet, command_flags) == 56,
               "xg2_lobby_packet command_flags offset");
_Static_assert(offsetof(xg2_lobby_packet, race_type) == 60,
               "xg2_lobby_packet race_type offset");
_Static_assert(offsetof(xg2_lobby_packet, bike_id) == 64,
               "xg2_lobby_packet bike_id offset");
_Static_assert(offsetof(xg2_lobby_packet, ready) == 68,
               "xg2_lobby_packet ready offset");
_Static_assert(offsetof(xg2_lobby_packet, track_id) == 72,
               "xg2_lobby_packet track_id offset");
_Static_assert(offsetof(xg2_lobby_packet, route_id) == 76,
               "xg2_lobby_packet route_id offset");
_Static_assert(offsetof(xg2_lobby_packet, laps) == 80,
               "xg2_lobby_packet laps offset");
_Static_assert(offsetof(xg2_lobby_packet, ai_enabled) == 84,
               "xg2_lobby_packet ai_enabled offset");
_Static_assert(offsetof(xg2_lobby_packet, ai_count) == 88,
               "xg2_lobby_packet ai_count offset");
_Static_assert(offsetof(xg2_lobby_packet, difficulty) == 92,
               "xg2_lobby_packet difficulty offset");
#endif

typedef struct xg2_input_state {
    uint16_t buttons;
    int8_t steering;
    int8_t throttle;
} xg2_input_state;

typedef struct xg2_input_packet {
    xg2_packet_header header;
    uint32_t simulation_tick;
    xg2_input_state input;
} xg2_input_packet;

typedef struct xg2_racer_state {
    uint32_t active;
    uint32_t slot;
    float position[3];
    float hull_points[15];
    float motion[12];
    float direction[3];
    float speed;
    uint32_t damage;
    uint32_t weapon;
    uint32_t lap;
    uint32_t checkpoint;
    uint32_t rank;
    uint32_t finished;
} xg2_racer_state;

typedef struct xg2_snapshot_packet {
    xg2_packet_header header;
    uint32_t simulation_tick;
    uint32_t racer_count;
    xg2_racer_state racers[XG2_MAX_RACERS];
} xg2_snapshot_packet;

typedef struct xg2_error_packet {
    xg2_packet_header header;
    uint32_t error_code;
    char message[96];
} xg2_error_packet;
#pragma pack(pop)

#endif
