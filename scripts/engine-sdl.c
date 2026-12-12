/* SDL2 frontend for the translated engine.
 *
 * Shows in a window the frame the engine draws: reads the 6 bitplanes and the
 * palette from guest memory (EHB), converts them to a texture and presents it.
 * Everything that touches the system (window, keyboard, files) goes through SDL; the
 * translated engine knows nothing about macOS. The same code builds on Windows and
 * Linux.
 *
 *   engine-sdl RAM.bin SLOW.bin [--screenshot FILE.bmp] [--turn N]
 *
 * Mouse: click on the panel boxes as in the game. Keys: up/down move forward and back,
 * left/right turn, A and D sidestep, R redraws, Esc quits. With --screenshot one frame is drawn, saved, and the program exits.
 *
 * Game loop: the frontend posts input events to the game's queue ($077024) and runs
 * the dispatcher ($0647d8) while it waits for a new event; the VBL handler ($075a28) runs at
 * an emulated 50 Hz inside the translated code. With --click X,Y a click can be tried without a window.
 * Still missing: files (library stubs), audio and the timed tasks outside the steps.
 */
#include <SDL.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <dirent.h>
/* Minimal emulation of the 50 Hz interrupt: every VBL_TICKS translated instructions it raises the flag
 * "a vblank has passed" ($1300,a5) and increments the frame counter (1302,a5), which is
 * what the game waits for in its wait loops. The full VBL tasks ($075a28) do not run
 * yet. A maximum-time watchdog stops real hangs and reports where they are. */
#define A4 0x9e9c06u          /* base of the C data (lea $9e9c06,a4 at $07f298) */
#define A5 0x9ebb70u          /* assembly variables (read at $077a9e) */
#define VBL_TICKS 14000u
#define WATCHDOG_TICKS 400000000u
static uint32_t tick_count, last_pc;
#include <setjmp.h>
static jmp_buf step_jb;
static int stepping;
static uint32_t vbl_frames, step_until;
#define STEP_FRAMES 30u   /* a step lasts at least 30 frames (0.6 s): commands wait for the game's timers */
static void vbl_tick(uint32_t pc);
static void trace_pc(uint32_t pc);
#define COV_TICK(pc) vbl_tick(pc)
#define HW_HOOK
#define CIA_HOOK
#include "engine.c"
/* Input devices. The game reads the mouse from JOY0DAT (8-bit X and Y counters), the left
 * button from CIA-A PRA bit 6, the right one from POTGOR bit 10 and the keyboard from the serial port of
 * CIA-A (SDR + ICR bit 3). This is the state that the frontend fills in from SDL events. */
static int mouse_x8, mouse_y8, button_left, button_right;
static uint8_t key_queue[64];
static unsigned key_head, key_tail;
static uint8_t key_sdr;
static int key_ready;

static void key_post(int raw_code, int released) {
    if ((key_head - key_tail) >= sizeof key_queue) return;
    key_queue[key_head++ % sizeof key_queue] = (uint8_t)(raw_code | (released ? 0x80 : 0));
}

static uint16_t intreq;   /* INTREQ: pending interrupt requests (the VBL raises bit 5) */
int hw_read_hook(uint32_t off, uint32_t *v) {
    switch (off) {
    case 0x01e: *v = intreq; return 1;                                                  /* INTREQR */
    case 0x00a: *v = ((uint32_t)(mouse_y8 & 0xff) << 8) | (mouse_x8 & 0xff); return 1;   /* JOY0DAT */
    case 0x016: *v = button_right ? 0xfbffu : 0xffffu; return 1;                          /* POTGOR: bit 10 = right button */
    case 0x004: *v = 0; return 1;                                                         /* VPOSR */
    case 0x006: *v = (uint32_t)((tick_count / 40) & 0xff) << 8; return 1;                 /* VHPOSR: advancing raster */
    }
    return 0;
}
/* Paula: four DMA audio channels. The game writes the address (LC), length in words (LEN),
 * period (PER) and volume (VOL) of each channel and turns DMA on in DMACON. When DMA is turned on, Paula
 * copies LC and LEN into its counters; when the sample ends it reloads them from the registers, which in the
 * meantime the game may have changed (so a sound plays once and then the channel
 * repeats a silent buffer). Channels 0 and 3 on the left, 1 and 2 on the right, as on the Amiga. */
#define PAULA_CLOCK 3546895.0   /* PAL */
#define AUDIO_RATE 44100
typedef struct { uint32_t lc, ptr, left; uint16_t len, per, vol; double phase; int active; } Channel;
static Channel channel[4];
static uint16_t dmacon_shadow;
static SDL_AudioDeviceID audio_device;

static void audio_lock(void) { if (audio_device) SDL_LockAudioDevice(audio_device); }
static void audio_unlock(void) { if (audio_device) SDL_UnlockAudioDevice(audio_device); }

static void channel_start(Channel *c) {
    c->ptr = c->lc;
    c->left = (c->len ? c->len : 65536u) * 2u;
    c->phase = 0;
    c->active = 1;
    if (getenv("BC_TRACE")) fprintf(stderr, "[paula] channel started: address %06x, %u words, period %u, volume %u\n", (unsigned)c->lc, (unsigned)c->len, (unsigned)c->per, (unsigned)c->vol);
}

void hw_write_hook(uint32_t off, uint32_t v) {
    if (off == 0x09c) { if (v & 0x8000) intreq |= v & 0x7fff; else intreq &= ~v; }   /* INTREQ */
    if (off >= 0x0a0 && off < 0x0e0) {
        audio_lock();
        Channel *c = &channel[(off - 0x0a0) >> 4];
        switch ((off - 0x0a0) & 15) {
        case 0: c->lc = (c->lc & 0xffffu) | ((v & 0x1fu) << 16); break;
        case 2: c->lc = (c->lc & 0xffff0000u) | (v & 0xfffeu); break;
        case 4: c->len = (uint16_t)v; break;
        case 6: c->per = (uint16_t)v; break;
        case 8: c->vol = (uint16_t)((v & 0x7f) > 64 ? 64 : (v & 0x7f)); break;
        }
        audio_unlock();
    } else if (off == 0x096) {
        audio_lock();
        if (v & 0x8000) dmacon_shadow |= v & 0x7fff; else dmacon_shadow &= ~v;
        for (int n = 0; n < 4; n++) {
            int on = (dmacon_shadow & 0x200) && (dmacon_shadow & (1u << n));
            if (on && !channel[n].active) channel_start(&channel[n]);
            if (!on) channel[n].active = 0;
        }
        audio_unlock();
    }
}

/* Mixes "frames" 16-bit stereo samples. */
static void mix_audio(int16_t *out, int frames) {
    for (int i = 0; i < frames; i++) {
        int left = 0, right = 0;
        for (int n = 0; n < 4; n++) {
            Channel *c = &channel[n];
            if (!c->active || c->per == 0) continue;
            int sample = (int8_t)MEM[c->ptr & (MEMSZ - 1)] * c->vol;   /* from -8192 to 8128 */
            if (n == 0 || n == 3) left += sample; else right += sample;
            c->phase += PAULA_CLOCK / (c->per < 124 ? 124 : c->per) / AUDIO_RATE;
            while (c->phase >= 1.0) {
                c->phase -= 1.0;
                c->ptr++;
                if (--c->left == 0) { c->ptr = c->lc; c->left = (c->len ? c->len : 65536u) * 2u; }
            }
        }
        out[2 * i] = (int16_t)(left * 2);
        out[2 * i + 1] = (int16_t)(right * 2);
    }
}
static void audio_callback(void *userdata, Uint8 *stream, int bytes) {
    (void)userdata;
    mix_audio((int16_t *)stream, bytes / 4);
}

/* Recording to a WAV file for windowless tests (--wav FILE). */
static const char *wav_path;
static int16_t *wav_samples;
static size_t wav_frames, wav_capacity;
static void wav_capture(unsigned game_frames) {
    size_t n = (size_t)game_frames * (AUDIO_RATE / 50);
    if (wav_frames + n > wav_capacity) {
        wav_capacity = (wav_frames + n) * 2;
        wav_samples = realloc(wav_samples, wav_capacity * 4);
    }
    mix_audio(wav_samples + 2 * wav_frames, (int)n);
    wav_frames += n;
}
static void wav_write(void) {
    FILE *f = fopen(wav_path, "wb");
    if (!f) return;
    uint32_t data = (uint32_t)(wav_frames * 4), rate = AUDIO_RATE, byte_rate = AUDIO_RATE * 4, riff = 36 + data;
    uint16_t pcm = 1, ch = 2, align = 4, bits = 16;
    uint32_t fmt = 16;
    fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(&fmt, 4, 1, f);
    fwrite(&pcm, 2, 1, f); fwrite(&ch, 2, 1, f); fwrite(&rate, 4, 1, f); fwrite(&byte_rate, 4, 1, f);
    fwrite(&align, 2, 1, f); fwrite(&bits, 2, 1, f); fwrite("data", 1, 4, f); fwrite(&data, 4, 1, f);
    fwrite(wav_samples, 4, wav_frames, f);
    fclose(f);
}

uint8_t cia_read_hook(uint32_t a) {
    unsigned reg = (a >> 8) & 15;
    if (a & 1) {                                   /* CIA-A, odd bytes */
        switch (reg) {
        case 0: return button_left ? 0xbf : 0xff;  /* PRA: bit 6 = left button (0 = pressed) */
        case 12: return key_sdr;                   /* SDR: the code, inverted and rotated as on the hardware */
        case 13: if (!key_ready && key_head != key_tail) {   /* ICR: bit 3 = a byte arrived from the keyboard */
                     uint8_t c = key_queue[key_tail++ % sizeof key_queue];
                     key_sdr = (uint8_t)~((c << 1) | (c >> 7));
                     key_ready = 1;
                 }
                 if (key_ready) { key_ready = 0; return 0x88; }
                 return 0;
        }
    }
    return 0;
}
void cia_write_hook(uint32_t a, uint8_t v) { (void)a; (void)v; }

/* AmigaOS library calls: the engine makes them with jsr (-N,a6); a6 identifies the library. */
#define EXEC_BASE      0x9d5276u
#define DOS_BASE       0x9d9cc0u
#define INTUITION_BASE 0x9d8d24u
#define GRAPHICS_BASE  0x9d6e1eu
static const char *lib_name(uint32_t a6) {
    return a6 == EXEC_BASE ? "exec" : a6 == DOS_BASE ? "dos" : a6 == INTUITION_BASE ? "intuition" :
           a6 == GRAPHICS_BASE ? "graphics" : "?";
}
/* GAMEDISK1: volume and saves. Reads look first in the saves folder and then in
 * the game data folder; writes always go to the saves. Names are matched
 * case-insensitively, as on an Amiga disk. */
static char data_dir[1024] = "inputs/BlackCrypt/data";
static char save_dir[1024] = "";
#define MAX_FILES 32
static FILE *files[MAX_FILES];
static uint32_t heap_next = 0xe0000u, heap_end = 0xff000u;   /* free chip RAM area in the checkpoint */

static void guest_string(uint32_t a, char *out, size_t size) {
    size_t i = 0;
    while (i + 1 < size && (out[i] = (char)rd8(a + i)) != 0) i++;
    out[i] = 0;
}

/* Looks for "name" inside "dir" ignoring case; writes the path found to out. */
static int find_ci(const char *dir, const char *name, char *out, size_t size) {
    char path[1024];
    snprintf(path, sizeof path, "%s", dir);
    const char *part = name;
    while (*part) {
        char comp[256];
        size_t n = 0;
        while (part[n] && part[n] != '/') n++;
        snprintf(comp, sizeof comp, "%.*s", (int)n, part);
        DIR *d = opendir(path);
        if (!d) return 0;
        struct dirent *e;
        int found = 0;
        while ((e = readdir(d)) != NULL)
            if (!strcasecmp(e->d_name, comp)) { size_t l = strlen(path); snprintf(path + l, sizeof path - l, "/%s", e->d_name); found = 1; break; }
        closedir(d);
        if (!found) return 0;
        part += n;
        if (*part == '/') part++;
    }
    snprintf(out, size, "%s", path);
    return 1;
}

static const char *strip_volume(const char *name) {
    const char *colon = strchr(name, ':');
    return colon ? colon + 1 : name;
}

static int resolve(const char *guest_name, int for_write, char *out, size_t size) {
    const char *name = strip_volume(guest_name);
    if (for_write) {
        snprintf(out, size, "%s/%s", save_dir, name);
        return 1;
    }
    if (save_dir[0] && find_ci(save_dir, name, out, size)) return 1;
    return find_ci(data_dir, name, out, size);
}

static int io_error;

static uint32_t file_open(const char *guest_name, uint32_t mode) {
    char path[1024];
    int writing = mode == 1006 || mode == 1004;
    if (!resolve(guest_name, writing, path, sizeof path)) { io_error = 205; return 0; }
    FILE *f = fopen(path, mode == 1006 ? "wb" : mode == 1004 ? "r+b" : "rb");
    if (!f && mode == 1004) f = fopen(path, "w+b");
    if (!f) { io_error = 205; return 0; }
    for (int i = 0; i < MAX_FILES; i++)
        if (!files[i]) { files[i] = f; return 0x100u + 4u * (uint32_t)i; }
    fclose(f);
    return 0;
}
static FILE *file_at(uint32_t handle) {
    uint32_t i = (handle - 0x100u) / 4u;
    return handle >= 0x100u && i < MAX_FILES ? files[i] : NULL;
}

static int notable_call;   /* set to 1 by an Open or an unhandled call: used by --explore */
/* exec lists in guest memory: node = next (0), previous (4); header = head,
 * tail (always 0), last. */
static void list_add_tail(uint32_t list, uint32_t node) {
    uint32_t last = rd32(list + 8);
    wr32(node, list + 4);
    wr32(node + 4, last);
    wr32(last, node);
    wr32(list + 8, node);
}
static void list_remove(uint32_t node) {
    uint32_t next = rd32(node), prev = rd32(node + 4);
    wr32(prev, next);
    wr32(next + 4, prev);
}

/* The parent process (main executable, port BCMain) does the screen work for the engine: printing the
 * panel texts and so on. Here there is a minimal stand-in: it records the command, answers 6 (done) and
 * puts the message back on the reply port. It draws nothing. */
static void server_message(uint32_t msg) {
    uint32_t code = rd16(msg + 20);
    if (getenv("BC_TRACE")) {
        char text[96] = "";
        uint32_t str = rd32(msg + 24);
        if (str >= 0x1000 && str < MEMSZ && code == 10) guest_string(str, text, sizeof text);
        fprintf(stderr, "[parent] command %u, word %u, pointer %06x \"%s\"\n", (unsigned)code, rd16(msg + 22), (unsigned)str, text);
    }
    wr16(msg + 20, 6);
    uint32_t reply = rd32(msg + 14);
    if (reply) list_add_tail(reply + 20, msg);
}

void amiga_call(M68 *m, int n) {
    uint32_t a6 = m->a[6];
    if ((a6 == DOS_BASE && n == 30) || a6 != DOS_BASE) notable_call = 1;
    char name[512];
    if (a6 == DOS_BASE) {
        switch (n) {
        case 30:                                   /* Open(name=d1, mode=d2) */
            guest_string(m->d[1], name, sizeof name);
            m->d[0] = file_open(name, m->d[2]);
            if (getenv("BC_TRACE")) fprintf(stderr, "[dos] Open(\"%s\", %u) -> %x\n", name, (unsigned)m->d[2], (unsigned)m->d[0]);
            return;
        case 36: {                                 /* Close(fh=d1) */
            FILE *f = file_at(m->d[1]);
            if (f) { fclose(f); files[(m->d[1] - 0x100u) / 4u] = NULL; }
            m->d[0] = 1;
            return;
        }
        case 42: {                                 /* Read(fh=d1, buf=d2, len=d3) */
            FILE *f = file_at(m->d[1]);
            uint32_t got = 0;
            if (f) {
                uint8_t chunk[4096];
                while (got < m->d[3]) {
                    size_t want = m->d[3] - got < sizeof chunk ? m->d[3] - got : sizeof chunk;
                    size_t r = fread(chunk, 1, want, f);
                    for (size_t i = 0; i < r; i++) wr8(m->d[2] + got + i, chunk[i]);
                    got += (uint32_t)r;
                    if (r < want) break;
                }
            }
            m->d[0] = f ? got : (uint32_t)-1;
            return;
        }
        case 48: {                                 /* Write(fh=d1, buf=d2, len=d3) */
            FILE *f = file_at(m->d[1]);
            uint32_t put = 0;
            if (f)
                for (; put < m->d[3]; put++) fputc((int)rd8(m->d[2] + put), f);
            m->d[0] = f ? put : (uint32_t)-1;
            return;
        }
        case 66: {                                 /* Seek(fh=d1, pos=d2, mode=d3: -1 start, 0 current, 1 end) */
            FILE *f = file_at(m->d[1]);
            if (!f) { m->d[0] = (uint32_t)-1; return; }
            long old = ftell(f);
            fseek(f, (long)(int32_t)m->d[2], (int32_t)m->d[3] < 0 ? SEEK_SET : m->d[3] == 0 ? SEEK_CUR : SEEK_END);
            m->d[0] = (uint32_t)old;
            return;
        }
        case 84: {                                 /* Lock(name=d1, mode=d2): succeeds if the file or directory exists */
            char path[1024];
            guest_string(m->d[1], name, sizeof name);
            m->d[0] = (!*strip_volume(name) || resolve(name, 0, path, sizeof path)) ? 0x80u : 0;
            if (!m->d[0]) io_error = 205;
            return;
        }
        case 90: case 96: m->d[0] = m->d[1]; return;   /* UnLock, DupLock */
        case 126: m->d[0] = 0; return;                  /* CurrentDir */
        case 132: m->d[0] = (uint32_t)io_error; return; /* IoErr */
        case 198: m->d[0] = 0; return;                  /* Delay: time is driven by the VBL */
        }
    } else if (a6 == EXEC_BASE) {
        switch (n) {
        case 198: {                                /* AllocMem(size=d0, flags=d1): from the free area, zeroed */
            uint32_t size = (m->d[0] + 7u) & ~7u;
            if (heap_next + size > heap_end) { m->d[0] = 0; return; }
            for (uint32_t i = 0; i < size; i++) wr8(heap_next + i, 0);
            m->d[0] = heap_next;
            heap_next += size;
            return;
        }
        case 210: return;                           /* FreeMem: nothing is given back */
        case 408: case 552: {                       /* OldOpenLibrary / OpenLibrary(name=a1) */
            guest_string(m->a[1], name, sizeof name);
            m->d[0] = !strcmp(name, "dos.library") ? DOS_BASE : !strcmp(name, "intuition.library") ? INTUITION_BASE :
                      !strcmp(name, "graphics.library") ? GRAPHICS_BASE : 0;
            return;
        }
        case 414: return;                           /* CloseLibrary */
        case 366: {                                 /* PutMsg(port=a0, msg=a1) */
            if (m->a[0] == rd32(A4 + 7764)) { server_message(m->a[1]); return; }   /* to the parent */
            list_add_tail(m->a[0] + 20, m->a[1]);
            return;
        }
        case 372: {                                 /* GetMsg(port=a0): first message or 0 */
            uint32_t first = rd32(m->a[0] + 20);
            if (rd32(first) == 0) { m->d[0] = 0; return; }   /* empty list */
            list_remove(first);
            m->d[0] = first;
            return;
        }
        case 378: {                                 /* ReplyMsg(msg=a1) */
            uint32_t reply = rd32(m->a[1] + 14);
            if (reply) list_add_tail(reply + 20, m->a[1]);
            return;
        }
        case 384: {                                 /* WaitPort(port=a0): without a real parent there is nothing to wait for */
            uint32_t first = rd32(m->a[0] + 20);
            if (rd32(first) == 0) { fprintf(stderr, "WaitPort on an empty port (%06x): nobody would answer\n", (unsigned)m->a[0]); exit(7); }
            m->d[0] = first;
            return;
        }
        }
    }
    fprintf(stderr, "[library] %s -%d not handled (d0=%x d1=%x d2=%x d3=%x a0=%x a1=%x)\n", lib_name(a6), n,
            (unsigned)m->d[0], (unsigned)m->d[1], (unsigned)m->d[2], (unsigned)m->d[3], (unsigned)m->a[0], (unsigned)m->a[1]);
    m->d[0] = 0;
}

/* Runs the level 3 handler ($075a28) as the CPU would: own stack with an exception
 * frame (SR, PC) that the final rte pops. The game masks it with INTENA. */
static void run_vbl(void) {
    M68 h;
    memset(&h, 0, sizeof h);
    h.a[7] = 0x9f2100u - 6;
    h.srhi = 0x2000;
    wr16(h.a[7], 0);
    wr32(h.a[7] + 2, 0x7fff0u);
    f_075a28(&h);
}
static int in_irq;
static void trace_pc(uint32_t pc) {
    static int n[4]; int k = pc == 0x75ff0u ? 0 : pc == 0x7ddeeu ? 1 : pc == 0x76028u ? 2 : 3;
    if (getenv("BC_TRACE") && n[k]++ < 3) fprintf(stderr, "[task] pc=%06x channel states: %02x %02x %02x %02x\n", (unsigned)pc, rd8(0x76080), rd8(0x76081), rd8(0x76082), rd8(0x76083));
}
static void vbl_tick(uint32_t pc) {
    last_pc = pc;
    if (pc == 0x75ff0u || pc == 0x7ddeeu || pc == 0x76028u || pc == 0x76062u) trace_pc(pc);
    /* $076e50: the game is waiting for an event and the queue is empty: the step is over. */
    if (stepping && pc == 0x76e50u && vbl_frames >= step_until && rd16(0x9ebb70u + 326) == 0) longjmp(step_jb, 1);
    if (tick_count % VBL_TICKS == VBL_TICKS - 1) intreq |= 0x0020;   /* the frame is over: VERTB pending */
    if (++tick_count % VBL_TICKS == 0 && !in_irq && (hw_read(0x01c) & 0x4020) == 0x4020) {
        in_irq = 1; run_vbl(); in_irq = 0; vbl_frames++;
    }
    if (tick_count == WATCHDOG_TICKS) { fprintf(stderr, "stuck near pc=%06x\n", (unsigned)pc); exit(6); }
}

#define COPPER 0x56ee4u       /* active copper list in the checkpoint (see check-ehb.py) */
#define SCREEN_W 320
#define SCREEN_H 200
#define PLANE_BYTES 40

/* Palette from the copper list's COLORxx registers (the first write wins). */
static void read_palette(uint32_t rgb[32]) {
    uint32_t seen = 0;
    for (uint32_t pc = COPPER; pc + 4 <= MEMSZ; pc += 4) {
        uint32_t first = (MEM[pc] << 8) | MEM[pc + 1], second = (MEM[pc + 2] << 8) | MEM[pc + 3];
        if (first == 0xffff && second == 0xfffe) break;
        if (first & 1 || first < 0x180 || first > 0x1be) continue;
        int n = (int)(first - 0x180) / 2;
        if (seen & (1u << n)) continue;
        seen |= 1u << n;
        rgb[n] = (((second >> 8) & 15) * 17u << 16) | (((second >> 4) & 15) * 17u << 8) | ((second & 15) * 17u);
    }
}

/* From the draw buffer (table at (1124,a5)) to 0xAARRGGBB pixels, with EHB. */
/* 0: the buffer being drawn into (view only); 1: the visible one (after the game's buffer swaps). */
static int show_visible;
static void render(uint32_t *pixels, const uint32_t palette[32]) {
    uint32_t table = rd32(A5 + (show_visible ? 1128 : 1124)), plane[6];
    for (int p = 0; p < 6; p++) plane[p] = rd32(table + 4 * p);
    for (int y = 0; y < SCREEN_H; y++)
        for (int x = 0; x < SCREEN_W; x++) {
            int index = 0;
            for (int p = 0; p < 6; p++)
                index |= ((MEM[plane[p] + y * PLANE_BYTES + (x >> 3)] >> (7 - (x & 7))) & 1) << p;
            uint32_t color = palette[index & 31];
            if (index & 32)   /* half-bright: PUAE halves the 8-bit value */
                color = (((color >> 16 & 255) >> 1) << 16) | (((color >> 8 & 255) >> 1) << 8) | ((color & 255) >> 1);
            pixels[y * SCREEN_W + x] = 0xff000000u | color;
        }
}

/* Calls the routine that draws the view, as the game would. */
static void draw_view(void) {
    M68 m;
    memset(&m, 0, sizeof m);
    m.a[4] = A4;
    m.a[7] = 0x9f4f00u;
    m.a[7] -= 2; wr16(m.a[7], 1);   /* argument: redraw */
    push32(&m, 0x7fff0u);           /* dummy return address */
    f_059e46(&m);
}

/* Queues an input event as the VBL tasks do: $077024, d0 = type, d1 = code. */
static void post_event(int type, int code, int x, int y) {
    M68 m;
    memset(&m, 0, sizeof m);
    m.a[4] = A4;
    m.a[5] = A5;
    m.a[7] = 0x9f4f00u;
    wr16(A5 + 266, x);
    wr16(A5 + 268, y);
    m.d[0] = type;
    m.d[1] = code;
    push32(&m, 0x7fff0u);
    f_077024(&m);
}

/* One turn of the event dispatcher ($0647d8): reads an event and executes it. */
static void game_step(unsigned frames) {
    M68 m;
    memset(&m, 0, sizeof m);
    m.a[4] = A4;
    m.a[7] = 0x9f4f00u;
    push32(&m, 0x7fff0u);
    unsigned frames_before = vbl_frames;
    step_until = vbl_frames + frames;
    if (setjmp(step_jb) == 0) { stepping = 1; f_0647d8(&m); }
    stepping = 0;
    if (wav_path) wav_capture(vbl_frames - frames_before);
}

/* Left click in screen coordinates: finds the box (table at 344,a5) and posts the event. */
static int click(int x, int y) {
    for (uint32_t t = A5 + 344; (int16_t)rd16(t) >= 0; t += 10) {
        if (!(rd8(t + 9) & 0x20)) continue;
        if (x < (int16_t)rd16(t) || y < (int16_t)rd16(t + 2) || x > (int16_t)rd16(t + 4) || y > (int16_t)rd16(t + 6)) continue;
        post_event(2, (int8_t)rd8(t + 8), x, y);
        return 1;
    }
    return 0;
}

/* Test of the dos layer: writes, reads back, seeks and compares with a data file. */
static int selftest(void) {
    const uint32_t scratch = 0xff800u;
    M68 m;
    int fails = 0;
#define NAME(str) do { for (size_t i_ = 0; i_ <= strlen(str); i_++) wr8(scratch + i_, (uint8_t)(str)[i_]); } while (0)
#define CALL(base, n, d1, d2, d3) do { memset(&m, 0, sizeof m); m.a[6] = (base); m.d[1] = (d1); m.d[2] = (d2); m.d[3] = (d3); amiga_call(&m, (n)); } while (0)
#define CHECK(cond, what) do { if (!(cond)) { fprintf(stderr, "FAILED: %s\n", what); fails++; } else fprintf(stderr, "ok: %s\n", what); } while (0)
    NAME("GAMEDISK1:Prova.DAT");
    CALL(DOS_BASE, 30, scratch, 1006, 0); uint32_t fh = m.d[0];
    CHECK(fh != 0, "Open(NEWFILE)");
    for (int i = 0; i < 16; i++) wr8(scratch + 0x100 + i, (uint8_t)(i * 7));
    CALL(DOS_BASE, 48, fh, scratch + 0x100, 16);
    CHECK(m.d[0] == 16, "Write 16 bytes");
    CALL(DOS_BASE, 36, fh, 0, 0);
    NAME("prova.dat");   /* lowercase: it must still be found */
    CALL(DOS_BASE, 30, scratch, 1005, 0); fh = m.d[0];
    CHECK(fh != 0, "Open(OLDFILE) ignoring case");
    CALL(DOS_BASE, 66, fh, 4, (uint32_t)-1);
    CALL(DOS_BASE, 42, fh, scratch + 0x200, 8);
    CHECK(m.d[0] == 8 && rd8(scratch + 0x200) == 28 && rd8(scratch + 0x207) == 77, "Seek + Read after the write");
    CALL(DOS_BASE, 36, fh, 0, 0);
    NAME("GAMEDISK1:bcdfa");
    CALL(DOS_BASE, 30, scratch, 1005, 0); fh = m.d[0];
    CHECK(fh != 0, "Open of a data file");
    CALL(DOS_BASE, 42, fh, scratch + 0x300, 4);
    char path[1024]; snprintf(path, sizeof path, "%s/bcdfa", data_dir);
    FILE *host = fopen(path, "rb"); uint8_t head[4] = {0}; if (host) { if (fread(head, 1, 4, host) != 4) head[0] = 0xff; fclose(host); }
    CHECK(m.d[0] == 4 && rd8(scratch + 0x300) == head[0] && rd8(scratch + 0x303) == head[3], "Read matches the file on disk");
    CALL(DOS_BASE, 36, fh, 0, 0);
    NAME("GAMEDISK1:nonesiste");
    CALL(DOS_BASE, 30, scratch, 1005, 0);
    CHECK(m.d[0] == 0, "Open of a nonexistent file fails");
    CALL(DOS_BASE, 132, 0, 0, 0);
    CHECK(m.d[0] == 205, "IoErr reports object not found (205)");
    return fails;
}

/* Exploration: depth-first visit of the states (x, y, direction) using the panel commands; it
 * stops at the first action that opens a file or makes an unhandled call (usually a staircase).
 * Each recursion level keeps a memory snapshot, so the depth is limited. */
#define EXPLORE_DEPTH 90
#define EXPLORE_FRAMES 20u
typedef struct { uint8_t *mem, *slow; uint16_t creg[0x100]; uint32_t frames; } Snapshot;
static void snap_save(Snapshot *s) {
    memcpy(s->mem, MEM, MEMSZ); memcpy(s->slow, SLOW, SLOWSZ); memcpy(s->creg, CREG, sizeof CREG); s->frames = vbl_frames;
}
static void snap_load(const Snapshot *s) {
    memcpy(MEM, s->mem, MEMSZ); memcpy(SLOW, s->slow, SLOWSZ); memcpy(CREG, s->creg, sizeof CREG);
}
static uint8_t visited[64][64][4];
static int explore_path[EXPLORE_DEPTH * 3], explore_len, explore_states;
static const char *action_name[3] = { "forward", "turn left", "turn right" };
static const int action_code[3] = { 2, 5, 6 };
static int explore_from(int depth) {
    Snapshot snap = { malloc(MEMSZ), malloc(SLOWSZ), {0}, 0 };
    snap_save(&snap);
    int found = 0;
    for (int a = 0; a < 3 && !found; a++) {
        snap_load(&snap);
        notable_call = 0;
        post_event(2, action_code[a], 0, 0);
        game_step(EXPLORE_FRAMES);
        explore_path[explore_len++] = a;
        if (notable_call) {
            fprintf(stderr, "found after %d actions, party x=%u y=%u direction=%u:\n", explore_len, rd16(A4 + 5954), rd16(A4 + 5952), rd16(A4 + 5956));
            for (int i = 0; i < explore_len; i++) fprintf(stderr, "  %s\n", action_name[explore_path[i]]);
            found = 1;
        } else {
            unsigned x = rd16(A4 + 5954) & 63, y = rd16(A4 + 5952) & 63, d = rd16(A4 + 5956) & 3;
            if (!visited[x][y][d] && depth + 1 < EXPLORE_DEPTH) {
                visited[x][y][d] = 1;
                explore_states++;
                found = explore_from(depth + 1);
            }
        }
        if (!found) explore_len--;
    }
    free(snap.mem); free(snap.slow);
    return found;
}
/* Probe: for every map cell that contains an object with a destination level (object byte 7
 * non-zero) try to enter it from each direction, starting from the adjacent cell. */
static int probe(void) {
    Snapshot snap = { malloc(MEMSZ), malloc(SLOWSZ), {0}, 0 };
    snap_save(&snap);
    static const int dx[4] = { 0, 1, 0, -1 }, dy[4] = { 1, 0, -1, 0 };   /* direction 0 south (y+1), 1 east (x+1), 2 north, 3 west */
    int found = 0, tried = 0;
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            uint32_t obj = rd32(0x9e643cu + 4u * (y * 64 + x)) & 0xfff;
            if (!obj || !rd8(0x9e2d8cu + 20u * obj + 7)) continue;
            for (int d = 0; d < 4; d++) {
                int px = x - dx[d], py = y - dy[d];
                if (px < 0 || py < 0 || px > 63 || py > 63) continue;
                snap_load(&snap);
                wr16(A4 + 5954, px); wr16(A4 + 5952, py); wr16(A4 + 5956, d);
                notable_call = 0; tried++;
                post_event(2, 2, 0, 0);
                game_step(EXPLORE_FRAMES);
                if (getenv("BC_TRACE")) fprintf(stderr, "from %d,%d dir %d towards %d,%d: now x=%u y=%u\n", px, py, d, x, y, rd16(A4 + 5954), rd16(A4 + 5952));
                if (notable_call) {
                    fprintf(stderr, "library call when entering x=%d y=%d (object %u, type %u, byte7 %u) from x=%d y=%d direction %d\n",
                            x, y, (unsigned)obj, rd8(0x9e2d8cu + 20u * obj + 5), rd8(0x9e2d8cu + 20u * obj + 7), px, py, d);
                    found++;
                }
            }
        }
    fprintf(stderr, "probe: %d attempts, %d with library calls\n", tried, found);
    free(snap.mem); free(snap.slow);
    return found;
}

/* Tries to enter a specific cell from each direction (x, y of the staircase). */
static int enter_cell(int x, int y) {
    Snapshot snap = { malloc(MEMSZ), malloc(SLOWSZ), {0}, 0 };
    snap_save(&snap);
    static const int dx[4] = { 0, 1, 0, -1 }, dy[4] = { 1, 0, -1, 0 };
    int found = 0;
    for (int d = 0; d < 4; d++) {
        snap_load(&snap);
        wr16(A4 + 5954, x - dx[d]); wr16(A4 + 5952, y - dy[d]); wr16(A4 + 5956, d);
        notable_call = 0;
        post_event(2, 2, 0, 0);
        game_step(120);
        fprintf(stderr, "from direction %d: now x=%u y=%u direction=%u, library calls: %s\n", d,
                rd16(A4 + 5954), rd16(A4 + 5952), rd16(A4 + 5956), notable_call ? "yes" : "no");
        found += notable_call;
    }
    free(snap.mem); free(snap.slow);
    return found;
}

/* Enters cell (x, y) from the south side and leaves the game in that state, for a screenshot. */
static uint32_t map_hash(void) {
    uint32_t h = 2166136261u;
    for (uint32_t i = 0; i < 64 * 64 * 4; i++) h = (h ^ rd8(0x9e643cu + i)) * 16777619u;
    return h;
}

static void go_cell(int x, int y) {
    uint32_t before = map_hash();
    wr16(A4 + 5954, x); wr16(A4 + 5952, y - 1); wr16(A4 + 5956, 0);
    post_event(2, 2, 0, 0);
    game_step(120);
    show_visible = 1;
    fprintf(stderr, "now x=%u y=%u direction=%u, map %s\n", rd16(A4 + 5954), rd16(A4 + 5952), rd16(A4 + 5956),
            map_hash() == before ? "unchanged" : "changed");
}

static int explore(void) {
    visited[rd16(A4 + 5954) & 63][rd16(A4 + 5952) & 63][rd16(A4 + 5956) & 3] = 1;
    int found = explore_from(0);
    for (int y = 0; y < 64; y++) {
        int any = 0; char row[65];
        for (int x = 0; x < 64; x++) { row[x] = (visited[x][y][0] || visited[x][y][1] || visited[x][y][2] || visited[x][y][3]) ? '#' : '.'; any |= row[x] == '#'; }
        row[64] = 0;
        if (any) fprintf(stderr, "y=%2d %s\n", y, row);
    }
    fprintf(stderr, "%s; states visited: %d\n", found ? "staircase found" : "no action opened a file", explore_states + 1);
    return found;
}

/* Sound test: calls the game's sound request ($07ddee: id, volume, channel). */
static void play_sound(int id, int volume, int chan) {
    M68 m;
    memset(&m, 0, sizeof m);
    m.a[4] = A4; m.a[5] = A5;
    m.a[7] = 0x9f4f00u;
    m.a[7] -= 2; wr16(m.a[7], chan);
    m.a[7] -= 2; wr16(m.a[7], volume);
    m.a[7] -= 2; wr16(m.a[7], id);
    push32(&m, 0x7fff0u);
    f_07ddee(&m);
}

static void turn(int delta) {
    uint32_t direction = (rd16(A4 + 5956) + delta) & 3;
    wr16(A4 + 5956, direction);
}

static int load(const char *path, uint8_t *dest, size_t size) {
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); return 0; }
    size_t n = fread(dest, 1, size, f);
    fclose(f);
    if (n != size) { fprintf(stderr, "%s: expected %zu bytes, read %zu\n", path, size, n); return 0; }
    return 1;
}

int main(int argc, char **argv) {
    int clicks[16][2], nclicks = 0, selftest_run = 0, explore_run = 0, go_run = 0, sound[4] = {0}, enter_xy[2] = {0};
    SDL_Keycode presses[16]; int npresses = 0, next_press = 0;
    const char *shot = NULL;
    int turns = 0;
    if (argc < 3) { fprintf(stderr, "usage: %s RAM.bin SLOW.bin [--screenshot F.bmp] [--turn N]\n", argv[0]); return 2; }
    for (int i = 3; i < argc; i++) {
        if (!strcmp(argv[i], "--screenshot") && i + 1 < argc) shot = argv[++i];
        else if (!strcmp(argv[i], "--click") && i + 1 < argc && nclicks < 16) { sscanf(argv[++i], "%d,%d", &clicks[nclicks][0], &clicks[nclicks][1]); nclicks++; }
        else if (!strcmp(argv[i], "--press") && i + 1 < argc) {   /* hands-free test: keys at 1 s intervals, e.g. right,up,up */
            for (char *t = strtok(argv[++i], ","); t && npresses < 16; t = strtok(NULL, ",")) presses[npresses++] = SDL_GetKeyFromName(t);
        }
        else if (!strcmp(argv[i], "--data") && i + 1 < argc) snprintf(data_dir, sizeof data_dir, "%s", argv[++i]);
        else if (!strcmp(argv[i], "--saves") && i + 1 < argc) snprintf(save_dir, sizeof save_dir, "%s", argv[++i]);
        else if (!strcmp(argv[i], "--selftest")) selftest_run = 1;
        else if (!strcmp(argv[i], "--sound") && i + 1 < argc) { sscanf(argv[++i], "%d,%d,%d", &sound[0], &sound[1], &sound[2]); sound[3] = 1; }
        else if (!strcmp(argv[i], "--wav") && i + 1 < argc) wav_path = argv[++i];
        else if (!strcmp(argv[i], "--explore")) explore_run = 1;
        else if (!strcmp(argv[i], "--probe")) explore_run = 2;
        else if (!strcmp(argv[i], "--enter") && i + 1 < argc) { sscanf(argv[++i], "%d,%d", &enter_xy[0], &enter_xy[1]); explore_run = 3; }
        else if (!strcmp(argv[i], "--go") && i + 1 < argc) { sscanf(argv[++i], "%d,%d", &enter_xy[0], &enter_xy[1]); go_run = 1; }
        else if (!strcmp(argv[i], "--turn") && i + 1 < argc) turns = atoi(argv[++i]);
    }
    if (!load(argv[1], MEM, MEMSZ) || !load(argv[2], SLOW, SLOWSZ)) return 2;

    if (!save_dir[0]) {   /* saves: SDL's per-user data folder (on every platform) */
        char *pref = SDL_GetPrefPath("BlackCrypt", "port");
        if (pref) { snprintf(save_dir, sizeof save_dir, "%s", pref); size_t l = strlen(save_dir); if (l && save_dir[l - 1] == '/') save_dir[l - 1] = 0; SDL_free(pref); }
    }
    if (selftest_run) return selftest() ? 1 : 0;
    if (SDL_Init(SDL_INIT_VIDEO) != 0) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
    SDL_Window *window = SDL_CreateWindow("Black Crypt", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                          960, 720, shot ? SDL_WINDOW_HIDDEN : SDL_WINDOW_RESIZABLE);
    SDL_Renderer *renderer = window ? SDL_CreateRenderer(window, -1, shot ? SDL_RENDERER_SOFTWARE : SDL_RENDERER_PRESENTVSYNC) : NULL;
    SDL_Texture *texture = renderer ? SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
                                                        SCREEN_W, SCREEN_H) : NULL;
    if (!texture) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
    SDL_RenderSetLogicalSize(renderer, SCREEN_W, SCREEN_H * 6 / 5);   /* pixels taller than wide, as on the original monitor */
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");

    uint32_t palette[32] = {0}, pixels[SCREEN_W * SCREEN_H];
    read_palette(palette);
    SDL_Rect picture = { 0, 0, SCREEN_W, SCREEN_H * 6 / 5 };

    if (!shot && !wav_path) {
        SDL_InitSubSystem(SDL_INIT_AUDIO);
        SDL_AudioSpec want = { .freq = AUDIO_RATE, .format = AUDIO_S16SYS, .channels = 2, .samples = 1024, .callback = audio_callback }, have;
        audio_device = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
        if (audio_device) SDL_PauseAudioDevice(audio_device, 0);
        else fprintf(stderr, "audio unavailable: %s\n", SDL_GetError());
    }
    hw_write(0x096, 0x83c0);   /* DMACON: DMAEN, bitplane, copper, blitter; the game turns the audio channels on */
    hw_write(0x09a, 0xc020);   /* INTENA: master + VERTB, as in the running game (the checkpoint does not carry the registers) */
    if (explore_run == 3) return enter_cell(enter_xy[0], enter_xy[1]) ? 0 : 1;
    if (explore_run == 2) return probe() ? 0 : 1;
    if (explore_run) return explore() ? 0 : 1;
    if (go_run) go_cell(enter_xy[0], enter_xy[1]);
    uint32_t clock_start = SDL_GetTicks() - 20 * vbl_frames;
    int running = 1, dirty = 1;
    if (sound[3]) { play_sound(sound[0], sound[1], sound[2]); game_step(100); }
    for (int i = 0; i < nclicks; i++) {
        if (!click(clicks[i][0], clicks[i][1])) { fprintf(stderr, "no box at %d,%d\n", clicks[i][0], clicks[i][1]); continue; }
        game_step(STEP_FRAMES);
        show_visible = 1;
        fprintf(stderr, "click %d,%d: step executed, party x=%u y=%u direction=%u\n", clicks[i][0], clicks[i][1], rd16(A4 + 5954), rd16(A4 + 5952), rd16(A4 + 5956));
        dirty = 1;
    }
    for (int i = 0; i < abs(turns); i++) turn(turns > 0 ? 1 : -1);
    if (turns) dirty = 1;
    while (running) {
        if (dirty) {
            draw_view();
            render(pixels, palette);
            SDL_UpdateTexture(texture, NULL, pixels, SCREEN_W * 4);
            dirty = 0;
        }
        SDL_RenderClear(renderer);
        SDL_RenderCopy(renderer, texture, NULL, &picture);
        if (shot) {
            int out_w, out_h;
            SDL_GetRendererOutputSize(renderer, &out_w, &out_h);   /* the whole window, not the logical size */
            SDL_Surface *surface = SDL_CreateRGBSurfaceWithFormat(0, out_w, out_h, 32, SDL_PIXELFORMAT_ARGB8888);
            SDL_RenderReadPixels(renderer, NULL, SDL_PIXELFORMAT_ARGB8888, surface->pixels, surface->pitch);
            int ok = SDL_SaveBMP(surface, shot) == 0;
            SDL_FreeSurface(surface);
            printf("%s %s\n", ok ? "saved" : "error on", shot);
            break;
        }
        SDL_RenderPresent(renderer);
        SDL_Event event;
        if (next_press < npresses && SDL_GetTicks() - clock_start > 1000u * (next_press + 1)) {
            SDL_Event key = { .key = { .type = SDL_KEYDOWN, .keysym = { .sym = presses[next_press++] } } };
            SDL_PushEvent(&key);
        }
        /* Time flows in real time: one frame (20 ms) at a time, even without input. */
        uint32_t target = (SDL_GetTicks() - clock_start) / 20;   /* frames that should have elapsed */
        if (vbl_frames < target) {
            unsigned due = target - vbl_frames;
            game_step(due > 5 ? 5 : due);            /* never faster than real time */
            show_visible = 1;
            dirty = 1;
        }
        if (SDL_WaitEventTimeout(&event, 5)) {
            if (event.type == SDL_QUIT) { fprintf(stderr, "exit: SDL_QUIT\n"); running = 0; }
            if (event.type == SDL_MOUSEBUTTONDOWN && event.button.button == SDL_BUTTON_LEFT) {
                int win_w, win_h;
                SDL_GetWindowSize(window, &win_w, &win_h);
                int gx = event.button.x * SCREEN_W / win_w;
                int gy = event.button.y * (SCREEN_H * 6 / 5) / win_h * 5 / 6;   /* remove the extra pixel height */
                if (click(gx, gy)) { game_step(1); show_visible = 1; dirty = 1; }
            }
            if (event.type == SDL_KEYDOWN && !event.key.repeat) {
                int code = 0;
                switch (event.key.keysym.sym) {
                case SDLK_ESCAPE: fprintf(stderr, "exit: key %s\n", SDL_GetKeyName(event.key.keysym.sym)); running = 0; break;
                case SDLK_UP:    code = 2; break;   /* forward */
                case SDLK_DOWN:  code = 1; break;   /* backward */
                case SDLK_LEFT:  code = 5; break;   /* turn left */
                case SDLK_RIGHT: code = 6; break;   /* turn right */
                case SDLK_a:     code = 3; break;   /* sidestep left */
                case SDLK_d:     code = 4; break;   /* sidestep right */
                case SDLK_r: dirty = 1; break;
                }
                if (code) { post_event(2, code, 0, 0); game_step(1); show_visible = 1; dirty = 1; }
            }
        }
    }
    if (wav_path) { wav_write(); fprintf(stderr, "audio written to %s (%zu samples)\n", wav_path, wav_frames); }
    fprintf(stderr, "frames emulated: %u, party x=%u y=%u direction=%u\n", (unsigned)vbl_frames, rd16(A4 + 5954), rd16(A4 + 5952), rd16(A4 + 5956));
    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
