/* Native host bindings shared by the standalone and parent-driven intro probes. */
int hw_read_hook(uint32_t off, uint32_t *value) {
    if (owns_blitter && off >= 0x040 && off <= 0x077) {
        *value = CREG[off >> 1];
        return 1;
    }
    fprintf(stderr, "Unhandled hardware read pc=%06x addr=%06x\n", pc, 0xdff000 + off);
    exit(1);
}

void hw_write_hook(uint32_t off, uint32_t value) {
    if (owns_blitter && off >= 0x040 && off <= 0x077)
        return;
    printf("pc=%06x write %06x=%04x\n", pc, 0xdff000 + off, value);
    if (off != 0x096 || (value != 0x20 && value != 0x8020))
        exit(1);
    ++dma_writes;
}

void graphics_blt_clear(M68 *m) {
    uint32_t address = m->a[1];
    uint32_t size = m->d[0];
    if (m->a[6] != graphics_base || m->d[1] != 1 ||
        address > sizeof MEM || size > sizeof MEM - address)
        exit(1);
    memset(MEM + address, 0, size);
}

void graphics_wait_tof(M68 *m) {
    /* The still-frame probe does not run in real time. */
    if (m->a[6] != graphics_base)
        exit(1);
}

void graphics_load_rgb4(M68 *m) {
    if (m->a[6] != graphics_base || m->d[0] != 32 || m->a[1] > sizeof MEM - 64)
        exit(1);
    for (unsigned i = 0; i < 32; ++i)
        palette[i] = rd16(m->a[1] + i * 2);
    ++palette_writes;
}

void graphics_own_blitter(M68 *m) {
    if (m->a[6] != graphics_base || owns_blitter)
        exit(1);
    owns_blitter = 1;
}

void graphics_disown_blitter(M68 *m) {
    if (m->a[6] != graphics_base || !owns_blitter)
        exit(1);
    owns_blitter = 0;
#ifdef INTRO_COMPLETE
    INTRO_COMPLETE();
#endif
}

void intro_sound_start(M68 *m) {
    (void)m;
    fprintf(stderr, "pc=%06x sound initialization omitted for still-frame probe\n", pc);
}


