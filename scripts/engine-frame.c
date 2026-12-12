/* Primo frame del dungeon con il motore tradotto.
 *
 * Carica nella memoria del motore la RAM del checkpoint (chip e slow), azzera la
 * finestra della vista nel buffer di disegno, chiama la routine che disegna la
 * vista ($059e46) e confronta il risultato con il buffer visibile.
 *
 *   engine-frame RAM.bin SLOW.bin [argomento]
 */
/* Copertura: quante volte ogni istruzione viene eseguita (scritta in frame-cover.txt). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
static uint32_t HIT[0x80000];
static uint32_t LAST_PC;
#define COV_TICK(pc) (HIT[(pc) & 0x7ffff]++, LAST_PC = (pc))
#define HW_HOOK 1
#include "engine.c"

static uint32_t BLT[0x80];             /* ultimi valori scritti nei registri del blitter */
static int TRACE_BLITS;                 /* con la variabile BLIT_TRACE: elenca ogni blit */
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
                printf("  riga %d: A=%02x%02x%02x%02x B=%02x%02x%02x%02x C=%02x%02x%02x%02x\n", r,
                       MEM[a + 2 * r], MEM[a + 2 * r + 1], MEM[a + 2 * r + 2], MEM[a + 2 * r + 3],
                       MEM[b + 2 * r], MEM[b + 2 * r + 1], MEM[b + 2 * r + 2], MEM[b + 2 * r + 3],
                       MEM[c + 40 * r], MEM[c + 40 * r + 1], MEM[c + 40 * r + 2], MEM[c + 40 * r + 3]);
        }
        printf("blit pc=%06x con0=%04x con1=%04x size=%04x A=%06x B=%06x C=%06x D=%06x\n", (unsigned)LAST_PC,
               (unsigned)BLT[0x40 >> 1], (unsigned)BLT[0x42 >> 1], (unsigned)v, (unsigned)a, (unsigned)b, (unsigned)c, (unsigned)d);
    }
}


#define A4 0x9e9c06u     /* base dei dati del C: l'ha scritta `lea $9e9c06,a4` a $07f298 */
#define A5 0x9ebb70u     /* blocco delle variabili dell'assembly (letto da $077a9e) */
#define VIEW_BYTES 26    /* la vista è larga 208 pixel */
#define VIEW_ROWS 140
#define PLANE_BYTES 40   /* 320 pixel per riga */

static uint32_t guest32(uint32_t a) { return rd32(a); }

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "uso: %s RAM.bin SLOW.bin [argomento]\n", argv[0]); return 2; }
    FILE *f = fopen(argv[1], "rb");
    if (!f || fread(MEM, 1, MEMSZ, f) != MEMSZ) { fprintf(stderr, "RAM non letta\n"); return 2; }
    fclose(f);
    f = fopen(argv[2], "rb");
    if (!f || fread(SLOW, 1, SLOWSZ, f) != SLOWSZ) { fprintf(stderr, "slow non letta\n"); return 2; }
    fclose(f);
    TRACE_BLITS = getenv("BLIT_TRACE") != 0;
    uint32_t argument = argc > 3 ? (uint32_t)strtoul(argv[3], 0, 0) : 0;

    uint32_t draw_table = guest32(A5 + 1124), shown_table = guest32(A5 + 1128);
    uint32_t draw[6], shown[6];
    for (int p = 0; p < 6; p++) { draw[p] = guest32(draw_table + 4 * p); shown[p] = guest32(shown_table + 4 * p); }
    printf("buffer di disegno $%05x, visibile $%05x\n", draw[0], shown[0]);

    for (int p = 0; p < 6; p++)
        for (int y = 0; y < VIEW_ROWS; y++)
            memset(&MEM[draw[p] + y * PLANE_BYTES], 0, VIEW_BYTES);

    M68 m;
    memset(&m, 0, sizeof m);
    m.a[4] = A4;
    m.a[7] = 0x9f4f00u;
    uint32_t sp0 = m.a[7];
    m.a[7] -= 2; wr16(m.a[7], argument);   /* argomento word dello stack */
    push32(&m, 0x7fff0u);                  /* indirizzo di ritorno fittizio */
    f_059e46(&m);
    printf("ritorno: a7=$%06x (atteso $%06x), %llu cicli\n",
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
    {   /* salva i due schermi interi (6 plane da 8000 byte) per scripts/frame-image.py */
        FILE *o = fopen("frame-ours.bin", "wb"), *r = fopen("frame-puae.bin", "wb");
        for (int p = 0; p < 6; p++) { fwrite(&MEM[draw[p]], 1, 8000, o); fwrite(&MEM[shown[p]], 1, 8000, r); }
        fclose(o); fclose(r);
    }
    printf("bit diversi nella vista: %ld su %ld", diff, total);
    if (diff) printf(" (x %d..%d, y %d..%d)", minx, maxx, miny, maxy);
    printf("\n");
    return diff == 0 ? 0 : 1;
}
