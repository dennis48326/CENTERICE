/* ESPN NHL 2K5 on the server that takes Xbox Live's place: what is this game's own. Xbox Live's library is live_xbox.inc in the shared
 * folder (../../../2K/nfl2k5/live, LIVE_HOME in CMakeLists.txt), for every game; at the end of this file is which of this game's functions
 * are which of the library's. Then the game's own code where it needs a change: news, errors, challenges, the way from a challenge to
 * the match (netplay.inc). NHL and NFL 2K5 have the same online code; the functions are the twins of those in NFL 2K5's src/live.inc. */
#define live_log np_log
#define LIVE_SEARCH_IDS {1, 2, 3, 4, 7, 8, 9}     /* (0x2309E0) */
#define LIVE_SEARCH_SESSION 4
#define LIVE_LETTER_PORT 0xE4B
#include "live_xbox.inc"

const LiveGame live_game = {0x53450032u, "ESPN NHL 2K5", "NHL", "nhl2k5_online.key", 1};    /* the title id is default.xbe's */

#define LV_WAIT_FN   0x00234985u        /* our function's address: padding between two functions of the game */

static void live_game_play(uint32_t play[3])   /* (in live_link.c's thread) */
{
    NlPlayer me;
    np_identity(&me, s_lv.name);
    s_np_me = me;
    play[0] = me.protocol;
    play[1] = me.game;
    play[2] = me.data;
}
static int live_game_playing(void) { return np_on(); }
static void live_game_named(const char *name)
{
    int k;
    for (k = 0; k < 16; ++k) s_np_me.name[k] = (uint8_t)name[k];
}
static void live_game_records(void)     /* (NHL_LIVE_TRACE) */
{
    np_log("result: ours %u, theirs %u; side %u; goals %u, %u\n", MEM32(0x826590), MEM32(0x826594), MEM32(0x82654C), MEM32(0x826598), MEM32(0x82659C));
}

/* The latest news. The game had them as a file of ESPN's (0x237320) and shows them on a page of its own. */
#define LV_PAPER 0x0084B390u            /* room for 2498 letters; how many: */
#define LV_PAPER_LETTERS 0x0084C718u
static void live_game_news(void) { MEM32(LV_PAPER_LETTERS) = lv_paper(LV_PAPER, 2498, 98, 2760); }
void sub_00237320(void)                 /* "Checking Latest News", on the way into Xbox Live */
{
    sub_00237320_gen();
    if (live_on()) live_game_news();
}

void sub_0021F250(void)                 /* an error in words (ecx) */
{
    char text[256];
    if (!live_on() || g_ecx != LV_SAY_WRONG) { sub_0021F250_gen(); return; }
    ll_explain(text, sizeof text);
    LV_DONE(lv_text(text), 0);
}

/* The game's own servers for news, leagues and rosters (ESPN's): there are none, and nothing is missing without them. */
void sub_00222280(void) { if (!live_on()) { sub_00222280_gen(); return; } MEM32(0x826490) = 0; LV_DONE(1, 0); }
void sub_0022A6C0(void) { if (!live_on()) { sub_0022A6C0_gen(); return; } LV_DONE(1, 0); }
void sub_00236870(void) { if (!live_on()) { sub_00236870_gen(); return; } MEM32(0x84B380) = 1; RET(1); }

/* A message (edx) in a box. The one before a Quick Match, that ESPN has not checked the rosters, is left out: it never will again, and
 * both sides play with the disc's (np_start). */
void sub_002CD680(void)
{
    if (live_on() && g_edx == 0x0046B6F8u) { LV_DONE(1, 6); return; }
    sub_002CD680_gen();
}

/* To the console's own menu, to manage accounts and the network: that is the launcher's ONLINE page. XLaunchNewImage does not come back. */
static void lv_dashboard(uint32_t why)
{
    live_log("to the console's menu, reason %u\n", why);
    nhl_to_launcher(1);
    for (;;) Sleep(1000);
}
void sub_0022B180(void) { if (!live_on()) { sub_0022B180_gen(); return; } lv_dashboard(1); }
void sub_0022C4A0(void) { if (!live_on()) { sub_0022C4A0_gen(); return; } lv_dashboard(2); }
void sub_00011F04(void)                 /* XLaunchNewImage(which program, data): none = the console's menu */
{
    if (!live_on() || LV_ARG(0)) { sub_00011F04_gen(); return; }
    lv_dashboard(LV_ARG(1) ? MEM32(LV_ARG(1)) : 0);
}

/* While "Sending Message." is shown: does it go on? The game takes the end of our failed task for "sent". 2 = failed: it says so. */
void sub_0032AAF0(void)
{
    if (!live_on()) { sub_0032AAF0_gen(); return; }
    MEM32(0x53E858) = 2;
    g_ecx = MEM32(0x899618);
    PUSH32(g_esp, 0);                   /* (the return address: nobody reads it) */
    sub_00233B80();
    LV_DONE(0, 1);
}

/* Voice: the game asks whether there is a headset, and there is none. The voice library is not started, and its functions,
 * which the game calls all the same, do nothing. */
void sub_0022F460(void) { if (!live_on()) { sub_0022F460_gen(); return; } LV_DONE(1, 0); }

/* Which of the game's sockets open (netplay.inc). */
static int lv_socket(uint32_t s) { return s == LV_CHALLENGE || s == NP_SOCKET; }

/* One found: how many fields, their types and sizes, where to: its attributes. Unlike NFL 2K5's search (lv_XOnlineMatchSearchParse), which
 * has them by their numbers, this one's results are (0x230980, 0x230880): four numbers, the host's name, numbers 8 and 9, then number 6,
 * the 100 bytes with the settings; 7 is only searched for. */
static void lv_NhlMatchParse(void)
{
    static const uint8_t ids[8] = {1, 2, 3, 4, 5, 8, 9, 6};
    const LvHit *h = lv_hit((const void *)XBOX_PTR(LV_ARG(0) + 4));
    uint32_t i, to = LV_ARG(3);
    for (i = 0; h && i < LV_ARG(1) && i < sizeof ids; ++i) {
        const uint32_t type = MEM32(LV_ARG(2) + 8 * i), room = type ? MEM32(LV_ARG(2) + 8 * i + 4) : 8;
        uint32_t bytes = 0;
        int at = 0;
        LvAttr a;
        if (type == 0x200000) to += 2;
        for (; at + (int)sizeof a <= h->bytes; at += a.bytes) {
            memcpy(&a, h->body + at, sizeof a);
            at += sizeof a;
            if (at + a.bytes > h->bytes) break;
            if (a.id != ids[i]) continue;
            bytes = min(a.bytes, type == 0x100000 ? room - 2 : room);
            memcpy((void *)XBOX_PTR(to), h->body + at, bytes);
            break;
        }
        if (type == 0x200000) MEM16(to - 2) = (uint16_t)bytes;
        to += room;
    }
    LV_DONE(h ? 0 : LV_E_FAIL, 4);
}

/* Is our match a private one? The finder asks it (0x341190, 0x341330, 0x340610) when nobody else's match is found: whoever has a public one open
 * then got "There are no games available", over the challenges, and OK closed the match. Xbox Live's search seems to have found one's own
 * too; this server's does not. So for the finder every open match is like a private one: it waits for somebody. */
void sub_00231010(void)
{
    const uint32_t from = MEM32(g_esp);
    sub_00231010_gen();
    if (live_on() && (from == 0x3411BEu || from == 0x341379u || from == 0x340680u)) g_eax = 1;
}

/* ---- from a challenge to the match ---- */

static void live_wait(void)             /* under the box "Contacting ...": 1 = keep it */
{
    g_eax = lv_meeting(!s_np.side, &s_np_me);
    RET(1);
}
recomp_func_t live_lookup(uint32_t va) { return va == LV_WAIT_FN ? live_wait : (recomp_func_t)0; }

static void lv_box(const char *text, uint32_t buttons, uint32_t wait)
{
    const uint32_t words = lv_text(text);
    PUSH32(g_esp, 0);
    PUSH32(g_esp, 0xFFFFFFFFu);
    PUSH32(g_esp, 0);
    PUSH32(g_esp, 0);
    PUSH32(g_esp, wait);
    PUSH32(g_esp, buttons);
    np_call(sub_002CD680, 0x9F0340, words);
}

/* The two are agreed (ecx: 0 = the one who was challenged, whose match it is): on to the match. */
void sub_00220820(void)
{
    const uint32_t side = g_ecx;
    const uint32_t with = MEM32(NP_PEER) >> 8;
    const char *minutes = getenv("NHL_LIVE_PERIOD");
    char name[16], text[512], why[256];
    int i;
    if (!live_on()) { sub_00220820_gen(); return; }
    for (i = 0; i < 15; ++i) name[i] = (char)MEM16(0x826568 + 2 * i);
    name[15] = 0;
    np_log("a match with %s, as side %u; seed %08X, flags %08X, settings", name, side, MEM32(NP_AGREED + 0x1AC), MEM32(NP_AGREED + 0x1B4));
    for (i = 0; i < 7; ++i) fprintf(stderr, " %08X", MEM32(NP_AGREED + 0x190 + 4 * i));
    fprintf(stderr, "\n");
    s_np.side = (int)side;
    lv_meet(with, 25000);
    snprintf(text, sizeof text, "Contacting %s.", name);
    lv_box(text, 0, LV_WAIT_FN);
    if (nl_state() != NL_AGREED) {
        nl_explain(why, sizeof why);
        np_log("no way to %s: state %d, %s\n", name, nl_state(), why);
        nl_close();
        snprintf(text, sizeof text, "%s could not be reached. %s", name, nl_reason(NULL) == NL_NO_ANSWER ? "" : why);
        lv_box(text, 0x49B6D4, 0);
        if (side) MEM32(0x84A47C) = 7;  /* "This game session is no longer available": and back to the menu */
        RET(0);
        return;
    }
    if (minutes) MEM32(NP_AGREED + 0x1A0) = strtoul(minutes, NULL, 0);      /* (tests; the same on both sides) */
    np_start((int)side);
    lv_session_shown(0);
    g_ecx = side;
    sub_00220820_gen();
}

/* It is over (netplay_frame): back in the online menus, where another one may follow. */
static void live_left(void) { lv_session_shown(1); }

/* ---- which function is which ---- */

LIVE_FUNCTION(sub_003CE97F, XNetXnAddrToInAddr)
LIVE_FUNCTION(sub_003CE9E9, XNetQosLookup)
LIVE_FUNCTION(sub_003E8DC7, XOnlineTaskContinue)
LIVE_FUNCTION(sub_003E8DD2, XOnlineTaskClose)
LIVE_FUNCTION(sub_003E8DDD, XOnlineGetUsers)
LIVE_FUNCTION(sub_003E8DE8, XOnlineLogon)
LIVE_FUNCTION(sub_003E8E02, XOnlineChangeLogonUsers)
LIVE_FUNCTION(sub_003E8E0D, XOnlineGetLogonUsers)
LIVE_FUNCTION(sub_003E8E87, XOnlineMatchSessionCreate)
LIVE_FUNCTION(sub_003E8E96, XOnlineMatchSessionUpdate)
LIVE_FUNCTION(sub_003E8EC6, XOnlineMatchSessionGetInfo)
LIVE_FUNCTION(sub_003E8ED1, XOnlineMatchSessionDelete)
LIVE_FUNCTION(sub_003E8EEF, XOnlineMatchSearch)
LIVE_FUNCTION(sub_003E8EFE, XOnlineMatchSearchGetResults)
LIVE_FUNCTION(sub_003E8F09, NhlMatchParse)
LIVE_FUNCTION(sub_003E8F14, XOnlineMatchSearchResultsLen)
LIVE_FUNCTION(sub_003E8F1F, XOnlineTitleIdIsSameTitle)
LIVE_FUNCTION(sub_003E8F2A, XOnlineNotificationSetState)
LIVE_FUNCTION(sub_003E8F4E, XOnlineNotificationIsPending)
LIVE_FUNCTION(sub_003E8F64, OwnAddressAndKey)
LIVE_FUNCTION(sub_003E8FA7, XOnlineFriendsEnumerate)
LIVE_FUNCTION(sub_003E8FB2, XOnlineFriendsEnumerateFinish)
LIVE_FUNCTION(sub_003E8FBD, XOnlineFriendsGetLatest)
LIVE_FUNCTION(sub_003E8FC8, XOnlineFriendsGetTitleName)
LIVE_FUNCTION(sub_003E8FD3, XOnlineFriendsRemove)
LIVE_FUNCTION(sub_003E8FDE, XOnlineFriendsRequest)
LIVE_FUNCTION(sub_003E9000, XOnlineFriendsGameInvite)
LIVE_FUNCTION(sub_003E9021, XOnlineFriendsRevokeGameInvite)
LIVE_FUNCTION(sub_003E9042, XOnlineFriendsAnswerRequest)
LIVE_FUNCTION(sub_003E904D, XOnlineFriendsAnswerGameInvite)
LIVE_FUNCTION(sub_003E906E, XOnlineMutelistGet)
LIVE_FUNCTION(sub_003E90FC, XOnlineStatRead)
LIVE_FUNCTION(sub_003E9107, XOnlineStatReadGetResult)
LIVE_FUNCTION(sub_003E9116, XOnlineStatLeaderEnumerate)
LIVE_FUNCTION(sub_003E9125, XOnlineStatLeaderEnumerateGetResults)
LIVE_FUNCTION(sub_003FE81F, XOnlineStatWrite)
LIVE_FUNCTION(sub_0040AA04, XOnlineStringVerifyGetResults)
LIVE_FUNCTION(sub_0040C102, ServerTime)
LIVE_FUNCTION(sub_0040C820, XOnlineArbitrationReport)

LIVE_TASK(sub_003E8F9C, LT_START, 0, 1, 2)     /* XOnlineFriendsStartup */
LIVE_TASK(sub_003E907D, LT_START, 0, 1, 2)     /* whom we do not want to hear: there is no voice */
LIVE_TASK(sub_0040AC09, LT_DONE, 1, 4, 5)     /* XOnlineStringVerify: are these words decent */
LIVE_TASK(sub_0040C7E1, LT_DONE, 1, 4, 5)     /* a ranked match begins */
LIVE_TASK(sub_0040C7F0, LT_DONE, 1, 3, 4)

LIVE_GIVES(sub_003CE969, 0, 2)
LIVE_GIVES(sub_003CE974, 0, 1)
LIVE_GIVES(sub_003CE9DA, 0, 5)
LIVE_GIVES(sub_003CEA05, 0, 1)
LIVE_GIVES(sub_003E8DF7, 0x1510F0u, 1)     /* XOnlineLogonTaskGetResults: well */
LIVE_GIVES(sub_003E8E18, LV_E_FAIL, 2)     /* XOnlineGetServiceInfo */
LIVE_GIVES(sub_003E8F59, 0, 3)
LIVE_GIVES(sub_003E9058, 0, 2)
LIVE_GIVES(sub_003E9063, 1, 1)     /* no invitation accepted in another game */
LIVE_GIVES(sub_003E9088, 0, 4)
LIVE_GIVES(sub_003E90AA, 0, 4)
LIVE_GIVES(sub_003E90CC, 0, 8)
LIVE_GIVES(sub_003E9488, 0, 1)
LIVE_GIVES(sub_003F2F60, 0, 2)
LIVE_GIVES(sub_003F2F6B, 0, 1)

/* These fail: content download, messages, teams, the search for the game's own servers, voice. */
LIVE_GIVES(sub_00276FEE, LV_E_FAIL, 2)
LIVE_GIVES(sub_00276FF3, LV_E_FAIL, 3)
LIVE_GIVES(sub_00276FF8, LV_E_FAIL, 3)
LIVE_GIVES(sub_00276FFD, LV_E_FAIL, 3)
LIVE_GIVES(sub_00277002, LV_E_FAIL, 3)
LIVE_GIVES(sub_00277007, LV_E_FAIL, 4)
LIVE_GIVES(sub_00277023, LV_E_FAIL, 4)
LIVE_GIVES(sub_0027703F, LV_E_FAIL, 6)
LIVE_GIVES(sub_00277063, LV_E_FAIL, 4)
LIVE_GIVES(sub_0027707F, LV_E_FAIL, 6)
LIVE_GIVES(sub_002770A8, LV_E_FAIL, 5)
LIVE_GIVES(sub_002770B1, LV_E_FAIL, 5)
LIVE_GIVES(sub_002770BA, LV_E_FAIL, 2)
LIVE_GIVES(sub_00277125, LV_E_FAIL, 1)
LIVE_GIVES(sub_003CE996, LV_E_FAIL, 4)
LIVE_GIVES(sub_003E8E2E, LV_E_FAIL, 2)
LIVE_GIVES(sub_003E8E39, LV_E_FAIL, 6)
LIVE_GIVES(sub_003E8E48, LV_E_FAIL, 4)
LIVE_GIVES(sub_003E8E53, LV_E_FAIL, 2)
LIVE_GIVES(sub_003E8E5E, LV_E_FAIL, 4)
LIVE_GIVES(sub_003E8E7C, LV_E_FAIL, 4)
LIVE_GIVES(sub_003E8F6F, LV_E_FAIL, 7)
LIVE_GIVES(sub_003F295C, LV_E_FAIL, 6)
LIVE_GIVES(sub_003F296B, LV_E_FAIL, 6)
LIVE_GIVES(sub_003F297A, LV_E_FAIL, 4)
LIVE_GIVES(sub_003F2985, LV_E_FAIL, 8)
LIVE_GIVES(sub_003F29AF, LV_E_FAIL, 1)
LIVE_GIVES(sub_003F29BA, LV_E_FAIL, 5)
LIVE_GIVES(sub_003F29C9, LV_E_FAIL, 2)
LIVE_GIVES(sub_003F3E32, LV_E_FAIL, 3)
LIVE_GIVES(sub_003F3E3D, LV_E_FAIL, 3)
LIVE_GIVES(sub_003F3E48, LV_E_FAIL, 3)
LIVE_GIVES(sub_003F3E53, LV_E_FAIL, 6)
LIVE_GIVES(sub_003F4099, LV_E_FAIL, 6)
LIVE_GIVES(sub_00404847, LV_E_FAIL, 4)
LIVE_GIVES(sub_00404852, LV_E_FAIL, 1)
LIVE_GIVES(sub_00404E26, LV_E_FAIL, 1)
LIVE_GIVES(sub_00404E31, LV_E_FAIL, 4)
LIVE_GIVES(sub_0040556B, LV_E_FAIL, 3)
LIVE_GIVES(sub_00405576, LV_E_FAIL, 9)
LIVE_GIVES(sub_0040CD07, LV_E_FAIL, 10)
LIVE_GIVES(sub_0040CD16, LV_E_FAIL, 5)
