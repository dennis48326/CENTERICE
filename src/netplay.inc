/* A match between two copies of the game (README "Play online"). The game's own online play does the work: once both have the same
 * agreement it exchanges the pads and nothing else, tick by tick, and each side runs the whole match. Xbox Live, which carried
 * the packets, is replaced here; the opponent comes from the server (live.inc), the connection between the two PCs is net_link.h.
 * ESPN NFL 2K5's and NBA 2K5's src/netplay.inc are the same for those games: the functions here are the twins of those there. */
#include <stdarg.h>
#include "net_link.h"


#define NP_PROTOCOL 1u                  /* one more for every change that makes a match come out differently, or its packets */
#define NP_SOCKET   0x00825F58u         /* the game's match socket */
#define LV_CHALLENGE 0x0084A440u        /* its socket for challenges (live.inc) */
#define NP_PEER     0x00826560u         /* the other side's address, as far as the game knows; then its port */
#define NP_AGREED   0x0084AE40u         /* the agreement: users, teams, settings, seed (0x222E80), 0x1B8 bytes */
#define NP_OWN      0x00826710u         /* our four users of 0x30 bytes: name, number, flags */
#define NP_OTHER    0x008267D0u         /* the other side's */
#define NP_SLOTS    0x0082CDD0u         /* everybody in the match, 8 of 0x3C bytes: in use, ours, which, name, number */
#define NP_IN_SLOTS 0x0082CFB0u         /* how many */
#define NP_STARTS   0x00826488u         /* 1: a match is about to start */
#define NP_SESSION  0x0082648Cu         /* 1, 2: the match is on */
#define NP_NUMBER   0x008265C1u         /* of our last packet that wanted an answer; the other side's: one before */
#define NP_PIECE    0x008265CCu         /* how long a piece (packet 8) the game waits for now */
#define NP_TROUBLE  0x0086BEC8u         /* the game's own "a network problem has been encountered" */

#define NP_RULES(at) (MEM32(0x8193C8) + (at))
#define NP_RULES_BYTES 0x1E8u         /* +0x2FC: rules, level, 2 x 22 sliders, camera (0x177940 sets them all) */
static struct {
    int on, side, lost, differ, kept;
    uint8_t own_settings[NP_RULES_BYTES + 5 * 4];
    int bad[NL_CHECKS];
    uint32_t tick, first[NL_CHECKS];
    struct { uint32_t tick; uint16_t v[NL_CHECKS]; } own[512];
    NlChecks batch;
    ULONGLONG told;
} s_np;
static NlPlayer s_np_me;
static const char *const np_names[NL_CHECKS] = {"random numbers", "third random numbers", "clock and state", "puck", "skaters", "settings"};

static int live_on(void);
static int lv_socket(uint32_t s);
static uint32_t lv_tell(uint32_t to, const void *data, uint32_t bytes);
static uint32_t lv_told(uint32_t to, uint32_t room, uint32_t from, uint32_t port);
static void live_left(void);

/* Two copies' lines have the same clock (this PC's), in seconds. */
static void np_log(const char *format, ...)
{
    char text[1024];
    va_list v;
    va_start(v, format);
    vsnprintf(text, sizeof text, format, v);
    va_end(v);
    fprintf(stderr, "[NET] %.2f %s", GetTickCount64() % 10000000 / 1000.0, text);
}

static int np_on(void) { return s_np.on; }
void netplay_quit(void) { nl_close(); }

/* Calls a function of the game: arguments in ecx / edx (+ pushed ones), which it pops itself. */
static uint32_t np_call(void (*fn)(void), uint32_t ecx, uint32_t edx)
{
    g_ecx = ecx;
    g_edx = edx;
    PUSH32(g_esp, 0);
    fn();
    return g_eax;
}

static uint32_t np_hash(uint32_t h, uint32_t va, uint32_t bytes)
{
    uint32_t i;
    for (i = 0; i < bytes; i += 4) h = (h ^ MEM32(va + i)) * 16777619u;
    return h;
}

/* Is this a packet the game would send, and one it can take? It did not have to ask: Xbox Live let nobody else in. The first byte
 * is the kind; with 0x80 it wants an answer and a number follows, with 0x40 it is that answer (0x2200B0, 0x221700).
 * 1: pads: the tick, then records whose first byte says how long they are (0x2B4B00), or one byte that asks for them again.
 * 7: a hello. 8: the button settings and rules of a side's four players (0x3590A0), as long as the game waits for.
 * Not let through: 4, who hears whom, and 5, the leagues'. */
static int np_sound(const uint8_t *b, int n)
{
    const int kind = b[0] & 0x3F;
    int at = 2;
    if (n < 2) return 0;
    if (b[0] & 0x40) return n == 2;
    if (kind == 7) return n == 2;
    if (kind == 8) return (b[0] & 0x80) && n == 2 + 0x170;
    if (b[0] != 1 || n > 0x301) return 0;
    while (at < n) at += (int)MEM32(0x496498 + 4 * (b[at] & 31));
    return n == 2 || at == n;
}

/* NHL_NET_CHECK=1: every packet that is not pads is written down. */
static void np_note(const char *what, const uint8_t *b, int n, int well)
{
    const char *e = getenv("NHL_NET_CHECK");
    if (e && *e == '1' && b[0] != 1) np_log("%s %02X, number %d, %d bytes%s; ours %d, theirs %d\n", what, b[0], n > 1 ? b[1] : -1, n, well ? "" : " NOT TAKEN", MEM8(NP_NUMBER), MEM8(NP_NUMBER - 1));
}

/* The game's sockets: open (0x23FFD0, ecx = its five words; address, port, where to), close, send, receive. With a server there:
 * the one for challenges goes through it, the match socket is quiet until there is a match, the others do not open. */
static void np_open(void (*own)(void))
{
    const uint32_t s = g_ecx, ok = lv_socket(s);
    if (!live_on()) { own(); return; }
    MEM32(s) = ok ? 1 : 0xFFFFFFFF;
    MEM32(s + 4) = MEM32(s + 8) = MEM32(s + 12) = MEM32(s + 16) = 0;
    g_eax = ok;
    RET(3);
}
void sub_0023FFD0(void) { np_open(sub_0023FFD0_gen); }
void sub_00240030(void) { np_open(sub_00240030_gen); }
void sub_00393F80(void)
{
    if (!live_on()) { sub_00393F80_gen(); return; }
    MEM32(g_ecx) = 0xFFFFFFFF;
    RET(0);
}
void sub_00240090(void)                 /* edx data; length, address, port */
{
    const uint32_t bytes = MEM32(g_esp + 4);
    if (!live_on()) { sub_00240090_gen(); return; }
    if (g_ecx == LV_CHALLENGE) g_eax = lv_tell(MEM32(g_esp + 8), (const void *)XBOX_PTR(g_edx), bytes);
    else {
        g_eax = np_on() && g_ecx == NP_SOCKET && bytes <= 1024 && nl_send((const void *)XBOX_PTR(g_edx), (int)bytes) ? bytes : 0;
        if (g_ecx == NP_SOCKET && bytes) np_note("sent", (const uint8_t *)XBOX_PTR(g_edx), (int)bytes, g_eax != 0);
    }
    RET(3);
}

/* The packets with numbers (np_sound): each side sends one, waits for the other's with the same number and for the answer to its own
 * (0x221910), then sends the next. When this PC was held up for a moment, the answer and the other side's next one are read together;
 * then the numbers are not the same again and both wait until they give up: "Unable to synchronize the consoles". So: the next one
 * waits here until we are there, and one from before, sent again because our answer was lost, only gets its answer.
 * 1 = the game may have it. NHL_NET_HITCH=<ms> (tests): before the game, packets are only read once in so long; NHL_NET_AS_WAS=1: without this. */
static struct { int n; uint8_t b[1100]; } s_np_next;
static int np_in_turn(const uint8_t *b, int n)
{
    const uint8_t ours = MEM8(NP_NUMBER);
    uint8_t answer[2];
    if (!(b[0] & 0x80) || b[1] == ours || getenv("NHL_NET_AS_WAS")) return 1;
    if (b[1] == (uint8_t)(ours + 1)) {
        memcpy(s_np_next.b, b, n);
        s_np_next.n = n;
        return 0;
    }
    answer[0] = (uint8_t)((b[0] & 0x3F) | 0x40);
    answer[1] = b[1];
    nl_send(answer, 2);
    return 0;
}
static int np_hitch(void)
{
    static int every = -1;
    if (every < 0) { const char *e = getenv("NHL_NET_HITCH"); every = e ? atoi(e) : 0; }
    return every > 20 && MEM32(NP_SESSION) == 1 && GetTickCount64() % every > 20;
}

void sub_00240120(void)                 /* edx room; its size, where the sender's address and port go */
{
    const uint32_t room = MEM32(g_esp + 4), from = MEM32(g_esp + 8), port = MEM32(g_esp + 12);
    uint8_t b[1100];
    int n = 0;
    if (!live_on()) { sub_00240120_gen(); return; }
    if (g_ecx == LV_CHALLENGE) { g_eax = lv_told(g_edx, room, from, port); RET(3); return; }
    if (np_on() && g_ecx == NP_SOCKET && s_np_next.n && s_np_next.b[1] == MEM8(NP_NUMBER)) {
        memcpy(b, s_np_next.b, n = s_np_next.n);
        s_np_next.n = 0;
    } else if (np_on() && g_ecx == NP_SOCKET && !np_hitch())
        while ((n = nl_recv(b, sizeof b)) > 0) {
            const int well = (uint32_t)n <= room && np_sound(b, n);
            np_note("came", b, n, well);
            if (well && np_in_turn(b, n)) break;
        }
    if (n > 0) {
        memcpy((void *)XBOX_PTR(g_edx), b, n);
        if (from) MEM32(from) = MEM32(NP_PEER);
        if (port) MEM16(port) = 32000;
    }
    g_eax = n > 0 ? n : 0;
    RET(3);
}

/* Is the cable in: yes. */
void sub_0002CD20(void) { if (!live_on()) { sub_0002CD20_gen(); return; } MEM32(0x5541B0) = 1; RET(0); }

/* Somebody leaves the table of players (ecx), without the voice chat. */
void sub_0022B270(void)
{
    const uint32_t at = NP_SLOTS + 0x3C * (g_ecx & 7);
    if (!np_on()) { sub_0022B270_gen(); return; }
    if (MEM32(at)) --MEM32(NP_IN_SLOTS);
    memset((void *)XBOX_PTR(at), 0, 0x3C);
    RET(0);
}

/* The table of players from both sides' four users (ecx = our side): a side's four pads follow each other. */
void sub_0021F5B0(void)
{
    int side, i;
    if (!np_on()) { sub_0021F5B0_gen(); return; }
    memset((void *)XBOX_PTR(NP_SLOTS), 0, 8 * 0x3C);
    MEM32(NP_IN_SLOTS) = 0;
    for (side = 0; side < 2; ++side)
        for (i = 0; i < 4; ++i) {
            const uint32_t from = (side == s_np.side ? NP_OWN : NP_OTHER) + 0x30 * i, at = NP_SLOTS + 0x3C * (4 * side + i);
            if (!MEM16(from)) continue;
            MEM32(at) = 1;
            MEM32(at + 4) = side == s_np.side;
            MEM32(at + 8) = i;
            memcpy((void *)XBOX_PTR(at + 0x10), (const void *)XBOX_PTR(from), 0x20);
            memcpy((void *)XBOX_PTR(at + 0x30), (const void *)XBOX_PTR(from + 0x20), 12);
            ++MEM32(NP_IN_SLOTS);
        }
    RET(0);
}

/* The pads of a tick are not both there (ecx = 1): the game's wait, at once over when the other side has left. */
void sub_00224510(void)
{
    if (np_on() && g_ecx == 1 && nl_gone() && !s_np.lost) {
        s_np.lost = 1;
        np_log("tick %u: the other side has left\n", s_np.tick);
        np_call(sub_00223B60, 1, 0);    /* "Connection with opponent lost" */
        g_ecx = 1;
    }
    sub_00224510_gen();
}

/* ---- the start ---- */

/* Our own settings, to have them back after the match: those of the match (0x234240). */
static void np_settings(int back)
{
    const struct { uint32_t at, bytes; } of[] = {{NP_RULES(0x2FC), NP_RULES_BYTES}, {NP_RULES(0x8CC), 4}, {0x4D6E64, 4}, {0x4D6E74, 4}, {0x7FB070, 4}, {0x7FAFD0, 4}};
    uint8_t *p = s_np.own_settings;
    int i;
    if (s_np.kept != back) return;
    for (i = 0; i < 6; p += of[i++].bytes)
        if (back) memcpy((void *)XBOX_PTR(of[i].at), p, of[i].bytes);
        else memcpy(p, (const void *)XBOX_PTR(of[i].at), of[i].bytes);
    s_np.kept = !back;
}

/* NHL_NET_SCRAMBLE=1 (tests, one side): other settings than usual, all those the agreement does not carry. */
static void np_scramble(void)
{
    const char *e = getenv("NHL_NET_SCRAMBLE");
    uint32_t at, n = 0;
    if (!e || *e != '1') return;
    for (at = NP_RULES(0x2FC); at < NP_RULES(0x2FC) + NP_RULES_BYTES; at += 4) {
        const uint32_t v = MEM32(at);
        if (v < 2) MEM32(at) = !v;
        else if (v >= 0x3D000000u && v <= 0x3F800000u) MEMF(at) = MEMF(at) > 0.5f ? 0.2f : 0.9f;
        else continue;
        ++n;
    }
    np_log("%u settings changed for the test\n", n);
}

static void np_start(int side)
{
    np_settings(0);
    np_scramble();
    memset((void *)XBOX_PTR(NP_RULES(0x2FC)), 0x86, NP_RULES_BYTES);    /* as at the start: 0x177940 leaves a few bytes out */
    MEM8(NP_RULES(0x421)) = 0;
    np_call(sub_00177940, NP_RULES(0x2FC), 0);                  /* both from the usual settings; the agreed ones come on top (0x234310) */
    s_np.side = side;
    s_np.on = 1;
    s_np.lost = s_np.differ = 0;
    s_np.tick = 0;
    s_np_next.n = 0;
    memset(s_np.bad, 0, sizeof s_np.bad);
    memset(s_np.own, 0xFF, sizeof s_np.own);
    np_call(sub_0038B8C0, 0, 0);                                /* both with the rosters of the disc */
}

static void np_report(void)
{
    char text[256];
    int i;
    nl_stats(text, sizeof text);
    np_log("the online match is over after %u ticks; %s\n", s_np.tick, text);
    for (i = 0; i < (int)NL_CHECKS; ++i)
        if (s_np.bad[i]) np_log("  %s: %d differ, first at tick %u\n", np_names[i], s_np.bad[i], s_np.first[i]);
    if (!s_np.differ) np_log("  the two matches were the same\n");
}

/* After every picture: is the match over, and gone? Then the online menus go on. */
void netplay_frame(void)
{
    static int idle;
    static uint32_t was;
    uint32_t now;
    if (!np_on()) return;
    now = MEM32(NP_SESSION) | MEM32(NP_STARTS) << 4 | (MEM32(0x8193CC) != 0) << 8;
    if (now != was) np_log("tick %u: session %u, starts %u, a match there %u\n", s_np.tick, now & 15, now >> 4 & 15, now >> 8);
    was = now;
    idle = !now ? idle + 1 : 0;
    if (idle < 30) return;
    np_report();
    nl_close();
    np_settings(1);
    s_np.on = 0;
    live_left();
}

/* What has to be the same on both PCs: this port's part of a match, the game, and its data: 64 pieces of each file and its size, so
 * another release or a changed file is noticed, a small change not always; the checksums during the match notice that. */
static uint32_t np_file(uint32_t h, const char *path, int pieces)
{
    static uint8_t b[1 << 16];
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    LARGE_INTEGER size, at;
    DWORD n, i;
    int k;
    if (f == INVALID_HANDLE_VALUE || !GetFileSizeEx(f, &size)) { if (f != INVALID_HANDLE_VALUE) CloseHandle(f); return h * 16777619u ^ 1; }
    h = (h ^ (uint32_t)size.QuadPart) * 16777619u;
    for (k = 0; !pieces || k < pieces; ++k) {
        if (pieces) {
            at.QuadPart = size.QuadPart / pieces * k & ~(LONGLONG)4095;
            SetFilePointerEx(f, at, NULL, FILE_BEGIN);
        }
        if (!ReadFile(f, b, pieces ? 4096 : sizeof b, &n, NULL) || !n) break;
        for (i = 0; i < n; ++i) h = (h ^ b[i]) * 16777619u;
    }
    CloseHandle(f);
    return h;
}
const char *nhl_game_files(void);       /* main.c */
static void np_identity(NlPlayer *me, const char *name)
{
    char path[1200];
    int i;
    memset(me, 0, sizeof *me);
    me->protocol = NP_PROTOCOL;
    snprintf(path, sizeof path, "%s\\default.xbe", nhl_game_files());
    me->game = np_file(2166136261u, path, 0);
    me->data = 2166136261u;
    for (i = 0; i < 16; ++i) {
        snprintf(path, sizeof path, "%s\\vcdata\\%X", nhl_game_files(), i);
        me->data = np_file(me->data, path, 64);
    }
    for (i = 0; i < 15 && name[i]; ++i) me->name[i] = (uint8_t)name[i];
}

/* ---- are the two matches the same? ---- */

/* NHL_NET_DUMP=<file>:<tick>,<tick>,...  writes the game's variables on these ticks, to compare two copies. */
static void np_dump(uint32_t at)
{
    const char *e = getenv("NHL_NET_DUMP"), *t = e ? strrchr(e, ':') : NULL;
    if (!t) return;
    for (++t; *t; t += strcspn(t, ","), t += *t == ',')
        if (strtoul(t, NULL, 0) == at) {
            char name[300];
            FILE *f;
            snprintf(name, sizeof name, "%.*s.%u", (int)(strrchr(e, ':') - e), e, at);
            f = fopen(name, "wb");
            if (f) { fwrite((const void *)XBOX_PTR(0x431E00), 1, 0x5CE000, f); fclose(f); }     /* .rdata to the end of .data */
        }
}

/* What the sync test found to be the same on both (st_look). */
static void np_look(uint32_t sum[NL_CHECKS])
{
    uint32_t v[ST_CHECKS];
    memset(sum, 0, NL_CHECKS * sizeof *sum);
    st_look(v);
    sum[0] = v[ST_RNG];
    if (!MEM32(0x8193CC) || MEM32(NP_SESSION) != 2) return;     /* (what an earlier match left) */
    sum[1] = v[ST_RNG3];
    sum[2] = v[ST_CLOCK] ^ v[ST_STEP] * 31 ^ v[ST_STATE] * 961;
    sum[3] = v[ST_PUCK];
    sum[4] = v[ST_TEAM1] ^ v[ST_TEAM2] * 31;
    sum[5] = np_hash(2166136261u, NP_RULES(0x2FC), NP_RULES_BYTES);
}

/* Once a tick, when the game has read the pads (sync_test.inc, 0x2B60B0). The game compares one byte of the random numbers a tick, which
 * does not notice a puck that lies elsewhere; so both sides send short checksums of what matters as well. */
static void np_tick(void)
{
    uint32_t sum[NL_CHECKS], i, k, at;
    static NlChecks c;
    static int have;
    if (!np_on() || !np_call(sub_002B4D10, 0, 0)) return;
    at = MEM32(0x8690A0) - MEM32(0x8690A8);     /* the tick now played: pads are sent so many ahead */
    if (!s_np.tick) { have = 0; np_log("exchanging pads, %u ticks ahead\n", MEM32(0x8690A8)); }
    ++s_np.tick;
    {   /* NHL_NET_GOAL=<tick>:<team>, the same in both copies: a goal (0x38C070's) for a test, random buttons hardly score */
        static const char *goal; static int asked; unsigned when, team;
        if (!asked) { asked = 1; goal = getenv("NHL_NET_GOAL"); }
        if (goal && sscanf(goal, "%u:%u", &when, &team) == 2 && when == at && team < 2 && MEM32(0x8193CC))
            ++MEM16(MEM32(0x8193C8) + 0x3DFC + 0x1154 + team * 0x48 + 8 + 8 * 2), ++MEM32(0x8195D8 + team * 4);
    }
    np_look(sum);
    np_dump(at);
    s_np.own[at % 512].tick = at;
    if (at % NL_BATCH == 0) s_np.batch.tick = at;
    for (i = 0; i < NL_CHECKS; ++i) s_np.batch.v[at % NL_BATCH][i] = s_np.own[at % 512].v[i] = (uint16_t)(sum[i] ^ sum[i] >> 16);
    if (at % NL_BATCH == NL_BATCH - 1 && s_np.batch.tick == at - (NL_BATCH - 1)) nl_send_checks(&s_np.batch);
    while (have || (have = nl_recv_checks(&c)) != 0) {
        if ((int)(c.tick + NL_BATCH - 1 - at) > 0) break;   /* the other side is ahead: later */
        have = 0;
        for (k = 0; k < NL_BATCH; ++k) {
            const uint32_t t = c.tick + k, o = t % 512;
            if (s_np.own[o].tick != t) continue;            /* (long ago) */
            for (i = 0; i < NL_CHECKS; ++i)
                if (s_np.own[o].v[i] != c.v[k][i] && !s_np.bad[i]++) {
                    s_np.first[i] = t;
                    s_np.differ = 1;
                    np_log("tick %u: %s differ\n", t, np_names[i]);
                }
        }
    }
    if (s_np.differ && !getenv("NHL_NET_KEEP")) MEM32(NP_TROUBLE) = 1;
    if (GetTickCount64() - s_np.told > 10000) {
        char text[256];
        s_np.told = GetTickCount64();
        nl_stats(text, sizeof text);
        np_log("tick %u (%u ahead)%s; %s\n", at, MEM32(0x8690A8), s_np.differ ? " NOT THE SAME" : "", text);
    }
}
