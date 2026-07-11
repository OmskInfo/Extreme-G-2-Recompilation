#pragma once

#include <cstdint>

struct XG2SpectatorBikeSnapshot {
    float position[3];
    float basis[9];
    uint32_t state;
};

struct XG2SpectatorSnapshot {
    uint32_t magic;
    uint32_t version;
    volatile uint32_t sequence;
    uint32_t frame;
    uint32_t racer_count;
    float camera_eye[3];
    float camera_target[3];
    XG2SpectatorBikeSnapshot racers[8];
};

struct XG2SpectatorTrackTriangle {
    float vertices[9];
};

struct XG2SpectatorTrackMesh {
    uint32_t magic;
    uint32_t version;
    volatile uint32_t sequence;
    uint32_t triangle_count;
    uint32_t source_address;
    XG2SpectatorTrackTriangle triangles[4096];
};

extern "C" void xg2_spectator_stream_update(uint8_t* rdram);
