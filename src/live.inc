/* ESPN NHL 2K5 on the server that takes Xbox Live's place: what is this game's own. Xbox Live's library is live_xbox.inc in the shared
 * folder (../../../2K/nfl2k5/live, LIVE_HOME in CMakeLists.txt), for every game; at the end of this file is which of this game's functions
 * are which of the library's. So far: signing in, friends, news, leaderboards. Matches do not work yet: none is ever found, and opening one
 * fails; the game says so. NHL and NFL 2K5 have the same online code; the functions here are the twins of those in NFL 2K5's src/live.inc. */
static void live_log(const char *format, ...)
{
    char line[1024];
    va_list a;
    va_start(a, format);
    vsnprintf(line, sizeof line, format, a);
    va_end(a);
    fprintf(stderr, "[LIVE] %s", line);
}
#define LIVE_SEARCH_IDS {1, 2, 3, 4, 7, 8}      /* (NFL 2K5's: not looked at here yet, there are no matches to find) */
#define LIVE_SEARCH_SESSION 4
#define LIVE_LETTER_PORT 0xE4B
#ifdef _MSC_VER
#pragma warning(disable : 4505)         /* what only matches need */
#endif
#include "live_xbox.inc"

const LiveGame live_game = {0x53450032u, "ESPN NHL 2K5", "NHL", "nhl2k5_online.key", 1};    /* the title id is default.xbe's */

static void live_game_play(uint32_t play[3]) { play[0] = play[1] = play[2] = 0; }       /* (matches) */
static int live_game_playing(void) { return 0; }
static void live_game_named(const char *name) { (void)name; }
static void live_game_records(void) {}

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

/* A message (edx) in a box. The one before a Quick Match, that ESPN has not checked the rosters, is left out.
 * "Creating Match." too: the box waits 30 s for a match that has failed (0x231230 looks for success only), so it has failed at once
 * (word 8 of the box, as after the 30 s). Not with the matches. */
void sub_002CD680(void)
{
    if (live_on() && g_edx == 0x0046B6F8u) { LV_DONE(1, 6); return; }
    if (live_on() && g_edx == 0x009F4370u) { MEM32(g_ecx + 0x20) = 1; LV_DONE(0, 6); return; }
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

/* The game's sockets (open twice, close, send, receive; ecx = its five words): quiet, with the server there. Open says yes: a
 * challenge that could not be listened for would end the sign-in. Is the cable in: yes. */
static void lv_open(void (*own)(void))
{
    const uint32_t s = g_ecx;
    if (!live_on()) { own(); return; }
    MEM32(s) = 1;
    MEM32(s + 4) = MEM32(s + 8) = MEM32(s + 12) = MEM32(s + 16) = 0;
    LV_DONE(1, 3);
}
void sub_0023FFD0(void) { lv_open(sub_0023FFD0_gen); }
void sub_00240030(void) { lv_open(sub_00240030_gen); }
void sub_00393F80(void) { if (!live_on()) { sub_00393F80_gen(); return; } MEM32(g_ecx) = 0xFFFFFFFFu; RET(0); }
void sub_00240090(void) { if (!live_on()) { sub_00240090_gen(); return; } LV_DONE(0, 3); }
void sub_00240120(void) { if (!live_on()) { sub_00240120_gen(); return; } LV_DONE(0, 3); }
void sub_0002CD20(void) { if (!live_on()) { sub_0002CD20_gen(); return; } MEM32(0x5541B0) = 1; RET(0); }

/* ---- which function is which ---- */

LIVE_FUNCTION(sub_003CE97F, XNetXnAddrToInAddr)
LIVE_FUNCTION(sub_003CE9E9, XNetQosLookup)
LIVE_FUNCTION(sub_003E8DC7, XOnlineTaskContinue)
LIVE_FUNCTION(sub_003E8DD2, XOnlineTaskClose)
LIVE_FUNCTION(sub_003E8DDD, XOnlineGetUsers)
LIVE_FUNCTION(sub_003E8DE8, XOnlineLogon)
LIVE_FUNCTION(sub_003E8E02, XOnlineChangeLogonUsers)
LIVE_FUNCTION(sub_003E8E0D, XOnlineGetLogonUsers)
LIVE_FUNCTION(sub_003E8E96, XOnlineMatchSessionUpdate)
LIVE_FUNCTION(sub_003E8EC6, XOnlineMatchSessionGetInfo)
LIVE_FUNCTION(sub_003E8ED1, XOnlineMatchSessionDelete)
LIVE_FUNCTION(sub_003E8EEF, XOnlineMatchSearch)     /* (finds nothing: no match is ever open) */
LIVE_FUNCTION(sub_003E8EFE, XOnlineMatchSearchGetResults)
LIVE_FUNCTION(sub_003E8F09, XOnlineMatchSearchParse)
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

LIVE_TASK(sub_003E8E87, LT_DONE, LV_E_FAIL, 7, 8)     /* XOnlineMatchSessionCreate: fails. With the matches: LIVE_FUNCTION(sub_003E8E87, XOnlineMatchSessionCreate) */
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
