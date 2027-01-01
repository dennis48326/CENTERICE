/*
 * ESPN NHL 2K5 -- the game's Direct3D, replaced at its boundary.
 *
 * The game statically links XDK 5849's D3D8 (section D3D, 0x39EE20-0x3B0670)
 * but calls only 17 of its entry points, nearly all from one small module at
 * 0x1BB30-0x1C030 (analysis/d3d_calls.py, analysis/xbsymbols.txt). It is the
 * module ESPN NHL 2K5 has at 0x33B30, and this file started as that port's.
 * The game draws by writing NV2A commands itself: 0x1BF90 jumps from the ring
 * to the game's own command buffer, whose last slot jumps back.
 * Comments below with other addresses than those are NFL 2K5's.
 *
 * So the replacements here own a small command ring in contiguous guest
 * memory (BeginPush hands out space in it), and EndPush walks what was
 * written -- following the game's jump out and back -- through the toolkit's
 * NV2A executor, whose decoded draws go to the Direct3D 11 back end
 * (gfx_d3d11.c). Clear and Swap go to the back end directly; CreateDevice
 * sends the surface setup XDK D3D would have sent.
 *
 * Every replacement is stdcall: arguments at g_esp+4.., return value in
 * g_eax, and it pops its return address plus its arguments (RET(n)).
 * recomp --exclude-manual skips generating these bodies (it scans this file
 * for sub_ definitions).
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <windows.h>

#include "recomp/gen/recomp_types.h"
#include "gfx_d3d11.h"

extern uint32_t xbox_ContiguousAlloc(uint32_t size, uint32_t alignment);
extern int xbox_ContiguousFree(uint32_t va);
extern int  xbox_worker_stack_alloc(void);
extern uint32_t xbox_AllocThreadTib(void);
extern RECOMP_TLS uint32_t g_fs_base;
#include "xbox_memory_layout.h"     /* XBOX_WORKER_STACK_TOP */
extern void nv2a_pb_scan_segment(uint32_t start_va, uint32_t end_va);
extern void nv2a_pb_exec_span(int begin);
extern void nv2a_pb_exec_counters(uint32_t out[3]);
extern void nv2a_pb_exec_phase_ms(double out[8]);
extern void nv2a_pb_exec_method(uint32_t subch, uint32_t method, uint32_t param);
extern void nv2a_pb_exec_drain(void);

#define ARG(n)  MEM32(g_esp + 4u + 4u * (n))
#define RET(n)  (g_esp += 4u + 4u * (n))

/* The NV2A sees physical addresses; the executor reads them through the
 * contiguous window at 0x80000000. */
#define PHYS(va)   ((uint32_t)(va) & 0x0FFFFFFFu)
#define WINDOW(pa) (0x80000000u | ((uint32_t)(pa) & 0x0FFFFFFFu))

static int s_trace = -1;
static int trace(void)
{
    if (s_trace < 0) {
        const char *e = getenv("NHL_TRACE_D3D");
        s_trace = e && *e && *e != '0';
    }
    return s_trace;
}
#define TRACE(...) do { if (trace()) { fprintf(stderr, __VA_ARGS__); fflush(stderr); } } while (0)

/* ── Device state ──────────────────────────────────────────────────────── */

#define RING_BLOCK   (1u << 20)        /* the game asks for 64 KB; room to spare */
#define RING_BYTES   RING_BLOCK
#define DEVICE_BYTES 0x2000u

static uint32_t s_ring;          /* guest VA of the ring */
static uint32_t s_ring_put;      /* next free byte (guest VA) */
static uint32_t s_push_start;    /* the open BeginPush, guest VA (0: none) */
static uint32_t s_device;        /* the guest block handed back as the device */
static uint32_t s_vblank_cb;     /* SetVerticalBlankCallback, guest VA */
extern void xbox_WakeDelayedThreads(void);   /* kernel_thread.c */
static uint32_t s_gamma_flags;
static uint8_t  s_gamma[3 * 256];
static uint32_t s_width = 640, s_height = 480;
static uint32_t s_surf_w, s_surf_h;   /* size the surfaces were made for */
static uint32_t s_color_va, s_zeta_va;
/* The buffers Swap rotates (D3DPRESENT_PARAMETERS.BufferSurfaces[]), as at
 * CreateDevice; s_color_now (GPU thread) = the one being drawn into. */
static uint32_t s_buffers[3];
static uint32_t s_nbuffers, s_color_now;
static uint32_t s_pitch, s_zpitch;  /* bytes per row of each */
static int s_own_surfaces;          /* colour / zeta allocated here, not supplied by the game */
static LARGE_INTEGER s_t0, s_freq;

static uint32_t vblank_count(void)
{
    LARGE_INTEGER now;
    if (!s_freq.QuadPart) {
        QueryPerformanceFrequency(&s_freq);
        QueryPerformanceCounter(&s_t0);
    }
    QueryPerformanceCounter(&now);
    return (uint32_t)((now.QuadPart - s_t0.QuadPart) * 60 / s_freq.QuadPart);
}

/* The surface methods XDK D3D's device init and SetRenderTarget send. The
 * game never sends them itself, and the executor needs them to know what a
 * batch draws into (and the CPU rasteriser where to write). */
static void send_surface_setup(void)
{
    uint32_t pitch = s_pitch ? s_pitch : s_width * 4;
    uint32_t zpitch = s_zpitch ? s_zpitch : pitch;
    nv2a_pb_exec_method(0, 0x0200, s_width << 16);        /* SURFACE_CLIP_HORIZONTAL */
    nv2a_pb_exec_method(0, 0x0204, s_height << 16);       /* SURFACE_CLIP_VERTICAL */
    /* colour A8R8G8B8 (8), zeta Z24S8 (2 << 4), pitch layout (1 << 8) */
    nv2a_pb_exec_method(0, 0x0208, 0x8u | (2u << 4) | (1u << 8));
    nv2a_pb_exec_method(0, 0x020C, pitch | (zpitch << 16)); /* SURFACE_PITCH */
    nv2a_pb_exec_method(0, 0x0210, PHYS(s_buffers[s_color_now])); /* SURFACE_COLOR_OFFSET */
    nv2a_pb_exec_method(0, 0x0214, PHYS(s_zeta_va));      /* SURFACE_ZETA_OFFSET */
}

/* Swap's other half, on the GPU thread after the picture is shown (0x424640):
 * the buffers rotate, the last one becoming the next frame's target. The game
 * keeps the same rotation itself (0x28D90) and reads the previous frame from
 * its buffer for the stadium's video screen: with one buffer modelled, every
 * other frame read memory nothing had drawn into and the screen flickered. */
static void rotate_buffers(void)
{
    if (s_nbuffers < 2)
        return;
    s_color_now = (s_color_now + s_nbuffers - 1) % s_nbuffers;
    gfx_set_display_surface(s_buffers[s_color_now]);
    nv2a_pb_exec_method(0, 0x0210, PHYS(s_buffers[s_color_now]));
}

static void start_vblank_thread(void);
static int swmethod_hook(uint32_t param, const uint32_t *regs);
extern void nv2a_pb_set_swmethod_hook(int (*hook)(uint32_t param, const uint32_t *regs));

/* ── Walking a closed push ─────────────────────────────────────────────── */

/* Run [start, end) of the ring. The stock walker stops at a top-level JUMP
 * (on hardware that is the ring wrapping); this game jumps out to its own
 * buffer and back, so follow jumps here and hand each straight run to the
 * executor, which itself follows CALLs. Ends when the walk is back at end. */
/* NHL_PB_DUMP=<n>: list the n-th span's commands (from 1). */
static int pb_dump_this(void)
{
    static LONG spans;
    static int want = -1;
    if (want < 0) {
        const char *e = getenv("NHL_PB_DUMP");
        want = e ? atoi(e) : 0;
    }
    return want && InterlockedIncrement(&spans) == want;
}

static void run_span(uint32_t start, uint32_t end)
{
    uint32_t va = WINDOW(start), stop = WINDOW(end), piece = va;
    uint32_t words = 0, jumps = 0;
    int dump = pb_dump_this();

    while (va != stop) {
        uint32_t w = MEM32(va);
        if (dump) {
            if ((w & 0x00030003u) == 0u) {
                uint32_t n = (w >> 18) & 0x7FFu, k;
                fprintf(stderr, "[PB] %08X %s subch %u method %04X x%u:", va,
                        (w & 0x40000000u) ? "NI" : "  ", (w >> 13) & 7u, w & 0x1FFCu, n);
                for (k = 0; k < n && k < 8; k++)
                    fprintf(stderr, " %08X", MEM32(va + 4 + 4 * k));
                fprintf(stderr, n > 8 ? " ...\n" : "\n");
            } else {
                fprintf(stderr, "[PB] %08X word %08X (%s)\n", va, w,
                        (w & 3u) == 1u || (w & 0xE0000003u) == 0x20000000u ? "jump"
                        : (w & 3u) == 2u ? "call" : (w & 0xFFFFu) == 0x20000u ? "return" : "?");
            }
        }
        if (++words > (1u << 22)) {
            fprintf(stderr, "[D3D] push walk from %08X: no way back to %08X after "
                            "%u words, %u jumps; abandoned\n", start, end, words, jumps);
            return;
        }
        if ((w & 3u) == 1u || (w & 0xE0000003u) == 0x20000000u) {  /* JUMP */
            uint32_t target = (w & 3u) == 1u ? (w & 0xFFFFFFFCu) : (w & 0x1FFFFFFCu);
            if (va > piece)
                nv2a_pb_scan_segment(piece, va);
            va = piece = WINDOW(target);
            jumps++;
            continue;
        }
        if ((w & 0x00030003u) == 0u) {                               /* methods */
            uint32_t count = (w >> 18) & 0x7FFu;
            va += 4 + 4 * count;
            continue;
        }
        va += 4;                       /* CALL / RETURN: the executor's part */
    }
    if (va > piece)
        nv2a_pb_scan_segment(piece, va);
    TRACE("[D3D] push %08X..%08X: %u words, %u jumps\n", start, end, words, jumps);
}

/* ── The GPU thread ────────────────────────────────────────────────────── */

/* On the console the GPU reads the push buffer while the CPU goes on with
 * the next frame. Running each push at EndPush on the game's thread made the
 * game wait for every draw: in a match's 60 fps stretches that thread was
 * busy 100% of the time, three quarters of it in the executor (README "Match
 * frame-rate limit"). Now one host thread owns the executor and all of
 * Direct3D 11 (the window too: SDL's events are read on the thread that made
 * it), and the game queues work to it in order: pushes, clears, gamma, swaps,
 * and the rare set-up calls, which wait for their result.
 *
 * What keeps the game from overwriting what the GPU has not read yet is the
 * game's own fence, as on the console: 0x334E0 queues a software method whose
 * callback (0x33410) clears a flag and the main loop (0x33660) sleeps on it.
 * The callback now runs on this thread, so the thread has a guest stack and
 * TIB of its own. Our own ring is reused only once everything queued has run.
 *
 * NHL_GPU_SYNC=1: wait for every queued command (the old order of events, on
 * the GPU thread). NHL_GPU_FRAMES=<n> (default 1): swaps the game may be
 * ahead of the GPU thread. */
enum { CMD_SPAN = 1, CMD_CLEAR, CMD_PRESENT, CMD_GAMMA, CMD_CALL };
typedef struct {
    int kind;
    uint32_t a, b, c, d;
    void (*fn)(void);
    uint8_t ramp[3 * 256];
} GpuCmd;

#define GPU_QUEUE 256u
static GpuCmd s_q[GPU_QUEUE];
static uint64_t s_q_put, s_q_take, s_q_done;
static SRWLOCK s_q_lock = SRWLOCK_INIT;
static CONDITION_VARIABLE s_q_work = CONDITION_VARIABLE_INIT;
static CONDITION_VARIABLE s_q_fin = CONDITION_VARIABLE_INIT;
static int s_gpu_sync = -1, s_gpu_frames = -1;

/* NHL_FRAME_LOG=1: one line per frame from each thread. [GAMEF] at Swap: the
 * game's frame time, how long it waited for the GPU thread (Swap's frame
 * limit, a full queue, BeginPush's drain) and its vblanks-a-frame value.
 * [GPUF] at the present: time in pushes, clears, the present itself (vsync
 * included) and idle, since the last present. Times in ms. */
static void roster_fuzz_frame(void);        /* roster_fuzz.inc */
void netplay_frame(void);                   /* netplay.inc: is an online match over? */
static int s_frame_log = -1;
static double s_now_ms(void)
{
    static LARGE_INTEGER f;
    LARGE_INTEGER t;
    if (!f.QuadPart) QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t);
    return (double)t.QuadPart * 1000.0 / (double)f.QuadPart;
}
static int frame_log(void)
{
    if (s_frame_log < 0) {
        const char *e = getenv("NHL_FRAME_LOG");
        s_frame_log = e && *e && *e != '0';
    }
    return s_frame_log;
}
static double s_game_wait_ms;              /* game thread, this frame */
static double s_gpu_span_ms, s_gpu_clear_ms, s_gpu_idle_ms, s_gpu_other_ms;
static unsigned s_gpu_spans;

static void gpu_wait(uint64_t seq)
{
    double t0 = frame_log() ? s_now_ms() : 0;
    AcquireSRWLockExclusive(&s_q_lock);
    while (s_q_done < seq)
        SleepConditionVariableSRW(&s_q_fin, &s_q_lock, INFINITE, 0);
    ReleaseSRWLockExclusive(&s_q_lock);
    if (t0) s_game_wait_ms += s_now_ms() - t0;
}

static void gpu_drain(void)
{
    uint64_t seq;
    AcquireSRWLockShared(&s_q_lock);
    seq = s_q_put;
    ReleaseSRWLockShared(&s_q_lock);
    gpu_wait(seq);
}

static void gpu_start(void);

/* Queue one command; returns its sequence number (done once s_q_done >= it). */
static uint64_t gpu_put(const GpuCmd *cmd)
{
    uint64_t seq;
    gpu_start();
    double t0 = frame_log() ? s_now_ms() : 0;
    AcquireSRWLockExclusive(&s_q_lock);
    while (s_q_put - s_q_done >= GPU_QUEUE)
        SleepConditionVariableSRW(&s_q_fin, &s_q_lock, INFINITE, 0);
    if (t0) s_game_wait_ms += s_now_ms() - t0;
    s_q[s_q_put % GPU_QUEUE] = *cmd;
    seq = ++s_q_put;
    WakeConditionVariable(&s_q_work);
    ReleaseSRWLockExclusive(&s_q_lock);
    if (s_gpu_sync)
        gpu_wait(seq);
    return seq;
}

/* Run fn on the GPU thread and wait for it. */
static void gpu_call(void (*fn)(void))
{
    GpuCmd cmd;
    cmd.kind = CMD_CALL;
    cmd.fn = fn;
    gpu_wait(gpu_put(&cmd));
}

static void gpu_run(GpuCmd *cmd)
{
    double t0 = frame_log() ? s_now_ms() : 0;
    switch (cmd->kind) {
    case CMD_SPAN:
        /* The hash memo may last the span: what a span reads the game leaves
         * alone until its fence has passed. */
        nv2a_pb_exec_span(1);
        run_span(cmd->a, cmd->b);
        nv2a_pb_exec_span(0);
        break;
    case CMD_CLEAR: {
        float zf;
        memcpy(&zf, &cmd->c, 4);
        gfx_clear(cmd->a, cmd->b, zf, cmd->d);
        break;
    }
    case CMD_PRESENT:
        /* NHL_SLOW_SHOT=<ms>:<file prefix>: the first 4 frames whose GPU span
         * passed <ms>, saved as <prefix><n>.bmp (what makes a frame slow). */
        if (t0) {
            static int on = -1, shots;
            static double ms;
            static char pre[400];
            if (on < 0) {
                const char *e = getenv("NHL_SLOW_SHOT");
                on = e && sscanf(e, "%lf:%399[^\n]", &ms, pre) == 2;
            }
            if (on && shots < 4 && s_gpu_span_ms > ms) {
                char path[512];
                snprintf(path, sizeof path, "%s%d.bmp", pre, shots++);
                gfx_shot_next_frame(path);
                fprintf(stderr, "[SLOWSHOT] %s: span %.2f ms\n", path, s_gpu_span_ms);
            }
        }
        gfx_present();
        rotate_buffers();
        if (t0) {
            static unsigned n;
            static uint32_t last[3];
            uint32_t now[3];
            double ph[8];
            nv2a_pb_exec_counters(now);
            nv2a_pb_exec_phase_ms(ph);
            fprintf(stderr, "[GPUF] %u span %.2f (%u) clear %.2f present %.2f other %.2f idle %.2f"
                            " batches %u verts %u tris %u | xf %.2f asm %.2f be %.2f"
                            " (first %.2f small %.2f dedup %.2f nsmall %.0f nbig %.0f)\n",
                    ++n, s_gpu_span_ms, s_gpu_spans, s_gpu_clear_ms, s_now_ms() - t0,
                    s_gpu_other_ms, s_gpu_idle_ms, now[0] - last[0], now[1] - last[1],
                    now[2] - last[2], ph[0], ph[1], ph[2], ph[3], ph[4], ph[5], ph[6], ph[7]);
            memcpy(last, now, sizeof last);
            s_gpu_span_ms = s_gpu_clear_ms = s_gpu_idle_ms = s_gpu_other_ms = 0;
            s_gpu_spans = 0;
            return;
        }
        break;
    case CMD_GAMMA:
        gfx_set_gamma(cmd->ramp);
        break;
    case CMD_CALL:
        cmd->fn();
        break;
    }
    /* Small batches the executor left with its workers (nv2a_pb_exec.c's
     * pipeline) are drawn before the command counts as done. */
    nv2a_pb_exec_drain();
    if (t0) {
        double d = s_now_ms() - t0;
        if (cmd->kind == CMD_SPAN) { s_gpu_span_ms += d; s_gpu_spans++; }
        else if (cmd->kind == CMD_CLEAR) s_gpu_clear_ms += d;
        else s_gpu_other_ms += d;
    }
}

extern volatile DWORD g_prof_gpu_tid;

static DWORD WINAPI gpu_thread(LPVOID unused)
{
    g_prof_gpu_tid = GetCurrentThreadId();
    static GpuCmd cmd;
    int slot;
    (void)unused;
    g_fs_base = xbox_AllocThreadTib();
    slot = xbox_worker_stack_alloc();
    if (slot < 0 || !g_fs_base)
        fprintf(stderr, "[D3D] GPU thread: no guest stack / TIB (GPU callbacks will fail)\n");
    else
        g_esp = XBOX_WORKER_STACK_TOP(slot);
    for (;;) {
        double ti = frame_log() ? s_now_ms() : 0;
        AcquireSRWLockExclusive(&s_q_lock);
        while (s_q_take == s_q_put)
            SleepConditionVariableSRW(&s_q_work, &s_q_lock, INFINITE, 0);
        if (ti) s_gpu_idle_ms += s_now_ms() - ti;
        cmd = s_q[s_q_take % GPU_QUEUE];
        s_q_take++;
        ReleaseSRWLockExclusive(&s_q_lock);
        gpu_run(&cmd);
        AcquireSRWLockExclusive(&s_q_lock);
        s_q_done++;
        WakeAllConditionVariable(&s_q_fin);
        ReleaseSRWLockExclusive(&s_q_lock);
    }
}

static void gpu_start(void)
{
    static int started;
    HANDLE h;
    if (started)
        return;
    started = 1;
    {
        const char *e = getenv("NHL_GPU_SYNC");
        s_gpu_sync = e && *e && *e != '0';
        e = getenv("NHL_GPU_FRAMES");
        s_gpu_frames = e ? atoi(e) : 1;
        if (s_gpu_frames < 0) s_gpu_frames = 0;
        if (s_gpu_frames > 8) s_gpu_frames = 8;
    }
    h = CreateThread(NULL, 0, gpu_thread, NULL, 0, NULL);
    if (!h) {
        fprintf(stderr, "[D3D] GPU thread: CreateThread failed (%lu)\n",
                (unsigned long)GetLastError());
        ExitProcess(1);
    }
    CloseHandle(h);
    fprintf(stderr, "[D3D] GPU thread started (%s, %d frame%s ahead)\n",
            s_gpu_sync ? "synchronous" : "asynchronous", s_gpu_frames,
            s_gpu_frames == 1 ? "" : "s");
}

/* CreateDevice's renderer part, on the GPU thread. */
static void device_setup_on_gpu(void)
{
    gfx_init(s_width, s_height);
    nv2a_pb_set_swmethod_hook(swmethod_hook);
    gfx_resize(s_width, s_height);
    s_color_now = 0;
    gfx_set_display_buffers(s_buffers, s_nbuffers);
    gfx_set_display_surface(s_buffers[0]);
    send_surface_setup();
}

/* ── The replacements ──────────────────────────────────────────────────── */

/* Direct3D_SetPushBufferSize(BasePushBufferSize, KickOffSize) */
void sub_0039EE20(void)
{
    TRACE("[D3D] SetPushBufferSize(%u, %u)\n", ARG(0), ARG(1));
    RET(2);
}

/* Direct3D_CreateDevice(Adapter, DeviceType, hFocusWindow, BehaviorFlags,
 *                       pPresentationParameters, ppReturnedDeviceInterface) */
void sub_0039EE40(void)
{
    uint32_t pp = ARG(4), out = ARG(5);

    if (pp) {
        s_width  = MEM32(pp + 0x00) ? MEM32(pp + 0x00) : 640;
        s_height = MEM32(pp + 0x04) ? MEM32(pp + 0x04) : 480;
        fprintf(stderr, "[D3D] CreateDevice %ux%u fmt %X count %u ms %X swap %u "
                        "autodepth %u/%X flags %X refresh %u interval %X\n",
                s_width, s_height, MEM32(pp + 0x08), MEM32(pp + 0x0C),
                MEM32(pp + 0x10), MEM32(pp + 0x14), MEM32(pp + 0x20),
                MEM32(pp + 0x24), MEM32(pp + 0x28), MEM32(pp + 0x2C),
                MEM32(pp + 0x30));
        TRACE("[D3D]   BufferSurfaces %08X %08X %08X depth %08X\n",
                MEM32(pp + 0x34), MEM32(pp + 0x38), MEM32(pp + 0x3C), MEM32(pp + 0x40));
        for (int k = 0; k < 4; k++) {
            uint32_t sp = MEM32(pp + 0x34 + 4 * k);
            if (sp) TRACE("[D3D]   surface %d: %08X %08X %08X %08X %08X %08X\n", k,
                            MEM32(sp), MEM32(sp + 4), MEM32(sp + 8), MEM32(sp + 12), MEM32(sp + 16), MEM32(sp + 20));
        }
    }
    if (!s_device || s_width != s_surf_w || s_height != s_surf_h) {
        gpu_drain();                    /* nothing queued may still use the old surfaces */
        /* The game creates the device twice: 640x480 at boot, then at the
         * mode it chose (720x480). Surfaces follow the size; the ring and the
         * device block are made once. */
        if (!s_device) {
            s_ring = xbox_ContiguousAlloc(RING_BLOCK, 0x1000);
            s_device = xbox_ContiguousAlloc(DEVICE_BYTES, 0x1000);
            s_ring_put = s_ring;
        }
        /* D3DPRESENT_PARAMETERS.BufferSurfaces[] / DepthStencilSurface: a
         * title may hand D3D its own frame buffers, and then D3D allocates
         * none. The game's second device does, from the top of its memory
         * arena; allocating more here took 2.7 MB the console never spends
         * (and, with the arena sized as on the console, did not fit). The
         * surface's Data is its physical address, Size packs width - 1,
         * height - 1 and pitch / 64 - 1. Swap rotates them
         * (rotate_buffers); NHL_ONE_BUFFER=1 keeps to the first. */
        if (s_own_surfaces) {
            xbox_ContiguousFree(s_color_va);
            xbox_ContiguousFree(s_zeta_va);
            s_own_surfaces = 0;
        }
        if (pp && MEM32(pp + 0x34) && MEM32(pp + 0x40)) {
            uint32_t cs = MEM32(pp + 0x34), zs = MEM32(pp + 0x40);
            s_color_va = 0x80000000u | MEM32(cs + 4);
            s_zeta_va = 0x80000000u | MEM32(zs + 4);
            s_pitch = ((MEM32(cs + 0x10) >> 24) + 1) * 64;
            s_zpitch = ((MEM32(zs + 0x10) >> 24) + 1) * 64;
            s_buffers[0] = s_color_va;
            s_nbuffers = 1;
            /* BackBufferCount + 1 of them (a count of 0 means 1) */
            for (uint32_t k = 1; k <= (MEM32(pp + 0x0C) ? MEM32(pp + 0x0C) : 1) && k < 3; k++) {
                uint32_t bs = MEM32(pp + 0x34 + 4 * k);
                if (!bs || getenv("NHL_ONE_BUFFER"))
                    break;
                s_buffers[s_nbuffers++] = 0x80000000u | MEM32(bs + 4);
            }
        } else {
            s_color_va = xbox_ContiguousAlloc(s_width * s_height * 4, 0x1000);
            s_zeta_va = xbox_ContiguousAlloc(s_width * s_height * 4, 0x1000);
            s_pitch = s_zpitch = 0;
            s_buffers[0] = s_color_va;
            s_nbuffers = 1;
            s_own_surfaces = 1;
        }
        s_surf_w = s_width;
        s_surf_h = s_height;
        if (!s_ring || !s_device || !s_color_va || !s_zeta_va) {
            fprintf(stderr, "[D3D] CreateDevice: contiguous memory exhausted\n");
            g_eax = 0x8007000Eu;                       /* E_OUTOFMEMORY */
            RET(6);
            return;
        }
        memset((void *)XBOX_PTR(s_device), 0, DEVICE_BYTES);
        for (int i = 0; i < 256; i++)
            s_gamma[i] = s_gamma[256 + i] = s_gamma[512 + i] = (uint8_t)i;
        gpu_call(device_setup_on_gpu);
        start_vblank_thread();
    }
    if (out)
        MEM32(out) = s_device;
    g_eax = 0;                                          /* D3D_OK */
    RET(6);
}

/* D3DDevice_SetGammaRamp(dwFlags, pRamp) */
void sub_0039EEF0(void)
{
    uint32_t ramp = ARG(1);
    s_gamma_flags = ARG(0);
    if (ramp) {
        for (int i = 0; i < 3 * 256; i++)
            s_gamma[i] = MEM8(ramp + i);
        if (getenv("NHL_TRACE_GAMMA")) {
            fprintf(stderr, "[GAMMA] SetGammaRamp flags %u:", s_gamma_flags);
            for (int c = 0; c < 3; c++) {
                fprintf(stderr, " %c", "RGB"[c]);
                for (int i = 0; i < 256; i += 32)
                    fprintf(stderr, " %u", s_gamma[c * 256 + i]);
                fprintf(stderr, " %u", s_gamma[c * 256 + 255]);
            }
            fprintf(stderr, "\n");
        }
        {
            static GpuCmd cmd;
            cmd.kind = CMD_GAMMA;
            memcpy(cmd.ramp, s_gamma, sizeof cmd.ramp);
            gpu_put(&cmd);
        }
    }
    RET(2);
}

/* D3DDevice_GetGammaRamp(pRamp) */
void sub_0039EF80(void)
{
    uint32_t ramp = ARG(0);
    if (ramp)
        for (int i = 0; i < 3 * 256; i++)
            MEM8(ramp + i) = s_gamma[i];
    RET(1);
}

/* D3DDevice_Release() */
void sub_0039F0D0(void)
{
    /* The game releases its boot device just before it sizes its memory
     * arena (the largest contiguous block it can get, 0x206C3), then makes
     * the real one. D3D's final Release frees the device's push buffer and
     * surfaces, so on hardware that memory is part of the arena; keeping it
     * here made the arena 3.4 MB smaller. */
    TRACE("[D3D] Release (caller %08X)\n", MEM32(g_esp));
    if (s_device) {
        gpu_drain();
        if (s_own_surfaces) {
            xbox_ContiguousFree(s_color_va);
            xbox_ContiguousFree(s_zeta_va);
            s_own_surfaces = 0;
        }
        xbox_ContiguousFree(s_device);
        xbox_ContiguousFree(s_ring);
        s_color_va = s_zeta_va = s_device = s_ring = 0;
        s_surf_w = s_surf_h = 0;
    }
    g_eax = 0;
    RET(0);
}

/* D3DDevice_KickPushBuffer(): pushes already ran at EndPush. */
void sub_0039F120(void)
{
    RET(0);
}

/* The vertical blank, 60 times a second. On hardware D3D's GPU interrupt
 * handler calls the callback; here a host thread does, on a guest worker
 * stack and a TIB of its own (as the toolkit's APU and USB models deliver
 * their interrupts). NFL 2K5's callback (0x26EE0) only counts: a frame
 * counter at 0xA6A9B4 and a countdown at 0xA6A9B0 that its loop paces on. */
static void run_vblank_callback(uint32_t swaps);

/* NHL_PEEK="va[:n][,va[:n]...]": print n dwords (default 8) at each guest
 * address, 5 s after the vblank callback starts. "*va" reads the pointer at
 * va first (one level). A bring-up aid. */
extern volatile uint32_t *g_bridge_thread_esp[];
extern uint32_t g_bridge_thread_ctx[];
extern volatile LONG g_bridge_thread_count;

/* Guest stacks of the spawned threads: the dwords that look like return
 * addresses into the title's code. */
static void dump_thread_stacks(void)
{
    LONG n = g_bridge_thread_count, k;
    for (k = 0; k < n && k < 32; k++) {
        uint32_t esp = g_bridge_thread_esp[k] ? *g_bridge_thread_esp[k] : 0, i;
        fprintf(stderr, "[STACK] thread ctx %08X esp %08X:", g_bridge_thread_ctx[k], esp);
        for (i = 0; esp && i < 256; i++) {
            uint32_t v = MEM32(esp + 4 * i);
            if (v >= 0x11000 && v < 0x431E00)
                fprintf(stderr, " %08X", v);
        }
        fprintf(stderr, "\n");
    }
}

static void peek_memory(void)
{
    const char *spec = getenv("NHL_PEEK");
    if (getenv("NHL_STACKS"))
        dump_thread_stacks();
    char buf[512], *tok, *ctx = NULL;
    if (!spec)
        return;
    strncpy(buf, spec, sizeof buf - 1);
    buf[sizeof buf - 1] = 0;
    for (tok = strtok_s(buf, ",", &ctx); tok; tok = strtok_s(NULL, ",", &ctx)) {
        int deref = *tok == '*';
        char *end;
        uint32_t va = (uint32_t)strtoul(tok + deref, &end, 16), n = 8;
        if (*end == ':')
            n = (uint32_t)strtoul(end + 1, NULL, 0);
        if (deref)
            va = MEM32(va);
        fprintf(stderr, "[PEEK] %s -> %08X:", tok, va);
        for (uint32_t i = 0; i < n && va; i++)
            fprintf(stderr, "%s %08X", (i % 8) ? "" : "\n   ", MEM32(va + 4 * i));
        fprintf(stderr, "\n");
    }
}
static volatile LONG s_swaps;
static volatile LONG s_vblank_alive;

static DWORD WINAPI vblank_thread(LPVOID unused)
{
    HANDLE timer = CreateWaitableTimerExW(NULL, NULL,
                        CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    LARGE_INTEGER freq, start, now;
    uint64_t ticks = 0;
    int slot;
    (void)unused;

    InterlockedExchange(&s_vblank_alive, 1);
    TRACE("[D3D] vblank thread starting\n");
    g_fs_base = xbox_AllocThreadTib();
    slot = xbox_worker_stack_alloc();
    TRACE("[D3D] vblank thread: TIB %08X, stack slot %d\n", g_fs_base, slot);
    if (slot < 0 || !g_fs_base) {
        fprintf(stderr, "[D3D] vblank thread: no guest stack / TIB\n");
        return 0;
    }
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&start);
    for (;;) {
        int64_t due_ns;
        ticks++;
        QueryPerformanceCounter(&now);
        {
            /* Whole seconds apart: together with the 1000000000 they passed 64 bits after 922 s, and the game, which
             * waits for these ticks, stood still from then on. */
            const int64_t t = now.QuadPart - start.QuadPart;
            due_ns = (int64_t)(ticks / 60) * 1000000000ll + (int64_t)(ticks % 60) * 1000000000ll / 60
                   - t / freq.QuadPart * 1000000000ll - t % freq.QuadPart * 1000000000ll / freq.QuadPart;
        }
        if (due_ns > 0) {
            if (timer) {
                LARGE_INTEGER due;
                due.QuadPart = -(due_ns / 100);
                SetWaitableTimer(timer, &due, 0, NULL, NULL, FALSE);
                WaitForSingleObject(timer, INFINITE);
            } else {
                Sleep((DWORD)(due_ns / 1000000));
            }
        }
        if (!s_vblank_cb)
            continue;
        g_esp = XBOX_WORKER_STACK_TOP(slot);
        g_eax = g_ecx = g_edx = g_ebx = g_esi = g_edi = 0;
        run_vblank_callback((uint32_t)s_swaps);
        xbox_WakeDelayedThreads();          /* the title polls its countdown */
        if (ticks == 300)
            peek_memory();
        {
            /* PRAMDAC 0x84C: only sub_00033DF0 writes it (a colour, then 0). */
            static uint32_t last84c;
            uint32_t v = MEM32(0xFD68084Cu);
            if (v != last84c)
                TRACE("[D3D] vblank %llu: PRAMDAC 0x84C = %06X\n", (unsigned long long)ticks, v);
            last84c = v;
        }
    }
}

/* Started with the device rather than when the game sets its callback: a
 * native thread created later, once the game's threads are running, was
 * seen never to start. */
static void start_vblank_thread(void)
{
    static int started;
    HANDLE h;
    if (started)
        return;
    started = 1;
    h = CreateThread(NULL, 0, vblank_thread, NULL, 0, NULL);
    if (!h) {
        fprintf(stderr, "[D3D] vblank thread: CreateThread failed (%lu)\n",
                (unsigned long)GetLastError());
        return;
    }
    SetThreadPriority(h, THREAD_PRIORITY_HIGHEST);
    CloseHandle(h);
}

/* D3DDevice_SetVerticalBlankCallback(pCallback) */
void sub_0039F130(void)
{
    static int started;
    (void)started;
    s_vblank_cb = ARG(0);
    TRACE("[D3D] SetVerticalBlankCallback(%08X), vblank thread alive %ld\n",
          s_vblank_cb, (long)s_vblank_alive);
    RET(1);
}

/* D3DDevice_SetFlickerFilter(Filter) / SetSoftDisplayFilter(Enable): TV only. */
void sub_0039F180(void) { RET(1); }
void sub_0039F1D0(void) { RET(1); }

/* D3DDevice_GetDisplayFieldStatus(pFieldStatus): {Field, VBlankCount} */
void sub_0039F980(void)
{
    uint32_t p = ARG(0);
    if (p) {
        MEM32(p + 0) = 3;                   /* D3DFIELD_PROGRESSIVE */
        MEM32(p + 4) = vblank_count();
    }
    RET(1);
}

/* The vertical blank callback, as the XDK's vblank DPC calls it:
 * cdecl, one argument (D3DVBLANKDATA *: {VBlank, Swap, Flags}). */
static void run_vblank_callback(uint32_t swaps)
{
    static uint32_t data;
    recomp_func_t fn;
    if (!s_vblank_cb)
        return;
    fn = recomp_lookup(s_vblank_cb);
    if (!fn) {
        fprintf(stderr, "[D3D] vblank callback %08X is not code\n", s_vblank_cb);
        s_vblank_cb = 0;
        return;
    }
    if (!data)
        data = xbox_ContiguousAlloc(0x1000, 0x1000);
    MEM32(data + 0) = vblank_count();
    MEM32(data + 4) = swaps;
    MEM32(data + 8) = 0;
    PUSH32(g_esp, data);
    PUSH32(g_esp, 0);                       /* return address */
    fn();
    g_esp += 4;                             /* cdecl: the caller pops */
}

/* D3D's software methods (NV097_NO_OPERATION with a parameter), which the
 * console GPU traps to D3D's interrupt handler. The title's own push-buffer
 * code uses one: 0x334E0 writes {0x1D8C: function, 0x1D90: context},
 * WAIT_FOR_IDLE, then NO_OPERATION(7), and the main loop (0x33660) waits for
 * the function (0x33410) to clear context+8 -- D3D's InsertCallback. The
 * handler calls function(context), cdecl, in push-buffer order. Other
 * parameters are logged once each and left alone. */
static int swmethod_hook(uint32_t param, const uint32_t *regs)
{
    static uint32_t seen;
    if (param == 6 || param == 7) {     /* read / write callbacks */
        uint32_t fn_va = regs[0x1D8C / 4], ctx = regs[0x1D90 / 4];
        recomp_func_t fn = recomp_lookup(fn_va);
        uint32_t save[7];
        if (!fn) {
            fprintf(stderr, "[D3D] GPU callback %08X is not code\n", fn_va);
            return 1;
        }
        save[0] = g_eax; save[1] = g_ecx; save[2] = g_edx; save[3] = g_ebx;
        save[4] = g_esi; save[5] = g_edi; save[6] = g_ebp;
        {
            uint32_t esp = g_esp;
            PUSH32(g_esp, ctx);
            PUSH32(g_esp, 0);               /* return address */
            fn();
            g_esp = esp;                    /* cdecl: the caller pops */
        }
        g_eax = save[0]; g_ecx = save[1]; g_edx = save[2]; g_ebx = save[3];
        g_esi = save[4]; g_edi = save[5]; g_ebp = save[6];
        xbox_WakeDelayedThreads();          /* the title polls for this */
        return 1;
    }
    if (param < 32 && !(seen & (1u << param))) {
        seen |= 1u << param;
        fprintf(stderr, "[D3D] software method NO_OPERATION(%u) not handled "
                "(0x1D8C %08X, 0x1D90 %08X)\n", param,
                regs[0x1D8C / 4], regs[0x1D90 / 4]);
    }
    return 0;
}

extern volatile LONG g_prof_swaps;   /* prof.c, NHL_PROF_STALL */

/* D3DDevice_Swap(Flags) */
void sub_003A0AA0(void)
{
    static uint32_t swaps;
    uint32_t flags = ARG(0);
    swaps++;
    TRACE("[D3D] Swap(%X) #%u\n", flags, swaps);
    InterlockedExchange(&s_swaps, (LONG)swaps);
    InterlockedExchange(&g_prof_swaps, (LONG)swaps);
    {
        /* At most s_gpu_frames swaps queued and not yet shown, as D3D bounds
         * how far the CPU runs ahead of the GPU. */
        static uint64_t presents[9];
        GpuCmd cmd;
        cmd.kind = CMD_PRESENT;
        presents[swaps % 9] = gpu_put(&cmd);
        if (swaps > (uint32_t)s_gpu_frames)
            gpu_wait(presents[(swaps - (uint32_t)s_gpu_frames) % 9]);
    }
    roster_fuzz_frame();
    netplay_frame();
    if (frame_log()) {
        static double last;
        double now = s_now_ms();
        fprintf(stderr, "[GAMEF] %u dt %.2f wait %.2f\n", swaps,
                last ? now - last : 0, s_game_wait_ms);
        last = now;
        s_game_wait_ms = 0;
    }
    g_eax = swaps;
    RET(1);
}

/* D3DDevice_Clear(Count, pRects, Flags, Color, Z, Stencil) */
void sub_003A0C50(void)
{
    uint32_t flags = ARG(2), color = ARG(3), z = ARG(4), stencil = ARG(5);
    GpuCmd cmd;
    if (ARG(0))
        TRACE("[D3D] Clear with %u rects (whole surface cleared)\n", ARG(0));
    cmd.kind = CMD_CLEAR;
    cmd.a = flags; cmd.b = color; cmd.c = z; cmd.d = stencil;
    gpu_put(&cmd);
    RET(6);
}

/* D3DDevice_DrawVerticesUP(PrimitiveType, VertexCount, pVertexStreamZeroData,
 * VertexStreamZeroStride): the game's one use (sub_00033CE0) draws four
 * zeroed vertices to flush state at init. Nothing to draw. */
void sub_003A10D0(void)
{
    TRACE("[D3D] DrawVerticesUP(%u, %u) ignored\n", ARG(0), ARG(1));
    RET(4);
}

/* D3DDevice_BeginPush(Count): space for Count dwords. */
void sub_003A16D0(void)
{
    uint32_t count = ARG(0), bytes = count * 4 + 64;

    if (s_push_start)
        fprintf(stderr, "[D3D] BeginPush(%u) while a push is open (%08X)\n",
                count, s_push_start);
    if (bytes > RING_BYTES) {
        fprintf(stderr, "[D3D] BeginPush(%u): larger than the ring\n", count);
        bytes = RING_BYTES;
    }
    if (s_ring_put + bytes > s_ring + RING_BYTES) {
        gpu_drain();                         /* every earlier push has run */
        s_ring_put = s_ring;
    }
    s_push_start = s_ring_put;
    g_eax = s_ring_put;
    RET(1);
}

/* D3DDevice_EndPush(pPush): pPush is one past the last dword written. */
void sub_003A16F0(void)
{
    uint32_t end = ARG(0);

    if (!s_push_start) {
        fprintf(stderr, "[D3D] EndPush(%08X) with no push open\n", end);
    } else if (end < s_push_start || end > s_ring + RING_BYTES) {
        fprintf(stderr, "[D3D] EndPush(%08X) outside the push at %08X\n",
                end, s_push_start);
    } else {
        /* Run on the GPU thread, in order with everything else queued. */
        GpuCmd cmd;
        cmd.kind = CMD_SPAN;
        cmd.a = s_push_start;
        cmd.b = end;
        gpu_put(&cmd);
        s_ring_put = (end + 63) & ~63u;
    }
    s_push_start = 0;
    RET(1);
}

/* 0x004266E0: `mov eax, 1; ret 4` (XbSymbolDatabase leaves it unnamed). The
 * game calls it once with 0 before the device exists and stores the result. */
void sub_003A1CD0(void)
{
    g_eax = 1;
    RET(1);
}

/* ---- XNet (not D3D, but replaced the same way) ----------------------------
 * XNetGetTitleXnAddr(pAddr) / XNetGetDebugXnAddr(pAddr): stdcall wrappers that
 * return XNET_GET_XNADDR_NONE (1) when the stack is not running, else ask the
 * stack. No network card is emulated, so the stack answered PENDING (0) until
 * its DHCP attempts timed out, and the boot code (sub_00045E60) polled both
 * every millisecond for about 20 s. Without a link the answer is NONE: the
 * game then runs as a console with no network cable. pAddr is left alone. */
void sub_003CEA10(void) { g_eax = 1; RET(1); }
void sub_003CEA1B(void) { g_eax = 1; RET(1); }

/* D3DDevice_BlockUntilVerticalBlank(): the next blank of the 60 Hz clock the
 * callback runs on. (NFL 2K5 never calls it; this game does, at 0x247550.) */
void sub_0039F150(void)
{
    uint32_t n = vblank_count();
    while (vblank_count() == n)
        Sleep(1);
    g_eax = 0;
    RET(0);
}

/* ── The idle-time thread ──────────────────────────────────────────────── */

/* The game's frame rate (0x2B09F0, ecx = 30 or 60): the time step of its main
 * loop (0x868494 = 1 / rate) and the vblanks a frame takes (0x4BDA6C). While
 * one is held (0x868488) further requests do nothing. It asks for 30 in the
 * camera shots between plays (0x2BB300) and the faceoff close-ups (0x68A90),
 * whose console frames took over 16 ms: those are timed by the step, and at 60
 * they last as long (measured: 5.05 / 5.03 s, 3.80 / 3.80, faceoffs about 6).
 * Replays (0x2B0D9C, 0x6E6F2) stay at 30: they show one recorded frame per
 * frame drawn, and at 60 the same recording ran in 22.5 s instead of 47.5.
 * NHL_SCENES_60=0: every scene as the game asks. */
void sub_002B09F0(void)
{
    static int up = -1, raised;
    uint32_t rate = g_ecx, was = MEM32(0x4BDA6Cu), from = MEM32(g_esp);
    int held = MEM32(0x868488u) != 0;
    int scene = (from >= 0x2BB300u && from < 0x2BB600u) || (from >= 0x68A90u && from < 0x68BB0u);
    if (up < 0) {
        const char *e = getenv("NHL_SCENES_60");
        up = !e || atoi(e) != 0;
    }
    if (frame_log())
        fprintf(stderr, "[RATE] %u asked from %08X%s, swap %ld, time %.3f\n", rate, from,
                held ? " (held)" : "", (long)s_swaps, (double)GetTickCount64() / 1000.0);
    if (!held || (raised && rate == 30 && !scene)) {    /* (or a replay inside a raised scene) */
        raised = up && rate == 30 && scene;
        if (raised)
            rate = 60;
        MEM32(0x868488u) = 1;
        MEM32(0x868490u) = rate;
        MEMF(0x868494u) = 1.0f / (float)(int32_t)rate;
        if (!held)
            MEM32(0x86848Cu) = was;             /* 0x2B0A50 puts it back */
        MEM32(0x4BDA6Cu) = rate == 30 ? 2 : 1;
    }
    g_eax = was;
    g_esp += 4;                                 /* ret */
}


/* 0x344E0: the loop of the thread 0x34540, which 0x34550 starts at idle
 * priority. It runs a list of registered jobs (0x34440) under a lock, for
 * ever, with no wait: on the console it gets only the time nothing else
 * wants. On a PC it had a core to itself and took the lock millions of times
 * a second, against the main thread. Same steps here; a pass that did nothing
 * worth measuring rests a millisecond. */
extern void sub_00034480(void), sub_00034440(void), sub_00015C05(void);

static void idle_lock_call(uint32_t thunk)      /* Rtl{Enter,Leave}CriticalSection(0x55BDEC) */
{
    recomp_func_t fn = recomp_lookup_kernel(MEM32(thunk));
    PUSH32(g_esp, 0x55BDECu);
    PUSH32(g_esp, 0u);
    fn();
}

void sub_000344E0(void)
{
    while (!MEM32(0x55BC44u)) {                 /* asked to stop */
        LARGE_INTEGER a, b, f;
        if (MEM32(0x55BE08u)) {                 /* somebody waits for the lock */
            PUSH32(g_esp, 0u);
            sub_00034480();
            PUSH32(g_esp, 1u);
            PUSH32(g_esp, 0u);
            sub_00015C05();                     /* Sleep(1) */
        }
        QueryPerformanceCounter(&a);
        idle_lock_call(0x431E54u);
        PUSH32(g_esp, 0u);
        sub_00034440();
        idle_lock_call(0x431E50u);
        QueryPerformanceCounter(&b);
        QueryPerformanceFrequency(&f);
        if ((b.QuadPart - a.QuadPart) * 20000 < f.QuadPart)     /* under 50 us */
            Sleep(1);
    }
    MEM32(0x55BC48u) = 1;
    RET(0);
}

/* The player's own buttons (remap.inc): which pad's player the game asks about, and in what situation. The game has 8 pads,
 * four of each side of an online match; 0x86909C is this machine's side. */
extern void nhl_buttons_asked(int port, int situation);
extern void nhl_buttons_tick(void);
extern void sub_0014D740_gen(void);
void sub_0014D740(void)
{
    const uint32_t pad = g_ecx, first = MEM32(0x86909Cu) * 4;
    if (g_edx && first <= 4)
        for (uint32_t i = 0; i < 4; ++i)
            if (MEM32(0x819478u + (first + i) * 4) == pad) { nhl_buttons_asked((int)i, (int)g_edx); break; }
    sub_0014D740_gen();
}

/* The sync test (sync_test.inc): what it asks before the game's own, which stays as <name>_gen. */
extern void sub_002B60B0_gen(void);
void sub_002B60B0(void);
extern void sub_002B4E00_gen(void);
void sub_002B4E00(void);
extern void sub_002B4E30_gen(void);
void sub_002B4E30(void);
extern void sub_002B4E50_gen(void);
void sub_002B4E50(void);
extern void sub_00032180_gen(void);
void sub_00032180(void);
extern void sub_00032210_gen(void);
void sub_00032210(void);
extern void sub_0012F4C0_gen(void);
void sub_0012F4C0(void);
extern void sub_0021FFB0_gen(void);
void sub_0021FFB0(void);
extern void sub_000430C0(void);
static void np_tick(void);                  /* netplay.inc */
#include "sync_test.inc"

/* Xbox Live's place (live.inc): the generated bodies stay, as <name>_gen. The recompiler (--exclude-manual) reads the list here. */
extern void sub_00011F04_gen(void);
void sub_00011F04(void);
extern void sub_0002CD20_gen(void);
void sub_0002CD20(void);
extern void sub_0021F250_gen(void);
void sub_0021F250(void);
extern void sub_00222280_gen(void);
void sub_00222280(void);
extern void sub_0022A6C0_gen(void);
void sub_0022A6C0(void);
extern void sub_0022B180_gen(void);
void sub_0022B180(void);
extern void sub_0022C4A0_gen(void);
void sub_0022C4A0(void);
extern void sub_0022F460_gen(void);
void sub_0022F460(void);
extern void sub_00236870_gen(void);
void sub_00236870(void);
extern void sub_00237320_gen(void);
void sub_00237320(void);
extern void sub_0023FFD0_gen(void);
void sub_0023FFD0(void);
extern void sub_00240030_gen(void);
void sub_00240030(void);
extern void sub_00240090_gen(void);
void sub_00240090(void);
extern void sub_00240120_gen(void);
void sub_00240120(void);
extern void sub_00276FEE_gen(void);
void sub_00276FEE(void);
extern void sub_00276FF3_gen(void);
void sub_00276FF3(void);
extern void sub_00276FF8_gen(void);
void sub_00276FF8(void);
extern void sub_00276FFD_gen(void);
void sub_00276FFD(void);
extern void sub_00277002_gen(void);
void sub_00277002(void);
extern void sub_00277007_gen(void);
void sub_00277007(void);
extern void sub_00277023_gen(void);
void sub_00277023(void);
extern void sub_0027703F_gen(void);
void sub_0027703F(void);
extern void sub_00277063_gen(void);
void sub_00277063(void);
extern void sub_0027707F_gen(void);
void sub_0027707F(void);
extern void sub_002770A8_gen(void);
void sub_002770A8(void);
extern void sub_002770B1_gen(void);
void sub_002770B1(void);
extern void sub_002770BA_gen(void);
void sub_002770BA(void);
extern void sub_00277125_gen(void);
void sub_00277125(void);
extern void sub_0032AAF0_gen(void);
void sub_0032AAF0(void);
extern void sub_00393F80_gen(void);
void sub_00393F80(void);
extern void sub_003CE969_gen(void);
void sub_003CE969(void);
extern void sub_003CE974_gen(void);
void sub_003CE974(void);
extern void sub_003CE97F_gen(void);
void sub_003CE97F(void);
extern void sub_003CE996_gen(void);
void sub_003CE996(void);
extern void sub_003CE9DA_gen(void);
void sub_003CE9DA(void);
extern void sub_003CE9E9_gen(void);
void sub_003CE9E9(void);
extern void sub_003CEA05_gen(void);
void sub_003CEA05(void);
extern void sub_003E8DC7_gen(void);
void sub_003E8DC7(void);
extern void sub_003E8DD2_gen(void);
void sub_003E8DD2(void);
extern void sub_003E8DDD_gen(void);
void sub_003E8DDD(void);
extern void sub_003E8DE8_gen(void);
void sub_003E8DE8(void);
extern void sub_003E8DF7_gen(void);
void sub_003E8DF7(void);
extern void sub_003E8E02_gen(void);
void sub_003E8E02(void);
extern void sub_003E8E0D_gen(void);
void sub_003E8E0D(void);
extern void sub_003E8E18_gen(void);
void sub_003E8E18(void);
extern void sub_003E8E2E_gen(void);
void sub_003E8E2E(void);
extern void sub_003E8E39_gen(void);
void sub_003E8E39(void);
extern void sub_003E8E48_gen(void);
void sub_003E8E48(void);
extern void sub_003E8E53_gen(void);
void sub_003E8E53(void);
extern void sub_003E8E5E_gen(void);
void sub_003E8E5E(void);
extern void sub_003E8E7C_gen(void);
void sub_003E8E7C(void);
extern void sub_003E8E87_gen(void);
void sub_003E8E87(void);
extern void sub_003E8E96_gen(void);
void sub_003E8E96(void);
extern void sub_003E8EC6_gen(void);
void sub_003E8EC6(void);
extern void sub_003E8ED1_gen(void);
void sub_003E8ED1(void);
extern void sub_003E8EEF_gen(void);
void sub_003E8EEF(void);
extern void sub_003E8EFE_gen(void);
void sub_003E8EFE(void);
extern void sub_003E8F09_gen(void);
void sub_003E8F09(void);
extern void sub_003E8F14_gen(void);
void sub_003E8F14(void);
extern void sub_003E8F1F_gen(void);
void sub_003E8F1F(void);
extern void sub_003E8F2A_gen(void);
void sub_003E8F2A(void);
extern void sub_003E8F4E_gen(void);
void sub_003E8F4E(void);
extern void sub_003E8F59_gen(void);
void sub_003E8F59(void);
extern void sub_003E8F64_gen(void);
void sub_003E8F64(void);
extern void sub_003E8F6F_gen(void);
void sub_003E8F6F(void);
extern void sub_003E8F9C_gen(void);
void sub_003E8F9C(void);
extern void sub_003E8FA7_gen(void);
void sub_003E8FA7(void);
extern void sub_003E8FB2_gen(void);
void sub_003E8FB2(void);
extern void sub_003E8FBD_gen(void);
void sub_003E8FBD(void);
extern void sub_003E8FC8_gen(void);
void sub_003E8FC8(void);
extern void sub_003E8FD3_gen(void);
void sub_003E8FD3(void);
extern void sub_003E8FDE_gen(void);
void sub_003E8FDE(void);
extern void sub_003E9000_gen(void);
void sub_003E9000(void);
extern void sub_003E9021_gen(void);
void sub_003E9021(void);
extern void sub_003E9042_gen(void);
void sub_003E9042(void);
extern void sub_003E904D_gen(void);
void sub_003E904D(void);
extern void sub_003E9058_gen(void);
void sub_003E9058(void);
extern void sub_003E9063_gen(void);
void sub_003E9063(void);
extern void sub_003E906E_gen(void);
void sub_003E906E(void);
extern void sub_003E907D_gen(void);
void sub_003E907D(void);
extern void sub_003E9088_gen(void);
void sub_003E9088(void);
extern void sub_003E90AA_gen(void);
void sub_003E90AA(void);
extern void sub_003E90CC_gen(void);
void sub_003E90CC(void);
extern void sub_003E90FC_gen(void);
void sub_003E90FC(void);
extern void sub_003E9107_gen(void);
void sub_003E9107(void);
extern void sub_003E9116_gen(void);
void sub_003E9116(void);
extern void sub_003E9125_gen(void);
void sub_003E9125(void);
extern void sub_003E9488_gen(void);
void sub_003E9488(void);
extern void sub_003F295C_gen(void);
void sub_003F295C(void);
extern void sub_003F296B_gen(void);
void sub_003F296B(void);
extern void sub_003F297A_gen(void);
void sub_003F297A(void);
extern void sub_003F2985_gen(void);
void sub_003F2985(void);
extern void sub_003F29AF_gen(void);
void sub_003F29AF(void);
extern void sub_003F29BA_gen(void);
void sub_003F29BA(void);
extern void sub_003F29C9_gen(void);
void sub_003F29C9(void);
extern void sub_003F2F60_gen(void);
void sub_003F2F60(void);
extern void sub_003F2F6B_gen(void);
void sub_003F2F6B(void);
extern void sub_003F3E32_gen(void);
void sub_003F3E32(void);
extern void sub_003F3E3D_gen(void);
void sub_003F3E3D(void);
extern void sub_003F3E48_gen(void);
void sub_003F3E48(void);
extern void sub_003F3E53_gen(void);
void sub_003F3E53(void);
extern void sub_003F4099_gen(void);
void sub_003F4099(void);
extern void sub_003FE81F_gen(void);
void sub_003FE81F(void);
extern void sub_00404847_gen(void);
void sub_00404847(void);
extern void sub_00404852_gen(void);
void sub_00404852(void);
extern void sub_00404E26_gen(void);
void sub_00404E26(void);
extern void sub_00404E31_gen(void);
void sub_00404E31(void);
extern void sub_0040556B_gen(void);
void sub_0040556B(void);
extern void sub_00405576_gen(void);
void sub_00405576(void);
extern void sub_0040AA04_gen(void);
void sub_0040AA04(void);
extern void sub_0040AC09_gen(void);
void sub_0040AC09(void);
extern void sub_0040C102_gen(void);
void sub_0040C102(void);
extern void sub_0040C7E1_gen(void);
void sub_0040C7E1(void);
extern void sub_0040C7F0_gen(void);
void sub_0040C7F0(void);
extern void sub_0040C820_gen(void);
void sub_0040C820(void);
extern void sub_0040CD07_gen(void);
void sub_0040CD07(void);
extern void sub_0040CD16_gen(void);
void sub_0040CD16(void);
extern void sub_002CD680_gen(void);
void sub_002CD680(void);
extern void sub_0021F5B0_gen(void);
void sub_0021F5B0(void);
extern void sub_00231010_gen(void);
void sub_00231010(void);
extern void sub_00220820_gen(void);
void sub_00220820(void);
extern void sub_00224510_gen(void);
void sub_00224510(void);
extern void sub_0022B270_gen(void);
void sub_0022B270(void);
extern void sub_00233B80(void), sub_00223B60(void), sub_002B4D10(void), sub_0038B8C0(void), sub_00177940(void);
extern void nhl_to_launcher(int online);        /* main.c */
#include "netplay.inc"
#include "live.inc"

/* The franchise lineup bug (roster_fix.inc): the generated bodies stay, as <name>_gen. */
extern void sub_0037FED0_gen(void);
void sub_0037FED0(void);
extern void sub_0037CA60_gen(void);
void sub_0037CA60(void);
extern void sub_0037D230(void), sub_0037F590(void), sub_0037D6C0(void), sub_00380060(void);
extern void sub_00080530_gen(void);
void sub_00080530(void);
extern void sub_0008F820_gen(void);
void sub_0008F820(void);
extern void sub_00382540(void), sub_0007ED60(void), sub_0008FB70(void), sub_0037C990(void), sub_0037B7A0(void), sub_00055250(void);
static void fuzz_count(int farm);            /* roster_fuzz.inc */
#include "roster_fix.inc"
extern void sub_0037B220(void), sub_0037B250(void), sub_0037B270(void), sub_0037F8C0(void), sub_0037F830(void), sub_0037D070(void),
    sub_00088160(void), sub_000883D0(void), sub_000808D0(void), sub_00081AD0(void), sub_00081B10(void), sub_00082340(void), sub_000B2AE0(void), sub_002CD6B0(void), sub_000B2D50(void), sub_000B2F20(void), sub_0037F560(void), sub_00080C90(void);
#include "roster_fuzz.inc"
