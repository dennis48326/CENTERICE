/* The player's own buttons (the launcher's CONTROLS page; buttons_skater= and buttons_goalie= in nhl2k5.ini).
 *
 * The game has a table of what every button does in every situation, and looks an action up in it with 0x14D740(ecx pad object,
 * edx situation, action..), only while its player is on the ice (d3d_hle.c tells nhl_buttons_asked). That says both when the
 * buttons are the player's own (never in a menu, the pause menu included) and whose: situations 11 to 13 are the goalie's
 * (with the puck, without, holding it), 18 the goalie of a shootout game.
 *
 * The buttons change places where the pads are read. An online match exchanges the pads as the game then has them, so both
 * sides see the same presses. A button keeps what it does until it is let go: it never turns into another press when the goalie
 * gets the puck. NHL_BUTTONS_LOG=1: prints each change of set. */
enum { SET_NONE = -1, SET_SKATER, SET_GOALIE };
static unsigned char s_does[2][8] = {{0, 1, 2, 3, 4, 5, 6, 7}, {0, 1, 2, 3, 4, 5, 6, 7}};      /* [set][button on the pad] = the Xbox button */
static volatile LONG s_play_tick = 10, s_asked_at[XBOX_MAX_CONTROLLERS], s_asked_what[XBOX_MAX_CONTROLLERS];

/* from[Xbox button] = the button on the pad that does it */
void nhl_buttons_set(const unsigned char *skater, const unsigned char *goalie)
{
    for (int i = 0; i < 8; i++) {
        s_does[SET_SKATER][skater[i] & 7] = (unsigned char)i;
        s_does[SET_GOALIE][goalie[i] & 7] = (unsigned char)i;
    }
}

void nhl_buttons_tick(void) { InterlockedIncrement(&s_play_tick); }     /* once a game tick (60 a second), in menus too */

void nhl_buttons_asked(int port, int situation)
{
    if (port < 0 || port >= XBOX_MAX_CONTROLLERS)
        return;
    s_asked_what[port] = situation;
    s_asked_at[port] = s_play_tick;
}

static int buttons_now(DWORD port)
{
    const LONG at = s_asked_at[port], what = s_asked_what[port];
    if (!at || s_play_tick - at > 3)
        return SET_NONE;
    return (what >= 11 && what <= 13) || what == 18 ? SET_GOALIE : SET_SKATER;
}

static void buttons_apply(DWORD port, XBOX_GAMEPAD *p)
{
    static signed char held[XBOX_MAX_CONTROLLERS][8];       /* 1 + what it does since it went down */
    static int was[XBOX_MAX_CONTROLLERS] = {SET_NONE, SET_NONE, SET_NONE, SET_NONE}, log = -1;
    const int set = buttons_now(port);
    BYTE in[8];
    if (log < 0)
        log = getenv("NHL_BUTTONS_LOG") != NULL;
    if (log && set != was[port])
        fprintf(stderr, "[BUTTONS] port %lu: %s (situation %ld)\n", (unsigned long)port,
                set == SET_NONE ? "as they are" : set == SET_GOALIE ? "goalie" : "skater", s_asked_what[port]);
    was[port] = set;
    memcpy(in, p->bAnalogButtons, 8);
    memset(p->bAnalogButtons, 0, 8);
    for (int i = 0; i < 8; i++) {
        if (!in[i]) { held[port][i] = 0; continue; }
        if (!held[port][i]) {
            held[port][i] = (signed char)(1 + (set == SET_NONE ? i : s_does[set][i]));
            if (log && in[i] > 100)
                fprintf(stderr, "[BUTTONS] port %lu: button %d does %d\n", (unsigned long)port, i, held[port][i] - 1);
        }
        BYTE *o = &p->bAnalogButtons[held[port][i] - 1];
        if (in[i] > *o) *o = in[i];
    }
}
