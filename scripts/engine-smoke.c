/* Prova di collegamento: carica la RAM del checkpoint nella memoria del motore
 * tradotto e controlla che il codice in MEM sia quello atteso. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern uint8_t MEM[];

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "uso: %s ram.bin\n", argv[0]); return 2; }
    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror(argv[1]); return 2; }
    size_t n = fread(MEM, 1, 0x200000, f);
    fclose(f);
    printf("caricati %zu byte; prologo LINK a $0573fe: %02x%02x\n", n, MEM[0x573fe], MEM[0x573ff]);
    return n == 0x200000 && MEM[0x573fe] == 0x4e && MEM[0x573ff] == 0x55 ? 0 : 1;
}
