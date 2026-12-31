/* The start-up launcher (launcher.cpp): opens in the game window before
 * anything loads, picks the game files, the music folder and the PC options,
 * and keeps them in nhl2k5.ini beside the exe. Escape in the game comes back
 * to it (main.c leave_game: the exe starts again with --launcher; the
 * recompiled runtime sits at fixed addresses and cannot be set up twice in one
 * process). */
#ifndef NHL_LAUNCHER_H
#define NHL_LAUNCHER_H

#ifdef __cplusplus
extern "C" {
#endif

#define NHL_SERVER "majesticjupiter.com"

enum { NHL_ASPECT_4_3, NHL_ASPECT_16_9, NHL_ASPECT_STRETCH };

/* Paths are in the ANSI code page, as main.c and the toolkit use them. */
typedef struct {
    char game_dir[1024];     /* game=       "" = found beside the exe (nhl_game_dir) */
    char save_dir[1024];     /* saves=      "" = `saves` beside the game files */
    char music_dir[1024];    /* music=      "" = `music` beside the game files */
    int  fullscreen;         /* fullscreen= the display's own size, borderless */
    int  window_w, window_h; /* window=     WxH, windowed mode */
    int  aspect;             /* aspect=     4:3 | 16:9 (the game's widescreen mode) | stretch */
    int  msaa;               /* msaa=       1 (off), 2, 4, 8 */
    int  aniso;              /* aniso=      1 (the game's own), 2, 4, 8, 16 */
    int  scale;              /* resolution= auto (0) or 1..8 x the game's 640x480 / 720x480 */
    int  audio;              /* audio=      0 = muted */
    int  show_launcher;      /* launcher=   0 = straight into the game */
    /* buttons_skater=, buttons_goalie= [Xbox button] = the button on the pad that does it (0-7: A B X Y BLACK WHITE LT RT) */
    unsigned char buttons[2][8];
    char discord_name[16];   /* discord_name= the player's name on the server, from Discord; the launcher keeps it */
    char online_server[128]; /* in place of Xbox Live: NHL_SERVER, unless there is a server_override=address[:port] */
} NhlSettings;

void nhl_settings_load(NhlSettings *s);         /* defaults, then nhl2k5.ini */
/* (input_sdl.c, remap.inc) */
void nhl_buttons_set(const unsigned char *skater, const unsigned char *goalie);
void nhl_settings_save(const NhlSettings *s);
/* The folders the settings mean (environment, setting, default). */
void nhl_game_dir(const NhlSettings *s, char *out, int size);
void nhl_save_dir(const NhlSettings *s, char *out, int size);
void nhl_music_dir(const NhlSettings *s, char *out, int size);

/* The folder for everything the game makes: --data=<folder> or RECOMPLAUNCHER_DATA (data_dir.inc). "" = none given. */
const char *nhl_data_dir(void);
/* --data and --game as they were given, for a start of the exe by itself. */
void nhl_options_again(wchar_t *out, int size);
/* --prepare: set the game up without a window (prepare.inc). The exit code. */
int nhl_wants_prepare(void);
int nhl_prepare(void);

/* Runs the launcher in the game window (gfx_open done) until FACE OFF (1;
 * settings saved) or QUIT / the window closing (0; settings saved).
 * Tests: NHL_LAUNCHER_TEST=<seconds>[:<page 0-5>][:quit]: that page, FACE OFF
 * (or QUIT) by itself after that time; NHL_LAUNCHER_SHOT=<file.bmp>: its last
 * frame; NHL_LAUNCHER_MOUSE="<ms>:<move|down|up>:<x>:<y>,<ms>:shot:<file.bmp>":
 * a scripted mouse (client pixels), also <ms>:<keydown|keyup>:<SDL key name> and <ms>:<paddown|padup>:<SDL gamepad button or axis>; NHL_LAUNCHER_IMAGE=<iso>: as if dropped on the window. */
int nhl_launcher_run(NhlSettings *s);

#ifdef __cplusplus
}
#endif
#endif
