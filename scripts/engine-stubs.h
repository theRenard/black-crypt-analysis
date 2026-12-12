/* Intestazione degli stub (translate-engine.sh genera l'elenco con STUB(n)).
 *
 * Stub delle chiamate di libreria (AmigaOS) del motore tradotto.
 *
 * Il codice tradotto chiama `jsr (-N,a6)` senza sapere se a6 è exec, dos o
 * un'altra libreria. Per ora ogni stub si ferma e dice quale chiamata manca:
 * il runtime vero va scritto stub per stub, guardando a6. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct { uint32_t d[8], a[8]; int x, n, z, v, c; uint32_t srhi; uint32_t osp; int split; } M68;

/* Il motore chiama amiga_call(m, n) (definita dal frontend). Senza frontend, questa versione
 * debole si ferma e dice quale chiamata manca. */
void amiga_call(M68 *m, int n);
__attribute__((weak)) void amiga_call(M68 *m, int n) {
    fprintf(stderr, "chiamata di libreria non implementata: -%d, a6=%06x\n", n, (unsigned)m->a[6]); exit(5); }
#define STUB(n) void lib_m##n(M68 *m) { amiga_call(m, n); }
