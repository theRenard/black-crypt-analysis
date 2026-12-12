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
 * Tasti: freccia sinistra/destra girano il gruppo e ridisegnano la vista, R
 * ridisegna, Esc o Q escono. Con --screenshot si disegna un frame, si salva e si esce.
 *
 * Stato attuale: non c'è ancora il ciclo di gioco (input, interrupt a 50 Hz,
 * audio). Il frontend chiama a mano la routine che disegna la vista.
 */
#include <SDL.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "engine.c"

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
static void render(uint32_t *pixels, const uint32_t palette[32]) {
    uint32_t table = rd32(A5 + 1124), plane[6];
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
    const char *shot = NULL;
    int turns = 0;
    if (argc < 3) { fprintf(stderr, "uso: %s RAM.bin SLOW.bin [--screenshot F.bmp] [--turn N]\n", argv[0]); return 2; }
    for (int i = 3; i < argc; i++) {
        if (!strcmp(argv[i], "--screenshot") && i + 1 < argc) shot = argv[++i];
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

    int running = 1, dirty = 1;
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
        if (SDL_WaitEventTimeout(&event, 100)) {
            if (event.type == SDL_QUIT) running = 0;
            if (event.type == SDL_KEYDOWN) {
                switch (event.key.keysym.sym) {
                case SDLK_ESCAPE: case SDLK_q: running = 0; break;
                case SDLK_LEFT: turn(-1); dirty = 1; break;
                case SDLK_RIGHT: turn(1); dirty = 1; break;
                case SDLK_r: dirty = 1; break;
                }
            }
        }
    }
    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
