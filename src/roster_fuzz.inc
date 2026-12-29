/* NHL_ROSTER_FUZZ=<cases>[,<seed>[,<only this case>]]: tries the game's own roster repair on damaged CPU
 * teams (test; included by d3d_hle.c). Once a franchise is on the franchise menu (and the file rfuzz.go is
 * in the working folder): damage at random (injuries, trades, releases, full rosters, no money), then the
 * repair of 0x2E9591; the league's memory is put back after every case. A repair that signs without end is
 * stopped (longjmp out of the game's code). [RFUZZ] lines tell what isn't put right. */
#include <setjmp.h>

static int s_rf_on;
static unsigned s_rf_n80530, s_rf_n8F820, s_rf_nfill;
static jmp_buf s_rf_jmp;
static uint32_t s_rf_seed;
static char s_rf_ops[512];

static uint32_t rf_rand(uint32_t n)
{
    s_rf_seed ^= s_rf_seed << 13; s_rf_seed ^= s_rf_seed >> 17; s_rf_seed ^= s_rf_seed << 5;
    return n ? s_rf_seed % n : 0;
}
static void rf_op(const char *f, ...)
{
    va_list a;
    size_t n = strlen(s_rf_ops);
    va_start(a, f);
    vsnprintf(s_rf_ops + n, sizeof s_rf_ops - n, f, a);
    va_end(a);
}
static void rf_count(unsigned *n, unsigned max)
{
    if (s_rf_on && ++*n > max)
        longjmp(s_rf_jmp, 1);
}
/* pushes a[n-1] .. a[0]: a[0] is the game function's first argument */
static uint32_t rf_call(recomp_func_t fn, uint32_t ecx, int n, const uint32_t *a)
{
    while (n--)
        PUSH32(g_esp, a[n]);
    g_ecx = ecx;
    PUSH32(g_esp, 0u);
    fn();
    return g_eax;
}
static uint32_t rf_teams(void) { return 0x68C5E0u + 0x13478u; }
static uint32_t rf_roster(uint32_t ft) { return MEM32(0x89D4D4u) + MEM8(ft + 0x18A4u) * 0x884u; }
static int rf_size(uint32_t r) { int n = 0; for (uint32_t i = 0; i < TEAM_SLOTS; i++) n += slot_used(TEAM_SLOT(r, i)); return n; }
static int rf_pos(uint32_t s) { return (MEM32(MEM32(0x89D4C8u) + MEM16(s) * 0x8Cu + 0x18u) >> 28) & 7; }
static uint32_t rf_pick(uint32_t r, int pos)            /* a random player's slot, pos -1: any */
{
    for (int k = 0; k < 400; k++) {
        uint32_t s = TEAM_SLOT(r, rf_rand(TEAM_SLOTS));
        if (slot_used(s) && (pos < 0 || rf_pos(s) == pos)) return s;
    }
    return 0;
}
static void rf_injure(uint32_t s)
{
    if (!s || slot_hurt(s)) return;
    MEM32(s + 4) |= 1u << 26;
    MEM32(s + 12) = (1 + rf_rand(120)) | (1 + rf_rand(5)) << 16 | rf_rand(20) << 19;
}
static void rf_fill(uint32_t r, int to, int hurt, int nogoalie)
{
    while (rf_size(r) < to) {
        uint32_t cnt = roster_call(sub_0037B250, 0, 0, 0), p = 0xFFFF;
        if (!cnt) return;
        for (int k = 0; k < 300; k++) {
            uint32_t s = roster_call(sub_0037B220, rf_rand(cnt), 0, 0);
            if (s && slot_used(s) && !(nogoalie && rf_pos(s) == 4)) { p = MEM16(s); break; }
        }
        if (p == 0xFFFF) return;
        roster_call(sub_0037B270, p, 0, 0);
        uint32_t a[3] = {p, 10, 1 + rf_rand(98)};
        uint32_t i = rf_call(sub_0037F8C0, r, 3, a);
        if ((int32_t)i < 0) return;
        if (hurt) rf_injure(TEAM_SLOT(r, i));
    }
}
static void rf_trade(uint32_t t, uint32_t o)
{
    uint32_t sp = g_esp, l = (g_esp -= 64), tt = t + 0x37Cu, to = o + 0x37Cu;
    int na = 1 + rf_rand(3), nb = 1 + rf_rand(3), pos = rf_rand(2) ? -1 : (int)rf_rand(5), n = 0, m = 0;
    for (int k = 0; k < 40 && n < na; k++) {
        uint32_t s = rf_pick(rf_roster(t), pos); int dup = 0;
        for (int i = 0; i < n; i++) dup |= s && MEM16(l + i * 2) == MEM16(s);
        if (s && !dup) { MEM16(l + n * 2) = MEM16(s); n++; }
    }
    for (int k = 0; k < 40 && m < nb; k++) {
        uint32_t s = rf_pick(rf_roster(o), -1); int dup = 0;
        for (int i = 0; i < m; i++) dup |= s && MEM16(l + 16 + i * 2) == MEM16(s);
        if (s && !dup) { MEM16(l + 16 + m * 2) = MEM16(s); m++; }
    }
    if (n && m) {
        uint32_t a[5] = {MEM8(o + 0x18A4u), (uint32_t)n, 0, l, l + 32}, b[5] = {MEM8(t + 0x18A4u), (uint32_t)m, 0, l + 16, l + 32};
        rf_op(" trade %dfor%d(pos%d)", n, m, pos);
        rf_call(sub_00088160, tt, 5, a);
        rf_call(sub_00088160, to, 5, b);
        roster_call(sub_000883D0, tt, 1, to);
    }
    g_esp = sp;
}

static void rf_run(int cases, uint32_t seed, int only)
{
    struct { uint32_t a, n; uint8_t *p; } R[5] = {
        {0x68C5E0u, 0x868000u - 0x68C5E0u, NULL}, {MEM32(0x89D4C8u), 0xE2Du * 0x8Cu, NULL}, {MEM32(0x89D4D4u), 0xACu * 0x884u, NULL},
        {MEM32(0x89D4D8u), 0x1F5u * 12u, NULL}, {0x89D4E8u, 4, NULL}};      /* (the free agents) */
    uint32_t esp = g_esp, eax = g_eax, ecx = g_ecx, edx = g_edx, ebx = g_ebx, esi = g_esi, edi = g_edi;
    static int hang[4], bad, ok, retry[8], shown, lineup, twice, asked;
    int names = (int)roster_call(sub_000B2AE0, 0, 0, 0);    /* the names new players get are loaded: 0x55500 */
    if (names) { roster_call(sub_002CD6B0, 0, 0, 0); roster_call(sub_000B2D50, 0, 0, 0); }
    for (int i = 0; i < 5; i++) { R[i].p = malloc(R[i].n); memcpy(R[i].p, (void *)XBOX_PTR(R[i].a), R[i].n); }
    fprintf(stderr, "[RFUZZ] start: %d cases, seed %u, players %X teams %X\n", cases, seed, R[1].a, R[2].a);
    for (volatile int c = 0; c < cases; c++) {
        static uint32_t t, r, farm; static int n, res, tries, phase, user, skip;
        for (int i = 0; i < 5; i++) memcpy((void *)XBOX_PTR(R[i].a), R[i].p, R[i].n);
        s_rf_seed = (seed + (uint32_t)c) * 2654435761u | 1u;
        if (only >= 0 && c != only) continue;
        do t = rf_teams() + rf_rand(30) * 0x18F8u; while (MEM32(t) != 2);
        r = rf_roster(t); farm = MEM32(t + 0x3B4u);
        s_rf_ops[0] = 0; user = rf_rand(3) == 0; skip = 0; s_rf_n80530 = s_rf_n8F820 = s_rf_nfill = 0; tries = 0; phase = 0; res = 0; s_rf_on = 1;
        if (!setjmp(s_rf_jmp)) {
            n = 1 + rf_rand(4);
            for (int k = 0; k < n; k++) {
                int pos = rf_rand(5), q;
                switch (rf_rand(10)) {
                case 0: q = 1 + rf_rand(25); rf_op(" injure%d", q);
                    while (q--) rf_injure(rf_pick(r, -1));
                    { uint32_t a[2] = {r, 0}; rf_call(sub_000808D0, t, 2, a); } break;
                case 1: case 2: { uint32_t o; do o = rf_teams() + rf_rand(30) * 0x18F8u; while (o == t || MEM32(o) != 2); rf_trade(t, o); } break;
                case 3: rf_op(" hurtpos%d", pos);
                    for (uint32_t i = 0; i < TEAM_SLOTS; i++) if (slot_used(TEAM_SLOT(r, i)) && rf_pos(TEAM_SLOT(r, i)) == pos) rf_injure(TEAM_SLOT(r, i));
                    { uint32_t a[2] = {r, 0}; rf_call(sub_000808D0, t, 2, a); } break;
                case 4: q = 58 + rf_rand(8); pos = rf_rand(2); rf_op(" fill%d%s", q, pos ? "hurt" : ""); rf_fill(r, q, pos, 1); break;
                case 5: q = 58 + rf_rand(8); pos = rf_rand(2); rf_op(" farm%d%s", q, pos ? "hurt" : ""); rf_fill(farm, q, pos, 1); break;
                case 6: rf_op(" broke"); MEM32(t + 0x1D8u) = rf_rand(2) ? 0u : (uint32_t)-5000; break;
                case 7: q = 1 + rf_rand(15); rf_op(" drop%d", q);
                    while (q--) { uint32_t s = rf_pick(r, -1); if (s) roster_call(sub_0037F830, r, 1, MEM16(s)); } break;
                case 9: rf_op(" nofree"); MEM16(0x89D4E8u) = 0; break;
                case 8: rf_op(" farmgoalies");
                    for (uint32_t i = 0; i < TEAM_SLOTS; i++) { uint32_t s = TEAM_SLOT(farm, i); if (slot_used(s) && rf_pos(s) == 4) { if (rf_rand(2)) rf_injure(s); else roster_call(sub_0037F830, farm, 1, MEM16(s)); } } break;
                }
            }
            phase = 1;
            if (user) {                                 /* a player's team that manages itself (0x80C90) */
                rf_op(" USER"); MEM32(t) = 0; MEM8(t + 0x18ABu) |= 0x40;
                skip = !roster_call(sub_00080C90, t, 0, 0);     /* (he is asked) */
            }
            if (c < 3 || only >= 0)
                fprintf(stderr, "[RFUZZ] in %d %.12s: roster %d farm %d dressed %d+%d healthy %d+%d flags %X lines %X:%s\n", c, (const char *)XBOX_PTR(r + 0x12u),
                        rf_size(r), rf_size(farm), dressed_count(r, 0), dressed_count(r, 1), healthy_count(r, 0), healthy_count(r, 1),
                        roster_call(sub_0037D070, r, 0, 0) & 0xFFFF, roster_call(sub_0037F560, r, 0, 0) & 0xFFFF, s_rf_ops);
            while (!skip && !roster_call(sub_00380060, r, 0, 0) && tries < 6) {
                uint32_t a[2] = {1, 0};
                tries++;
                rf_call(sub_00081AD0, t, 2, a);
            }
            if (!skip && !roster_call(sub_00380060, r, 0, 0)) res = 1;
            if (!skip && !res && (dressed_count(r, 0) != 18 || dressed_count(r, 1) != 2)) res = 3;
            for (uint32_t i = 0; i < 30 && !res; i++)   /* a man on two teams, or twice on one */
                for (uint32_t j = 0; j < TEAM_SLOTS && !res; j++) {
                    uint32_t q = MEM32(0x89D4D4u) + i * 0x884u, s = TEAM_SLOT(q, j);
                    if (slot_used(s) && q != r)
                        for (uint32_t k = 0; k < TEAM_SLOTS; k++) if (MEM16(TEAM_SLOT(r, k)) == MEM16(s)) res = 4;
                }
            if (user) MEM32(t) = 2;
            phase = 2;
            roster_call(sub_00082340, t, 0, 0);          /* the season's start */
            { uint32_t a[1] = {1}; rf_call(sub_00081B10, t, 1, a); }   /* a day */
        } else res = 2;
        s_rf_on = 0;
        g_esp = esp;
        retry[tries & 7]++;
        if (res == 0) ok++;
        if (res == 1) bad++;
        if (res == 2) hang[phase]++;
        if (res == 3) lineup++;
        if (res == 4) twice++;
        asked += skip;
        if (c < 3 || (res && shown++ < 60) || only >= 0)
            fprintf(stderr, "[RFUZZ] case %d %.12s: %s phase %d tries %d signs %u news %u roster %d farm %d dressed %d+%d healthy %d+%d flags %X:%s\n", c,
                    (const char *)XBOX_PTR(r + 0x12u), res == 1 ? "NEVER LEGAL" : res == 2 ? "ENDLESS" : res == 3 ? "BAD LINEUP" : res == 4 ? "TWICE" : skip ? "asked" : "ok", phase, tries, s_rf_n80530, s_rf_n8F820, rf_size(r), rf_size(farm),
                    dressed_count(r, 0), dressed_count(r, 1), healthy_count(r, 0), healthy_count(r, 1), roster_call(sub_0037D070, r, 0, 0) & 0xFFFF, s_rf_ops);
        g_esp = esp;
    }
    for (int i = 0; i < 5; i++) { memcpy((void *)XBOX_PTR(R[i].a), R[i].p, R[i].n); free(R[i].p); }
    fprintf(stderr, "[RFUZZ] end: ok %d, never legal %d, endless in the damage %d / the repair %d / a day %d, bad lineup %d, twice %d, asked %d; tries 0..6: %d %d %d %d %d %d %d\n", ok, bad,
            hang[0], hang[1], hang[2], lineup, twice, asked, retry[0], retry[1], retry[2], retry[3], retry[4], retry[5], retry[6]);
    if (names) roster_call(sub_000B2F20, 0, 0, 0);
    g_eax = eax; g_ecx = ecx; g_edx = edx; g_ebx = ebx; g_esi = esi; g_edi = edi; g_esp = esp;
}

static void roster_fuzz_frame(void)
{
    static int st = -1, n, only = -1; static unsigned seed = 1;
    if (st < 0) {
        const char *e = getenv("NHL_ROSTER_FUZZ");
        st = e && sscanf(e, "%d,%u,%d", &n, &seed, &only) >= 1;
    }
    if (st == 1 && GetFileAttributesA("rfuzz.go") != INVALID_FILE_ATTRIBUTES && DeleteFileA("rfuzz.go"))
        rf_run(n, seed, only);
}

static void fuzz_count(int farm) { rf_count(farm ? &s_rf_n8F820 : &s_rf_n80530, 300); }
