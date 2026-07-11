#include "recomp.h"
#include <stdio.h>
#define SLOG(nm) do { static int _n=0; if(_n++==0){ printf("[STUB] %s #1\n", nm); fflush(stdout);} } while(0)
// libultra funcs routed to librecomp's ultramodern bridges (real host scheduler) instead of empty.
void osCreateThread_recomp(uint8_t* rdram, recomp_context* ctx);
void xg2_si_rawdma(uint8_t* rdram, recomp_context* ctx);  // __osSiRawStartDma -> signal SI done (app/main.cpp)
void func_8004BA20(uint8_t* rdram, recomp_context* ctx){(void)rdram;(void)ctx;}
void func_8005A33C(uint8_t* rdram, recomp_context* ctx){SLOG("func_8005A33C");(void)rdram;(void)ctx;}
void func_80075B78(uint8_t* rdram, recomp_context* ctx){(void)rdram;(void)ctx;}
void func_8007611C(uint8_t* rdram, recomp_context* ctx){(void)rdram;(void)ctx;}
void func_80076138(uint8_t* rdram, recomp_context* ctx){(void)rdram;(void)ctx;}
void func_80076154(uint8_t* rdram, recomp_context* ctx){(void)rdram;(void)ctx;}
void func_80076160(uint8_t* rdram, recomp_context* ctx){(void)rdram;(void)ctx;}
void func_800765DC(uint8_t* rdram, recomp_context* ctx){(void)rdram;(void)ctx;}
void func_800766A0(uint8_t* rdram, recomp_context* ctx){(void)rdram;(void)ctx;}
void func_8007BA98(uint8_t* rdram, recomp_context* ctx){(void)rdram;(void)ctx;}
void func_8007BB48(uint8_t* rdram, recomp_context* ctx){(void)rdram;(void)ctx;}
void func_8007BC28(uint8_t* rdram, recomp_context* ctx){(void)rdram;(void)ctx;}
void func_8007BCA8(uint8_t* rdram, recomp_context* ctx){(void)rdram;(void)ctx;}
void func_8007BD08(uint8_t* rdram, recomp_context* ctx){ /* osCreateThread(thread=a0,id=a1,entry=a2,arg=a3) */
    printf("[thread] osCreateThread id=%d entry=0x%08X arg=0x%08X thread=0x%08X\n",
           (int)(int32_t)ctx->r5, (uint32_t)ctx->r6, (uint32_t)ctx->r7, (uint32_t)ctx->r4); fflush(stdout);
    osCreateThread_recomp(rdram, ctx); }
void func_8007C39C(uint8_t* rdram, recomp_context* ctx){(void)rdram;(void)ctx;}
void func_8007C484(uint8_t* rdram, recomp_context* ctx){(void)rdram;(void)ctx;}
void func_8007C5DC(uint8_t* rdram, recomp_context* ctx){(void)rdram;(void)ctx;}
void func_8007C768(uint8_t* rdram, recomp_context* ctx){(void)rdram;(void)ctx;}
void func_8007C788(uint8_t* rdram, recomp_context* ctx){(void)rdram;(void)ctx;}
void func_8007C7A8(uint8_t* rdram, recomp_context* ctx){(void)rdram;(void)ctx;}
void func_8007C9D8(uint8_t* rdram, recomp_context* ctx){(void)rdram;(void)ctx;}
void func_8007CC78(uint8_t* rdram, recomp_context* ctx){(void)rdram;(void)ctx;}
void func_8007CC98(uint8_t* rdram, recomp_context* ctx){(void)rdram;(void)ctx;}
void func_8007CCA8(uint8_t* rdram, recomp_context* ctx){(void)rdram;(void)ctx;}
void func_8007D678(uint8_t* rdram, recomp_context* ctx){(void)rdram;(void)ctx;}
void func_8007D708(uint8_t* rdram, recomp_context* ctx){(void)rdram;(void)ctx;}
void func_8008E7A8(uint8_t* rdram, recomp_context* ctx){(void)rdram;(void)ctx;}
void func_80090C38(uint8_t* rdram, recomp_context* ctx){(void)rdram;(void)ctx;}
void func_800967BC(uint8_t* rdram, recomp_context* ctx){(void)rdram;(void)ctx;}
void func_800968D0(uint8_t* rdram, recomp_context* ctx){(void)rdram;(void)ctx;}
void func_800974CC(uint8_t* rdram, recomp_context* ctx){(void)rdram;(void)ctx;}
void func_800AC56C(uint8_t* rdram, recomp_context* ctx){SLOG("func_800AC56C");(void)rdram;(void)ctx;}
// [merged/un-ignored] void func_800C2DA8(uint8_t* rdram, recomp_context* ctx){SLOG("func_800C2DA8");(void)rdram;(void)ctx;}
void func_800DFEFC(uint8_t* rdram, recomp_context* ctx){SLOG("func_800DFEFC");(void)rdram;(void)ctx;}
void func_800E3C24(uint8_t* rdram, recomp_context* ctx){SLOG("func_800E3C24");(void)rdram;(void)ctx;}
void func_800E631C(uint8_t* rdram, recomp_context* ctx){SLOG("func_800E631C");(void)rdram;(void)ctx;}
void func_800E7484(uint8_t* rdram, recomp_context* ctx){SLOG("func_800E7484");(void)rdram;(void)ctx;}
void func_800E7664(uint8_t* rdram, recomp_context* ctx){SLOG("func_800E7664");(void)rdram;(void)ctx;}
void func_800E7A9C(uint8_t* rdram, recomp_context* ctx){SLOG("func_800E7A9C");(void)rdram;(void)ctx;}
void func_800E7BDC(uint8_t* rdram, recomp_context* ctx){SLOG("func_800E7BDC");(void)rdram;(void)ctx;}
void func_800E7DCC(uint8_t* rdram, recomp_context* ctx){SLOG("func_800E7DCC");(void)rdram;(void)ctx;}
void func_800E8144(uint8_t* rdram, recomp_context* ctx){SLOG("func_800E8144");(void)rdram;(void)ctx;}
void func_800E832C(uint8_t* rdram, recomp_context* ctx){SLOG("func_800E832C");(void)rdram;(void)ctx;}
void func_800EB94C(uint8_t* rdram, recomp_context* ctx){SLOG("func_800EB94C");(void)rdram;(void)ctx;}
void func_800ECA84(uint8_t* rdram, recomp_context* ctx){SLOG("func_800ECA84");(void)rdram;(void)ctx;}
// [merged/un-ignored] void func_800ECCDC(uint8_t* rdram, recomp_context* ctx){SLOG("func_800ECCDC");(void)rdram;(void)ctx;}
// [merged/un-ignored] void func_800ED918(uint8_t* rdram, recomp_context* ctx){SLOG("func_800ED918");(void)rdram;(void)ctx;}
// [merged/un-ignored] void func_800EDC1C(uint8_t* rdram, recomp_context* ctx){SLOG("func_800EDC1C");(void)rdram;(void)ctx;}
// [merged/un-ignored] void func_800EDCEC(uint8_t* rdram, recomp_context* ctx){SLOG("func_800EDCEC");(void)rdram;(void)ctx;}
// [un-ignored] void func_800EE000(uint8_t* rdram, recomp_context* ctx){SLOG("func_800EE000");(void)rdram;(void)ctx;}
// [un-ignored] void func_800EE224(uint8_t* rdram, recomp_context* ctx){SLOG("func_800EE224");(void)rdram;(void)ctx;}
// [merged/un-ignored] void func_800EEDC4(uint8_t* rdram, recomp_context* ctx){SLOG("func_800EEDC4");(void)rdram;(void)ctx;}
// [un-ignored] void func_800EFAB4(uint8_t* rdram, recomp_context* ctx){SLOG("func_800EFAB4");(void)rdram;(void)ctx;}
void func_800EFCC8(uint8_t* rdram, recomp_context* ctx){SLOG("func_800EFCC8");(void)rdram;(void)ctx;}
void func_8014B768(uint8_t* rdram, recomp_context* ctx){SLOG("func_8014B768");(void)rdram;(void)ctx;}
void func_80151ED0(uint8_t* rdram, recomp_context* ctx){SLOG("func_80151ED0");(void)rdram;(void)ctx;}
void func_80152020(uint8_t* rdram, recomp_context* ctx){SLOG("func_80152020");(void)rdram;(void)ctx;}
void func_8015289C(uint8_t* rdram, recomp_context* ctx){SLOG("func_8015289C");(void)rdram;(void)ctx;}
void func_8015DB84(uint8_t* rdram, recomp_context* ctx){SLOG("func_8015DB84");(void)rdram;(void)ctx;}
void func_8015E4BC(uint8_t* rdram, recomp_context* ctx){SLOG("func_8015E4BC");(void)rdram;(void)ctx;}
// SI/controller raw HW funcs (0xA480) -- stubbed (no controller); return 0
void func_80087B48(uint8_t* rdram, recomp_context* ctx){ ctx->r2=0; (void)rdram; }
void func_80087C78(uint8_t* rdram, recomp_context* ctx){ xg2_si_rawdma(rdram, ctx); } /* __osSiRawStartDma */
// [merged+un-ignored] void func_800F13E4(uint8_t* rdram, recomp_context* ctx){SLOG("func_800F13E4");(void)rdram;(void)ctx;}
void func_800F141C(uint8_t* rdram, recomp_context* ctx){SLOG("func_800F141C");(void)rdram;(void)ctx;}
// [un-ignored] void func_800F1B64(uint8_t* rdram, recomp_context* ctx){SLOG("func_800F1B64");(void)rdram;(void)ctx;}
// [merged+un-ignored] void func_800F1D3C(uint8_t* rdram, recomp_context* ctx){SLOG("func_800F1D3C");(void)rdram;(void)ctx;}
void func_800F230C(uint8_t* rdram, recomp_context* ctx){SLOG("func_800F230C");(void)rdram;(void)ctx;}
void func_800F2C30(uint8_t* rdram, recomp_context* ctx){SLOG("func_800F2C30");(void)rdram;(void)ctx;}
// [merged+un-ignored] void func_800F035C(uint8_t* rdram, recomp_context* ctx){SLOG("func_800F035C");(void)rdram;(void)ctx;}
// [merged/un-ignored] void func_800F02B4(uint8_t* rdram, recomp_context* ctx){SLOG("func_800F02B4");(void)rdram;(void)ctx;}
