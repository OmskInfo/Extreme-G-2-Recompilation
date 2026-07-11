/* XG2 boot harness: load the code/data image into RDRAM, set up the context,
 * and run the real game init (func_8004E094) to capture the libultra call
 * trace. Stubs call runtime_log(); we abort after a budget to escape waits. */
#include "recomp.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

static uint8_t* g_rdram = NULL;
static LONG WINAPI fault(EXCEPTION_POINTERS* ep){
    if(ep->ExceptionRecord->ExceptionCode==EXCEPTION_ACCESS_VIOLATION){
        uintptr_t a=(uintptr_t)ep->ExceptionRecord->ExceptionInformation[1];
        long off=(long)((intptr_t)a-(intptr_t)g_rdram);
        unsigned vaddr=0x80000000u+(unsigned)off;
        printf("\n[ACCESS VIOLATION at %p]\n",(void*)a);
        printf("  = rdram + 0x%lX  => N64 vaddr 0x%08X\n",off,vaddr);
        if((vaddr&0xF0000000u)==0xA0000000u||(vaddr>=0xA4000000u&&vaddr<0xC0000000u))
            printf("  -> HARDWARE register (MMIO) access -- needs libultra/runtime\n");
        fflush(stdout);
    }
    return EXCEPTION_EXECUTE_HANDLER;
}

void func_8004E094(uint8_t* rdram, recomp_context* ctx);   /* game main */
recomp_func_t* get_function(int32_t vram);                 /* from lookup.o */

int32_t* section_addresses = NULL;
void cop0_status_write(recomp_context* c, gpr v){(void)c;(void)v;}
gpr cop0_status_read(recomp_context* c){(void)c;return 0;}
void switch_error(const char* f,uint32_t v,uint32_t j){(void)f;(void)v;(void)j;}
void do_break(uint32_t v){(void)v;}

static int g_calls = 0;
static unsigned g_last = 0; static int g_rep = 0;
void runtime_log(unsigned addr){
    /* collapse runs of the same addr (spin loops) */
    if(addr==g_last){ if(++g_rep<3) printf("  [stub] 0x%08X\n",addr); }
    else { g_last=addr; g_rep=0; printf("  [stub] 0x%08X\n",addr); }
    fflush(stdout);
    if(++g_calls > 120){ printf("\n[budget reached: %d stub calls -> stopping]\n",g_calls); fflush(stdout); exit(42); }
}

static gpr SEXT(uint32_t v){ return (gpr)(int64_t)(int32_t)v; }

int main(void){
    SetUnhandledExceptionFilter(fault);
    /* Oversized flat memory covering KSEG0+KSEG1 (0x80000000-0xC0000000) so
     * MMIO reads land in zeroed memory instead of segfaulting -- lets us see
     * how far boot gets and what it depends on. (diagnostic, not real MMIO) */
    size_t SZ = 0x40000000u; /* 1 GB, zero-on-demand */
    uint8_t* rdram=(uint8_t*)VirtualAlloc(NULL, SZ, MEM_RESERVE|MEM_COMMIT, PAGE_READWRITE);
    if(!rdram){ printf("alloc failed\n"); return 1; }
    g_rdram=rdram;

    /* load code/data image (big-endian) into RDRAM, byteswapping each word so
     * native little-endian MEM_W reads return the correct values */
    FILE* fp=fopen("../extracted/full_code.bin","rb");
    if(!fp){ printf("cannot open full_code.bin\n"); return 1; }
    fseek(fp,0,SEEK_END); long n=ftell(fp); fseek(fp,0,SEEK_SET);
    unsigned char* buf=malloc(n); fread(buf,1,n,fp); fclose(fp);
    uint8_t* dst=rdram + (0x8004BA20u-0x80000000u);
    for(long i=0;i+3<n;i+=4){ dst[i]=buf[i+3]; dst[i+1]=buf[i+2]; dst[i+2]=buf[i+1]; dst[i+3]=buf[i]; }
    printf("loaded %ld bytes of code/data image into RDRAM @ 0x8004BA20\n", n);

    recomp_context ctx; memset(&ctx,0,sizeof ctx);
    ctx.mips3_float_mode=1;
    ctx.r29=SEXT(0x803FFFF0);   /* sp, as the boot stub sets */
    ctx.r28=SEXT(0x80000000);   /* gp (rough) */

    printf("\n=== calling game init func_8004E094 ===\n"); fflush(stdout);
    func_8004E094(rdram,&ctx);
    printf("\n[game init returned normally after %d libultra calls]\n", g_calls);
    return 0;
}
