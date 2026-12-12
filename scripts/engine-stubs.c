/* Stub delle chiamate di libreria (AmigaOS) del motore tradotto.
 *
 * Il codice tradotto chiama `jsr (-N,a6)` senza sapere se a6 è exec, dos o
 * un'altra libreria. Per ora ogni stub si ferma e dice quale chiamata manca:
 * il runtime vero va scritto stub per stub, guardando a6. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct { uint32_t d[8], a[8]; int x, n, z, v, c; uint32_t srhi; uint32_t osp; int split; } M68;

#define STUB(n) void lib_m##n(M68 *m) { \
    fprintf(stderr, "chiamata di libreria non implementata: -%d, a6=%06x\n", n, (unsigned)m->a[6]); exit(5); }

STUB(30) STUB(36) STUB(42) STUB(48) STUB(66) STUB(78) STUB(84) STUB(90) STUB(96)
STUB(126) STUB(132) STUB(198) STUB(210) STUB(294) STUB(330) STUB(336) STUB(354)
STUB(360) STUB(366) STUB(372) STUB(378) STUB(384) STUB(414) STUB(552)
