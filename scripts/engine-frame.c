/* First dungeon frame with the translated engine.
 *
 * Loads the checkpoint RAM (chip and slow) into the engine's memory, clears the
 * view window in the draw buffer, calls the routine that draws the
 * view ($059e46) and compares the result with the visible buffer.
 *
 *   engine-frame RAM.bin SLOW.bin [argument]
 */
/* Coverage: how many times each instruction is executed (written to frame-cover.txt). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
static uint32_t HIT[0x80000];
static uint32_t LAST_PC;
#define COV_TICK(pc) (HIT[(pc) & 0x7ffff]++, LAST_PC = (pc))
#define HW_HOOK 1
#include "engine.c"

static uint32_t BLT[0x80];             /* last values written to the blitter registers */
static int TRACE_BLITS;                 /* with the BLIT_TRACE variable: list every blit */
int hw_read_hook(uint32_t off, uint32_t *v) { (void)off; (void)v; return 0; }
void hw_write_hook(uint32_t off, uint32_t v) {
    if (off < 0x40 || off >= 0x80) return;
    BLT[off >> 1] = v;
    if (off == 0x58 && TRACE_BLITS) {
        uint32_t d = (BLT[0x54 >> 1] << 16) | BLT[0x56 >> 1], a = (BLT[0x50 >> 1] << 16) | BLT[0x52 >> 1];
        uint32_t b = (BLT[0x4c >> 1] << 16) | BLT[0x4e >> 1], c = (BLT[0x48 >> 1] << 16) | BLT[0x4a >> 1];
        if (getenv("BLIT_DUMP") && (v >> 6) == 140 && (v & 63) == 2) {
            printf("  mods A=%04x B=%04x C=%04x D=%04x fwm=%04x lwm=%04x\n", (unsigned)BLT[0x64 >> 1], (unsigned)BLT[0x62 >> 1],
                   (unsigned)BLT[0x60 >> 1], (unsigned)BLT[0x66 >> 1], (unsigned)BLT[0x44 >> 1], (unsigned)BLT[0x46 >> 1]);
            for (int r = 0; r < 4; r++)
                printf("  row %d: A=%02x%02x%02x%02x B=%02x%02x%02x%02x C=%02x%02x%02x%02x\n", r,
                       MEM[a + 2 * r], MEM[a + 2 * r + 1], MEM[a + 2 * r + 2], MEM[a + 2 * r + 3],
                       MEM[b + 2 * r], MEM[b + 2 * r + 1], MEM[b + 2 * r + 2], MEM[b + 2 * r + 3],
                       MEM[c + 40 * r], MEM[c + 40 * r + 1], MEM[c + 40 * r + 2], MEM[c + 40 * r + 3]);
        }
        printf("blit pc=%06x con0=%04x con1=%04x size=%04x A=%06x B=%06x C=%06x D=%06x\n", (unsigned)LAST_PC,
               (unsigned)BLT[0x40 >> 1], (unsigned)BLT[0x42 >> 1], (unsigned)v, (unsigned)a, (unsigned)b, (unsigned)c, (unsigned)d);
    }
}


#define A4 0x9e9c06u     /* base of the C data: set by `lea $9e9c06,a4` at $07f298 */
#define A5 0x9ebb70u     /* block of the assembly variables (read at $077a9e) */
#define VIEW_BYTES 26    /* the view is 208 pixels wide */
#define VIEW_ROWS 140
#define PLANE_BYTES 40   /* 320 pixels per row */

static uint32_t guest32(uint32_t a) { return rd32(a); }

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: %s RAM.bin SLOW.bin [argument]\n", argv[0]); return 2; }
    FILE *f = fopen(argv[1], "rb");
    if (!f || fread(MEM, 1, MEMSZ, f) != MEMSZ) { fprintf(stderr, "RAM not read\n"); return 2; }
    fclose(f);
    f = fopen(argv[2], "rb");
    if (!f || fread(SLOW, 1, SLOWSZ, f) != SLOWSZ) { fprintf(stderr, "slow RAM not read\n"); return 2; }
    fclose(f);
    TRACE_BLITS = getenv("BLIT_TRACE") != 0;
    uint32_t argument = argc > 3 ? (uint32_t)strtoul(argv[3], 0, 0) : 0;

    uint32_t draw_table = guest32(A5 + 1124), shown_table = guest32(A5 + 1128);
    uint32_t draw[6], shown[6];
    for (int p = 0; p < 6; p++) { draw[p] = guest32(draw_table + 4 * p); shown[p] = guest32(shown_table + 4 * p); }
    printf("draw buffer $%05x, visible $%05x\n", draw[0], shown[0]);

    for (int p = 0; p < 6; p++)
        for (int y = 0; y < VIEW_ROWS; y++)
            memset(&MEM[draw[p] + y * PLANE_BYTES], 0, VIEW_BYTES);

    M68 m;
    memset(&m, 0, sizeof m);
    m.a[4] = A4;
    m.a[7] = 0x9f4f00u;
    uint32_t sp0 = m.a[7];
    m.a[7] -= 2; wr16(m.a[7], argument);   /* word argument on the stack */
    push32(&m, 0x7fff0u);                  /* dummy return address */
    f_059e46(&m);
    printf("return: a7=$%06x (expected $%06x), %llu cycles\n",
           (unsigned)m.a[7], (unsigned)(sp0 - 2), (unsigned long long)CYCLES);

    {
        FILE *c = fopen("frame-cover.txt", "w");
        for (uint32_t a = 0; a < 0x80000; a++) if (HIT[a]) fprintf(c, "%06x %u\n", (unsigned)a, (unsigned)HIT[a]);
        fclose(c);
    }
    long diff = 0, total = 0;
    int minx = 999, maxx = -1, miny = 999, maxy = -1;
    for (int p = 0; p < 6; p++)
        for (int y = 0; y < VIEW_ROWS; y++)
            for (int x = 0; x < VIEW_BYTES; x++) {
                uint8_t a = MEM[draw[p] + y * PLANE_BYTES + x], b = MEM[shown[p] + y * PLANE_BYTES + x];
                total += 8;
                for (int bit = 0; bit < 8; bit++)
                    if (((a ^ b) >> bit) & 1) {
                        diff++;
                        if (x * 8 + 7 - bit < minx) minx = x * 8 + 7 - bit;
                        if (x * 8 + 7 - bit > maxx) maxx = x * 8 + 7 - bit;
                        if (y < miny) miny = y;
                        if (y > maxy) maxy = y;
                    }
            }
    {   /* save the two full screens (6 planes of 8000 bytes) for scripts/frame-image.py */
        FILE *o = fopen("frame-ours.bin", "wb"), *r = fopen("frame-puae.bin", "wb");
        for (int p = 0; p < 6; p++) { fwrite(&MEM[draw[p]], 1, 8000, o); fwrite(&MEM[shown[p]], 1, 8000, r); }
        fclose(o); fclose(r);
    }
    printf("differing bits in the view: %ld of %ld", diff, total);
    if (diff) printf(" (x %d..%d, y %d..%d)", minx, maxx, miny, maxy);
    printf("\n");
    return diff == 0 ? 0 : 1;
}
