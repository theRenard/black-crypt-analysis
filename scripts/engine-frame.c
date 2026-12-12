/* Primo frame del dungeon con il motore tradotto.
 *
 * Carica nella memoria del motore la RAM del checkpoint (chip e slow), azzera la
 * finestra della vista nel buffer di disegno, chiama la routine che disegna la
 * vista ($059e46) e confronta il risultato con il buffer visibile.
 *
 *   engine-frame RAM.bin SLOW.bin [argomento]
 */
#include "engine.c"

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
