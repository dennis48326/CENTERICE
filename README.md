# Center Ice: ESPN NHL 2K5, native Windows build

The original Xbox game (`default.xbe`), statically recompiled to C with
[xboxrecomp](https://github.com/sp00nznet/xboxrecomp) and built as an x64
Windows program. Graphics: Direct3D 11. Controllers, window and sound: SDL3.
The game's data is read from the unpacked disc in `../game_files`; none of it
is in the exe.

<a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

## How to play

You need Windows (64-bit), a Direct3D 11 graphics card and your own copy of the North American Xbox release: its disc
image (`.iso`), or a folder with its files (`default.xbe` and `vcdata`). Unpacking an image takes 4.6 GB.

1. Put the program in a folder of its own, not in Program Files.
2. Start `CenterIce.exe`. On the GAME page, CHOOSE DISC IMAGE, then UNPACK (or BROWSE to the folder).
3. FACE OFF. Escape goes back to the launcher.

Updating from v1.1.3 or older: unzip over the old folder, start `CenterIce.exe` from now on and delete `nhl2k5.exe`. Settings,
saves and the online sign-in stay (`nhl2k5.ini`, `nhl2k5.log` and `nhl2k5_online.key` keep their names).

### RecompLauncher and other launchers

[RecompLauncher](https://recomplauncher.com) reads `recomplauncher.json` beside the exe: it asks for your disc, sets the game
up, and Play starts it with no other window. Settings, saves, music and logs are then in the game's `recompdata` folder.
The same options work anywhere:

| Option | What it does |
|---|---|
| `--data=<folder>` | Everything the game makes goes there: settings, saves, music, log, shader cache, online key. `RECOMPLAUNCHER_DATA` does the same |
| `--game=<folder>` | The unpacked game to play, for this start |
| `--prepare --game=<image or folder>` | Sets the game up without a window: unpacks an image into `game` in the data folder, uses a folder where it is. Prints its progress; exit code 0 when ready |
| `--launcher`, `--no-launcher` | Opens the game's own launcher, or skips it |

`py -3 package.py <version>` makes the release zip with `recomplauncher.json` in it.

## Setting up from this repository

This repository holds no game files and no code made from them. You need your own copy of the game; the C code of the
game itself (`src/recomp/gen`) is generated on your machine from its `default.xbe` and is never committed.
(Steps run from a fresh clone on 2026-12-27; the generated code came out the same as the original's.)

You need Windows, Visual Studio with the C++ desktop tools, CMake 3.20 or later, Python 3.10 or later with
`pip install capstone`, SDL3's Visual C++ development package (3.4.10 used here) and the Dear ImGui sources (1.91.9b).
The commands are for PowerShell.

1. In an empty folder, get the parts side by side (FOURTHDOWN, the NFL 2K5 port, for its `live/`):

       git clone https://github.com/dennis48326/CENTERICE.git nhl2k5
       git clone https://github.com/dennis48326/FOURTHDOWN.git nfl2k5
       git clone https://github.com/sp00nznet/xboxrecomp.git
       git -C xboxrecomp checkout e71693bb389e604cefd2f39dc35cc18b1a8ff5c2
       git -C xboxrecomp apply ../nhl2k5/toolkit/xboxrecomp.patch
       Copy-Item -Recurse nhl2k5/analysis analysis

2. Unpack your own disc image into `game_files` beside them:

       cd xboxrecomp
       py -3 -m tools.xiso unpack <disc image>.iso -o ../game_files

3. Generate the game's code (still in xboxrecomp; `analysis/regen.sh` is the same for Git Bash):

       py -3 -m tools.xbe_parser ../game_files/default.xbe --json ../game_files/default_analysis.json
       py -3 -m tools.disasm ../game_files/default.xbe --text-only --extra-sections "D3D,DSOUND,WMADEC,XGRPH,XNET,XONLINE,XPP,PSFD_I,PSFD_B,PSFD_P,PSFD00" --seed-functions ../analysis/seed_functions.json
       py -3 -m tools.func_id ../game_files/default.xbe
       py -3 -m tools.abi_analysis ../game_files/default.xbe
       cd ..
       py -3 analysis/apply_xdk_names.py
       cd xboxrecomp
       py -3 -m tools.recomp ../game_files/default.xbe --all --split 250 --gen-dir ../nhl2k5/src/recomp/gen --exclude-manual ../nhl2k5/src/d3d_hle.c

4. Build (about 15 minutes the first time):

       cd ../nhl2k5
       cmake -S . -B build -DNHL_SDL3_DIR=<SDL3 folder>/cmake -DNHL_IMGUI_DIR=<Dear ImGui folder> -DLIVE_HOME=../nfl2k5
       cmake --build build --config RelWithDebInfo --parallel --target nhl2k5

5. Start `build/RelWithDebInfo/CenterIce.exe`. It finds `game_files` by itself.

## Playing

`build/RelWithDebInfo/CenterIce.exe` opens the launcher: game files, display, graphics, music folder,
controls, online. FACE OFF (or Enter, or Start on a pad) starts the game.

F11: full screen. Escape: leave the game, back to the launcher; what the game hasn't saved is lost.
If it is writing a save at that moment, the window's title says so and it leaves when the save is
complete. The close button waits the same way.

Controllers: any pad SDL knows, up to four, plugged in at any time. A/B/X/Y are
by position; the shoulders are White (left) and Black (right).

Keyboard (added to pad 1):

| Keys | Pad | Keys | Pad |
|---|---|---|---|
| WASD / keypad | left stick | Z X C V | A B X Y |
| IJKL | right stick | Q E | White, Black |
| arrows | D-pad | 1 3 | triggers |
| Enter, Backspace | Start, Back | Shift, Ctrl | stick clicks |

The buttons can be changed on the launcher's CONTROLS page: turn to a situation (offense with the puck, offense without it,
defense, goalie with the puck, goalie without it), choose an action, press its new button or pick it. The two buttons change places.
The three skater pages share one set of buttons, the goalie pages have their own, and the set changes when the goalie gets the
puck. This counts on the ice only, for every pad and the keyboard: menus and the pause menu keep the usual buttons. The game's own controller
layout screen doesn't show it, and swaps made there come on top. The sticks, the D-pad and Start stay as they are.

Saves are in `../saves`. A log, `nhl2k5.log`, is written beside the exe.

### From a disc image

The launcher takes the disc's image itself: on the GAME page, CHOOSE DISC IMAGE (or drop the file on the window), then UNPACK.
It is unpacked once (4.6 GB) into `game` beside the exe, or ANOTHER FOLDER, and the game runs from there; the image
isn't needed any more. An `.iso` of the game partition alone and one of the whole disc both work; `.zip`, `.7z`, `.cso` don't.
Only the original North American release is accepted, as an image or as a folder: the program is made from that one's code.

## Xbox Live

The game's own XBOX LIVE menu works with the server of the ESPN NFL 2K5 port (majesticjupiter.com, built in). In the launcher's
ONLINE page, sign in with Discord once (it opens the browser). The game then signs in by itself when it starts; the
main menu says SIGNED IN and the name. Discord is the only way in: no name is typed anywhere. If the server has no Discord sign-in, the page says so.

- The account is the same as in NFL 2K5 if it is the same Discord account: same name, same friends. A friend in the
  other game is shown with that game's name. One game at a time: signing in here signs the other one out.
- Works: Quick Match, OptiMatch and Create a Match: ranked and unranked games, Battle Mode, Skills Competition. Friends and
  requests, the latest news, records, ratings and the leaderboards (Overall, Offense, Defense), signing out and in.
- Both players need the same version of this port and the same game files. Both play with the disc's rosters and the usual rules and
  sliders; what the host chose in Create a Match comes on top. Your own settings are back after the match.
- Ranked games: the host is the home team (on the right), the challenger the visitor; the D-pad only takes your controller to that side.
  If the other side disappears, the game returns to the menu and the one who stayed gets the win, for less.
- Quick Match only looks for ordinary games; OptiMatch finds the others, by Game Mode.
- Not there: leagues, ESPN messages, downloads, voice (ESPN's and Microsoft's own servers).

`nhl2k5_online.key` beside the exe is the player's key: keep it, give it to nobody.

## Your own music

The Xbox let games play the CDs its owner had copied to the console. Here, put songs in
`../music`: each folder is a soundtrack, loose songs become "My Music" (mp3, m4a, flac,
wav, wma, and ogg / opus where Windows can read them). New songs are converted when the
game starts. In the game: Options, Arena Music: switch off the built-in songs you don't
want, go to an empty slot, press A, choose the soundtrack with the triggers, then a song
or Copy All. Start, Save keeps it.

The game remembers songs by their place in the list. New songs go to the end, so adding is
safe; taking songs away moves the ones after them up. At most 100 soundtracks of 500 songs;
names are cut at 31 characters.

## Settings

The launcher keeps them in `nhl2k5.ini` beside the exe:

    game=<unpacked disc>        saves=<folder>        music=<folder>
    window=1280x960             fullscreen=1
    aspect=4:3|16:9|stretch     resolution=auto   (or 1 to 8 times 640x480)
    msaa=1|2|4|8                aniso=1|2|4|8|16
    audio=0                     launcher=0   (straight into the game)
    buttons_skater=A,B,X,Y,RB,LB,LT,RT   buttons_goalie=..   (the button that does what A, B, X.. did)
    discord_name=<name>         server_override=<address[:port]>   (another server)

Empty folders are found by themselves: the game in `game` beside the exe or `game_files` in a folder
above it, `saves` and `music` beside the game files. `--launcher` always opens the launcher,
`--no-launcher` never. Runs with redirected output or scripted input skip it.

## The franchise lineup bug

An original bug: a franchise or season with injuries on could freeze on the calendar or crash. Fixed in `src/roster_fix.inc`; saves
that already have it are repaired as their teams come up to play.

- Cause: a CPU team's injured player whose contract says he plays hurt stays dressed. When the game later refills that team it dresses 18
  healthy skaters and leaves him in: 19 skaters.
- Freeze: before a simulated game, `0x2E9140` repairs the away team "until its roster is complete" (`0x2E9591`), and every repair ends with 19.
- Crash: the match tables have 20 places a team (`0x37CA60` packs the dressed into them); a line player can be left outside.
- Fix: he sits (scratched, or injured reserve by the game's own rule at `0x808D0`) once there is a full lineup without him.
- Tested: three seasons simulated with the most injuries, with two playoffs and off-seasons between; saves with all 29 CPU teams broken, which
  freeze (calendar) and crash (playoffs) without the fix. In a game you play yourself, a broken opponent did not crash here even without it.
- `NHL_ROSTER_FIX=0`: as the original. `NHL_ROSTER_LOG=1`: prints who sits.

A full roster was a second way for the calendar to freeze: a team with 65 men and too few healthy ones "signs" players for ever, as they
fit nowhere, and so does a farm team of 65 without two healthy goalies. Now one man leaves first: hurt before healthy, the lowest
rated, from a position with men to spare. A CPU trade can set off either, as it refills both teams' lineups.

Test: `NHL_ROSTER_FUZZ=<cases>[,<seed>[,<only this case>]]` damages teams at random in a loaded franchise (injuries, trades, releases,
full or empty rosters, no money, no free agents), has the game repair each, and reports every one that doesn't end in a legal lineup.
It starts when a file `rfuzz.go` appears in the working folder; about 25,000 cases a run (`src/roster_fuzz.inc`).

## Frame rate

60 fps, at 3x too (Ryzen 9 3900X, RTX 2080 SUPER): four minutes of a match averaged 60.0, with 4 of
13,260 frames over 22 ms. 3x with 4x MSAA and 16x filtering: 59.7. The card is not the limit (about 27%
busy at 690 of its 2130 MHz); the renderer's CPU thread is, at 6.7 ms a typical frame and 13.7 the heaviest.

The game asks for 30 or 60 at `0x2B09F0` (time step and vblanks a frame, `0x4BDA6C`):

- Camera shots between plays and faceoff close-ups asked for 30 and now run at 60. They last as long.
- Replays stay at 30: they show one recorded frame per frame drawn, so 60 plays them twice as fast.
- `NHL_SCENES_60=0`: every scene as the game asks.

What made room for that (2026-12-26, a frame of 495,000 vertices: 16.0 -> about 13 ms):

- A draw sets only the D3D11 state that changed. `NHL_BIND_CHECK=1` asks D3D what is bound before each
  draw and compares (4.4 million draws, 0 wrong); `NHL_BIND_ALL=1` sets everything as before.
- D3D11 reads the executor's vertices in their own layout: one memcpy a batch.
- Duplicate vertices are found on the worker threads (`pj_dedup` in the toolkit's `nv2a_pb_exec.c`).
  `RECOMP_XF_PIPELINE_CHECK=1` compares with the old path (1.6 million batches, 0 differ).
- 3/8 of the processor's threads work on vertices, 9 at most (was 1/4, 6): `RECOMP_XF_THREADS`.
- Three swap chain buffers (was two): `NHL_SWAP_BUFFERS`.

Measuring: `../analysis/bench.sh <name> <scale> [ENV=v..]` plays a match with random buttons, then
`benchsum.py`, `drops.py` (late frames apart from 30 fps scenes) and `heavy.py` (time by scene size) read
its log. `NHL_GPU_TIME`'s card time includes gaps where the card waits for work: look at its load and
clock (`smi-<name>.csv`) before calling it busy.

## Building

After the set-up above, from Git Bash (`../analysis` is the working copy of `analysis/`; copy changes back to commit them):

    ../analysis/regen.sh    # xbe -> src/recomp/gen; after changing seeds or adding a sub_X to d3d_hle.c
    ../analysis/build.sh    # 13 min in full, seconds when only src/*.c changed

The toolkit is FOURTHDOWN's `../xboxrecomp` with five more changes, all in `toolkit/xboxrecomp.patch` (the third is
the vertex work under Frame rate). First: the console's depth-clamp mode
(NV097 0x1D78) is honoured. Without it the text of every message box is
clipped away. Second: `xbox_SaveBusy()` says whether a save is being
written. Fourth: a thread the game suspends is parked only once it has left its critical sections; without
that, one start in roughly 10 to 30 stopped on a black screen (`RECOMP_TRACE_SUSPEND=1` logs it). Fifth (FOURTHDOWN has it too): the near plane is the
console's own (NV097 0x0394), not shader constant 59, where the game may keep something else; NFL 2K5 lost its
team names to that.

## Source

| File | |
|---|---|
| `src/main.c` | start-up, toolkit options, leaving the game (Escape: the exe starts again with `--launcher`, as the runtime can't be set up twice in one process) |
| `src/launcher.cpp` | the launcher (Dear ImGui, `NHL_IMGUI_DIR`) and `nhl2k5.ini` |
| `src/d3d_hle.c` | the game's D3D entry points, and `sub_000344E0`, the idle thread, which spun on a lock |
| `src/gfx_d3d11.c`, `gfx_*.inc` | the renderer |
| `src/live.inc` | our server instead of Xbox Live, this game's part: which function is which, and what only this game does. The rest is the shared `live/` (its README says how) |
| `src/netplay.inc` | an online match: both PCs run all of it and exchange only the pads, with checksums every tick. A function defined there needs its `_gen` line in `d3d_hle.c`, then regen |
| `src/sync_test.inc` | the sync test (below) |
| `src/disc_image.inc` | the launcher's disc image reader and unpacker |
| `src/online_page.inc` | the launcher's ONLINE page |
| `src/input_sdl.c` | SDL pads and keyboard, scripted input for tests |
| `src/remap.inc`, `src/buttons_page.inc` | the player's own buttons: in the game, in the launcher |
| `src/music_import.c` | the music folder as Xbox soundtracks (`TDATA/fffe0000/music`: ST.DB and WMA files) |
| `src/recomp_manual.c` | reports for failed indirect calls |
| `src/prof.c` | sampling profiler (`NHL_PROF`) |
| `src/recomp/gen` | generated, don't edit |

## When something doesn't happen in the game

Look for unresolved indirect calls in the log first. A function reached only
through a pointer can be missed by the disassembler, and then its call does
nothing (the first faceoff never came because of one). Add its address to
`../analysis/seed_functions.json`, then regen and build.
`NHL_ICALL_STACK=1` prints who called it.

- `../analysis/tomatch.sh random:7`: start, play into a match, press random buttons (needs a saved profile)
- `../analysis/play.sh do|stop`: drive a running game: `a`, `wait:500`, `shot:<file.bmp>`
- `../analysis/xfn.py <va>`, `xref.py <va>`: disassemble a function, find uses of an address
- `NHL_TRACE_DRAWS=<frame>`, `NHL_PICK=<frame>:<x>,<y>`: what was drawn
- `NHL_FRAME_LOG=1`: frame times
- `NHL_LAUNCHER_TEST=<s>[:<page 0-5>][:quit]`, `NHL_LAUNCHER_SHOT=<bmp>`, `NHL_LAUNCHER_MOUSE=...`, `NHL_LAUNCHER_IMAGE=<iso>` (`launcher.h`): drive the launcher; `NHL_ESCAPE_AT=<frame>`: press Escape
- `NHL_LIVE=<address>` the server, `NHL_NET_NAME=<name>`, `NHL_LIVE_KEY=<file>` another player's key, `NHL_NET_BIND=127.0.0.1` stay on this PC,
  `NHL_LIVE_TRACE=1`; without a server: `NHL_LIVE=` empty. A local one: `fourthdown-server --bind 127.0.0.1 --data <folder>`

## Sync test

In an online match both PCs run the whole match and exchange only the pads, so the same pads must give the same match on both.
`src/sync_test.inc` checks that: it records every tick's pads and what the match looks like, and plays them back into other copies.

    ../analysis/sync.sh rec <name> 27000 NHL_SYNC_WAIT=600     # random buttons, 60 ticks a second (SEED=<n>: other buttons)
    ../analysis/sync.sh play <name> <copies> <tag> [ENV=v..]
    ../analysis/sync5.sh <name> <tag> <seconds>                # five different settings at once, every CPU core kept busy
    ../analysis/syncmiss.py <recording> <log>                  # waits a copy was too slow for

Result (27 December 2026): **the match stays the same**, if the game runs the way it does online.

- 27000 ticks (7.5 minutes), three copies at 1x, 2x and 3x: random numbers, clock, puck and all skaters the same on every tick.
- 12000 ticks, four copies with other settings and all cores busy: the same (one of them counts up to tick 5971 only).

What a match needs for that. The game does all of it itself online; the test switches it on:

- the match clock goes on by 1/60 s a tick, not by the PC's timer (`0x81942C`), and 60 frames a second are never let go of;
- `0x21FFB0` answers "online": cutscenes, which last as long as their file takes to load, are left out;
- the slower side is waited for (`0x2B4E00`, `0x2B4E30`), the commentary included: scripts ask how long the announcer
  still talks, and draw random numbers by the answer. A recording can't wait, so a copy that is slower than `NHL_SYNC_WAIT`
  allows may drift. The test says so ("too slow for the recording") and counts nothing after that.

The second random generator (`0x55B9F0`) may differ: copies with another seed for it still played the same match.

## Online matches, for developers

`../analysis/live.sh` runs a server and two copies (Ann, Bob) on this PC, `liveto.sh` finds the way through the menus, `net/go.sh [ENV=..]` both
up to the challenge, `liveto.sh play` on to the ice. Settings for tests:

- `NHL_NET_CHECK=1` writes packets down, `NHL_NET_DELAY=<ms>[:<more>]`, `NHL_NET_LOSS=<percent>`, `NHL_NET_HITCH=<ms>`, `NHL_NET_RELAY=1` (only through the server)
- `NHL_NET_SCRAMBLE=1` (one side): other rules and sliders; `NHL_LIVE_PERIOD=<minutes>`; `NHL_NET_GOAL=<tick>:<team>` (both sides the same): a goal
- `NHL_NET_DUMP=<file>:<tick>,..`: the game's variables, to compare; `NHL_NET_KEEP=1`: go on although the two differ

Checked on one PC (1 January 2027): a game of 31 minutes with two overtimes, ranked games to the end with 160 ms and 5 % loss, a second game
after the first, the other side gone, rules changed in the pause menu, Battle Mode, Skills Competition.
Not tried: two different PCs (another CPU), several players on one side, invitations by friends.

## Licence

MIT, see `LICENSE`. It covers this repository's own code, not the game, which belongs to its publishers. Parts by others
keep their own terms: `toolkit/` (the xboxrecomp patch: MIT, with some files LGPL-2.1-or-later; the licences are in
that folder) and `src/recomp_manual.c`, which started as xboxrecomp's template (MIT, `toolkit/LICENSE.xboxrecomp`).
