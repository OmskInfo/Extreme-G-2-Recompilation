#include "spectator_stream.h"

#include <Windows.h>
#include <GL/gl.h>
#include <cmath>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace {
HWND g_hwnd = nullptr;
HDC g_dc = nullptr;
HGLRC g_gl = nullptr;
HANDLE g_mapping = nullptr;
const XG2SpectatorSnapshot* g_shared = nullptr;
HANDLE g_track_mapping = nullptr;
const XG2SpectatorTrackMesh* g_shared_track = nullptr;
XG2SpectatorTrackMesh g_track_copy{};
XG2SpectatorSnapshot g_copy{};
float g_origin[3]{};
float g_camera[3]{0.0f, 140.0f, 500.0f};
float g_yaw = 0.0f;
float g_pitch = -0.18f;
bool g_origin_set = false;
bool g_track_aligned = false;
float g_track_offset[3]{};
bool g_mouse_look = false;
std::vector<float> g_track_vertices;
std::vector<uint32_t> g_track_indices;
bool g_track_loaded = false;

bool key(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

void load_track() {
    if (g_track_loaded) return;
    g_track_loaded = true;
    std::ifstream file("openxg2/interp/track_world.obj");
    if (!file) return;
    std::string line;
    while (std::getline(file, line)) {
        if (line.rfind("v ", 0) == 0) {
            std::istringstream in(line.substr(2));
            float x = 0, y = 0, z = 0;
            if (in >> x >> y >> z) {
                g_track_vertices.push_back(x);
                g_track_vertices.push_back(y);
                g_track_vertices.push_back(z);
            }
        }
        else if (line.rfind("f ", 0) == 0) {
            std::istringstream in(line.substr(2));
            uint32_t a = 0, b = 0, c = 0;
            if (in >> a >> b >> c && a && b && c) {
                g_track_indices.push_back((a - 1) * 3);
                g_track_indices.push_back((b - 1) * 3);
                g_track_indices.push_back((c - 1) * 3);
            }
        }
    }
}

void align_track_to_bike() {
    if (g_track_aligned || !g_origin_set || g_track_vertices.empty() || g_copy.racer_count == 0) return;
    const float *bike = g_copy.racers[0].position;
    float best = 1.0e30f;
    uint32_t bestIndex = 0;
    for (uint32_t i = 0; i + 2 < g_track_vertices.size(); i += 3) {
        const float dx = g_track_vertices[i] - bike[0];
        const float dy = g_track_vertices[i + 1] - bike[1];
        const float dz = g_track_vertices[i + 2] - bike[2];
        const float distance = dx * dx + dy * dy + dz * dz;
        if (distance < best) { best = distance; bestIndex = i; }
    }
    g_track_offset[0] = bike[0] - g_track_vertices[bestIndex];
    g_track_offset[1] = bike[1] - g_track_vertices[bestIndex + 1];
    g_track_offset[2] = bike[2] - g_track_vertices[bestIndex + 2];
    g_track_aligned = true;
}

void read_snapshot() {
    if (!g_shared) {
        g_mapping = OpenFileMappingA(FILE_MAP_READ, FALSE, "Local\\OpenXG2RaceSnapshot");
        if (g_mapping) g_shared = static_cast<const XG2SpectatorSnapshot*>(MapViewOfFile(g_mapping, FILE_MAP_READ, 0, 0, sizeof(XG2SpectatorSnapshot)));
    }
    if (!g_shared) return;
    for (int tries = 0; tries < 3; tries++) {
        const uint32_t before = g_shared->sequence;
        if (before & 1u) continue;
        std::memcpy(&g_copy, g_shared, sizeof(g_copy));
        const uint32_t after = g_shared->sequence;
        if (before == after && !(after & 1u) && g_copy.magic == 0x58473253 && g_copy.version == 1) break;
    }
    if (!g_shared_track) {
        g_track_mapping = OpenFileMappingA(FILE_MAP_READ, FALSE, "Local\\OpenXG2TrackMesh");
        if (g_track_mapping) g_shared_track = static_cast<const XG2SpectatorTrackMesh*>(MapViewOfFile(g_track_mapping, FILE_MAP_READ, 0, 0, sizeof(XG2SpectatorTrackMesh)));
    }
    if (g_shared_track) {
        const uint32_t before = g_shared_track->sequence;
        if (!(before & 1u) && before != 0) {
            std::memcpy(&g_track_copy, g_shared_track, sizeof(g_track_copy));
            if (before != g_shared_track->sequence || (g_track_copy.sequence & 1u)) g_track_copy.triangle_count = 0;
        }
    }
    if (!g_origin_set) {
        for (uint32_t i = 0; i < g_copy.racer_count; i++) {
            if (std::fabs(g_copy.racers[i].position[0]) > 100.0f || std::fabs(g_copy.racers[i].position[2]) > 100.0f) {
                std::memcpy(g_origin, g_copy.racers[i].position, sizeof(g_origin));
                g_origin_set = true;
                break;
            }
        }
    }
}

void draw_collision_mesh() {
    if (g_track_copy.triangle_count == 0) return;
    glColor3f(0.75f, 0.52f, 0.12f);
    glBegin(GL_TRIANGLES);
    for (uint32_t i = 0; i < g_track_copy.triangle_count && i < 4096; i++) {
        const auto &triangle = g_track_copy.triangles[i];
        for (int v = 0; v < 3; v++) {
            glVertex3f(triangle.vertices[v * 3 + 0] - g_origin[0],
                       triangle.vertices[v * 3 + 1] - g_origin[1],
                       triangle.vertices[v * 3 + 2] - g_origin[2]);
        }
    }
    glEnd();
}

void draw_grid() {
    glColor3f(0.15f, 0.18f, 0.22f);
    glBegin(GL_LINES);
    for (int i = -20; i <= 20; i++) {
        glVertex3f(float(i * 100), 0, -2000); glVertex3f(float(i * 100), 0, 2000);
        glVertex3f(-2000, 0, float(i * 100)); glVertex3f(2000, 0, float(i * 100));
    }
    glEnd();
    glBegin(GL_LINES);
    glColor3f(0.8f, 0.15f, 0.15f); glVertex3f(0, 2, 0); glVertex3f(300, 2, 0);
    glColor3f(0.15f, 0.8f, 0.2f); glVertex3f(0, 2, 0); glVertex3f(0, 300, 0);
    glColor3f(0.15f, 0.35f, 0.9f); glVertex3f(0, 2, 0); glVertex3f(0, 2, -300);
    glEnd();
}

void draw_track() {
    if (g_track_vertices.empty() || g_track_indices.empty()) return;
    glColor3f(0.16f, 0.23f, 0.20f);
    glBegin(GL_TRIANGLES);
    for (uint32_t index : g_track_indices) {
        if (index + 2 >= g_track_vertices.size()) continue;
        glVertex3f(g_track_vertices[index] + g_track_offset[0] - g_origin[0],
                   g_track_vertices[index + 1] + g_track_offset[1] - g_origin[1],
                   g_track_vertices[index + 2] + g_track_offset[2] - g_origin[2]);
    }
    glEnd();
    glColor3f(0.35f, 0.42f, 0.38f);
    glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
    glBegin(GL_TRIANGLES);
    for (uint32_t index : g_track_indices) {
        if (index + 2 >= g_track_vertices.size()) continue;
        glVertex3f(g_track_vertices[index] + g_track_offset[0] - g_origin[0],
                   g_track_vertices[index + 1] + g_track_offset[1] - g_origin[1],
                   g_track_vertices[index + 2] + g_track_offset[2] - g_origin[2]);
    }
    glEnd();
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
}

void draw_racers() {
    for (uint32_t i = 0; i < g_copy.racer_count && i < 8; i++) {
        const auto &r = g_copy.racers[i];
        const float x = r.position[0] - g_origin[0];
        const float y = r.position[1] - g_origin[1];
        const float z = r.position[2] - g_origin[2];
        if (std::fabs(x) > 200000.0f || std::fabs(z) > 200000.0f) continue;
        glPushMatrix();
        glTranslatef(x, y + 18.0f, z);
        glColor3f(i == 0 ? 1.0f : 0.2f + 0.1f * i, i == 0 ? 0.2f : 0.7f, i == 0 ? 0.1f : 1.0f - 0.08f * i);
        glBegin(GL_TRIANGLES);
        glVertex3f(0, 35, -35); glVertex3f(-18, 0, 18); glVertex3f(18, 0, 18);
        glEnd();
        glPopMatrix();
    }
}

void update_camera() {
    const float speed = key(VK_SHIFT) ? 35.0f : 10.0f;
    const float fx = -std::sinf(g_yaw) * std::cosf(g_pitch);
    const float fy = std::sinf(g_pitch);
    const float fz = -std::cosf(g_yaw) * std::cosf(g_pitch);
    const float rx = std::cosf(g_yaw), rz = -std::sinf(g_yaw);
    if (key('W')) { g_camera[0] += fx * speed; g_camera[1] += fy * speed; g_camera[2] += fz * speed; }
    if (key('S')) { g_camera[0] -= fx * speed; g_camera[1] -= fy * speed; g_camera[2] -= fz * speed; }
    if (key('A')) { g_camera[0] -= rx * speed; g_camera[2] -= rz * speed; }
    if (key('D')) { g_camera[0] += rx * speed; g_camera[2] += rz * speed; }
    if (key('Q')) g_camera[1] -= speed;
    if (key('E')) g_camera[1] += speed;
    if (key(VK_LEFT)) g_yaw -= 0.025f;
    if (key(VK_RIGHT)) g_yaw += 0.025f;
    if (key(VK_UP)) g_pitch += 0.02f;
    if (key(VK_DOWN)) g_pitch -= 0.02f;
    if (GetForegroundWindow() == g_hwnd && key(VK_RBUTTON)) {
        RECT rc{}; GetClientRect(g_hwnd, &rc);
        POINT center{(rc.right - rc.left) / 2, (rc.bottom - rc.top) / 2};
        POINT cursor{}; GetCursorPos(&cursor); ScreenToClient(g_hwnd, &cursor);
        if (g_mouse_look) {
            g_yaw += float(cursor.x - center.x) * 0.004f;
            g_pitch -= float(cursor.y - center.y) * 0.004f;
        }
        ClientToScreen(g_hwnd, &center);
        SetCursorPos(center.x, center.y);
        g_mouse_look = true;
    }
    else {
        g_mouse_look = false;
    }
    if (g_pitch > 1.4f) g_pitch = 1.4f;
    if (g_pitch < -1.4f) g_pitch = -1.4f;
}

void draw_frame() {
    RECT rc{}; GetClientRect(g_hwnd, &rc);
    const float aspect = float(rc.right) / float(rc.bottom ? rc.bottom : 1);
    glViewport(0, 0, rc.right, rc.bottom);
    glClearColor(0.015f, 0.02f, 0.035f, 1.0f); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glMatrixMode(GL_PROJECTION); glLoadIdentity();
    const float n = 1.0f, f = 100000.0f, t = std::tanf(0.55f) * n;
    glFrustum(-t * aspect, t * aspect, -t, t, n, f);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    glRotatef(-g_pitch * 57.29578f, 1, 0, 0); glRotatef(-g_yaw * 57.29578f, 0, 1, 0);
    glTranslatef(-g_camera[0], -g_camera[1], -g_camera[2]);
    glEnable(GL_DEPTH_TEST); glDisable(GL_TEXTURE_2D);
    load_track();
    align_track_to_bike();
    draw_collision_mesh();
    if (g_track_copy.triangle_count == 0) draw_track();
    draw_grid(); draw_racers();
    SwapBuffers(g_dc);
}

LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_CLOSE || msg == WM_DESTROY) { PostQuitMessage(0); return 0; }
    return DefWindowProcA(hwnd, msg, wp, lp);
}
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int show) {
    WNDCLASSA wc{}; wc.hInstance = instance; wc.lpfnWndProc = wnd_proc; wc.lpszClassName = "XG2StreamViewer";
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW); RegisterClassA(&wc);
    g_hwnd = CreateWindowA(wc.lpszClassName, "OpenXG2 Stream Spectator", WS_OVERLAPPEDWINDOW,
                           80, 80, 1000, 760, nullptr, nullptr, instance, nullptr);
    g_dc = GetDC(g_hwnd);
    PIXELFORMATDESCRIPTOR pfd{sizeof(pfd), 1, PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER,
                              PFD_TYPE_RGBA, 32, 0, 0, 0, 0, 0, 0, 0, 0, 24, 8, 0, PFD_MAIN_PLANE, 0, 0, 0, 0};
    SetPixelFormat(g_dc, ChoosePixelFormat(g_dc, &pfd), &pfd);
    g_gl = wglCreateContext(g_dc); wglMakeCurrent(g_dc, g_gl);
    ShowWindow(g_hwnd, show); SetTimer(g_hwnd, 1, 16, nullptr);
    MSG msg{};
    while (GetMessageA(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg); DispatchMessageA(&msg);
        read_snapshot(); update_camera(); draw_frame();
    }
    if (g_gl) { wglMakeCurrent(nullptr, nullptr); wglDeleteContext(g_gl); }
    if (g_dc) ReleaseDC(g_hwnd, g_dc);
    if (g_shared) UnmapViewOfFile(g_shared);
    if (g_mapping) CloseHandle(g_mapping);
    if (g_shared_track) UnmapViewOfFile(g_shared_track);
    if (g_track_mapping) CloseHandle(g_track_mapping);
    return 0;
}
