/* The franchise bug: CPU teams with 21 men dressed. (Included by d3d_hle.c, which also has the list the
 * recompiler reads: the game's own bodies stay, as <name>_gen.)
 *
 * After each game the game sits a team's injured (0x808D0: injured reserve or scratched), but not a man
 * its contract says plays hurt: he stays dressed. When another of that team is hurt, or one heals, the
 * auto-fill (0x37FED0) sends everybody healthy to the reserves and dresses 18 healthy skaters and 2
 * goalies. It passes over the injured, so the man who plays hurt is still dressed: 19 skaters. Then
 *  - the calendar freezes: before a simulated game 0x2E9140 repairs the second team "until its roster is
 *    complete" (0x2E9591), and the repair ends with the same 19 every time;
 *  - the game crashes in, or on the way into, a match: 0x37CA60 packs the dressed into roster slots
 *    0..19, one stays behind it, and everything per player has 20 places a team.
 * Both are in the original (people turned injuries off, or repaired the teams by hand).
 *
 * Here the man who plays hurt sits when the auto-fill has a full lineup without him, by the rule of
 * 0x808D0; and a lineup that isn't one is repaired before a match packs it, which is what helps a
 * franchise saved in that state. NHL_ROSTER_FIX=0: as the original. NHL_ROSTER_LOG=1: what it does. */

#define TEAM_SLOTS 65u
#define TEAM_SLOT(team, i) ((team) + 0x54u + (i) * 0x18u)

static uint32_t roster_call(recomp_func_t fn, uint32_t ecx, int args, uint32_t arg)
{
    g_ecx = ecx;
    if (args)
        PUSH32(g_esp, arg);
    PUSH32(g_esp, 0u);
    fn();
    return g_eax;
}

static int roster_fix_on(void)
{
    static int on = -1;
    if (on < 0) {
        const char *e = getenv("NHL_ROSTER_FIX");
        on = !e || atoi(e) != 0;
    }
    return on;
}

static int roster_log(void)
{
    static int on = -1;
    if (on < 0) {
        const char *e = getenv("NHL_ROSTER_LOG");
        on = e && atoi(e) != 0;
    }
    return on;
}

static int slot_used(uint32_t s) { return MEM16(s) <= 0xE2Cu; }
static int slot_hurt(uint32_t s) { return (MEM32(s + 4) >> 26) & 1; }
static int slot_dressed(uint32_t s) { return slot_used(s) && (MEM32(s + 4) & 0x3FFFFFFu) == 2u; }   /* status 1 */
static int slot_goalie(uint32_t s) { return ((MEM32(MEM32(0x89D4C8u) + MEM16(s) * 0x8Cu + 0x18u) >> 28) & 7) == 4; }

static int dressed_count(uint32_t team, int goalies)
{
    int n = 0;
    for (uint32_t i = 0; i < TEAM_SLOTS; i++)
        n += slot_dressed(TEAM_SLOT(team, i)) && slot_goalie(TEAM_SLOT(team, i)) == goalies;
    return n;
}

static int healthy_count(uint32_t team, int goalies)
{
    int n = 0;
    for (uint32_t i = 0; i < TEAM_SLOTS; i++)
        n += slot_used(TEAM_SLOT(team, i)) && !slot_hurt(TEAM_SLOT(team, i)) && slot_goalie(TEAM_SLOT(team, i)) == goalies;
    return n;
}

/* Out of the lineup: 0x80AEB..0x80B3D. */
static void slot_sit(uint32_t team, uint32_t s)
{
    uint32_t inj = MEM32(s + 12), days = inj & 0x1FFu;
    int ir = slot_hurt(s) && ((inj >> 16) & 7) >= 3 && days >= 7 && days < 0x1FDu;
    MEM32(s + 4) = (MEM32(s + 4) & 0xFC000000u) | (ir ? 8u : 4u);       /* status 3, injured reserve / 2, scratched */
    MEM8(s + 9) = 0;                                                    /* (captain, alternate) */
    if (roster_log())
        fprintf(stderr, "[ROSTER] %.16s: player %u sits (%s), %u days left\n", (const char *)XBOX_PTR(team + 0x12u),
                MEM16(s), ir ? "injured reserve" : "scratched", days);
    roster_call(sub_0037D6C0, team, 1, MEM16(s));                       /* off the lines */
}

/* The dressed who play hurt sit, while there are more dressed than a game takes. */
static int sit_extra_hurt(uint32_t team)
{
    int sat = 0;
    for (int g = 0; g < 2; g++)
        for (uint32_t i = 0; i < TEAM_SLOTS && dressed_count(team, g) > (g ? 2 : 18); i++) {
            uint32_t s = TEAM_SLOT(team, i);
            if (slot_dressed(s) && slot_hurt(s) && slot_goalie(s) == g) {
                slot_sit(team, s);
                sat++;
            }
        }
    return sat;
}

/* 0x37FED0(ecx team): the auto-fill of roster and lines. */
void sub_0037FED0(void)
{
    uint32_t team = g_ecx;
    sub_0037FED0_gen();
    if (roster_fix_on()) {
        uint32_t eax = g_eax, ecx = g_ecx, edx = g_edx;
        if (sit_extra_hurt(team) && !roster_call(sub_0037D230, team, 0, 0))     /* he was the captain */
            roster_call(sub_0037F590, team, 0, 0);
        g_eax = eax; g_ecx = ecx; g_edx = edx;
    }
}

/* 0x37CA60(ecx team): packs the dressed into slots 0..19, before a match and before a team is copied for one. */
void sub_0037CA60(void)
{
    uint32_t team = g_ecx, mode = MEM32(MEM32(0x8193C8u) + 0x1Cu);
    if (roster_fix_on() && (mode == 7 || mode == 9)) {                  /* season, franchise */
        int bad = 0;
        if (dressed_count(team, 0) > 18 || dressed_count(team, 1) > 2)
            bad = sit_extra_hurt(team) + 1;
        if ((bad || dressed_count(team, 0) < 18 || dressed_count(team, 1) < 2)
            && !roster_call(sub_00380060, team, 0, 0)
            && healthy_count(team, 0) >= 18 && healthy_count(team, 1) >= 2) {
            if (roster_log())
                fprintf(stderr, "[ROSTER] %.16s: lineup of %d + %d filled before a match\n", (const char *)XBOX_PTR(team + 0x12u),
                        dressed_count(team, 0), dressed_count(team, 1));
            roster_call(sub_0037FED0, team, 0, 0);
        }
        g_ecx = team;
    }
    sub_0037CA60_gen();
}
