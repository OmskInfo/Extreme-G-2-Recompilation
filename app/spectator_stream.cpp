#include "spectator_stream.h"

#include <Windows.h>
#include <algorithm>
#include <cstring>

namespace {
constexpr uint32_t SnapshotMagic = 0x58473253;
constexpr uint32_t SnapshotVersion = 1;
constexpr uint32_t RacerBase = 0x80170880u;
constexpr uint32_t RacerStride = 0x668u;
constexpr uint32_t RacerCountAddress = 0x80173C28u;

XG2SpectatorSnapshot* g_snapshot = nullptr;
HANDLE g_mapping = nullptr;
XG2SpectatorTrackMesh* g_track = nullptr;
HANDLE g_track_mapping = nullptr;
uint32_t g_frame = 0;

uint8_t* rdram_ptr(uint8_t* rdram, uint32_t address) {
    return rdram + (address & 0x1FFFFFFFu);
}

bool finite_float(float value) {
    return value == value && value > -100000000.0f && value < 100000000.0f;
}

void ensure_mapping() {
    if (g_snapshot) return;
    g_mapping = CreateFileMappingA(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0,
                                   sizeof(XG2SpectatorSnapshot), "Local\\OpenXG2RaceSnapshot");
    if (!g_mapping) return;
    g_snapshot = static_cast<XG2SpectatorSnapshot*>(MapViewOfFile(g_mapping, FILE_MAP_ALL_ACCESS, 0, 0,
                                                                    sizeof(XG2SpectatorSnapshot)));
    if (!g_snapshot) {
        CloseHandle(g_mapping);
        g_mapping = nullptr;
    }
}

void ensure_track_mapping() {
    if (g_track) return;
    g_track_mapping = CreateFileMappingA(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0,
                                         sizeof(XG2SpectatorTrackMesh), "Local\\OpenXG2TrackMesh");
    if (!g_track_mapping) return;
    g_track = static_cast<XG2SpectatorTrackMesh*>(MapViewOfFile(g_track_mapping, FILE_MAP_ALL_ACCESS, 0, 0,
                                                                 sizeof(XG2SpectatorTrackMesh)));
    if (!g_track) {
        CloseHandle(g_track_mapping);
        g_track_mapping = nullptr;
    }
}
}

extern "C" void xg2_spectator_stream_update(uint8_t* rdram) {
    if (!rdram) return;
    ensure_mapping();
    ensure_track_mapping();
    if (!g_snapshot) return;

    const uint32_t countRaw = *reinterpret_cast<uint32_t*>(rdram_ptr(rdram, RacerCountAddress));
    const uint32_t count = std::min<uint32_t>(countRaw, 8);
    const uint32_t begin = g_snapshot->sequence;
    g_snapshot->sequence = begin + 1u;
    g_snapshot->magic = SnapshotMagic;
    g_snapshot->version = SnapshotVersion;
    g_snapshot->frame = ++g_frame;
    g_snapshot->racer_count = count;
    std::memset(g_snapshot->camera_eye, 0, sizeof(g_snapshot->camera_eye));
    std::memset(g_snapshot->camera_target, 0, sizeof(g_snapshot->camera_target));

    for (uint32_t i = 0; i < 8; i++) {
        auto* racer = rdram_ptr(rdram, RacerBase + i * RacerStride);
        auto& out = g_snapshot->racers[i];
        std::memcpy(out.position, racer, sizeof(out.position));
        std::memcpy(out.basis, racer + 0xB8, sizeof(out.basis));
        out.state = *reinterpret_cast<uint32_t*>(racer + 0x588);
        for (float value : out.position) {
            if (!finite_float(value)) {
                std::memset(&out, 0, sizeof(out));
                break;
            }
        }
    }
    g_snapshot->sequence = begin + 2u;

    if (!g_track) return;
    auto rd = [&](uint32_t address) { return *reinterpret_cast<uint32_t*>(rdram_ptr(rdram, address)); };
    auto in_rdram = [](uint32_t address) { return address >= 0x80000000u && address < 0x80800000u; };
    const uint32_t collision_state = rd(0x8017CCB8u);
    const uint32_t scene = in_rdram(collision_state) ? rd(collision_state + 8u) : 0;
    const uint32_t mesh = in_rdram(scene) ? rd(scene + 0x38u) : 0;
    const uint32_t raw_count = in_rdram(scene) ? rd(scene + 0x58u) : 0;
    const uint32_t triangle_count = (in_rdram(mesh) && raw_count <= 4096u &&
                                     mesh + raw_count * 0x38u <= 0x80800000u) ? raw_count : 0;
    const uint32_t track_begin = g_track->sequence;
    g_track->sequence = track_begin + 1u;
    g_track->magic = SnapshotMagic;
    g_track->version = SnapshotVersion;
    g_track->triangle_count = triangle_count;
    g_track->source_address = mesh;
    for (uint32_t i = 0; i < triangle_count; i++) {
        const uint32_t record = mesh + i * 0x38u;
        auto &triangle = g_track->triangles[i];
        for (int v = 0; v < 3; v++) {
            const int32_t x = *reinterpret_cast<int32_t*>(rdram_ptr(rdram, record + uint32_t(v * 4)));
            const int32_t y = *reinterpret_cast<int32_t*>(rdram_ptr(rdram, record + uint32_t(v * 4 + 4)));
            const int32_t z = *reinterpret_cast<int32_t*>(rdram_ptr(rdram, record + uint32_t(v * 4 + 8)));
            triangle.vertices[v * 3 + 0] = float(x);
            triangle.vertices[v * 3 + 1] = float(y);
            triangle.vertices[v * 3 + 2] = float(z);
        }
    }
    g_track->sequence = track_begin + 2u;
}
