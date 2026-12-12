/* Frontend SDL2 per il motore tradotto.
 *
 * Mostra in una finestra il frame che il motore disegna: legge i 6 bitplane e la
 * palette dalla memoria guest (EHB), li converte in una texture e la presenta.
 * Tutto ciò che tocca il sistema (finestra, tastiera, file) passa da SDL; il
 * motore tradotto non conosce macOS. Lo stesso codice si compila su Windows e
 * Linux.
 *
 *   engine-sdl RAM.bin SLOW.bin [--screenshot FILE.bmp] [--turn N]
 *
 * Mouse: click sui riquadri del pannello come nel gioco. Tasti: su/giù avanti e indietro,
 * sinistra/destra girano, A e D passi laterali, R ridisegna, Esc esce. Con --screenshot si disegna un frame, si salva e si esce.
 *
 * Ciclo di gioco: il frontend posta gli eventi di input nella coda del gioco ($077024) e fa girare
 * il dispatcher ($0647d8) finché aspetta un nuovo evento; l'handler del VBL ($075a28) gira a
 * 50 Hz emulati dentro il codice tradotto. Con --click X,Y si prova un click senza finestra.
 * Mancano ancora i file (stub di libreria), l'audio e i task a tempo fuori dai passi.
 */
#include <SDL.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <dirent.h>
/* Interrupt a 50 Hz emulato in modo minimo: ogni VBL_TICKS istruzioni tradotte alza il flag
 * "è passato un vblank" ($1300,a5) e incrementa il contatore di quadri (1302,a5), che è
 * ciò che il gioco aspetta nei cicli di attesa. I task completi del VBL ($075a28) non girano
 * ancora. Un controllo a tempo massimo ferma i blocchi veri e dice dove sono. */
#define A4 0x9e9c06u          /* base dei dati del C (lea $9e9c06,a4 a $07f298) */
#define A5 0x9ebb70u          /* variabili dell'assembly (letto da $077a9e) */
#define VBL_TICKS 14000u
#define WATCHDOG_TICKS 400000000u
static uint32_t tick_count, last_pc;
#include <setjmp.h>
static jmp_buf step_jb;
static int stepping;
static uint32_t vbl_frames, step_until;
#define STEP_FRAMES 30u   /* un passo dura almeno 30 quadri (0,6 s): i comandi aspettano i timer del gioco */
static void vbl_tick(uint32_t pc);
static void trace_pc(uint32_t pc);
#define COV_TICK(pc) vbl_tick(pc)
#define HW_HOOK
#define CIA_HOOK
#include "engine.c"
/* Periferiche d'ingresso. Il gioco legge il mouse da JOY0DAT (contatori X e Y a 8 bit), il tasto
 * sinistro da CIA-A PRA bit 6, il destro da POTGOR bit 10 e la tastiera dalla porta seriale di
 * CIA-A (SDR + ICR bit 3). Qui c'è lo stato che il frontend riempie con gli eventi di SDL. */
static int mouse_x8, mouse_y8, button_left, button_right;
static uint8_t key_queue[64];
static unsigned key_head, key_tail;
static uint8_t key_sdr;
static int key_ready;

static void key_post(int raw_code, int released) {
    if ((key_head - key_tail) >= sizeof key_queue) return;
    key_queue[key_head++ % sizeof key_queue] = (uint8_t)(raw_code | (released ? 0x80 : 0));
}

static uint16_t intreq;   /* INTREQ: richieste di interrupt in attesa (il VBL alza il bit 5) */
int hw_read_hook(uint32_t off, uint32_t *v) {
    switch (off) {
    case 0x01e: *v = intreq; return 1;                                                  /* INTREQR */
    case 0x00a: *v = ((uint32_t)(mouse_y8 & 0xff) << 8) | (mouse_x8 & 0xff); return 1;   /* JOY0DAT */
    case 0x016: *v = button_right ? 0xfbffu : 0xffffu; return 1;                          /* POTGOR: bit 10 = tasto destro */
    case 0x004: *v = 0; return 1;                                                         /* VPOSR */
    case 0x006: *v = (uint32_t)((tick_count / 40) & 0xff) << 8; return 1;                 /* VHPOSR: raster che avanza */
    }
    return 0;
}
/* Paula: quattro canali audio a DMA. Il gioco scrive indirizzo (LC), lunghezza in parole (LEN),
 * periodo (PER) e volume (VOL) di ogni canale e accende il DMA in DMACON. All'accensione Paula
 * copia LC e LEN nei suoi contatori; quando il campione finisce li ricarica dai registri, che nel
 * frattempo il gioco può avere cambiato (così un suono suona una volta e poi il canale
 * ripete un buffer silenzioso). Canali 0 e 3 a sinistra, 1 e 2 a destra, come sull'Amiga. */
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
    if (getenv("BC_TRACE")) fprintf(stderr, "[paula] canale avviato: indirizzo %06x, %u parole, periodo %u, volume %u\n", (unsigned)c->lc, (unsigned)c->len, (unsigned)c->per, (unsigned)c->vol);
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

/* Mescola "frames" campioni stereo a 16 bit. */
static void mix_audio(int16_t *out, int frames) {
    for (int i = 0; i < frames; i++) {
        int left = 0, right = 0;
        for (int n = 0; n < 4; n++) {
            Channel *c = &channel[n];
            if (!c->active || c->per == 0) continue;
            int sample = (int8_t)MEM[c->ptr & (MEMSZ - 1)] * c->vol;   /* da -8192 a 8128 */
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

/* Registrazione su file WAV per le prove senza finestra (--wav FILE). */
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
    if (a & 1) {                                   /* CIA-A, byte dispari */
        switch (reg) {
        case 0: return button_left ? 0xbf : 0xff;  /* PRA: bit 6 = tasto sinistro (0 = premuto) */
        case 12: return key_sdr;                   /* SDR: il codice, invertito e ruotato come sull'hardware */
        case 13: if (!key_ready && key_head != key_tail) {   /* ICR: bit 3 = è arrivato un byte dalla tastiera */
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

/* Chiamate di libreria AmigaOS: il motore le fa con jsr (-N,a6); a6 dice la libreria. */
#define EXEC_BASE      0x9d5276u
#define DOS_BASE       0x9d9cc0u
#define INTUITION_BASE 0x9d8d24u
#define GRAPHICS_BASE  0x9d6e1eu
static const char *lib_name(uint32_t a6) {
    return a6 == EXEC_BASE ? "exec" : a6 == DOS_BASE ? "dos" : a6 == INTUITION_BASE ? "intuition" :
           a6 == GRAPHICS_BASE ? "graphics" : "?";
}
/* Volume GAMEDISK1: e salvataggi. Le letture cercano prima nella cartella dei salvataggi e poi in
 * quella dei dati del gioco; le scritture vanno sempre nei salvataggi. I nomi si cercano senza
 * badare alle maiuscole, come su un disco Amiga. */
static char data_dir[1024] = "inputs/BlackCrypt/data";
static char save_dir[1024] = "";
#define MAX_FILES 32
static FILE *files[MAX_FILES];
static uint32_t heap_next = 0xe0000u, heap_end = 0xff000u;   /* zona di chip RAM libera nel checkpoint */

static void guest_string(uint32_t a, char *out, size_t size) {
    size_t i = 0;
    while (i + 1 < size && (out[i] = (char)rd8(a + i)) != 0) i++;
    out[i] = 0;
}

/* Cerca "name" dentro "dir" ignorando le maiuscole; scrive il percorso trovato in out. */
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

static int notable_call;   /* messo a 1 da un Open o da una chiamata non gestita: serve a --explore */
/* Liste di exec nella memoria guest: nodo = successivo (0), precedente (4); intestazione = testa,
 * coda (sempre 0), ultimo. */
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

/* Il processo padre (eseguibile principale, porta BCMain) fa per il motore le cose di schermo: stampare i
 * testi del pannello e altro. Qui c'è un sostituto minimo: registra il comando, risponde 6 (fatto) e
 * rimette il messaggio sulla porta di risposta. Non disegna niente. */
static void server_message(uint32_t msg) {
    uint32_t code = rd16(msg + 20);
    if (getenv("BC_TRACE")) {
        char text[96] = "";
        uint32_t str = rd32(msg + 24);
        if (str >= 0x1000 && str < MEMSZ && code == 10) guest_string(str, text, sizeof text);
        fprintf(stderr, "[padre] comando %u, parola %u, puntatore %06x \"%s\"\n", (unsigned)code, rd16(msg + 22), (unsigned)str, text);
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
        case 66: {                                 /* Seek(fh=d1, pos=d2, mode=d3: -1 inizio, 0 qui, 1 fine) */
            FILE *f = file_at(m->d[1]);
            if (!f) { m->d[0] = (uint32_t)-1; return; }
            long old = ftell(f);
            fseek(f, (long)(int32_t)m->d[2], (int32_t)m->d[3] < 0 ? SEEK_SET : m->d[3] == 0 ? SEEK_CUR : SEEK_END);
            m->d[0] = (uint32_t)old;
            return;
        }
        case 84: {                                 /* Lock(name=d1, mode=d2): vale se il file o la cartella esistono */
            char path[1024];
            guest_string(m->d[1], name, sizeof name);
            m->d[0] = (!*strip_volume(name) || resolve(name, 0, path, sizeof path)) ? 0x80u : 0;
            if (!m->d[0]) io_error = 205;
            return;
        }
        case 90: case 96: m->d[0] = m->d[1]; return;   /* UnLock, DupLock */
        case 126: m->d[0] = 0; return;                  /* CurrentDir */
        case 132: m->d[0] = (uint32_t)io_error; return; /* IoErr */
        case 198: m->d[0] = 0; return;                  /* Delay: il tempo lo fa il VBL */
        }
    } else if (a6 == EXEC_BASE) {
        switch (n) {
        case 198: {                                /* AllocMem(size=d0, flags=d1): dalla zona libera, azzerata */
            uint32_t size = (m->d[0] + 7u) & ~7u;
            if (heap_next + size > heap_end) { m->d[0] = 0; return; }
            for (uint32_t i = 0; i < size; i++) wr8(heap_next + i, 0);
            m->d[0] = heap_next;
            heap_next += size;
            return;
        }
        case 210: return;                           /* FreeMem: non si restituisce */
        case 408: case 552: {                       /* OldOpenLibrary / OpenLibrary(name=a1) */
            guest_string(m->a[1], name, sizeof name);
            m->d[0] = !strcmp(name, "dos.library") ? DOS_BASE : !strcmp(name, "intuition.library") ? INTUITION_BASE :
                      !strcmp(name, "graphics.library") ? GRAPHICS_BASE : 0;
            return;
        }
        case 414: return;                           /* CloseLibrary */
        case 366: {                                 /* PutMsg(port=a0, msg=a1) */
            if (m->a[0] == rd32(A4 + 7764)) { server_message(m->a[1]); return; }   /* verso il padre */
            list_add_tail(m->a[0] + 20, m->a[1]);
            return;
        }
        case 372: {                                 /* GetMsg(port=a0): primo messaggio o 0 */
            uint32_t first = rd32(m->a[0] + 20);
            if (rd32(first) == 0) { m->d[0] = 0; return; }   /* lista vuota */
            list_remove(first);
            m->d[0] = first;
            return;
        }
        case 378: {                                 /* ReplyMsg(msg=a1) */
            uint32_t reply = rd32(m->a[1] + 14);
            if (reply) list_add_tail(reply + 20, m->a[1]);
            return;
        }
        case 384: {                                 /* WaitPort(port=a0): senza padre vero non si può aspettare */
            uint32_t first = rd32(m->a[0] + 20);
            if (rd32(first) == 0) { fprintf(stderr, "WaitPort su una porta vuota (%06x): nessuno risponderebbe\n", (unsigned)m->a[0]); exit(7); }
            m->d[0] = first;
            return;
        }
        }
    }
    fprintf(stderr, "[libreria] %s -%d non gestita (d0=%x d1=%x d2=%x d3=%x a0=%x a1=%x)\n", lib_name(a6), n,
            (unsigned)m->d[0], (unsigned)m->d[1], (unsigned)m->d[2], (unsigned)m->d[3], (unsigned)m->a[0], (unsigned)m->a[1]);
    m->d[0] = 0;
}

/* Esegue l'handler del livello 3 ($075a28) come farebbe la CPU: stack proprio con un frame
 * di eccezione (SR, PC) che l'rte finale ritira. Il gioco lo maschera con INTENA. */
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
    if (getenv("BC_TRACE") && n[k]++ < 3) fprintf(stderr, "[task] pc=%06x stati canale: %02x %02x %02x %02x\n", (unsigned)pc, rd8(0x76080), rd8(0x76081), rd8(0x76082), rd8(0x76083));
}
static void vbl_tick(uint32_t pc) {
    last_pc = pc;
    if (pc == 0x75ff0u || pc == 0x7ddeeu || pc == 0x76028u || pc == 0x76062u) trace_pc(pc);
    /* $076e50: il gioco aspetta un evento e la coda è vuota: il passo è finito. */
    if (stepping && pc == 0x76e50u && vbl_frames >= step_until && rd16(0x9ebb70u + 326) == 0) longjmp(step_jb, 1);
    if (tick_count % VBL_TICKS == VBL_TICKS - 1) intreq |= 0x0020;   /* il quadro è finito: VERTB in attesa */
    if (++tick_count % VBL_TICKS == 0 && !in_irq && (hw_read(0x01c) & 0x4020) == 0x4020) {
        in_irq = 1; run_vbl(); in_irq = 0; vbl_frames++;
    }
    if (tick_count == WATCHDOG_TICKS) { fprintf(stderr, "bloccato vicino a pc=%06x\n", (unsigned)pc); exit(6); }
}

#define COPPER 0x56ee4u       /* copper list attiva nel checkpoint (vedi check-ehb.py) */
#define SCREEN_W 320
#define SCREEN_H 200
#define PLANE_BYTES 40

/* Palette dai registri COLORxx della copper list (vale la prima scrittura). */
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

/* Dal buffer di disegno (tabella a (1124,a5)) a pixel 0xAARRGGBB, con EHB. */
/* 0: il buffer in cui si disegna (vista da sola); 1: quello visibile (dopo gli scambi del gioco). */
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
            if (index & 32)   /* half-bright: PUAE dimezza il valore a 8 bit */
                color = (((color >> 16 & 255) >> 1) << 16) | (((color >> 8 & 255) >> 1) << 8) | ((color & 255) >> 1);
            pixels[y * SCREEN_W + x] = 0xff000000u | color;
        }
}

/* Chiama la routine che disegna la vista, come farebbe il gioco. */
static void draw_view(void) {
    M68 m;
    memset(&m, 0, sizeof m);
    m.a[4] = A4;
    m.a[7] = 0x9f4f00u;
    m.a[7] -= 2; wr16(m.a[7], 1);   /* argomento: ridisegno */
    push32(&m, 0x7fff0u);           /* indirizzo di ritorno fittizio */
    f_059e46(&m);
}

/* Accoda un evento di input come fanno i task del VBL: $077024, d0 = tipo, d1 = codice. */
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

/* Un giro del dispatcher degli eventi ($0647d8): legge un evento e lo esegue. */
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

/* Click sinistro in coordinate dello schermo: cerca il riquadro (tabella a 344,a5) e posta l'evento. */
static int click(int x, int y) {
    for (uint32_t t = A5 + 344; (int16_t)rd16(t) >= 0; t += 10) {
        if (!(rd8(t + 9) & 0x20)) continue;
        if (x < (int16_t)rd16(t) || y < (int16_t)rd16(t + 2) || x > (int16_t)rd16(t + 4) || y > (int16_t)rd16(t + 6)) continue;
        post_event(2, (int8_t)rd8(t + 8), x, y);
        return 1;
    }
    return 0;
}

/* Prova del livello dos: scrive, rilegge, cerca e confronta con un file dei dati. */
static int selftest(void) {
    const uint32_t scratch = 0xff800u;
    M68 m;
    int fails = 0;
#define NAME(str) do { for (size_t i_ = 0; i_ <= strlen(str); i_++) wr8(scratch + i_, (uint8_t)(str)[i_]); } while (0)
#define CALL(base, n, d1, d2, d3) do { memset(&m, 0, sizeof m); m.a[6] = (base); m.d[1] = (d1); m.d[2] = (d2); m.d[3] = (d3); amiga_call(&m, (n)); } while (0)
#define CHECK(cond, what) do { if (!(cond)) { fprintf(stderr, "FALLITO: %s\n", what); fails++; } else fprintf(stderr, "ok: %s\n", what); } while (0)
    NAME("GAMEDISK1:Prova.DAT");
    CALL(DOS_BASE, 30, scratch, 1006, 0); uint32_t fh = m.d[0];
    CHECK(fh != 0, "Open(NEWFILE)");
    for (int i = 0; i < 16; i++) wr8(scratch + 0x100 + i, (uint8_t)(i * 7));
    CALL(DOS_BASE, 48, fh, scratch + 0x100, 16);
    CHECK(m.d[0] == 16, "Write 16 byte");
    CALL(DOS_BASE, 36, fh, 0, 0);
    NAME("prova.dat");   /* minuscolo: va trovato lo stesso */
    CALL(DOS_BASE, 30, scratch, 1005, 0); fh = m.d[0];
    CHECK(fh != 0, "Open(OLDFILE) senza badare alle maiuscole");
    CALL(DOS_BASE, 66, fh, 4, (uint32_t)-1);
    CALL(DOS_BASE, 42, fh, scratch + 0x200, 8);
    CHECK(m.d[0] == 8 && rd8(scratch + 0x200) == 28 && rd8(scratch + 0x207) == 77, "Seek + Read dopo la scrittura");
    CALL(DOS_BASE, 36, fh, 0, 0);
    NAME("GAMEDISK1:bcdfa");
    CALL(DOS_BASE, 30, scratch, 1005, 0); fh = m.d[0];
    CHECK(fh != 0, "Open di un file dei dati");
    CALL(DOS_BASE, 42, fh, scratch + 0x300, 4);
    char path[1024]; snprintf(path, sizeof path, "%s/bcdfa", data_dir);
    FILE *host = fopen(path, "rb"); uint8_t head[4] = {0}; if (host) { if (fread(head, 1, 4, host) != 4) head[0] = 0xff; fclose(host); }
    CHECK(m.d[0] == 4 && rd8(scratch + 0x300) == head[0] && rd8(scratch + 0x303) == head[3], "Read uguale al file sul disco");
    CALL(DOS_BASE, 36, fh, 0, 0);
    NAME("GAMEDISK1:nonesiste");
    CALL(DOS_BASE, 30, scratch, 1005, 0);
    CHECK(m.d[0] == 0, "Open di un file che non c'è fallisce");
    CALL(DOS_BASE, 132, 0, 0, 0);
    CHECK(m.d[0] == 205, "IoErr dice oggetto non trovato (205)");
    return fails;
}

/* Esplorazione: visita in profondità gli stati (x, y, direzione) con i comandi del pannello e si
 * ferma alla prima azione che apre un file o fa una chiamata non gestita (di solito una scala).
 * Ogni livello di ricorsione tiene un'istantanea di memoria, quindi la profondità è limitata. */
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
static const char *action_name[3] = { "avanti", "gira a sinistra", "gira a destra" };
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
            fprintf(stderr, "trovato dopo %d azioni, gruppo x=%u y=%u direzione=%u:\n", explore_len, rd16(A4 + 5954), rd16(A4 + 5952), rd16(A4 + 5956));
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
/* Sonda: per ogni cella della mappa che contiene un oggetto con un livello di destinazione (byte 7
 * dell'oggetto non nullo) prova ad entrarci da ciascuna direzione, partendo dalla cella accanto. */
static int probe(void) {
    Snapshot snap = { malloc(MEMSZ), malloc(SLOWSZ), {0}, 0 };
    snap_save(&snap);
    static const int dx[4] = { 0, 1, 0, -1 }, dy[4] = { 1, 0, -1, 0 };   /* direzione 0 sud (y+1), 1 est (x+1), 2 nord, 3 ovest */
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
                if (getenv("BC_TRACE")) fprintf(stderr, "da %d,%d dir %d verso %d,%d: ora x=%u y=%u\n", px, py, d, x, y, rd16(A4 + 5954), rd16(A4 + 5952));
                if (notable_call) {
                    fprintf(stderr, "chiamata di libreria entrando in x=%d y=%d (oggetto %u, tipo %u, byte7 %u) da x=%d y=%d direzione %d\n",
                            x, y, (unsigned)obj, rd8(0x9e2d8cu + 20u * obj + 5), rd8(0x9e2d8cu + 20u * obj + 7), px, py, d);
                    found++;
                }
            }
        }
    fprintf(stderr, "sonda: %d tentativi, %d con chiamate di libreria\n", tried, found);
    free(snap.mem); free(snap.slow);
    return found;
}

/* Prova a entrare in una cella precisa da ciascuna direzione (x, y della scala). */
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
        fprintf(stderr, "da direzione %d: ora x=%u y=%u direzione=%u, chiamate di libreria: %s\n", d,
                rd16(A4 + 5954), rd16(A4 + 5952), rd16(A4 + 5956), notable_call ? "sì" : "no");
        found += notable_call;
    }
    free(snap.mem); free(snap.slow);
    return found;
}

/* Entra nella cella (x, y) dal lato sud e lascia il gioco in quello stato, per uno screenshot. */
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
    fprintf(stderr, "ora x=%u y=%u direzione=%u, mappa %s\n", rd16(A4 + 5954), rd16(A4 + 5952), rd16(A4 + 5956),
            map_hash() == before ? "invariata" : "cambiata");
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
    fprintf(stderr, "%s; stati visitati: %d\n", found ? "scala trovata" : "nessuna azione ha aperto un file", explore_states + 1);
    return found;
}

/* Prova del suono: chiama la richiesta di suono del gioco ($07ddee: id, volume, canale). */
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
    if (n != size) { fprintf(stderr, "%s: attesi %zu byte, letti %zu\n", path, size, n); return 0; }
    return 1;
}

int main(int argc, char **argv) {
    int clicks[16][2], nclicks = 0, selftest_run = 0, explore_run = 0, go_run = 0, sound[4] = {0}, enter_xy[2] = {0};
    SDL_Keycode presses[16]; int npresses = 0, next_press = 0;
    const char *shot = NULL;
    int turns = 0;
    if (argc < 3) { fprintf(stderr, "uso: %s RAM.bin SLOW.bin [--screenshot F.bmp] [--turn N]\n", argv[0]); return 2; }
    for (int i = 3; i < argc; i++) {
        if (!strcmp(argv[i], "--screenshot") && i + 1 < argc) shot = argv[++i];
        else if (!strcmp(argv[i], "--click") && i + 1 < argc && nclicks < 16) { sscanf(argv[++i], "%d,%d", &clicks[nclicks][0], &clicks[nclicks][1]); nclicks++; }
        else if (!strcmp(argv[i], "--press") && i + 1 < argc) {   /* prova senza mani: tasti a intervalli di 1 s, es. right,up,up */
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

    if (!save_dir[0]) {   /* salvataggi: la cartella dei dati utente di SDL (su ogni piattaforma) */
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
    SDL_RenderSetLogicalSize(renderer, SCREEN_W, SCREEN_H * 6 / 5);   /* pixel più alti che larghi, come sul monitor originale */
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");

    uint32_t palette[32] = {0}, pixels[SCREEN_W * SCREEN_H];
    read_palette(palette);
    SDL_Rect picture = { 0, 0, SCREEN_W, SCREEN_H * 6 / 5 };

    if (!shot && !wav_path) {
        SDL_InitSubSystem(SDL_INIT_AUDIO);
        SDL_AudioSpec want = { .freq = AUDIO_RATE, .format = AUDIO_S16SYS, .channels = 2, .samples = 1024, .callback = audio_callback }, have;
        audio_device = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
        if (audio_device) SDL_PauseAudioDevice(audio_device, 0);
        else fprintf(stderr, "audio non disponibile: %s\n", SDL_GetError());
    }
    hw_write(0x096, 0x83c0);   /* DMACON: DMAEN, bitplane, copper, blitter; i canali audio li accende il gioco */
    hw_write(0x09a, 0xc020);   /* INTENA: master + VERTB, come nel gioco acceso (il checkpoint non porta i registri) */
    if (explore_run == 3) return enter_cell(enter_xy[0], enter_xy[1]) ? 0 : 1;
    if (explore_run == 2) return probe() ? 0 : 1;
    if (explore_run) return explore() ? 0 : 1;
    if (go_run) go_cell(enter_xy[0], enter_xy[1]);
    uint32_t clock_start = SDL_GetTicks() - 20 * vbl_frames;
    int running = 1, dirty = 1;
    if (sound[3]) { play_sound(sound[0], sound[1], sound[2]); game_step(100); }
    for (int i = 0; i < nclicks; i++) {
        if (!click(clicks[i][0], clicks[i][1])) { fprintf(stderr, "nessun riquadro a %d,%d\n", clicks[i][0], clicks[i][1]); continue; }
        game_step(STEP_FRAMES);
        show_visible = 1;
        fprintf(stderr, "click %d,%d: passo eseguito, gruppo x=%u y=%u direzione=%u\n", clicks[i][0], clicks[i][1], rd16(A4 + 5954), rd16(A4 + 5952), rd16(A4 + 5956));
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
            SDL_GetRendererOutputSize(renderer, &out_w, &out_h);   /* la finestra intera, non la dimensione logica */
            SDL_Surface *surface = SDL_CreateRGBSurfaceWithFormat(0, out_w, out_h, 32, SDL_PIXELFORMAT_ARGB8888);
            SDL_RenderReadPixels(renderer, NULL, SDL_PIXELFORMAT_ARGB8888, surface->pixels, surface->pitch);
            int ok = SDL_SaveBMP(surface, shot) == 0;
            SDL_FreeSurface(surface);
            printf("%s %s\n", ok ? "salvato" : "errore su", shot);
            break;
        }
        SDL_RenderPresent(renderer);
        SDL_Event event;
        if (next_press < npresses && SDL_GetTicks() - clock_start > 1000u * (next_press + 1)) {
            SDL_Event key = { .key = { .type = SDL_KEYDOWN, .keysym = { .sym = presses[next_press++] } } };
            SDL_PushEvent(&key);
        }
        /* Il tempo scorre in tempo reale: un quadro (20 ms) per volta, anche senza input. */
        uint32_t target = (SDL_GetTicks() - clock_start) / 20;   /* quadri che dovrebbero essere passati */
        if (vbl_frames < target) {
            unsigned due = target - vbl_frames;
            game_step(due > 5 ? 5 : due);            /* mai più veloce del tempo reale */
            show_visible = 1;
            dirty = 1;
        }
        if (SDL_WaitEventTimeout(&event, 5)) {
            if (event.type == SDL_QUIT) { fprintf(stderr, "uscita: SDL_QUIT\n"); running = 0; }
            if (event.type == SDL_MOUSEBUTTONDOWN && event.button.button == SDL_BUTTON_LEFT) {
                int win_w, win_h;
                SDL_GetWindowSize(window, &win_w, &win_h);
                int gx = event.button.x * SCREEN_W / win_w;
                int gy = event.button.y * (SCREEN_H * 6 / 5) / win_h * 5 / 6;   /* togli l'altezza extra dei pixel */
                if (click(gx, gy)) { game_step(1); show_visible = 1; dirty = 1; }
            }
            if (event.type == SDL_KEYDOWN && !event.key.repeat) {
                int code = 0;
                switch (event.key.keysym.sym) {
                case SDLK_ESCAPE: fprintf(stderr, "uscita: tasto %s\n", SDL_GetKeyName(event.key.keysym.sym)); running = 0; break;
                case SDLK_UP:    code = 2; break;   /* avanti */
                case SDLK_DOWN:  code = 1; break;   /* indietro */
                case SDLK_LEFT:  code = 5; break;   /* gira a sinistra */
                case SDLK_RIGHT: code = 6; break;   /* gira a destra */
                case SDLK_a:     code = 3; break;   /* passo laterale a sinistra */
                case SDLK_d:     code = 4; break;   /* passo laterale a destra */
                case SDLK_r: dirty = 1; break;
                }
                if (code) { post_event(2, code, 0, 0); game_step(1); show_visible = 1; dirty = 1; }
            }
        }
    }
    if (wav_path) { wav_write(); fprintf(stderr, "audio scritto in %s (%zu campioni)\n", wav_path, wav_frames); }
    fprintf(stderr, "quadri emulati: %u, gruppo x=%u y=%u direzione=%u\n", (unsigned)vbl_frames, rd16(A4 + 5954), rd16(A4 + 5952), rd16(A4 + 5956));
    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
