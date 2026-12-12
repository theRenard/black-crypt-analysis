/* Prova isolata del blitter funzionale del runtime con i parametri del blit
 * della striscia sinistra ($07be16): A=maschera, B=immagine, C=D=sfondo,
 * moduli A/B = -2, C/D = 36, maschera ultima word = 0, minterm $CA, 140 righe
 * larghe 2 word. Confronta con il modello (A&B)|(~A&C) calcolato a parte. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "engine.c"

static void reg(uint32_t off, uint32_t v) { wr16(0xdff000 + off, v); }
static void reg32(uint32_t off, uint32_t v) { reg(off, v >> 16); reg(off + 2, v & 0xffff); }

int main(int argc, char **argv) {
    FILE *f = fopen(argv[1], "rb");
    if (!f || fread(MEM, 1, MEMSZ, f) != MEMSZ) return 2;
    fclose(f);
    const uint32_t A = 0xa0350, B = 0xa0468, D = 0x105b0;
    uint8_t expect[140][4];
    for (int r = 0; r < 140; r++) {
        uint16_t a0 = MEM[A + 2 * r] << 8 | MEM[A + 2 * r + 1], b0 = MEM[B + 2 * r] << 8 | MEM[B + 2 * r + 1];
        uint16_t c0 = MEM[D + 40 * r] << 8 | MEM[D + 40 * r + 1];
        uint16_t d0 = (a0 & b0) | (~a0 & c0);
        expect[r][0] = d0 >> 8; expect[r][1] = d0 & 255;
        expect[r][2] = MEM[D + 40 * r + 2]; expect[r][3] = MEM[D + 40 * r + 3];
    }
    reg(0x44, 0xffff); reg(0x46, 0x0000);
    reg(0x64, 0xfffe); reg(0x62, 0xfffe); reg(0x60, 36); reg(0x66, 36);
    reg(0x42, 0); reg(0x40, 0x0fca);
    reg32(0x50, A); reg32(0x4c, B); reg32(0x48, D); reg32(0x54, D);
    printf("CREG: con0=%04x con1=%04x afwm=%04x alwm=%04x amod=%04x bmod=%04x cmod=%04x dmod=%04x A=%04x%04x B=%04x%04x C=%04x%04x D=%04x%04x\n",
           CREG[0x40>>1], CREG[0x42>>1], CREG[0x44>>1], CREG[0x46>>1], CREG[0x64>>1], CREG[0x62>>1], CREG[0x60>>1], CREG[0x66>>1],
           CREG[0x50>>1], CREG[0x52>>1], CREG[0x4c>>1], CREG[0x4e>>1], CREG[0x48>>1], CREG[0x4a>>1], CREG[0x54>>1], CREG[0x56>>1]);
    reg(0x58, (140 << 6) | 2);
    int bad = 0;
    for (int r = 0; r < 140; r++)
        for (int k = 0; k < 4; k++)
            if (MEM[D + 40 * r + k] != expect[r][k]) bad++;
    printf("byte diversi dal modello: %d su 560\n", bad);
    printf("riga 0: %02x%02x%02x%02x (atteso %02x%02x%02x%02x)\n", MEM[D], MEM[D + 1], MEM[D + 2], MEM[D + 3],
           expect[0][0], expect[0][1], expect[0][2], expect[0][3]);
    for (int r = 0; r < 6; r++)
        printf("riga %d: %02x%02x%02x%02x (atteso %02x%02x%02x%02x)\n", r, MEM[D + 40 * r], MEM[D + 40 * r + 1],
               MEM[D + 40 * r + 2], MEM[D + 40 * r + 3], expect[r][0], expect[r][1], expect[r][2], expect[r][3]);
    return bad != 0;
}
