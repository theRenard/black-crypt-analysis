/* Translate and run the real parent entry with a minimal CLI process fixture. */
#define TICK_HOOK
#define HW_HOOK
#include "main.c"

static uint32_t pc;
static unsigned calls;
static const char *configuration_path;
static const char *intro_path;
static const uint32_t screen_base = 0x9e1110;
static const uint32_t window_base = 0x9e1720;
static const uint32_t intro_entry = 0x9e1b58;
static uint32_t bitmap_base;
static unsigned cleared_colors;
static unsigned dma_writes;
static int owns_blitter;
static unsigned palette_writes;
static uint16_t palette[32];
static FILE *intro_resources;
static const char *resources_path;
static const char *title_path;
static const char *menu_path;
static unsigned intro_bytes;
static unsigned scripted_clicks;
static const uint32_t user_port = 0x5f0020;
static const uint32_t mouse_message = 0x5f0100;
static int menu_event_queued;
static int menu_event_delivered;
static int menu_event_replied;
static const char *party_code_path;
static const char *party_data_path;
static const char *party_graphics_path;
static const char *party_capture_path;
static FILE *party_graphics;
static uint32_t party_graphics_bytes;
static const uint32_t party_entry = 0x650000;
static const uint32_t party_data = 0x656000;
static const uint32_t party_bss = 0x657000;
static const uint32_t party_process = 0x660000;
static const uint32_t party_stack = 0x670ffc;
static uint32_t party_message;
static int party_started;
static uint32_t child_directory;
static int party_message_delivered;
static uint32_t main_port;
static uint32_t child_context_message;
static int child_running;
static M68 parent_cpu;
static M68 child_cpu;
static uint32_t parent_resume;
static uint32_t child_resume;
static M68 state;
static int load_hunk(const char *path, uint32_t address, size_t size);
static FILE *configuration;
static uint32_t directory;
static unsigned configuration_bytes;
static uint32_t signal_mask = 0xff;
static unsigned port_count;
static const uint32_t port_list = 0x5f0200;
static const uint32_t intuition_base = 0x9d8d24;
static const uint32_t graphics_base = 0x9d6e1e;
static uint32_t heap_next = 0x104d0;
static const uint32_t process = 0x9da178;
static const uint32_t cli = 0x9da3a8;
static const uint32_t program_name = 0x9da2a0;
static const uint32_t command_line = 0x9da300;
static const uint32_t exec_base = 0x9d5276;
static const uint32_t dos_base = 0x9d9cc0;
static const uint32_t entry_stack = 0x9dd564;

void tick_hook(M68 *m, uint32_t address, uint32_t cycles) {
    (void)cycles;
    pc = address;
    if (pc == 0x9e1c3c || pc == 0x9e1c56) {
        /* Deliver one scripted button event at each intro wait. */
        wr16(m->a[5] + 36, 1);
        ++scripted_clicks;
    }
    if (pc == 0x9e1e5e) {
        const uint32_t timer = m->a[5] + 34;
        uint32_t remaining = rd16(timer);
        if (remaining)
            wr16(timer, remaining - 1);
    }
}

static void unsupported(const char *name, M68 *m) {
    fprintf(stderr, "pc=%06x unimplemented %s A6=%06x D0=%08x D1=%08x A0=%08x A1=%08x\n",
            pc, name, m->a[6], m->d[0], m->d[1], m->a[0], m->a[1]);
}

/* Amiga library offsets are local to the base held in A6. */
void exec_supervisor(M68 *m) {
    if (m->a[6] != dos_base || m->d[2] != 1005) {
        unsupported("exec.library/Supervisor or DOS Open", m);
        exit(1);
    }
    const uint32_t filename = m->d[1];
    if (pc == 0x9e0942 && calls == 7 && filename == 0x9e096e && MEM[filename] == '*') {
        printf("pc=%06x DOS Open * (console)\n", pc);
        m->d[0] = rd32(process + 160);
        ++calls;
        return;
    }
    if (pc == 0x9de18a && directory == 1 && filename == 0x9df417 &&
        memcmp(MEM + filename, "Configuration.Dat", sizeof("Configuration.Dat")) == 0) {
        configuration = fopen(configuration_path, "rb");
        if (!configuration) {
            perror(configuration_path);
            exit(1);
        }
        printf("pc=%06x DOS Open Configuration.Dat\n", pc);
        m->d[0] = 2;
        return;
    }
    if (pc == 0x9e1ee6 && filename <= sizeof MEM - 6 && memcmp(MEM + filename, "bcdfr", 6) == 0) {
        intro_resources = fopen(resources_path, "rb");
        if (!intro_resources) {
            perror(resources_path);
            exit(1);
        }
        m->d[0] = 3;
        printf("pc=%06x DOS Open bcdfr\n", pc);
        return;
    }
    if (pc == 0x65218a && child_directory == 5 && filename <= sizeof MEM - 6 &&
        memcmp(MEM + filename, "bcdfo", 6) == 0) {
        party_graphics = fopen(party_graphics_path, "rb");
        if (!party_graphics) {
            perror(party_graphics_path);
            exit(1);
        }
        m->d[0] = 4;
        printf("pc=%06x DOS Open bcdfo\n", pc);
        return;
    }
    unsupported("dos.library/Open", m);
    exit(1);
}

void exec_alert(M68 *m) {
    unsupported("exec.library/Alert", m);
    exit(1);
}

void exec_old_open_library(M68 *m) {
    const uint32_t name = m->a[1];
    if ((calls != 0 && !(party_started && pc == 0x65423a)) || m->a[6] != exec_base || name > sizeof MEM - sizeof("dos.library") ||
        memcmp(MEM + name, "dos.library", sizeof("dos.library"))) {
        unsupported("exec.library/OldOpenLibrary", m);
        exit(1);
    }
    printf("pc=%06x OldOpenLibrary dos.library\n", pc);
    m->d[0] = dos_base;
    ++calls;
}

void exec_alloc_mem(M68 *m) {
    const uint32_t size = m->d[0];
    const uint32_t flags = m->d[1];
    if (m->a[6] == intuition_base && pc == 0x9de31e) {
        const uint32_t screen = m->a[0];
        if (screen > sizeof MEM - 10)
            exit(1);
        const unsigned width = rd16(screen + 4);
        const unsigned height = rd16(screen + 6);
        const unsigned depth = rd16(screen + 8);
        printf("OpenScreen request width=%u height=%u depth=%u ports=%u\n",
               width, height, depth, port_count);
        if (width != 320 || height != 200 || depth != 6 || port_count != 2)
            exit(1);
        m->d[0] = screen_base;
        return;
    }
    const uint32_t heap_end = 0x160000;
    if (m->a[6] != exec_base || !size || size > heap_end - heap_next ||
        (flags & ~0x10003u)) {
        unsupported("exec.library/AllocMem", m);
        exit(1);
    }
    printf("pc=%06x AllocMem bytes=%u flags=%08x base=%06x\n", pc, size, flags, heap_next);
    m->d[0] = heap_next;
    m->d[1] = 0;
    if (flags & 0x10000)
        memset(MEM + heap_next, 0, size);
    heap_next += (size + 7) & ~7u;
    ++calls;
}

void exec_find_task(M68 *m) {
    if (party_started && (pc == 0x6542fc || pc == 0x65125a || pc == 0x654786) &&
        m->a[6] == exec_base && m->a[1] == 0) {
        printf("pc=%06x bcdfp FindTask(NULL) process=%06x startup-message=%06x\n",
               pc, party_process, party_message);
        m->d[0] = party_process;
        return;
    }
    if ((pc == 0x9dded6 || pc == 0x9e0cf6) && m->a[6] == exec_base && m->a[1] == 0) {
        m->d[0] = process;
        return;
    }
    if (pc != 0x9e086c || calls != 2 || m->a[6] != exec_base || m->a[1] != 0 ||
        m->d[0] != 0x9dc5cc || m->a[0] != 0x9dc5cc) {
        unsupported("exec.library/FindTask", m);
        exit(1);
    }
    printf("pc=%06x FindTask(NULL) process=%06x CLI=%06x (fixture)\n", pc, process, cli);
    m->d[0] = process;
    ++calls;
}

void dos_input(M68 *m) {
    if (party_started && pc == 0x654398 && m->a[6] == dos_base) {
        m->d[0] = rd32(party_process + 156);
        return;
    }
    if (calls != 5 || pc != 0x9e0908 || m->a[6] != dos_base) {
        unsupported("dos.library/Input", m);
        exit(1);
    }
    printf("pc=%06x DOS Input\n", pc);
    m->d[0] = rd32(process + 156);
    ++calls;
}

void dos_output(M68 *m) {
    if (party_started && pc == 0x6543aa && m->a[6] == dos_base) {
        m->d[0] = rd32(party_process + 160);
        return;
    }
    if (calls != 6 || pc != 0x9e091a || m->a[6] != dos_base) {
        unsupported("dos.library/Output", m);
        exit(1);
    }
    printf("pc=%06x DOS Output\n", pc);
    m->d[0] = rd32(process + 160);
    ++calls;
}

void dos_lock(M68 *m) {
    if (party_started && pc == 0x651282 && m->a[6] == dos_base && m->d[1] == 0x651f2e &&
        m->d[2] == (uint32_t)-2 && rd8(m->d[1]) == 0) {
        m->d[0] = directory;
        return;
    }
    if (pc != 0x9ddefe || m->a[6] != dos_base || m->d[1] != 0x9df3e8 ||
        m->d[2] != (uint32_t)-2 || MEM[m->d[1]] != 0) {
        unsupported("dos.library/Lock", m);
        fprintf(stderr, "D2=%08x\n", m->d[2]);
        exit(1);
    }
    m->d[0] = 1;
    printf("pc=%06x DOS Lock current directory\n", pc);
}

void dos_current_dir(M68 *m) {
    if (child_running && pc == 0x650f6e && m->a[6] == dos_base && m->d[1] == 5) {
        m->d[0] = child_directory;
        child_directory = 5;
        return;
    }
    if (party_started && pc == 0x65129c && m->a[6] == dos_base && m->d[1] == directory) {
        m->d[0] = child_directory;
        child_directory = m->d[1];
        return;
    }
    if (pc != 0x9ddf18 || m->a[6] != dos_base || m->d[1] != 1)
        exit(1);
    m->d[0] = directory;
    directory = m->d[1];
}

void dos_dup_lock(M68 *m) {
    if (pc != 0x650f5a || m->a[6] != dos_base || m->d[1] != directory) {
        unsupported("dos.library/DupLock", m);
        exit(1);
    }
    m->d[0] = 5;
}

void dos_unlock(M68 *m) {
    if (pc != 0x650f86 || m->a[6] != dos_base || m->d[1] != directory) {
        unsupported("dos.library/UnLock", m);
        exit(1);
    }
}

void dos_read(M68 *m) {
    const uint32_t destination = m->d[2];
    if (m->a[6] == dos_base && m->d[1] == 4 && party_graphics) {
        const uint32_t size = m->d[3];
        if (destination > sizeof MEM || size > sizeof MEM - destination ||
            fread(MEM + destination, 1, size, party_graphics) != size) {
            unsupported("dos.library/Read bcdfo", m);
            exit(1);
        }
        party_graphics_bytes += size;
        m->d[0] = size;
        printf("pc=%06x DOS Read bcdfo bytes=%u destination=%06x\n", pc, size, destination);
        FILE *capture = fopen(party_capture_path, "wb");
        if (!capture) {
            perror(party_capture_path);
            exit(1);
        }
        const size_t written = fwrite(MEM + destination, 1, size, capture);
        if (fclose(capture) != 0 || written != size) {
            fprintf(stderr, "Could not write %s\n", party_capture_path);
            exit(1);
        }
        return;
    }
    if (m->a[6] == dos_base && m->d[1] == 3 && intro_resources) {
        const uint32_t size = m->d[3];
        if (destination > sizeof MEM || size > sizeof MEM - destination ||
            fread(MEM + destination, 1, size, intro_resources) != size) {
            unsupported("dos.library/Read bcdfr", m);
            exit(1);
        }
        intro_bytes += size;
        m->d[0] = size;
        return;
    }
    if (pc != 0x9de1b8 || m->a[6] != dos_base || m->d[1] != 2 || m->d[3] != 8 ||
        destination > sizeof MEM - 8 || !configuration)
        exit(1);
    configuration_bytes = (unsigned)fread(MEM + destination, 1, 8, configuration);
    m->d[0] = configuration_bytes;
    printf("pc=%06x DOS Read Configuration.Dat bytes=%u destination=%06x\n",
           pc, configuration_bytes, destination);
}

void dos_close(M68 *m) {
    if (pc == 0x6521b2 && m->a[6] == dos_base && m->d[1] == 4 && party_graphics) {
        int status = fclose(party_graphics);
        printf("pc=%06x bcdfo graphics loaded=%u\n", pc, party_graphics_bytes);
        exit(status == 0 && party_graphics_bytes == 63010 ? 0 : 1);
    }
    if (m->a[6] == dos_base && m->d[1] == 3 && intro_resources) {
        const int status = fclose(intro_resources);
        intro_resources = NULL;
        if (status || intro_bytes != 138560)
            exit(1);
        m->d[0] = 1;
        return;
    }
    if (pc != 0x9de1cc || m->a[6] != dos_base || m->d[1] != 2 || !configuration)
        exit(1);
    int status = fclose(configuration);
    configuration = NULL;
    if (status || configuration_bytes != 8)
        exit(1);
    m->d[0] = 1;
}

void exec_alloc_signal(M68 *m) {
    if (m->a[6] != exec_base || m->d[0] != UINT32_MAX) {
        unsupported("exec.library/AllocSignal", m);
        exit(1);
    }
    m->d[0] = UINT32_MAX;
    for (unsigned bit = 31; bit >= 8; --bit) {
        if (!(signal_mask & (1u << bit))) {
            signal_mask |= 1u << bit;
            m->d[0] = bit;
            return;
        }
    }
}

void exec_free_signal(M68 *m) {
    if (m->a[6] != exec_base || m->d[0] < 8 || m->d[0] >= 32) {
        unsupported("exec.library/FreeSignal", m);
        exit(1);
    }
    signal_mask &= ~(1u << m->d[0]);
}

void exec_add_port(M68 *m) {
    const uint32_t port = m->a[1];
    if (m->a[6] != exec_base || port > sizeof MEM - 34 ||
        rd32(port + 16) != (child_running ? party_process : process)) {
        unsupported("exec.library/AddPort", m);
        exit(1);
    }
    const uint32_t messages = port + 20;
    wr32(messages, messages + 4);
    wr32(messages + 4, 0);
    wr32(messages + 8, messages);
    const uint32_t tail_pred = rd32(port_list + 8);
    wr32(port, port_list + 4);
    wr32(port + 4, tail_pred);
    wr32(tail_pred, port);
    wr32(port_list + 8, port);
    const uint32_t name = rd32(port + 10);
    if (name > sizeof MEM - 6)
        exit(1);
    if (memcmp(MEM + name, "BCMain", 6) == 0)
        main_port = port;
    printf("pc=%06x AddPort %.*s\n", pc, 6, (char *)MEM + name);
    ++port_count;
}

void exec_open_library(M68 *m) {
    const uint32_t name = m->a[1];
    if (m->a[6] != exec_base || m->d[0] != 0 || name > sizeof MEM - 18) {
        unsupported("exec.library/OpenLibrary", m);
        exit(1);
    }
    if (memcmp(MEM + name, "dos.library", sizeof("dos.library")) == 0)
        m->d[0] = dos_base;
    else if (memcmp(MEM + name, "intuition.library", sizeof("intuition.library")) == 0)
        m->d[0] = intuition_base;
    else if (memcmp(MEM + name, "graphics.library", sizeof("graphics.library")) == 0)
        m->d[0] = graphics_base;
    else {
        unsupported("exec.library/OpenLibrary", m);
        exit(1);
    }
    printf("pc=%06x OpenLibrary %s\n", pc, (char *)MEM + name);
}

void graphics_init_bitmap(M68 *m) {
    if (party_started && pc == 0x650014 && m->a[6] == exec_base &&
        m->a[1] == 0x651f28 && memcmp(MEM + m->a[1], "BCMain", sizeof("BCMain")) == 0) {
        uint32_t port = rd32(port_list);
        while (port != port_list + 4) {
            uint32_t name = rd32(port + 10);
            if (name <= sizeof MEM - sizeof("BCMain") &&
                memcmp(MEM + name, "BCMain", sizeof("BCMain")) == 0) {
                m->d[0] = port;
                printf("pc=%06x bcdfp FindPort BCMain=%06x\n", pc, port);
                if (!party_message_delivered)
                    exit(1);
                return;
            }
            port = rd32(port);
        }
        exit(1);
    }
    const uint32_t bitmap = m->a[0];
    if (m->a[6] != graphics_base || bitmap > sizeof MEM - 40 || m->d[0] != 6 ||
        m->d[1] != 320 || m->d[2] != 200) {
        unsupported("graphics.library/InitBitMap", m);
        exit(1);
    }
    bitmap_base = rd32(0x9e1008);
    memset(MEM + bitmap, 0, 40);
    wr16(bitmap, 40);
    wr16(bitmap + 2, 200);
    wr8(bitmap + 5, 6);
    printf("pc=%06x InitBitMap 320x200x6\n", pc);
}

void intuition_open_window(M68 *m) {
    // The following translated code uses Window.RPort and Window.IDCMPFlags.
    if (m->a[6] != intuition_base || pc != 0x9de34c || m->a[0] != 0x9e0fb8) {
        unsupported("intuition.library/OpenWindow", m);
        exit(1);
    }
    wr32(window_base + 50, 0x5f0000);
    wr32(window_base + 86, user_port);
    wr8(user_port + 15, 7);
    wr32(user_port + 16, process);
    const uint32_t messages = user_port + 20;
    wr32(messages, messages + 4);
    wr32(messages + 8, messages);
    m->d[0] = window_base;
    printf("pc=%06x OpenWindow (host window state)\n", pc);
}

void graphics_set_rgb4(M68 *m) {
    if (m->a[6] != graphics_base || m->a[0] != screen_base + 44 ||
        m->d[0] != cleared_colors || cleared_colors >= 32 ||
        m->d[1] || m->d[2] || m->d[3]) {
        unsupported("graphics.library/SetRGB4", m);
        exit(1);
    }
    ++cleared_colors;
}

void intuition_screen_to_front(M68 *m) {
    if (m->a[6] != intuition_base || m->a[0] != screen_base)
        exit(1);
}

void intuition_close_workbench(M68 *m) {
    if (m->a[6] != intuition_base || pc != 0x9ddf2e)
        exit(1);
    m->d[0] = 1;
}

void dos_load_seg(M68 *m) {
    if (pc == 0x9de8b0 && m->a[6] == dos_base && m->d[1] <= sizeof MEM - 6 &&
        memcmp(MEM + m->d[1], "bcdfp", 6) == 0) {
        if (!menu_event_replied || !load_hunk(party_code_path, party_entry, 22032) ||
            !load_hunk(party_data_path, party_data, 3724))
            exit(1);
        wr32(party_entry - 4, (party_data - 4) / 4);
        wr32(party_data - 4, (party_bss - 4) / 4);
        wr32(party_bss - 4, 0);
        printf("pc=%06x DOS LoadSeg bcdfp after Create New Party\n", pc);
        m->d[0] = (party_entry - 4) / 4;
        return;
    }
    if (pc != 0x9de9c4 || m->a[6] != dos_base || m->d[1] > sizeof MEM - 6 ||
        memcmp(MEM + m->d[1], "bcdfq", 6)) {
        unsupported("dos.library/LoadSeg", m);
        exit(1);
    }
    FILE *file = fopen(intro_path, "rb");
    static const unsigned char expected_entry[] = {0x4b, 0xfa, 0x01, 0xaa};
    if (!file) {
        perror(intro_path);
        exit(1);
    }
    int valid = fseek(file, 36, SEEK_SET) == 0 &&
                fread(MEM + intro_entry, 1, 5284, file) == 5284 &&
                memcmp(MEM + intro_entry, expected_entry, sizeof expected_entry) == 0;
    fclose(file);
    if (!valid)
        exit(1);
    m->d[0] = (intro_entry - 4) / 4;
    printf("pc=%06x LoadSeg bcdfq entry=%06x\n", pc, intro_entry);
}

void dos_unload_seg(M68 *m) {
    if (pc != 0x9dea06 || m->a[6] != dos_base || m->d[1] != (intro_entry - 4) / 4) {
        unsupported("dos.library/UnLoadSeg", m);
        exit(1);
    }
    memset(MEM + intro_entry, 0, 5284);
    printf("pc=%06x UnLoadSeg bcdfq\n", pc);
}

void intro_entered(M68 *m) {
    const uint32_t argument = m->a[0];
    if (argument != 0x9e0ff4 || rd32(argument + 20) != bitmap_base ||
        rd32(argument + 72) != screen_base || rd32(argument + 76) != window_base ||
        rd32(argument + 84) != screen_base + 44 || cleared_colors != 32)
        exit(1);
    printf("parent called bcdfq entry=%06x A0=%06x pixels=%06x screen=%06x window=%06x\n",
           intro_entry, argument, bitmap_base, screen_base, window_base);
}

#include "intro-picture.h"

static void title_complete(void) {
    if (intro_bytes != 90560 || dma_writes != 1 || palette_writes != 48 || BLITS != 96)
        exit(1);
    printf("title from parent-driven intro: bcdfr=%u bytes blits=%ld\n", intro_bytes, BLITS);
    if (!emit_intro_frame(title_path, bitmap_base, palette))
        exit(1);
}

#define INTRO_COMPLETE() title_complete()
#include "intro-video-runtime.h"

void intro_sound_end(M68 *m) {
    (void)m;
}

void intro_returned(M68 *m) {
    (void)m;
    if (intro_resources || intro_bytes != 138560 || scripted_clicks != 2 || dma_writes != 2)
        exit(1);
    printf("pc=9ddf4c parent resumed after two scripted intro clicks\n");
}

void menu_ready(M68 *m) {
    (void)m;
    printf("pc=%06x first main menu drawn\n", pc);
    if (!emit_intro_frame(menu_path, bitmap_base, palette))
        exit(1);
    const uint32_t messages = user_port + 20;
    wr32(mouse_message, messages + 4);
    wr32(mouse_message + 4, messages);
    wr32(mouse_message + 20, 8);  /* IDCMP_MOUSEBUTTONS */
    wr16(mouse_message + 24, 104); /* SELECTDOWN */
    wr16(mouse_message + 32, 100);
    wr16(mouse_message + 34, 80);
    wr32(messages, mouse_message);
    wr32(messages + 8, mouse_message);
    menu_event_queued = 1;
}

void dos_create_proc(M68 *m) {
    const uint32_t name = m->d[1];
    if (pc != 0x9de8dc || m->a[6] != dos_base || m->d[4] != 4096 ||
        m->d[3] != (party_entry - 4) / 4 || m->d[2] != 0 ||
        name > sizeof MEM - sizeof("BC Game") || memcmp(MEM + name, "BC Game", sizeof("BC Game"))) {
        unsupported("dos.library/CreateProc", m);
        exit(1);
    }
    const uint32_t port = party_process + 92;
    wr32(port + 16, party_process);
    wr32(port + 20, port + 24);
    wr32(port + 28, port + 20);
    wr32(party_stack + 4, m->d[4]);
    m->d[0] = port;
    printf("pc=%06x CreateProc BC Game entry=%06x stack=%u\n", pc, party_entry, m->d[4]);
}

static uint32_t first_message(uint32_t port) {
    const uint32_t list = port + 20;
    uint32_t head = rd32(list);
    return head == list + 4 ? 0 : head;
}

static void enqueue_message(uint32_t port, uint32_t message) {
    if (port > sizeof MEM - 34 || message > sizeof MEM - 20)
        exit(1);
    const uint32_t list = port + 20;
    const uint32_t tail_pred = rd32(list + 8);
    if (tail_pred > sizeof MEM - 4)
        exit(1);
    wr32(message, list + 4);
    wr32(message + 4, tail_pred);
    wr32(tail_pred, message);
    wr32(list + 8, message);
}

static uint32_t dequeue_message(uint32_t port) {
    const uint32_t message = first_message(port);
    if (message) {
        const uint32_t list = port + 20;
        const uint32_t successor = rd32(message);
        wr32(list, successor);
        wr32(successor + 4, list);
    }
    return message;
}

void exec_put_msg(M68 *m) {
    const uint32_t port = m->a[0];
    const uint32_t message = m->a[1];
    if (m->a[6] != exec_base || !port || !message) {
        unsupported("exec.library/PutMsg", m);
        exit(1);
    }
    if (pc == 0x9de918 && port == party_process + 92 && message == 0x9e1072 && !party_message)
        party_message = message;
    else if (pc == 0x9de98a && message == 0x9e0ff4)
        child_context_message = message;
    else if ((pc != 0x6500d6 && pc != 0x650f30) || port != main_port) {
        unsupported("exec.library/PutMsg route", m);
        exit(1);
    }
    enqueue_message(port, message);
    printf("pc=%06x PutMsg port=%06x msg=%06x field14=%04x\n",
           pc, port, message, rd16(message + 20));
}

void exec_wait_port(M68 *m) {
    const uint32_t port = m->a[0];
    if (m->a[6] != exec_base || !port || port > sizeof MEM - 34)
        exit(1);
    if (first_message(port)) {
        m->d[0] = first_message(port);
        return;
    }
    const uint32_t continuation = pc + 4;
    if (!child_running && pc == 0x9de86a && party_message) {
        parent_cpu = *m;
        parent_resume = continuation;
        if (!party_started) {
            child_cpu.a[7] = party_stack;
            child_resume = party_entry;
            party_started = 1;
        } else {
            child_cpu.d[0] = first_message(child_cpu.a[0]);
            if (!child_cpu.d[0])
                exit(1);
        }
        *m = child_cpu;
        child_running = 1;
        task_jump(m, child_resume);
    }
    if (child_running && pc == 0x650e2e && parent_resume) {
        child_cpu = *m;
        child_resume = continuation;
        parent_cpu.d[0] = first_message(parent_cpu.a[0]);
        if (!parent_cpu.d[0])
            exit(1);
        *m = parent_cpu;
        child_running = 0;
        task_jump(m, parent_resume);
    }
    unsupported("exec.library/WaitPort", m);
    exit(1);
}

void exec_wait(M68 *m) {
    if (m->a[6] != exec_base || !menu_event_queued || m->d[0] != (1u << rd8(user_port + 15))) {
        unsupported("exec.library/Wait", m);
        exit(1);
    }
}

void exec_get_msg(M68 *m) {
    if (m->a[6] == exec_base && (pc == 0x654356 || pc == 0x650e42 || pc == 0x9de87c) &&
        m->a[0] && m->a[0] <= sizeof MEM - 34) {
        m->d[0] = dequeue_message(m->a[0]);
        if (pc == 0x654356) {
            if (m->d[0] != party_message)
                exit(1);
            party_message_delivered = 1;
        }
        printf("pc=%06x GetMsg port=%06x msg=%06x\n", pc, m->a[0], m->d[0]);
        return;
    }
    if (m->a[6] != exec_base || m->a[0] != user_port) {
        unsupported("exec.library/GetMsg", m);
        exit(1);
    }
    const uint32_t messages = user_port + 20;
    uint32_t head = rd32(messages);
    if (head == messages + 4) {
        m->d[0] = 0;
        return;
    }
    if (head != mouse_message || menu_event_delivered) {
        unsupported("exec.library/GetMsg message", m);
        exit(1);
    }
    wr32(messages, rd32(head));
    wr32(messages + 8, messages);
    menu_event_queued = 0;
    menu_event_delivered = 1;
    m->d[0] = head;
}

void exec_reply_msg(M68 *m) {
    if (m->a[6] == exec_base && (pc == 0x9de970 || pc == 0x650106 || pc == 0x9ddfe0)) {
        const uint32_t message = m->a[1];
        if (!message || message > sizeof MEM - 22)
            exit(1);
        const uint32_t port = rd32(message + 14);
        enqueue_message(port, message);
        printf("pc=%06x ReplyMsg msg=%06x field14=%04x\n", pc, message, rd16(message + 20));
        if (pc == 0x650106 && (message != child_context_message || port != main_port ||
                              rd16(message + 20) != 1))
            exit(1);
        return;
    }
    if (m->a[6] != exec_base || m->a[1] != mouse_message || !menu_event_delivered || menu_event_replied) {
        unsupported("exec.library/ReplyMsg", m);
        exit(1);
    }
    menu_event_replied = 1;
}

void game_exit(M68 *m) {
    unsupported("game exit", m);
    exit(1);
}

void game_error(M68 *m) {
    unsupported("game error handler", m);
    exit(1);
}

static int load_hunk(const char *path, uint32_t address, size_t size) {
    FILE *file = fopen(path, "rb");
    if (!file) {
        perror(path);
        return 0;
    }
    size_t read_count = fread(MEM + address, 1, size, file);
    int end = fgetc(file);
    int failed = ferror(file);
    fclose(file);
    return read_count == size && end == EOF && !failed;
}

int main(int argc, char **argv) {
    if (argc != 12 || !load_hunk(argv[1], 0x9ddec0, 12496) || !load_hunk(argv[2], 0x9e0f98, 360))
        return 1;
    configuration_path = argv[3];
    intro_path = argv[4];
    resources_path = argv[5];
    title_path = argv[6];
    menu_path = argv[7];
    party_code_path = argv[8];
    party_data_path = argv[9];
    party_graphics_path = argv[10];
    party_capture_path = argv[11];
    wr32(4, exec_base);
    wr32(entry_stack + 4, 4000);
    wr32(port_list, port_list + 4);
    wr32(port_list + 8, port_list);

    /* Fields used by the translated CLI startup, expressed as guest BPTRs. */
    wr32(process + 156, 0x2770b1);
    wr32(process + 160, 0x276b13);
    wr32(process + 164, 1);
    wr32(process + 172, cli / 4);
    wr32(cli + 16, program_name / 4);
    static const char name[] = "WHDBoot.exe";
    wr8(program_name, sizeof name - 1);
    memcpy(MEM + program_name + 1, name, sizeof name - 1);
    wr8(command_line, '\n');

    state.d[0] = 1;
    state.a[0] = command_line;
    state.a[7] = entry_stack;
    TASK_RUN(&state, call_addr(&state, 0x9ddec0), (void)0);
    fprintf(stderr, "Native parent returned before the checkpoint at PC=%06x\n", pc);
    return 1;
}
