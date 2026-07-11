#include "recomp.h"
/* minimal libultra CPU-control primitives */
static gpr g_sr = 0x24000000;  /* status: CU1 (FPU) + base flags */
void func_8007CC78(uint8_t* r, recomp_context* c){ (void)r; c->r2 = g_sr; }       /* __osGetSR */
void func_8007CC98(uint8_t* r, recomp_context* c){ (void)r; g_sr = c->r4; }        /* __osSetSR */
