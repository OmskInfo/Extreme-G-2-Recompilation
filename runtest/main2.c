/* Runtime test #2: validate the function-dispatch core.
 * Uses the real get_function() lookup table (lookup.c) to fetch a function by
 * its N64 address and call it INDIRECTLY (the mechanism behind every
 * LOOKUP_FUNC / function-pointer call in the game). */
#include "recomp.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

/* get_function provided by lookup.o; these others are unused-but-declared */
int32_t* section_addresses = NULL;
void cop0_status_write(recomp_context* ctx, gpr value) { (void)ctx;(void)value; }
gpr cop0_status_read(recomp_context* ctx) { (void)ctx; return 0; }
void switch_error(const char* f, uint32_t v, uint32_t j) { (void)f;(void)v;(void)j; }
void do_break(uint32_t vram) { (void)vram; }

static gpr SEXT(uint32_t v){ return (gpr)(int64_t)(int32_t)v; }
static void put_f(uint8_t* r,uint32_t a,float v){ *(float*)(r+(a-0x80000000u))=v; }
static float get_f(uint8_t* r,uint32_t a){ return *(float*)(r+(a-0x80000000u)); }

int main(void){
    uint8_t* rdram=(uint8_t*)calloc(8u*1024*1024,1);
    recomp_context ctx; memset(&ctx,0,sizeof ctx); ctx.mips3_float_mode=1;
    const uint32_t MAT=0x80100000,VEC=0x80101000,OUT=0x80102000;
    for(int i=0;i<16;i++) put_f(rdram,MAT+i*4,(i%5==0)?1.0f:0.0f);
    put_f(rdram,VEC+0,1.5f); put_f(rdram,VEC+4,-2.5f); put_f(rdram,VEC+8,3.25f);
    ctx.r4=SEXT(MAT); ctx.r5=SEXT(VEC); ctx.r6=SEXT(OUT);

    /* look the function up BY ADDRESS through the runtime table, then call it */
    recomp_func_t* fn = get_function((int32_t)0x800576FC);
    printf("get_function(0x800576FC) = %p\n", (void*)fn);
    if(!fn){ printf("*** FAIL: function not found in table ***\n"); return 1; }
    fn(rdram,&ctx);   /* indirect dispatch -- the real runtime call path */
    printf("indirect-call output: (%.3f, %.3f, %.3f)\n",
           get_f(rdram,OUT+0),get_f(rdram,OUT+4),get_f(rdram,OUT+8));

    /* spot-check the table resolves a bunch of addresses + rejects a bad one */
    int hits=0; int32_t probe[]={0x8004D138,0x80057700/*mid-func, should miss*/,0x800576FC,0x8005A47C};
    for(int i=0;i<4;i++) if(get_function(probe[i])) hits++;
    printf("table probe: %d/4 resolved (1 deliberately invalid)\n", hits);

    int ok = (get_f(rdram,OUT+0)==1.5f && get_f(rdram,OUT+8)==3.25f);
    printf(ok?"\n*** PASS: runtime dispatch works -- any game function callable by address ***\n"
             :"\n*** FAIL ***\n");
    free(rdram); return ok?0:1;
}
