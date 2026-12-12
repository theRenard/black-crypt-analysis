/* Host for the translated child bootstrap with a synthetic LoadSeg list. */
#define UNKNOWN_HOOK
#define TICK_HOOK
#ifdef STARTUP
#include "startup.c"
#else
#include "bootstrap.c"
#endif

static M68 *cpu;
static uint32_t pc;
#ifndef STARTUP
static const char *dump_path;
#endif

void tick_hook(M68 *m, uint32_t address, uint32_t clocks) {
    (void)clocks;
    cpu = m;
    pc = address;
}

void exec_free_mem(M68 *m) {
    /* Retain the freed bytes for inspection. No later allocation is simulated. */
    fprintf(stderr, "FreeMem pc=%06x block=%06x bytes=%u\n",
            pc, m->a[1], m->d[0]);
}

static void log_registers(void) {
    fprintf(stderr, "SP=%06x CCR=%d%d%d%d%d\n",
            cpu->a[7], cpu->x, cpu->n, cpu->z, cpu->v, cpu->c);
    for (unsigned i = 0; i < 8; ++i)
        fprintf(stderr, "D%u=%08x A%u=%08x\n", i, cpu->d[i], i, cpu->a[i]);
}

void unknown_hook(uint32_t target) {
    fprintf(stderr, "Translated frontier pc=%06x target=%06x\n", pc, target);
    log_registers();
#ifdef STARTUP
    exit(1);
#else
    FILE *dump = fopen(dump_path, "wb");
    if (!dump)
        exit(1);
    size_t written = fwrite(MEM, 1, sizeof MEM, dump);
    int status = fclose(dump);
    exit(written == sizeof MEM && status == 0 && pc == 0x02003a &&
         target == 0x021000 ? 0 : 1);
#endif
}

#ifdef STARTUP
static void stop_at_vector(const char *name, M68 *m, unsigned offset) {
    fprintf(stderr, "Unimplemented exec.library/%s pc=%06x vector=%06x A6=%06x\n",
            name, pc, m->a[6] - offset, m->a[6]);
    log_registers();
    exit(pc == 0x04924a && offset == 294 ? 0 : 1);
}

void exec_supervisor(M68 *m) {
    stop_at_vector("Supervisor", m, 30);
}

void exec_alert(M68 *m) {
    stop_at_vector("Alert", m, 108);
}

void exec_old_open_library(M68 *m) {
    static const char name[] = "dos.library";
    uint32_t requested = m->a[1];
    if (requested > sizeof MEM - sizeof name || memcmp(MEM + requested, name, sizeof name))
        stop_at_vector("OldOpenLibrary", m, 408);
    /* Synthetic handle. Any DOS vector reached through it still needs a binding. */
    m->d[0] = 0x11000;
    fprintf(stderr, "OldOpenLibrary pc=%06x name=%s synthetic_handle=%06x\n",
            pc, name, m->d[0]);
}

void exec_alloc_mem(M68 *m) {
    const uint32_t memf_clear = 1u << 16;
    static uint32_t next = 0x12000;
    const uint32_t end = 0x13000;
    uint32_t requested = m->d[0];
    if (m->d[1] & ~memf_clear)
        stop_at_vector("AllocMem flags", m, 198);
    m->d[0] = 0;
    if (requested == 0 || requested > end - next)
        return;
    m->d[0] = next;
    if (m->d[1] & memf_clear)
        memset(MEM + next, 0, requested);
    next += (requested + 7u) & ~7u;
    fprintf(stderr, "AllocMem pc=%06x bytes=%u block=%06x\n", pc, requested, m->d[0]);
}

void exec_find_task(M68 *m) {
    stop_at_vector("FindTask", m, 294);
}
#endif

int main(int argc, char **argv) {
#ifdef STARTUP
    if (argc != 2)
        return 2;
#else
    if (argc != 3)
        return 2;
    dump_path = argv[2];
#endif
    FILE *input = fopen(argv[1], "rb");
    if (!input)
        return 1;
    size_t size = fread(MEM, 1, sizeof MEM, input);
    fclose(input);
    if (size != sizeof MEM)
        return 1;
    M68 state = {0};
    state.a[7] = 0x01f000;
    call_addr(&state, 0x020000);
    return 1;
}
