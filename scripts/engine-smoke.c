/* Link test: loads the checkpoint RAM into the translated engine's memory
 * and checks that the code in MEM is the expected one. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern uint8_t MEM[];

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: %s ram.bin\n", argv[0]); return 2; }
    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror(argv[1]); return 2; }
    size_t n = fread(MEM, 1, 0x200000, f);
    fclose(f);
    printf("loaded %zu bytes; LINK prologue at $0573fe: %02x%02x\n", n, MEM[0x573fe], MEM[0x573ff]);
    return n == 0x200000 && MEM[0x573fe] == 0x4e && MEM[0x573ff] == 0x55 ? 0 : 1;
}
