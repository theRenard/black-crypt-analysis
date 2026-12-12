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
 * sinistra/destra girano, A e D passi laterali, R ridisegna, Esc o Q escono. Con --screenshot si disegna un frame, si salva e si esce.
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
/* Interrupt a 50 Hz emulato in modo minimo: ogni VBL_TICKS istruzioni tradotte alza il flag
 * "è passato un vblank" ($1300,a5) e incrementa il contatore di quadri (1302,a5), che è
 * ciò che il gioco aspetta nei cicli di attesa. I task completi del VBL ($075a28) non girano
 * ancora. Un controllo a tempo massimo ferma i blocchi veri e dice dove sono. */
#define VBL_TICKS 14000u
#define WATCHDOG_TICKS 400000000u
static uint32_t tick_count, last_pc;
#include <setjmp.h>
static jmp_buf step_jb;
static int stepping;
static uint32_t vbl_frames, step_until;
#define STEP_FRAMES 30u   /* un passo dura almeno 30 quadri (0,6 s): i comandi aspettano i timer del gioco */
static void vbl_tick(uint32_t pc);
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

int hw_read_hook(uint32_t off, uint32_t *v) {
    switch (off) {
    case 0x00a: *v = ((uint32_t)(mouse_y8 & 0xff) << 8) | (mouse_x8 & 0xff); return 1;   /* JOY0DAT */
    case 0x016: *v = button_right ? 0xfbffu : 0xffffu; return 1;                          /* POTGOR: bit 10 = tasto destro */
    case 0x004: *v = 0; return 1;                                                         /* VPOSR */
    case 0x006: *v = (uint32_t)((tick_count / 40) & 0xff) << 8; return 1;                 /* VHPOSR: raster che avanza */
    }
    return 0;
}
void hw_write_hook(uint32_t off, uint32_t v) { (void)off; (void)v; }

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
static void vbl_tick(uint32_t pc) {
    last_pc = pc;
    /* $076e50: il gioco aspetta un evento e la coda è vuota: il passo è finito. */
    if (stepping && pc == 0x76e50u && vbl_frames >= step_until && rd16(0x9ebb70u + 326) == 0) longjmp(step_jb, 1);
    if (++tick_count % VBL_TICKS == 0 && !in_irq && (hw_read(0x01c) & 0x4020) == 0x4020) {
        in_irq = 1; run_vbl(); in_irq = 0; vbl_frames++;
    }
    if (tick_count == WATCHDOG_TICKS) { fprintf(stderr, "bloccato vicino a pc=%06x\n", (unsigned)pc); exit(6); }
}

#define A4 0x9e9c06u          /* base dei dati del C (lea $9e9c06,a4 a $07f298) */
#define A5 0x9ebb70u          /* variabili dell'assembly (letto da $077a9e) */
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
    step_until = vbl_frames + frames;
    if (setjmp(step_jb) == 0) { stepping = 1; f_0647d8(&m); }
    stepping = 0;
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
    int clicks[16][2], nclicks = 0;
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
        else if (!strcmp(argv[i], "--turn") && i + 1 < argc) turns = atoi(argv[++i]);
    }
    if (!load(argv[1], MEM, MEMSZ) || !load(argv[2], SLOW, SLOWSZ)) return 2;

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

    hw_write(0x09a, 0xc020);   /* INTENA: master + VERTB, come nel gioco acceso (il checkpoint non porta i registri) */
    uint32_t clock_start = SDL_GetTicks() - 20 * vbl_frames;
    int running = 1, dirty = 1;
    for (int i = 0; i < nclicks; i++) {
        if (!click(clicks[i][0], clicks[i][1])) { fprintf(stderr, "nessun riquadro a %d,%d\n", clicks[i][0], clicks[i][1]); continue; }
        game_step(STEP_FRAMES);
        show_visible = 1;
        fprintf(stderr, "click %d,%d: passo eseguito, gruppo x=%u y=%u direzione=%u\n", clicks[i][0], clicks[i][1], rd16(A4 + 5952), rd16(A4 + 5954), rd16(A4 + 5956));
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
            if (event.type == SDL_QUIT) running = 0;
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
                case SDLK_ESCAPE: case SDLK_q: running = 0; break;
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
    fprintf(stderr, "quadri emulati: %u, gruppo x=%u y=%u direzione=%u\n", (unsigned)vbl_frames, rd16(A4 + 5952), rd16(A4 + 5954), rd16(A4 + 5956));
    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
