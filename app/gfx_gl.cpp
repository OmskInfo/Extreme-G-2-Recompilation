// Minimal F3DEX2 2D renderer for XG2 (OpenXG2 recomp): opens a real window and draws the game's
// 2D UI, which is built entirely from G_TEXRECT (textured rectangles) + N64 textures. This is NOT a
// full RDP/RT64 implementation -- it handles the 2D texrect path (title/menus/HUD) so we can SEE the
// game. 3D triangle (G_VTX/G_TRI) handling can be layered on later.
#include <windows.h>
#include <GL/gl.h>
#include <cstdint>
#include <cstdio>
#include <vector>

static uint8_t* RD = nullptr;             // rdram base (byteswapped, as the recomp stores it)
static HWND  g_hwnd = nullptr;
static HDC   g_hdc  = nullptr;
static HGLRC g_glrc = nullptr;
static const int N64W = 320, N64H = 240, SCALE = 2;

// --- byteswapped RDRAM accessors ---
static inline uint32_t rdw(uint32_t a){ return *(uint32_t*)(RD + (a & 0x1FFFFFFF)); }
static inline uint8_t  rdb(uint32_t a){ return RD[((a & 0x1FFFFFFF) ^ 3)]; }
static inline uint16_t rdh(uint32_t a){ return ((uint16_t)rdb(a) << 8) | rdb(a+1); }

static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l){
    if (m == WM_CLOSE) { PostQuitMessage(0); return 0; }
    return DefWindowProcA(h, m, w, l);
}

extern "C" bool gl_init(uint8_t* rdram) {
    RD = rdram;
    WNDCLASSA wc{}; wc.lpfnWndProc = WndProc; wc.hInstance = GetModuleHandleA(nullptr);
    wc.lpszClassName = "XG2GL"; wc.hCursor = LoadCursorA(nullptr, IDC_ARROW);
    RegisterClassA(&wc);
    RECT r{0,0,N64W*SCALE,N64H*SCALE}; AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    g_hwnd = CreateWindowA("XG2GL", "OpenXG2 (recomp)", WS_OVERLAPPEDWINDOW|WS_VISIBLE,
                           CW_USEDEFAULT, CW_USEDEFAULT, r.right-r.left, r.bottom-r.top,
                           nullptr, nullptr, wc.hInstance, nullptr);
    if (!g_hwnd) { printf("[gl] CreateWindow failed %lu\n", GetLastError()); return false; }
    g_hdc = GetDC(g_hwnd);
    PIXELFORMATDESCRIPTOR pfd{}; pfd.nSize=sizeof(pfd); pfd.nVersion=1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW|PFD_SUPPORT_OPENGL|PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA; pfd.cColorBits = 32; pfd.cDepthBits = 16;
    int pf = ChoosePixelFormat(g_hdc, &pfd); SetPixelFormat(g_hdc, pf, &pfd);
    g_glrc = wglCreateContext(g_hdc);
    if (!g_glrc || !wglMakeCurrent(g_hdc, g_glrc)) { printf("[gl] WGL context failed\n"); return false; }
    glViewport(0, 0, N64W*SCALE, N64H*SCALE);
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); glOrtho(0, N64W, N64H, 0, -1, 1); // N64 screen, y-down
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glClearColor(0.05f, 0.05f, 0.10f, 1.0f);
    glDepthFunc(GL_LEQUAL);
    printf("[gl] window + GL context up (%dx%d)\n", N64W*SCALE, N64H*SCALE); fflush(stdout);
    return true;
}

// --- texture state ---
// N64 loads texels into TMEM (G_LOADBLOCK) from one G_SETTIMG source, and the palette (G_LOADTLUT)
// from another. We track: timg = current SETTIMG; tex_src = SETTIMG captured at LOADBLOCK (the real
// texture data); tlut = SETTIMG captured at LOADTLUT (the palette).
struct TexState { uint32_t timg=0, tex_src=0, tlut=0; int fmt=0, siz=0, w=0, h=0; } g_t;
// G_SETPRIMCOLOR (0xFA): the N64 text/UI combiner is typically (PRIM_rgb * tex_coverage) -> the real
// color of text/sprites comes from PRIM, with the CI/I texture providing the glyph shape (alpha).
static uint8_t g_prim[4] = {255,255,255,255};

static inline uint32_t rgba5551(uint16_t v){
    int r=(v>>11)&31, g=(v>>6)&31, b=(v>>1)&31, a=(v&1)?255:0;
    return (uint32_t)((r*255/31) | (g*255/31)<<8 | (b*255/31)<<16 | a<<24);
}

// decode the current tile texture (g_t) from RDRAM into an RGBA8 buffer.
// Sets g_coverage=true for "coverage" textures (CI with a transparent/alpha-ramp palette = text/masks
// -> tinted by PRIM color) vs false for "color" textures (RGBA, or CI with a real color palette =
// the gold ring/icons/logo -> shown with their own colors).
static int g_dbg=0;
static bool g_coverage=false;
static bool decode_tex(std::vector<uint32_t>& out){
    int w=g_t.w, h=g_t.h; if (w<=0||h<=0||w>1024||h>1024) return false;
    out.assign((size_t)w*h, 0);
    uint32_t base=g_t.tex_src ? g_t.tex_src : g_t.timg;
    bool ci = (g_t.fmt==2);
    // NOTE: distinguishing "color" vs "coverage" CI textures by the palette's alpha bit misfires
    // (the cloudy menu background got treated as opaque color and flooded the screen). Treat CI/I as
    // coverage for now (text/UI tinted by PRIM) -- full color fidelity needs real combiner emulation.
    bool color_pal=false;
    g_coverage = (g_t.fmt==4) || (ci && !color_pal);
    for (int y=0;y<h;y++) for (int x=0;x<w;x++){
        int i=y*w+x; uint32_t px=0;
        if (g_t.fmt==0 && g_t.siz==2){ px=rgba5551(rdh(base+i*2)); }                 // RGBA16
        else if (g_t.fmt==0 && g_t.siz==3){ uint32_t v=rdw(base+i*4);                 // RGBA32
            px=((v>>24)&255)|(((v>>16)&255)<<8)|(((v>>8)&255)<<16)|((v&255)<<24); }
        else if (ci){ uint8_t idx = (g_t.siz==1) ? rdb(base+i)                         // CI8 / CI4 index
                                  : ((i&1)?(rdb(base+i/2)&0xF):(rdb(base+i/2)>>4));
            if (color_pal) px=rgba5551(rdh(g_t.tlut+idx*2));                           // real color palette
            else { uint8_t A=(g_t.siz==0)?idx*17:idx; px=0xFFFFFF|(A<<24); } }         // coverage -> white+alpha (PRIM tints)
        else if (g_t.fmt==3 && g_t.siz==1){ uint8_t b=rdb(base+i); uint8_t I=(b>>4)*17,A=(b&0xF)*17; px=I|(I<<8)|(I<<16)|(A<<24);} // IA8
        else if (g_t.fmt==3 && g_t.siz==2){ uint16_t v=rdh(base+i*2); uint8_t I=v>>8,A=v&255; px=I|(I<<8)|(I<<16)|(A<<24);} // IA16
        else if (g_t.fmt==4){ uint8_t I=(g_t.siz==0)?(((rdb(base+i/2)>>((i&1)?0:4))&0xF)*17):rdb(base+i); px=0xFFFFFF|(I<<24);} // I4/I8 -> coverage
        else { px=0x80FFFFFFu; } // unknown fmt -> semi-transparent white
        out[i]=px;
    }
    return true;
}

static int g_rect=0;
static long g_rect_total=0;
static void draw_texrect(int xl,int yl,int xh,int yh){
    std::vector<uint32_t> tex;
    bool ok = decode_tex(tex);
    if (++g_rect_total <= 10) {
        printf("[rect] #%ld xy=(%d,%d)-(%d,%d) px=(%.1f,%.1f)-(%.1f,%.1f) fmt=%d siz=%d wh=%dx%d timg=%08X tlut=%08X ok=%d\n",
               g_rect_total, xl,yl,xh,yh, xl/4.0f,yl/4.0f,xh/4.0f,yh/4.0f, g_t.fmt,g_t.siz,g_t.w,g_t.h,g_t.timg,g_t.tlut, ok?1:0);
        fflush(stdout);
    }
    float x0=xl/4.0f, y0=yl/4.0f, x1=xh/4.0f, y1=yh/4.0f;
    // 2D isolation: texrects are screen-space, independent of the 3D G_MTX matrices + depth
    glDisable(GL_DEPTH_TEST);
    glMatrixMode(GL_PROJECTION); glPushMatrix(); glLoadIdentity(); glOrtho(0,N64W,N64H,0,-1,1);
    glMatrixMode(GL_MODELVIEW);  glPushMatrix(); glLoadIdentity();
    if (ok){
        GLuint id; glGenTextures(1,&id); glBindTexture(GL_TEXTURE_2D,id);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,g_t.w,g_t.h,0,GL_RGBA,GL_UNSIGNED_BYTE,tex.data());
        glEnable(GL_TEXTURE_2D);
        if (g_coverage) glColor4ub(g_prim[0],g_prim[1],g_prim[2],g_prim[3]); else glColor4ub(255,255,255,255); // text->PRIM, color tex->as-is
        glBegin(GL_QUADS);
        glTexCoord2f(0,0); glVertex2f(x0,y0);
        glTexCoord2f(1,0); glVertex2f(x1,y0);
        glTexCoord2f(1,1); glVertex2f(x1,y1);
        glTexCoord2f(0,1); glVertex2f(x0,y1);
        glEnd();
        glDeleteTextures(1,&id);
    } else {
        glDisable(GL_TEXTURE_2D); glColor4f(0.6f,0.6f,0.6f,0.5f);
        glBegin(GL_QUADS); glVertex2f(x0,y0); glVertex2f(x1,y0); glVertex2f(x1,y1); glVertex2f(x0,y1); glEnd();
    }
    glMatrixMode(GL_PROJECTION); glPopMatrix(); glMatrixMode(GL_MODELVIEW); glPopMatrix(); // restore 3D matrices
    g_rect++;
}

static bool g_dirty=false, g_newframe=true;

// ---- 3D state (F3DEX2 vertices + matrices) ----
struct Vtx { float x,y,z; uint8_t r,g,b,a; float s,t; };
static Vtx g_vtx[64];

// N64 Mtx (64B: 16 s16 int parts, then 16 u16 frac parts, row-major) -> GL column-major float[16].
// Loading N64 row-major flattened as GL column-major effectively transposes, which matches N64's
// row-vector * matrix convention vs GL's matrix * column-vector.
static void load_matrix_to_gl(uint32_t base, bool mul){
    float m[16];
    for (int i=0;i<4;i++) for (int j=0;j<4;j++){
        int16_t ip=(int16_t)rdh(base + (i*4+j)*2);
        uint16_t fp=(uint16_t)rdh(base + 32 + (i*4+j)*2);
        m[i*4+j] = ip + fp/65536.0f;
    }
    if (mul) glMultMatrixf(m); else glLoadMatrixf(m);
}

static void load_verts(uint32_t addr, int n, int v0){
    for (int i=0;i<n && v0+i<64;i++){
        uint32_t b=addr + i*16;
        Vtx& v=g_vtx[v0+i];
        v.x=(int16_t)rdh(b+0); v.y=(int16_t)rdh(b+2); v.z=(int16_t)rdh(b+4);
        v.s=(int16_t)rdh(b+8)/32.0f; v.t=(int16_t)rdh(b+10)/32.0f;
        v.r=rdb(b+12); v.g=rdb(b+13); v.b=rdb(b+14); v.a=rdb(b+15);
    }
}
static bool g_tex_bound=false;
static void emit_v(int i){
    Vtx*v=&g_vtx[i];
    if (g_tex_bound){ glTexCoord2f(v->s/g_t.w, v->t/g_t.h);
        if (g_coverage) glColor4ub(g_prim[0],g_prim[1],g_prim[2],g_prim[3]);  // text/mask: PRIM color
        else            glColor4ub(255,255,255,255); }                        // color texture: show as-is
    else glColor4ub(v->r,v->g,v->b,v->a);                                     // untextured: vertex/shade color
    glVertex3f(v->x,v->y,v->z);
}
// draw 1 or 2 triangles, textured with the current tile if one is set up
static void draw_tris(int ntri, uint32_t w0, uint32_t w1){
    glEnable(GL_DEPTH_TEST);
    std::vector<uint32_t> tex; GLuint id=0;
    g_tex_bound = (g_t.w>0 && g_t.h>0 && decode_tex(tex));
    if (g_tex_bound){
        glGenTextures(1,&id); glBindTexture(GL_TEXTURE_2D,id);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_REPEAT);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,g_t.w,g_t.h,0,GL_RGBA,GL_UNSIGNED_BYTE,tex.data());
        glEnable(GL_TEXTURE_2D);
    } else glDisable(GL_TEXTURE_2D);
    glBegin(GL_TRIANGLES);
    emit_v(((w0>>16)&0xFF)/2); emit_v(((w0>>8)&0xFF)/2); emit_v((w0&0xFF)/2);
    if (ntri==2){ emit_v(((w1>>16)&0xFF)/2); emit_v(((w1>>8)&0xFF)/2); emit_v((w1&0xFF)/2); }
    glEnd();
    if (id) glDeleteTextures(1,&id);
}

// Walk an F3DEX2 display list and render its 2D texrects + 3D triangles.
extern "C" void gl_render_dl(uint32_t dl){
    if (!RD || !g_glrc) return;
    if (g_newframe) { glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT); g_newframe=false; }
    g_dirty=true;
    // ONE-SHOT: dump the full command stream of the first DL containing a TEXRECT (to see how the
    // CI texture palette is actually loaded). Pre-scan for 0xE4, then print every command.
    static bool g_dumped=false;
    if (!g_dumped) {
        uint32_t a2=dl, st2[64]; int d2=0; bool hastr=false;
        for (int n=0;n<5000;n++){ uint32_t w0=rdw(a2),w1=rdw(a2+4); uint32_t op=w0>>24; a2+=8;
            if(op==0xE4){hastr=true;break;} if(op==0xDE){if(!((w0>>16)&1)&&d2<63)st2[d2++]=a2;a2=w1;} else if(op==0xDF){if(d2>0)a2=st2[--d2];else break;} }
        if (hastr) { g_dumped=true; uint32_t a3=dl,st3[64];int d3=0;
            printf("[dldump] DL @ %08X:\n", dl);
            for(int n=0;n<120;n++){ uint32_t w0=rdw(a3),w1=rdw(a3+4); uint32_t op=w0>>24;
                printf("  %02X %08X %08X\n",op,w0,w1); a3+=8;
                if(op==0xDE){if(!((w0>>16)&1)&&d3<63)st3[d3++]=a3;a3=w1;} else if(op==0xDF){if(d3>0)a3=st3[--d3];else break;} }
            fflush(stdout); }
    }
    uint32_t a=dl, stack[64]; int depth=0, guard=0;
    while (guard++ < 500000){
        uint32_t w0=rdw(a), w1=rdw(a+4); uint32_t op=w0>>24; a+=8;
        switch(op){
        case 0xDE: { uint32_t push=!((w0>>16)&1); if(push&&depth<63)stack[depth++]=a; a=w1; } break; // G_DL
        case 0xDF: { if(depth>0) a=stack[--depth]; else return; } break;                              // G_ENDDL
        case 0xDA: { int p=w0&0xFF; bool proj=p&0x04, load=p&0x02, push=!(p&0x01);                     // G_MTX
                     glMatrixMode(proj?GL_PROJECTION:GL_MODELVIEW);
                     if(push && !proj) glPushMatrix();
                     load_matrix_to_gl(w1, !load); } break;
        case 0xD8: { glMatrixMode(GL_MODELVIEW); int n=(w1/64); for(int i=0;i<n;i++) glPopMatrix(); } break; // G_POPMTX
        case 0x01: { int n=(w0>>12)&0xFF, vend=(w0>>1)&0x7F; load_verts(w1, n, vend-n); } break;       // G_VTX
        case 0x05: { draw_tris(1, w0, w1); } break;                                                    // G_TRI1
        case 0x06: { draw_tris(2, w0, w1); } break;                                                    // G_TRI2
        case 0xFD: { g_t.fmt=(w0>>21)&7; g_t.siz=(w0>>19)&3; g_t.timg=w1; } break;                    // G_SETTIMG
        case 0xF5: { g_t.fmt=(w0>>21)&7; g_t.siz=(w0>>19)&3; } break;                                 // G_SETTILE (tile fmt/siz)
        case 0xF3: { g_t.tex_src=g_t.timg; } break;                                                   // G_LOADBLOCK (texels src = cur timg)
        case 0xF0: { g_t.tlut=g_t.timg; } break;                                                      // G_LOADTLUT (palette src = cur timg)
        case 0xFA: { g_prim[0]=w1>>24; g_prim[1]=w1>>16; g_prim[2]=w1>>8; g_prim[3]=w1; } break;       // G_SETPRIMCOLOR
        case 0xF2: { int uls=(w0>>12)&0xFFF, ult=w0&0xFFF, lrs=(w1>>12)&0xFFF, lrt=w1&0xFFF;          // G_SETTILESIZE
                     g_t.w=(lrs-uls)/4+1; g_t.h=(lrt-ult)/4+1; } break;
        case 0xE4: { int xh=(w0>>12)&0xFFF, yh=w0&0xFFF, xl=(w1>>12)&0xFFF, yl=w1&0xFFF;              // G_TEXRECT
                     // texrect is followed by 2 RDPHALF cmds (s/t, dsdx/dtdy) -- skip them
                     a+=16; draw_texrect(xl,yl,xh,yh); } break;
        case 0xE5: { a+=16; } break;                                                                  // G_TEXRECTFLIP
        default: break;
        }
    }
}

extern "C" void gl_present(){
    if (!g_glrc) return;
    if (g_dirty) { glFlush(); SwapBuffers(g_hdc); g_dirty=false; g_newframe=true; }  // present only completed frames
    g_rect=0;
    MSG msg; while (PeekMessageA(&msg,nullptr,0,0,PM_REMOVE)){ TranslateMessage(&msg); DispatchMessageA(&msg); }
}
