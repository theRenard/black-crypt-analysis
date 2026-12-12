/* Stub header (translate-engine.sh generates the list with STUB(n)).
 *
 * Stubs for the library calls (AmigaOS) of the translated engine.
 *
 * The translated code calls `jsr (-N,a6)` without knowing whether a6 is exec, dos or
 * another library. For now every stub stops and reports which call is missing:
 * the real runtime has to be written stub by stub, by looking at a6. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct { uint32_t d[8], a[8]; int x, n, z, v, c; uint32_t srhi; uint32_t osp; int split; } M68;

/* The engine calls amiga_call(m, n) (defined by the frontend). Without a frontend, this weak
 * version stops and reports which call is missing. */
void amiga_call(M68 *m, int n);
__attribute__((weak)) void amiga_call(M68 *m, int n) {
    fprintf(stderr, "library call not implemented: -%d, a6=%06x\n", n, (unsigned)m->a[6]); exit(5); }
#define STUB(n) void lib_m##n(M68 *m) { amiga_call(m, n); }
