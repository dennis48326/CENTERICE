/* The sync test (README "Sync test"): does a match played again from its inputs come out the same? That is what an
 * online match needs: both sides run the whole match and exchange the pads only. NFL 2K5's (sync_test.inc there), whose
 * online code this game has too.
 *   NHL_SYNC_RECORD=<file>  writes every tick's pads, as the game reads them, and what the match looks like.
 *   NHL_SYNC_PLAY=<file>    gives the game those pads again, tick by tick, and compares.
 *   NHL_SYNC_TICKS=<n>      ends it after n ticks (60 a second).
 *   NHL_SYNC_DUMP=<file>:<tick>,..   all of the game's memory on these ticks, to compare two runs (analysis/syncdiff.py).
 *   NHL_SYNC_TRACE=<a>:<b>  who draws the match's random numbers in these ticks.
 *   NHL_SYNC_WAIT=<n>      the recording waits n ticks for the slower side (120): more if playbacks say "too slow".
 *   NHL_SYNC_SEED2=<n>      the generator that is not part of the match starts elsewhere once the match is there.
 * As online (0x223B90), a tick is 1/60 s whatever the frame took, and the match's random numbers (0x868A30) start from an
 * agreed seed. The other generator (0x55B9F0) is not agreed on online, but picks the teams of a quick game: it is agreed on
 * here until the match loads. The game's tick (0x43140) calls 0x2B60B0 once, for the pads. */

#define ST_MAGIC 0x33544E48u        /* "HNT3" */
#define ST_PADS  0x0086BED4u        /* 8 pads of 0x244 bytes, the first four are this machine's */
#define ST_RNG_A 0x00868A30u        /* the match's; 0x1C0 bytes each */
#define ST_RNG_B 0x0055B9F0u
#define ST_RNG_C 0x00754F70u        /* seeded with 1 when a match loads (0x75484) */
enum { ST_RNG, ST_RNG3, ST_CLOCK, ST_STEP, ST_STATE, ST_PUCK, ST_TEAM1, ST_TEAM2, ST_RNG2, ST_CHECKS };
static const char *const st_names[ST_CHECKS] = {"random numbers", "third random numbers", "match clock", "time step",
                                                "state of play", "puck", "first team's skaters", "second team's skaters",
                                                "second random numbers (not part of the match)"};
typedef struct { uint32_t v[ST_CHECKS]; uint32_t waits; uint32_t pad[4][15]; } StTick;

static uint32_t st_call(void (*fn)(void), uint32_t ecx, uint32_t edx)
{
    g_ecx = ecx;
    g_edx = edx;
    PUSH32(g_esp, 0);
    fn();
    return g_eax;
}
static uint32_t st_hash(uint32_t h, uint32_t va, uint32_t bytes)
{
    uint32_t i;
    for (i = 0; i < bytes; i += 4) h = (h ^ MEM32(va + i)) * 16777619u;
    return h;
}
/* somebody on the ice, or the puck: where, and which way (0 when there is no match) */
static uint32_t st_body(uint32_t h, uint32_t o)
{
    uint32_t at;
    if (o < 0x80000000u || o >= 0x84000000u) return h;
    at = MEM32(o + 0x18A4);
    if (at >= 0x10000u) h = st_hash(h, at, 12);
    return (h ^ MEM16(o + 0x96C)) * 16777619u;
}
static uint32_t st_team(uint32_t t)
{
    uint32_t h = 2166136261u, i;
    if (t < 0x80000000u || t >= 0x84000000u) return 0;
    for (i = 0; i < 26; ++i) h = st_body(h, MEM32(t + 0x1C + 4 * i));
    return h;
}
static void st_look(uint32_t *v)
{
    memset(v, 0, ST_CHECKS * sizeof *v);
    v[ST_RNG] = st_hash(2166136261u, ST_RNG_A, 0x1C0);
    v[ST_RNG2] = st_hash(2166136261u, ST_RNG_B, 0x1C0);
    v[ST_RNG3] = st_hash(2166136261u, ST_RNG_C, 0x1C0);
    v[ST_CLOCK] = MEM32(0x8194EC);
    v[ST_STEP] = MEM32(0x868478);
    v[ST_STATE] = MEM32(0x8195B8) << 16 ^ MEM32(0x8195BC);
    if (MEM32(0x8193CC)) {              /* a match is there (0xE7940 .. 0xE80D0) */
        v[ST_PUCK] = st_body(2166136261u, MEM32(0x8194D4));
        v[ST_TEAM1] = st_team(MEM32(0x8194E0));
        v[ST_TEAM2] = st_team(MEM32(0x8194DC));
    }
}

/* Online, a side that has finished loading says so (0x2B4E00, ecx = which wait) and goes on when both have (0x2B4E30):
 * on the same tick for both, however long each took. Offline nobody waits. Here the recording waits st_wait ticks more
 * and keeps the ticks its waits ended on (StTick.waits, a bit each); a playback ends them on the same ones. */
static uint32_t st_wait = 120;
static int st_mode = -1;                /* 0 off, 1 record, 2 play */
static uint32_t st_tick, st_end[32], st_waiting, st_owed;    /* owed: ended in the recording, we are not there yet */
static uint32_t st_missed;              /* 1 + the first tick with such a wait: online the other side would have waited for us */
static int st_trace(void)
{
    static uint32_t from = 1, to;
    if (from > to && !to) { const char *e = getenv("NHL_SYNC_TRACE"); to = 1; from = 2; if (e) sscanf(e, "%u:%u", &from, &to); }
    return st_mode > 0 && st_tick >= from && st_tick <= to;
}
void sub_002B4E00(void)
{
    const uint32_t id = g_ecx & 31;
    if (st_mode <= 0) { sub_002B4E00_gen(); return; }
    st_end[id] = st_tick + st_wait;
    if (st_owed >> id & 1) { st_owed &= ~(1u << id); fprintf(stderr, "[SYNC] %u wait %u: here at last\n", st_tick, id); }
    else st_waiting |= 1u << id;
    fprintf(stderr, "[SYNC] %u wait %u: here (from %X)\n", st_tick, id, MEM32(g_esp));
    RET(0);
}
void sub_002B4E30(void)
{
    if (st_mode <= 0) { sub_002B4E30_gen(); return; }
    g_eax = !(st_waiting >> (g_ecx & 31) & 1);
    RET(0);
}
void sub_002B4E50(void)
{
    if (st_mode <= 0) { sub_002B4E50_gen(); return; }
    st_waiting &= ~(1u << (g_ecx & 31));
    RET(0);
}
void sub_0012F4C0(void)                 /* the match clock goes on: by 1/60 s online (0x81942C), else by the machine's timer */
{
    const uint32_t was = MEM32(0x81942C);
    if (st_mode > 0) MEM32(0x81942C) = 1;
    sub_0012F4C0_gen();
    MEM32(0x81942C) = was;
}
/* "Is this an online match?" The match itself asks it to leave out what depends on how fast a machine loads (cutscenes:
 * 0x45AD0, 0x502F6, 0x50383, 0x514B6) and to hold 60 frames a second again after what let go of them (0x6B6A8, 0xA4D05,
 * 0xCD099, 0xCD316, 0xCD589, 0xCDF73). It hears yes here. The network code, and what 0x53CA8 sets up, do not. */
void sub_0021FFB0(void)
{
    const uint32_t from = MEM32(g_esp);
    sub_0021FFB0_gen();
    if (st_mode > 0 && from > 0x44000u && from < 0xDA000u && from != 0x53C9Eu && from != 0x53CADu)
        g_eax = 1;
}
void sub_00032180(void)                 /* a random number (ecx = which generator) */
{
    if (st_trace() && g_ecx != ST_RNG_B) {
        char line[200];
        int n = snprintf(line, sizeof line, "[SYNC] %u draw %c from", st_tick, g_ecx == ST_RNG_A ? 'A' : 'C');
        uint32_t k, w;
        for (k = 0; k < 60 && n < 150; ++k)     /* what looks like code on its stack: its callers, mostly */
            if ((w = MEM32(g_esp + 4 * k)) > 0x11005u && w < 0x39EE00u && (MEM8(w - 5) == 0xE8 || MEM8(w - 2) == 0xFF || MEM8(w - 3) == 0xFF))
                n += snprintf(line + n, sizeof line - n, " %X", w);
        fprintf(stderr, "%s\n", line);
    }
    sub_00032180_gen();
}
void sub_00032210(void)                 /* seeds one (ecx, edx) */
{
    if (st_mode > 0) fprintf(stderr, "[SYNC] %u seed of %X: %X from %X\n", st_tick, g_ecx, g_edx, MEM32(g_esp));
    sub_00032210_gen();
}

static void st_dump(void)
{
    static const char *e;
    static int init;
    const char *t;
    if (!init) { init = 1; e = getenv("NHL_SYNC_DUMP"); if (e) e = _strdup(e); }
    if (!e || !(t = strrchr(e, ':'))) return;
    for (++t; *t; t += strcspn(t, ","), t += *t == ',')
        if (strtoul(t, NULL, 0) == st_tick) {
            char name[400];
            FILE *f;
            uint32_t at;
            static const uint8_t none[4096];
            snprintf(name, sizeof name, "%.*s.%u", (int)(strrchr(e, ':') - e), e, st_tick);
            f = fopen(name, "wb");
            for (at = 0; f && at < 0x8000000u; at += 4096) {       /* (64 MB from 0, then from 0x80000000; a page that is not there: zeros) */
                MEMORY_BASIC_INFORMATION m;
                const void *p = (const void *)XBOX_PTR(at < 0x4000000u ? at : at + 0x7C000000u);
                const int ok = VirtualQuery(p, &m, sizeof m) && m.State == MEM_COMMIT && !(m.Protect & (PAGE_NOACCESS | PAGE_GUARD));
                fwrite(ok ? p : none, 1, 4096, f);
            }
            if (f) fclose(f);
        }
}

static void st_end_run(int bad)
{
    fflush(stderr);
    ExitProcess(bad);
}

void sub_002B60B0(void)
{
    static FILE *f;
    static int mixed;
    static uint32_t last, seed2, bad[ST_CHECKS], first[ST_CHECKS];
    StTick t, was;
    uint32_t i, k;

    nhl_buttons_tick();                         /* remap.inc */
    if (st_mode == 0) { sub_002B60B0_gen(); np_tick(); return; }
    if (st_mode < 0) {
        const char *r = getenv("NHL_SYNC_RECORD"), *p = getenv("NHL_SYNC_PLAY"), *n = getenv("NHL_SYNC_TICKS"), *s = getenv("NHL_SYNC_SEED2");
        uint32_t head[2] = {ST_MAGIC, 20040830u};
        const uint32_t ecx = g_ecx, edx = g_edx;
        st_mode = 0;
        if (r && *r) { f = fopen(r, "wb"); st_mode = 1; if (f) fwrite(head, 4, 2, f); }
        else if (p && *p) { f = fopen(p, "rb"); st_mode = 2; if (f && (fread(head, 4, 2, f) != 2 || head[0] != ST_MAGIC)) { fclose(f); f = NULL; } }
        if (st_mode && !f) { fprintf(stderr, "[SYNC] cannot use the file\n"); st_mode = 0; }
        if (st_mode) {
            last = n ? (uint32_t)strtoul(n, NULL, 0) : 0;
            if (getenv("NHL_SYNC_WAIT")) st_wait = (uint32_t)strtoul(getenv("NHL_SYNC_WAIT"), NULL, 0);
            seed2 = s ? (uint32_t)strtoul(s, NULL, 0) : 0;
            st_call(sub_000430C0, 1, 0);        /* 60 a second, held */
            st_call(sub_00032210, ST_RNG_A, head[1]);
            st_call(sub_00032210, ST_RNG_B, head[1] + 1);
            fprintf(stderr, "[SYNC] %s\n", st_mode == 1 ? "recording" : "playing back");
        }
        g_ecx = ecx; g_edx = edx;
        if (!st_mode) { sub_002B60B0_gen(); np_tick(); return; }
    }
    sub_002B60B0_gen();
    st_look(t.v);
    st_dump();
    if (seed2 && !mixed && MEMF(0x8194EC) > 0.0f) { mixed = 1; st_call(sub_00032210, ST_RNG_B, seed2); }
    for (i = 0; i < 4; ++i) {
        const uint32_t p = ST_PADS + 0x244 * i;
        t.pad[i][0] = MEM32(p + 0x154); t.pad[i][1] = MEM32(p + 0x158); t.pad[i][2] = MEM32(p + 0x170);
        for (k = 0; k < 12; ++k) t.pad[i][3 + k] = MEM32(p + 0x1E4 + 8 * k);
    }
    if (st_tick % 1800 == 0) fprintf(stderr, "[SYNC] at tick %u, match clock %.2f\n", st_tick, MEMF(0x8194EC));
    if (st_mode == 1) {
        t.waits = 0;
        for (i = 0; i < 32; ++i)
            if ((st_waiting >> i & 1) && st_tick >= st_end[i]) t.waits |= 1u << i;
        st_waiting &= ~t.waits;
        fwrite(&t, sizeof t, 1, f);
        if (st_tick % 60 == 0) fflush(f);
        if (++st_tick == last) { fclose(f); fprintf(stderr, "[SYNC] recorded %u ticks\n", st_tick); st_end_run(0); }
        return;
    }
    if ((last && st_tick == last) || fread(&was, sizeof was, 1, f) != 1) {
        int any = 0;
        fprintf(stderr, "[SYNC] played %u ticks\n", st_tick);
        for (i = 0; i < ST_CHECKS; ++i)
            if (bad[i]) { any |= i != ST_RNG2 && !(st_missed && first[i] >= st_missed); fprintf(stderr, "[SYNC]   %s: %u differ, first at tick %u\n", st_names[i], bad[i], first[i]); }
            else fprintf(stderr, "[SYNC]   %s: the same\n", st_names[i]);
        if (st_missed) fprintf(stderr, "[SYNC]   counts up to tick %u only (too slow for the recording there)\n", st_missed - 1);
        fprintf(stderr, "[SYNC] %s\n", any ? "NOT THE SAME" : st_missed ? "THE SAME AS FAR AS IT COUNTS, THE REST UNDECIDED" : "THE SAME");
        st_end_run(any);
    }
    for (i = 0; i < ST_CHECKS; ++i)
        if (was.v[i] != t.v[i] && !bad[i]++) {
            first[i] = st_tick;
            fprintf(stderr, "[SYNC] tick %u: %s differ (%08X, was %08X)\n", st_tick, st_names[i], t.v[i], was.v[i]);
        }
    for (i = 0; i < 4; ++i) {
        const uint32_t p = ST_PADS + 0x244 * i;
        MEM32(p + 0x154) = was.pad[i][0]; MEM32(p + 0x158) = was.pad[i][1]; MEM32(p + 0x170) = was.pad[i][2];
        for (k = 0; k < 12; ++k) MEM32(p + 0x1E4 + 8 * k) = was.pad[i][3 + k];
    }
    if (was.waits & ~st_waiting && !st_missed) {
        st_missed = st_tick + 1;
        fprintf(stderr, "[SYNC] tick %u: too slow for the recording (waits %X); what differs from here on says nothing: record with more NHL_SYNC_WAIT\n",
                st_tick, was.waits & ~st_waiting);
    }
    if (was.waits & ~st_waiting) fprintf(stderr, "[SYNC] %u wait: missed %X\n", st_tick, was.waits & ~st_waiting);
    st_owed |= was.waits & ~st_waiting;
    st_waiting &= ~was.waits;
    ++st_tick;
}
