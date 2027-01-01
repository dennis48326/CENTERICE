"""Once: NHL's netplay.inc from NBA 2K5's, with this game's addresses."""
import re,os
s=open('Q:/Claude/NBA2K5/nba2k5/src/netplay.inc',encoding='utf-8',newline='').read(); nl='\r\n' if '\r\n' in s else '\n'; s=s.replace('\r\n','\n')
def r(a,b,n=1):
    global s
    assert s.count(a)>=1,a
    s=s.replace(a,b)
r(' * ESPN NFL 2K5\'s src/netplay.inc is the same for that game: the functions here are the twins of those there. */',
  ' * ESPN NFL 2K5\'s and NBA 2K5\'s src/netplay.inc are the same for those games: the functions here are the twins of those there. */')
a=s.index('#define NP_SOCKET'); b=s.index('static struct {\n    int on, side')
s=s[:a]+'''#define NP_SOCKET   0x00825F58u         /* the game's match socket */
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

'''+s[b:]
r('on, side, lost, differ, kept, said_same;\n    uint8_t own_settings[NP_SETTINGS_BYTES];','on, side, lost, differ, kept;\n    uint8_t own_settings[0x400];')
r('{"random numbers", "clock and state", "players", "other bodies", "-", "-"}','{"random numbers", "third random numbers", "clock and state", "puck", "skaters", "settings"}')
r(', 0xE3C80, 0xE58B0)' if ', 0xE3C80, 0xE58B0)' in s else '(0xE3C80, 0xE58B0)','(0x2200B0, 0x221700)'); r('(0x63A10)','(0x2B4B00)')
r(''' * 7: a hello. 8: a piece of the created player of 24/7: where it goes, how long it is, and it (0xE2260 copies it unasked).
''',''' * 7: a hello. 8: the button settings and rules of a side's four players (0x3590A0), as long as the game waits for.
''')
r('''    if (kind == 8) return (b[0] & 0x80) && n >= 6 && n == 6 + (b[4] | b[5] << 8) && (b[2] | b[3] << 8) + n - 6 <= (int)NP_TRUCK;
''','''    if (kind == 8) return (b[0] & 0x80) && n == 2 + 0x170;
''')
r('0x490668','0x496498'); r('NBA_NET','NHL_NET'); r('NBA_LIVE','NHL_LIVE')
a=s.index('    if (e && *e == \'1\' && b[0] != 1)'); b=s.index('}\n\n/* The game\'s sockets')
s=s[:a]+'''    if (e && *e == '1' && b[0] != 1) np_log("%s %02X, number %d, %d bytes%s; ours %d, theirs %d\\n", what, b[0], n > 1 ? b[1] : -1, n, well ? "" : " NOT TAKEN", MEM8(NP_NUMBER), MEM8(NP_NUMBER - 1));
'''+s[b:]
r('open (0x37A880, ecx','open (0x23FFD0, ecx')
for x,y in (('37A880','23FFD0'),('37A8E0','240030'),('37A940','393F80'),('37A9C0','240090'),('37AA50','240120')): r('sub_00'+x,'sub_00'+y)
r('(0xE5AF0)','(0x221910)'); r('MEM8(0x994681)','MEM8(NP_NUMBER)')
r('void sub_00047720(void) { if (!live_on()) { sub_00047720_gen(); return; } MEM32(0x95E310) = 1; RET(0); }','void sub_0002CD20(void) { if (!live_on()) { sub_0002CD20_gen(); return; } MEM32(0x5541B0) = 1; RET(0); }')
r('sub_00212030','sub_0022B270'); r('sub_000E3100','sub_0021F5B0')
r('void sub_000E8E10(void); void sub_00063D10(void);\n',''); r('sub_000E98F0','sub_00224510'); r('sub_000E8E10','sub_00223B60'); r('sub_00063D10','sub_002B4D10')
# start
a=s.index('/* NHL_NET_SCRAMBLE=1'); b=s.index('static void np_report(void)')
s=s[:a]+'''/* Our own settings, to have them back after the match: those of the match (0x234240). */
#define NP_RULES(at) (MEM32(0x8193C8) + (at))
static void np_settings(int back)
{
    const struct { uint32_t at, bytes; } of[] = {{NP_RULES(0x330), 0x100}, {NP_RULES(0x8CC), 4}, {0x4D6E64, 4}, {0x4D6E74, 4}, {0x7FB070, 4}, {0x7FAFD0, 4}};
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
    for (at = NP_RULES(0x330); at < NP_RULES(0x430); at += 4) {
        const uint32_t v = MEM32(at);
        if (v < 2) MEM32(at) = !v;
        else if (v >= 0x3D000000u && v <= 0x3F800000u) MEMF(at) = MEMF(at) > 0.5f ? 0.2f : 0.9f;
        else continue;
        ++n;
    }
    np_log("%u settings changed for the test\\n", n);
}

static void np_start(int side)
{
    np_settings(0);
    np_scramble();
    s_np.side = side;
    s_np.on = 1;
    s_np.lost = s_np.differ = 0;
    s_np.tick = 0;
    s_np_next.n = 0;
    memset(s_np.bad, 0, sizeof s_np.bad);
    memset(s_np.own, 0xFF, sizeof s_np.own);
    np_call(sub_0038B8C0, 0, 0);                                /* both with the rosters of the disc */
}

'''+s[b:]
a=s.index('/* After every picture:'); b=s.index('/* What has to be the same on both PCs')
s=s[:a]+'''/* After every picture: is the match over, and gone? Then the online menus go on. */
void netplay_frame(void)
{
    static int idle;
    static uint32_t was;
    uint32_t now;
    if (!np_on()) return;
    now = MEM32(NP_SESSION) | MEM32(NP_STARTS) << 4 | (MEM32(0x8193CC) != 0) << 8;
    if (now != was) np_log("tick %u: session %u, starts %u, a match there %u\\n", s_np.tick, now & 15, now >> 4 & 15, now >> 8);
    was = now;
    idle = !now ? idle + 1 : 0;
    if (idle < 30) return;
    np_report();
    nl_close();
    np_settings(1);
    s_np.on = 0;
    live_left();
}

'''+s[b:]
r('nba_game_files','nhl_game_files'); r('vc_53450031','vc_53450032')
r('fwrite((const void *)XBOX_PTR(0x48D000), 1, 0x893000, f); fclose(f); }     /* .rdata to the end of .data */','fwrite((const void *)XBOX_PTR(0x431E00), 1, 0x5CE000, f); fclose(f); }     /* .rdata to the end of .data */')
a=s.index('/* The random numbers always:')
s=s[:a]+'''/* What the sync test found to be the same on both (st_look). */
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
    sum[5] = np_hash(2166136261u, NP_RULES(0x330), 0x100);
}

/* Once a tick, when the game has read the pads (sync_test.inc, 0x2B60B0). The game compares one byte of the random numbers a tick, which
 * does not notice a puck that lies elsewhere; so both sides send short checksums of what matters as well. */
static void np_tick(void)
{
    uint32_t sum[NL_CHECKS], i, k, at;
    static NlChecks c;
    static int have;
'''+s[s.index("    if (!np_on() || !np_call(sub_002B4D10, 0, 0)) return;\n    at ="):]
r('0x974FA0','0x8690A0'); r('0x974FA8','0x8690A8'); r('MEM32(0x977878) = 1;    /* the game\'s own "a network problem has been encountered" */','MEM32(NP_TROUBLE) = 1;')
r('                    if (!i) s_np.differ = 1;\n','                    s_np.differ = 1;\n')
left=re.findall(r'0x(?:9[789]|A[ABCE]|C[AB])[0-9A-F]{4}\b|NBA.{0,20}|NP_RNG|NP_TRUCK|NP_CONTEXT',s); print(left)
t='netplay.inc.new'; open(t,'w',encoding='utf-8',newline='').write(s.replace('\n',nl)); os.replace(t,'netplay.inc')
