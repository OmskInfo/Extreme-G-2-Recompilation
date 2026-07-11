/* Native test harness: runs a real recompiled Extreme-G 2 function
 * (func_800576FC = 4x4 matrix * 3D vector transform) and verifies output.
 * With an identity matrix, transform(v) must equal v. */
#include "recomp.h"
#include <stdio.h>
#include <string.h>

void func_800576FC(uint8_t* rdram, recomp_context* ctx);

/* --- minimal runtime stubs (the leaf func doesn't call these, but they are
 *     declared extern in recomp.h, so provide them for linking) --- */
int32_t* section_addresses = NULL;
recomp_func_t* get_function(int32_t vram) { (void)vram; return NULL; }
void cop0_status_write(recomp_context* ctx, gpr value) { (void)ctx; (void)value; }
gpr cop0_status_read(recomp_context* ctx) { (void)ctx; return 0; }
void switch_error(const char* f, uint32_t v, uint32_t j) { (void)f;(void)v;(void)j; }
void do_break(uint32_t vram) { (void)vram; }

/* sign-extend a KSEG0 vaddr into a 64-bit gpr (as the recompiler expects) */
static gpr SEXT(uint32_t vaddr) { return (gpr)(int64_t)(int32_t)vaddr; }

/* write a float into rdram at a KSEG0 vaddr (MEM_W reads words natively) */
static void put_f(uint8_t* rdram, uint32_t vaddr, float v) {
    *(float*)(rdram + (vaddr - 0x80000000u)) = v;
}
static float get_f(uint8_t* rdram, uint32_t vaddr) {
    return *(float*)(rdram + (vaddr - 0x80000000u));
}

int main(void) {
    uint8_t* rdram = (uint8_t*)calloc(8u * 1024 * 1024, 1);
    recomp_context ctx; memset(&ctx, 0, sizeof(ctx));
    ctx.mips3_float_mode = 1;

    const uint32_t MAT = 0x80100000, VEC = 0x80101000, OUT = 0x80102000;

    /* identity 4x4 matrix (column-major: M0,M5,M10,M15 = 1) */
    for (int i = 0; i < 16; i++) put_f(rdram, MAT + i * 4, (i % 5 == 0) ? 1.0f : 0.0f);
    /* input vector */
    float vx = 1.5f, vy = -2.5f, vz = 3.25f;
    put_f(rdram, VEC + 0, vx);
    put_f(rdram, VEC + 4, vy);
    put_f(rdram, VEC + 8, vz);

    ctx.r4 = SEXT(MAT);   /* $a0 = matrix  */
    ctx.r5 = SEXT(VEC);   /* $a1 = vector  */
    ctx.r6 = SEXT(OUT);   /* $a2 = output  */

    func_800576FC(rdram, &ctx);   /* <-- run recompiled XG2 code natively */

    float rx = get_f(rdram, OUT + 0), ry = get_f(rdram, OUT + 4), rz = get_f(rdram, OUT + 8);
    printf("input : (%.3f, %.3f, %.3f)\n", vx, vy, vz);
    printf("output: (%.3f, %.3f, %.3f)\n", rx, ry, rz);

    int ok = (rx == vx && ry == vy && rz == vz);
    printf(ok ? "\n*** PASS: recompiled XG2 code ran correctly! ***\n"
              : "\n*** FAIL ***\n");

    /* also test a non-identity case: scale by 2 on x, translate z by +10 */
    for (int i = 0; i < 16; i++) put_f(rdram, MAT + i * 4, (i % 5 == 0) ? 1.0f : 0.0f);
    put_f(rdram, MAT + 0 * 4, 2.0f);    /* M0 = 2 -> x scaled 2x */
    put_f(rdram, MAT + 14 * 4, 10.0f);  /* M14 -> z translation +10 */
    func_800576FC(rdram, &ctx);
    printf("\nscale-x2 + z+10: (%.3f, %.3f, %.3f)  [expect (%.3f, %.3f, %.3f)]\n",
           get_f(rdram, OUT+0), get_f(rdram, OUT+4), get_f(rdram, OUT+8),
           vx*2, vy, vz+10);

    free(rdram);
    return ok ? 0 : 1;
}
