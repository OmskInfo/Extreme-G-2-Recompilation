#include <windows.h>
#include <GL/gl.h>
#include <cmath>
#include <chrono>
#include <thread>

extern "C" void xg2_camera_tuning_get(float*, float*, int*, float*, float*, float*, float*, float*);

namespace {
HWND g_hwnd = nullptr;
HDC g_dc = nullptr;
HGLRC g_rc = nullptr;
bool g_visible = false;
bool g_prevF2 = false;
float g_yaw = 0.6f, g_pitch = -0.25f;
float g_distance = 500.0f;

LRESULT CALLBACK wndproc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_CLOSE) { ShowWindow(h, SW_HIDE); g_visible = false; return 0; }
    return DefWindowProcA(h, m, w, l);
}

void line(float ax, float ay, float az, float bx, float by, float bz) {
    glVertex3f(ax, ay, az); glVertex3f(bx, by, bz);
}

void draw_sphere(float r) {
    for (int a = 0; a < 12; a++) {
        float t = a * 3.14159265f / 12.0f;
        glBegin(GL_LINE_LOOP);
        for (int i = 0; i < 32; i++) {
            float p = i * 6.2831853f / 32.0f;
            glVertex3f(r * cosf(t) * cosf(p), r * sinf(t), r * cosf(t) * sinf(p));
        }
        glEnd();
    }
}

void draw_frame() {
    float floor = 110.0f, steep = 0.75f; int enabled = 1;
    float eye[3]{}, bike[3]{}, up[3]{}, local = 0.0f, world = 0.0f;
    xg2_camera_tuning_get(&floor, &steep, &enabled, eye, bike, up, &local, &world);
    float ul = sqrtf(up[0]*up[0] + up[1]*up[1] + up[2]*up[2]);
    if (ul < 0.01f) { up[0]=0; up[1]=1; up[2]=0; ul=1; }
    for (float& v : up) v /= ul;
    float relE[3] = {eye[0]-bike[0], eye[1]-bike[1], eye[2]-bike[2]};

    int w = 900, h = 650; RECT rc{}; GetClientRect(g_hwnd, &rc); w=rc.right; h=rc.bottom;
    glViewport(0, 0, w, h); glClearColor(0.025f,0.03f,0.05f,1); glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    glMatrixMode(GL_PROJECTION); glLoadIdentity();
    float aspect = h ? (float)w/(float)h : 1.0f, nearZ=1.0f, farZ=5000.0f, f=1.0f/tanf(0.5f);
    glFrustum(-nearZ/f*aspect, nearZ/f*aspect, -nearZ/f, nearZ/f, nearZ, farZ);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    float cp=cosf(g_pitch), sp=sinf(g_pitch), cy=cosf(g_yaw), sy=sinf(g_yaw);
    float cx=relE[0] + g_distance*cp*cy, cyy=relE[1] + g_distance*sp, cz=relE[2] + g_distance*cp*sy;
    gluLookAt:
    // Fixed-function look-at without GLU.
    float fx=-cx, fy=-cyy, fz=-cz, fl=sqrtf(fx*fx+fy*fy+fz*fz); fx/=fl; fy/=fl; fz/=fl;
    float rx=fz, ry=0, rz=-fx, rl=sqrtf(rx*rx+rz*rz); rx/=rl; rz/=rl;
    float ux=ry*fz-rz*fy, uy=rz*fx-rx*fz, uz=rx*fy-ry*fx;
    float m[16]={rx,ux,-fx,0, ry,uy,-fy,0, rz,uz,-fz,0, 0,0,0,1}; glMultMatrixf(m); glTranslatef(-cx,-cyy,-cz);
    glEnable(GL_DEPTH_TEST); glLineWidth(2.0f);
    glBegin(GL_LINES); glColor3f(1,0.2f,0.2f); line(0,0,0,120,0,0); glColor3f(0.2f,1,0.2f); line(0,0,0,0,120,0); glColor3f(0.2f,0.6f,1); line(0,0,0,0,0,120); glEnd();
    glPushMatrix(); glTranslatef(relE[0],relE[1],relE[2]); glColor3f(0.1f,1,1); draw_sphere(20.0f); glPopMatrix();
    glColor3f(1,0.8f,0.1f); glBegin(GL_LINES); line(0,0,0,relE[0],relE[1],relE[2]); glEnd();
    glColor3f(1,0.3f,0.2f); draw_sphere(50.0f);
    glColor3f(0.2f,1,0.3f); glBegin(GL_LINES); line(0,0,0,up[0]*160,up[1]*160,up[2]*160); glEnd();
    glColor3f(0.35f,0.35f,0.4f); glBegin(GL_LINES); for(int i=-8;i<=8;i++){ line(i*80,-floor,-640,i*80,-floor,640); line(-640,-floor,i*80,640,-floor,i*80); } glEnd();
    SwapBuffers(g_dc);
}

void run() {
    WNDCLASSA wc{}; wc.lpfnWndProc=wndproc; wc.hInstance=GetModuleHandleA(nullptr); wc.lpszClassName="XG2CameraLab"; wc.hCursor=LoadCursorA(nullptr,IDC_ARROW); RegisterClassA(&wc);
    RECT r{0,0,900,650}; AdjustWindowRect(&r,WS_OVERLAPPEDWINDOW,FALSE);
    g_hwnd=CreateWindowA("XG2CameraLab","XG2 Camera Lab (F10)",WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,r.right-r.left,r.bottom-r.top,nullptr,nullptr,wc.hInstance,nullptr);
    g_dc=GetDC(g_hwnd); PIXELFORMATDESCRIPTOR pfd{}; pfd.nSize=sizeof(pfd); pfd.nVersion=1; pfd.dwFlags=PFD_DRAW_TO_WINDOW|PFD_SUPPORT_OPENGL|PFD_DOUBLEBUFFER; pfd.iPixelType=PFD_TYPE_RGBA; pfd.cColorBits=32; pfd.cDepthBits=24; int pf=ChoosePixelFormat(g_dc,&pfd); SetPixelFormat(g_dc,pf,&pfd); g_rc=wglCreateContext(g_dc); wglMakeCurrent(g_dc,g_rc);
    for (;;) { MSG msg; while(PeekMessageA(&msg,nullptr,0,0,PM_REMOVE)){ if(msg.message==WM_QUIT)return; TranslateMessage(&msg); DispatchMessageA(&msg); }
        bool f2=(GetAsyncKeyState(VK_F10)&0x8000)!=0; if(f2&&!g_prevF2){g_visible=!g_visible; ShowWindow(g_hwnd,g_visible?SW_SHOW:SW_HIDE); if(g_visible) SetForegroundWindow(g_hwnd);} g_prevF2=f2;
        if(g_visible){ if(GetAsyncKeyState('A')&0x8000)g_yaw-=0.02f; if(GetAsyncKeyState('D')&0x8000)g_yaw+=0.02f; if(GetAsyncKeyState('W')&0x8000)g_distance-=8; if(GetAsyncKeyState('S')&0x8000)g_distance+=8; if(GetAsyncKeyState('Q')&0x8000)g_pitch+=0.02f; if(GetAsyncKeyState('E')&0x8000)g_pitch-=0.02f; if(g_distance<80)g_distance=80; draw_frame(); } std::this_thread::sleep_for(std::chrono::milliseconds(16)); }
}
}

extern "C" void xg2_camera_lab_start() { std::thread(run).detach(); }
