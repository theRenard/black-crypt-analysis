/* Run the translated intro with a minimal host display and file environment. */
#define HW_HOOK
#define TICK_HOOK
#include "intro.c"

static uint32_t pc;
static unsigned libraries_opened;
static unsigned dma_writes;
static int owns_blitter;
static const char *data_path;
static const char *raven_path;
static int save_frame(const char *path);
#ifdef INTRO_WINDOW
int show_intro_window(const char *path);
#endif
static FILE *data_file;
static uint32_t loaded_bytes;
static uint16_t palette[32];
static unsigned palette_writes;
static const uint32_t graphics_base = 0x13000;
static const uint32_t exec_base = 0x10000;
static const uint32_t argument = 0x9e0ff4;
static const uint32_t bitmap_base = 0x20000;
static const uint32_t screen = 0x14000;
static const uint32_t viewport = 0x15000;
static const uint32_t intuition_base = 0x12000;

void tick_hook(M68 *m, uint32_t address, uint32_t clocks) {
    (void)clocks;
    pc = address;
    if (pc == 0x9e1bf0 && raven_path && !save_frame(raven_path))
        exit(1);
    /* Each wait iteration advances one emulated VBlank in the still probe. */
    if (pc == 0x9e1e5e) {
        uint32_t timer = m->a[5] + 34;
        uint32_t remaining = rd16(timer);
        if (remaining)
            wr16(timer, remaining - 1);
    }
}

void exec_open_library(M68 *m) {
    static const char *names[] = {"dos.library", "graphics.library", "intuition.library"};
    static const uint32_t bases[] = {0x11000, 0x13000, 0x12000};
    uint32_t address = m->a[1];
    if (m->a[6] != exec_base || m->d[0] != 0 || libraries_opened >= 3 ||
        address > sizeof MEM - 18 || strcmp((const char *)MEM + address, names[libraries_opened])) {
        fprintf(stderr, "Unhandled OpenLibrary pc=%06x A1=%06x\n", pc, address);
        exit(1);
    }
    m->d[0] = bases[libraries_opened];
    printf("pc=%06x OpenLibrary %s\n", pc, names[libraries_opened]);
    ++libraries_opened;
}

void intuition_screen_to_front(M68 *m) {
    if (m->a[6] != intuition_base || m->a[0] != rd32(argument + 72) || m->a[0] == 0)
        exit(1);
    printf("pc=%06x ScreenToFront screen=%06x (host display)\n", pc, m->a[0]);
}


void dos_open(M68 *m) {
    if (m->a[6] != 0x11000 || m->d[2] != 1005 || m->d[1] > sizeof MEM - 6 ||
        memcmp(MEM + m->d[1], "bcdfr", 6) || data_file) {
        fprintf(stderr, "Unhandled DOS Open pc=%06x\n", pc);
        exit(1);
    }
    data_file = fopen(data_path, "rb");
    if (!data_file) {
        perror(data_path);
        exit(1);
    }
    m->d[0] = 1;
    printf("pc=%06x open bcdfr\n", pc);
}

void dos_read(M68 *m) {
    const uint32_t address = m->d[2];
    const uint32_t size = m->d[3];
    if (!data_file || m->a[6] != 0x11000 || m->d[1] != 1 ||
        address > sizeof MEM || size > sizeof MEM - address ||
        fread(MEM + address, 1, size, data_file) != size) {
        fprintf(stderr, "DOS Read failed pc=%06x addr=%06x bytes=%u\n", pc, address, size);
        exit(1);
    }
    loaded_bytes += size;
    m->d[0] = size;
}

#include "intro-video-runtime.h"
#include "intro-picture.h"

static int save_frame(const char *path) {
    return emit_intro_frame(path, rd32(argument + 20), palette);
}

static int load_intro_code(const char *path) {
    static const unsigned char expected_header[] = {
        0, 0, 3, 0xf3, 0, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0,
        0, 0, 0, 1, 0, 0, 5, 0x29, 0x40, 0, 0x4f, 0xc9, 0, 0, 3, 0xe9,
        0, 0, 5, 0x29
    };
    unsigned char header[sizeof expected_header];
    FILE *file = fopen(path, "rb");
    if (!file) {
        perror(path);
        return 0;
    }
    int valid = fread(header, 1, sizeof header, file) == sizeof header &&
                memcmp(header, expected_header, sizeof header) == 0 &&
                fread(MEM + 0x9e1b58, 1, 5284, file) == 5284;
    fclose(file);
    return valid;
}

/* Runs are serialized. Library vector stubs use this runtime's memory. */
int render_intro(const char *code_path, const char *resources_path,
                 const char *title_path, const char *credits_path) {
    memset(MEM, 0, sizeof MEM);
    memset(WRLOG, 0, sizeof WRLOG);
    memset(CREG, 0, sizeof CREG);
    memset(palette, 0, sizeof palette);
    libraries_opened = dma_writes = loaded_bytes = palette_writes = 0;
    owns_blitter = 0;
    BLITS = 0;
    BZERO = 1;
    RET_PC = NO_RET;
    if (!load_intro_code(code_path))
        return 1;
    data_path = resources_path;
    raven_path = credits_path;
    wr32(4, exec_base);
    wr32(argument + 20, bitmap_base);
    wr32(argument + 72, screen);
    wr32(argument + 84, viewport);
    M68 cpu = {0};
    cpu.a[0] = argument;
    cpu.a[7] = 0x9d0000;
    call_addr(&cpu, 0x9e1b58);
    if (data_file) {
        fclose(data_file);
        data_file = NULL;
    }
    printf("bcdfr bytes=%u palette writes=%u blits=%ld pc=%06x\n",
           loaded_bytes, palette_writes, BLITS, pc);
    return libraries_opened != 3 || dma_writes != 1 || loaded_bytes != 90560 ||
           palette_writes != 48 || BLITS != 96 || owns_blitter || !save_frame(title_path);
}

#ifndef INTRO_LIBRARY
int main(int argc, char **argv) {
    if (argc != 5) {
        fprintf(stderr, "Usage: %s bcdfq bcdfr title.ppm credits.ppm\n", argv[0]);
        return 2;
    }
    int result = render_intro(argv[1], argv[2], argv[3], argv[4]);
#ifdef INTRO_WINDOW
    if (!result)
        return show_intro_window(argv[3]);
#endif
    return result;
}
#endif
