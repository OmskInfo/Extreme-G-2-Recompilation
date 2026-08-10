#include "menu_sync.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static xg2_lobby_packet empty_packet(void)
{
    xg2_lobby_packet packet;

    memset(&packet, 0, sizeof(packet));
    return packet;
}

static xg2_lobby_packet valid_host_packet(void)
{
    xg2_lobby_packet packet = empty_packet();

    packet.host_screen = XG2_MENU_RACE_TYPE;
    packet.laps = 3u;
    assert(xg2_menu_sync_packet_valid(&packet, XG2_ROLE_HOST));
    return packet;
}

static xg2_lobby_packet valid_guest_packet(void)
{
    xg2_lobby_packet packet = empty_packet();

    packet.guest_screen = XG2_MENU_RACE_TYPE;
    assert(xg2_menu_sync_packet_valid(&packet, XG2_ROLE_GUEST));
    return packet;
}

static void duplicate_event_is_not_applied_twice(void)
{
    xg2_menu_sync sync;
    xg2_lobby_packet packet = valid_host_packet();

    xg2_menu_sync_init(&sync, XG2_ROLE_GUEST);
    packet.host_cursor = 1u;
    packet.host_event = XG2_MENU_EVENT_RIGHT;
    packet.host_event_sequence = 1u;

    assert(xg2_menu_sync_receive(&sync, &packet) == XG2_SYNC_APPLY_EVENT);
    assert(sync.applied_event_sequence == 0u);
    assert(xg2_menu_sync_receive(&sync, &packet) == XG2_SYNC_DUPLICATE);

    xg2_menu_sync_observe(&sync, XG2_MENU_RACE_TYPE, 1u);
    assert(sync.applied_event_sequence == 1u);
    assert(xg2_menu_sync_receive(&sync, &packet) == XG2_SYNC_DUPLICATE);
}

static void host_waits_for_ordered_acknowledgment(void)
{
    xg2_menu_sync sync;
    xg2_lobby_packet packet = valid_guest_packet();

    xg2_menu_sync_init(&sync, XG2_ROLE_HOST);
    assert(xg2_menu_sync_host_event(&sync, XG2_MENU_EVENT_RIGHT,
                                    XG2_MENU_RACE_TYPE, 1u));
    assert(!xg2_menu_sync_host_event(&sync, XG2_MENU_EVENT_CONFIRM,
                                     XG2_MENU_TRACK, 0u));

    packet.guest_cursor = 1u;
    assert(xg2_menu_sync_receive(&sync, &packet) == XG2_SYNC_WAIT_FOR_ACK);

    packet.guest_ack_sequence = 1u;
    assert(xg2_menu_sync_receive(&sync, &packet) == XG2_SYNC_IGNORED);
    assert(xg2_menu_sync_host_event(&sync, XG2_MENU_EVENT_CONFIRM,
                                    XG2_MENU_TRACK, 0u));

    packet.guest_ack_sequence = 3u;
    assert(xg2_menu_sync_receive(&sync, &packet) == XG2_SYNC_DESYNC);
}

static void host_packet_validation_matches_coordinator(void)
{
    xg2_lobby_packet packet;

#define REJECT_HOST_FIELD(field, value)                              \
    do {                                                              \
        packet = valid_host_packet();                                 \
        packet.field = (value);                                       \
        assert(!xg2_menu_sync_packet_valid(&packet, XG2_ROLE_HOST));   \
    } while (0)

    REJECT_HOST_FIELD(host_screen, XG2_MENU_UNKNOWN);
    REJECT_HOST_FIELD(host_screen, XG2_MENU_LOADING + 1u);
    REJECT_HOST_FIELD(guest_screen, XG2_MENU_WAITING);
    REJECT_HOST_FIELD(guest_cursor, 1u);
    REJECT_HOST_FIELD(guest_ack_sequence, 1u);
    REJECT_HOST_FIELD(host_event, XG2_MENU_EVENT_BACK + 1u);
    REJECT_HOST_FIELD(host_cursor, 32u);
    REJECT_HOST_FIELD(command_flags, 4u);
    REJECT_HOST_FIELD(bike_id, 26u);
    REJECT_HOST_FIELD(ready, 2u);
    REJECT_HOST_FIELD(ai_enabled, 2u);
    REJECT_HOST_FIELD(ai_count, 7u);
    REJECT_HOST_FIELD(difficulty, 16u);
    REJECT_HOST_FIELD(laps, 0u);
    REJECT_HOST_FIELD(laps, 100u);
    REJECT_HOST_FIELD(race_type, 16u);
    REJECT_HOST_FIELD(track_id, 64u);
    REJECT_HOST_FIELD(route_id, 16u);

    packet = valid_host_packet();
    packet.host_event = XG2_MENU_EVENT_RIGHT;
    assert(!xg2_menu_sync_packet_valid(&packet, XG2_ROLE_HOST));
    packet = valid_host_packet();
    packet.host_event_sequence = 1u;
    assert(!xg2_menu_sync_packet_valid(&packet, XG2_ROLE_HOST));

#undef REJECT_HOST_FIELD
}

static void bootstrap_serialization_is_valid_for_both_roles(void)
{
    xg2_menu_sync host;
    xg2_menu_sync guest;
    xg2_lobby_packet packet;

    xg2_menu_sync_init(&host, XG2_ROLE_HOST);
    packet = empty_packet();
    xg2_menu_sync_write_packet(&host, &packet);
    assert(host.local_screen == XG2_MENU_WAITING);
    assert(packet.host_screen == XG2_MENU_WAITING);
    assert(packet.laps == 1u);
    assert(xg2_menu_sync_packet_valid(&packet, XG2_ROLE_HOST));

    xg2_menu_sync_init(&guest, XG2_ROLE_GUEST);
    packet = empty_packet();
    xg2_menu_sync_write_packet(&guest, &packet);
    assert(guest.local_screen == XG2_MENU_WAITING);
    assert(packet.guest_screen == XG2_MENU_WAITING);
    assert(packet.laps == 0u);
    assert(xg2_menu_sync_packet_valid(&packet, XG2_ROLE_GUEST));
}

static void pending_event_defers_command_until_acknowledged(void)
{
    xg2_menu_sync host;
    xg2_lobby_packet packet;
    xg2_lobby_packet acknowledgment = valid_guest_packet();
    const uint32_t commands =
        XG2_MENU_COMMAND_START | XG2_MENU_COMMAND_RESYNC;

    xg2_menu_sync_init(&host, XG2_ROLE_HOST);
    host.command_flags = commands;
    assert(xg2_menu_sync_host_event(&host, XG2_MENU_EVENT_RIGHT,
                                    XG2_MENU_RACE_TYPE, 2u));

    packet = empty_packet();
    xg2_menu_sync_write_packet(&host, &packet);
    assert(packet.host_event == XG2_MENU_EVENT_RIGHT);
    assert(packet.host_event_sequence == 1u);
    assert(packet.command_flags == XG2_MENU_COMMAND_NONE);
    assert(host.command_flags == commands);
    assert(xg2_menu_sync_packet_valid(&packet, XG2_ROLE_HOST));

    acknowledgment.guest_cursor = 2u;
    acknowledgment.guest_ack_sequence = 1u;
    assert(xg2_menu_sync_receive(&host, &acknowledgment) == XG2_SYNC_IGNORED);

    packet = empty_packet();
    xg2_menu_sync_write_packet(&host, &packet);
    assert(packet.host_event == XG2_MENU_EVENT_NONE);
    assert(packet.host_event_sequence == 0u);
    assert(packet.command_flags == commands);
    assert(host.command_flags == commands);
    assert(xg2_menu_sync_packet_valid(&packet, XG2_ROLE_HOST));
}

static void guest_packet_validation_matches_coordinator(void)
{
    xg2_lobby_packet packet;

#define REJECT_GUEST_FIELD(field, value)                              \
    do {                                                               \
        packet = valid_guest_packet();                                 \
        packet.field = (value);                                        \
        assert(!xg2_menu_sync_packet_valid(&packet, XG2_ROLE_GUEST));   \
    } while (0)

    REJECT_GUEST_FIELD(guest_screen, XG2_MENU_UNKNOWN);
    REJECT_GUEST_FIELD(guest_screen, XG2_MENU_LOADING + 1u);
    REJECT_GUEST_FIELD(guest_cursor, 32u);
    REJECT_GUEST_FIELD(host_screen, XG2_MENU_WAITING);
    REJECT_GUEST_FIELD(host_cursor, 1u);
    REJECT_GUEST_FIELD(host_event, XG2_MENU_EVENT_RIGHT);
    REJECT_GUEST_FIELD(host_event_sequence, 1u);
    REJECT_GUEST_FIELD(command_flags, XG2_MENU_COMMAND_START);
    REJECT_GUEST_FIELD(race_type, 1u);
    REJECT_GUEST_FIELD(track_id, 1u);
    REJECT_GUEST_FIELD(route_id, 1u);
    REJECT_GUEST_FIELD(laps, 1u);
    REJECT_GUEST_FIELD(ai_enabled, 1u);
    REJECT_GUEST_FIELD(ai_count, 1u);
    REJECT_GUEST_FIELD(difficulty, 1u);
    REJECT_GUEST_FIELD(bike_id, 26u);
    REJECT_GUEST_FIELD(ready, 2u);

    packet = valid_guest_packet();
    assert(!xg2_menu_sync_packet_valid(&packet, XG2_ROLE_NONE));

#undef REJECT_GUEST_FIELD
}

static void invalid_receive_fails_closed_by_direction(void)
{
    xg2_menu_sync guest;
    xg2_menu_sync host;
    xg2_lobby_packet packet = valid_host_packet();

    xg2_menu_sync_init(&guest, XG2_ROLE_GUEST);
    packet.track_id = 64u;
    assert(xg2_menu_sync_receive(&guest, &packet) == XG2_SYNC_DESYNC);
    assert(guest.desynchronized);

    xg2_menu_sync_init(&host, XG2_ROLE_HOST);
    packet = valid_guest_packet();
    packet.laps = 1u;
    assert(xg2_menu_sync_receive(&host, &packet) == XG2_SYNC_DESYNC);
    assert(host.desynchronized);
}

static void serialization_round_trips_through_role_validation(void)
{
    xg2_menu_sync host;
    xg2_menu_sync guest;
    xg2_lobby_packet packet;

    xg2_menu_sync_init(&host, XG2_ROLE_HOST);
    xg2_menu_sync_observe(&host, XG2_MENU_TRACK, 4u);
    host.setup_revision = 7u;
    host.local_bike_id = 5u;
    host.local_ready = 1u;
    host.command_flags = XG2_MENU_COMMAND_RESYNC;
    host.race_type = 15u;
    host.track_id = 63u;
    host.route_id = 15u;
    host.laps = 99u;
    host.ai_enabled = 1u;
    host.ai_count = 6u;
    host.difficulty = 15u;
    packet = empty_packet();
    xg2_menu_sync_write_packet(&host, &packet);
    assert(xg2_menu_sync_packet_valid(&packet, XG2_ROLE_HOST));
    assert(packet.guest_screen == XG2_MENU_UNKNOWN);
    assert(packet.guest_cursor == 0u);
    assert(packet.guest_ack_sequence == 0u);
    assert(packet.laps == 99u);

    xg2_menu_sync_init(&guest, XG2_ROLE_GUEST);
    xg2_menu_sync_observe(&guest, XG2_MENU_BIKE, 8u);
    guest.setup_revision = 7u;
    guest.local_bike_id = 17u;
    guest.local_ready = 1u;
    guest.command_flags = XG2_MENU_COMMAND_START;
    guest.race_type = 15u;
    guest.track_id = 63u;
    guest.route_id = 15u;
    guest.laps = 99u;
    guest.ai_enabled = 1u;
    guest.ai_count = 6u;
    guest.difficulty = 15u;
    packet = empty_packet();
    xg2_menu_sync_write_packet(&guest, &packet);
    assert(xg2_menu_sync_packet_valid(&packet, XG2_ROLE_GUEST));
    assert(packet.host_screen == XG2_MENU_UNKNOWN);
    assert(packet.host_cursor == 0u);
    assert(packet.host_event == XG2_MENU_EVENT_NONE);
    assert(packet.host_event_sequence == 0u);
    assert(packet.command_flags == XG2_MENU_COMMAND_NONE);
    assert(packet.race_type == 0u);
    assert(packet.track_id == 0u);
    assert(packet.route_id == 0u);
    assert(packet.laps == 0u);
    assert(packet.ai_enabled == 0u);
    assert(packet.ai_count == 0u);
    assert(packet.difficulty == 0u);
    assert(packet.bike_id == 17u);
    assert(packet.ready == 1u);
    assert(packet.setup_revision == 7u);
}

static void host_packet_publishes_expected_post_event_state(void)
{
    xg2_menu_sync host;
    xg2_lobby_packet packet = empty_packet();

    xg2_menu_sync_init(&host, XG2_ROLE_HOST);
    xg2_menu_sync_observe(&host, XG2_MENU_RACE_TYPE, 0u);
    assert(xg2_menu_sync_host_event(&host, XG2_MENU_EVENT_CONFIRM,
                                    XG2_MENU_TRACK, 3u));
    xg2_menu_sync_write_packet(&host, &packet);

    assert(xg2_menu_sync_packet_valid(&packet, XG2_ROLE_HOST));
    assert(packet.host_screen == XG2_MENU_TRACK);
    assert(packet.host_cursor == 3u);
    assert(packet.host_event == XG2_MENU_EVENT_CONFIRM);
    assert(packet.host_event_sequence == 1u);
}

static void observation_mismatch_marks_desync(void)
{
    xg2_menu_sync sync;
    xg2_lobby_packet packet = valid_host_packet();

    xg2_menu_sync_init(&sync, XG2_ROLE_GUEST);
    packet.host_cursor = 2u;
    packet.host_event = XG2_MENU_EVENT_RIGHT;
    packet.host_event_sequence = 1u;

    assert(xg2_menu_sync_receive(&sync, &packet) == XG2_SYNC_APPLY_EVENT);
    xg2_menu_sync_observe(&sync, XG2_MENU_RACE_TYPE, 1u);
    assert(sync.desynchronized);
    assert(sync.applied_event_sequence == 0u);
    assert(xg2_menu_sync_receive(&sync, &packet) == XG2_SYNC_DESYNC);
}

static void bikes_remain_independent(void)
{
    xg2_menu_sync host;
    xg2_menu_sync guest;
    xg2_lobby_packet packet;

    xg2_menu_sync_init(&host, XG2_ROLE_HOST);
    xg2_menu_sync_observe(&host, XG2_MENU_BIKE, 4u);
    xg2_menu_sync_init(&guest, XG2_ROLE_GUEST);
    xg2_menu_sync_observe(&guest, XG2_MENU_BIKE, 17u);
    host.local_bike_id = 4u;
    guest.local_bike_id = 17u;

    packet = empty_packet();
    xg2_menu_sync_write_packet(&guest, &packet);
    assert(xg2_menu_sync_receive(&host, &packet) == XG2_SYNC_IGNORED);
    assert(host.local_bike_id == 4u);
    assert(host.remote_bike_id == 17u);

    packet = empty_packet();
    xg2_menu_sync_write_packet(&host, &packet);
    assert(xg2_menu_sync_receive(&guest, &packet) == XG2_SYNC_IGNORED);
    assert(guest.local_bike_id == 17u);
    assert(guest.remote_bike_id == 4u);
}

static void start_requires_matching_revision_and_both_ready(void)
{
    xg2_menu_sync sync;

    xg2_menu_sync_init(&sync, XG2_ROLE_HOST);
    sync.setup_revision = 4u;
    sync.local_ready = 1u;
    sync.remote_ready = 1u;
    sync.remote_setup_revision = 4u;
    assert(xg2_menu_sync_can_start(&sync));

    sync.remote_setup_revision = 3u;
    assert(!xg2_menu_sync_can_start(&sync));
    sync.remote_setup_revision = 4u;
    sync.remote_ready = 0u;
    assert(!xg2_menu_sync_can_start(&sync));
    sync.remote_ready = 1u;
    sync.desynchronized = 1u;
    assert(!xg2_menu_sync_can_start(&sync));
    sync.desynchronized = 0u;
    sync.pending_event_sequence = 5u;
    assert(!xg2_menu_sync_can_start(&sync));
}

static void start_rejects_event_payload_and_is_one_shot(void)
{
    xg2_menu_sync guest;
    xg2_lobby_packet packet = valid_host_packet();

    xg2_menu_sync_init(&guest, XG2_ROLE_GUEST);
    xg2_menu_sync_observe(&guest, XG2_MENU_READY, 0u);
    guest.setup_revision = 8u;
    guest.local_ready = 1u;
    packet.host_screen = XG2_MENU_READY;
    packet.setup_revision = 8u;
    packet.ready = 1u;
    packet.command_flags = XG2_MENU_COMMAND_START;

    assert(xg2_menu_sync_receive(&guest, &packet) == XG2_SYNC_START);
    guest.local_ready = 0u;
    guest.local_screen = XG2_MENU_WAITING;
    assert(xg2_menu_sync_receive(&guest, &packet) == XG2_SYNC_DUPLICATE);

    packet = valid_host_packet();
    packet.command_flags = XG2_MENU_COMMAND_START;
    packet.host_event = XG2_MENU_EVENT_RIGHT;
    packet.host_event_sequence = 1u;
    assert(!xg2_menu_sync_packet_valid(&packet, XG2_ROLE_HOST));
}

int main(void)
{
    duplicate_event_is_not_applied_twice();
    host_waits_for_ordered_acknowledgment();
    host_packet_validation_matches_coordinator();
    guest_packet_validation_matches_coordinator();
    bootstrap_serialization_is_valid_for_both_roles();
    pending_event_defers_command_until_acknowledged();
    invalid_receive_fails_closed_by_direction();
    serialization_round_trips_through_role_validation();
    host_packet_publishes_expected_post_event_state();
    observation_mismatch_marks_desync();
    bikes_remain_independent();
    start_requires_matching_revision_and_both_ready();
    start_rejects_event_payload_and_is_one_shot();
    puts("Menu synchronization self-test passed.");
    return 0;
}
