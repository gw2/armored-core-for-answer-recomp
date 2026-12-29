# Playing Armored Core: For Answer on Windows

This port needs your own copy of the game (Xbox 360, USA). It ships with no
game code or game files: you build it once from your disc image (see the
[README](../README.md#building)).

It is younger than the Armored Core 4 port. What works and what has only been
looked at by its own test tools is in [ROADMAP.md](ROADMAP.md); nothing here
has been played through by a person yet.

## First start

1. Run `run_acfa.bat` (for a Release build, run `acfa.exe` in
   `acfa/out/build/win-amd64-release`).
2. A click, or START, skips the intro movie. Click or press START on the title
   screen.
3. Your saves and settings are in
   `%USERPROFILE%\Saved Games\Armored Core For Answer` (`acfa.toml` holds the
   settings). The game's own folder is only read.

The picture, the keyboard and the mouse are set in the game: SYSTEM, then
VIDEO OPTIONS or KEYBOARD / MOUSE. A change that needs a restart offers one.

FRAME RATE in VIDEO OPTIONS sets the frames a second in a mission (60 is the
game's own). Menus and videos always run at 60. How high a PC gets depends on
the scene: the PC this was made on reaches about 105 in the first mission.

## Armored Core 4 data

SYSTEM, IMPORT DATA brings in the AC schematics and the paint data (emblems and
colours) of the [Armored Core 4 port](https://github.com/gw2/armored-core-4-recomp)
on the same PC. It reads
`%USERPROFILE%\Saved Games\Armored Core 4`; if your Armored Core 4 data is
somewhere else, set `acfa_ac4_data_root` in `acfa.toml`.

Choose IMPORT DESIGN DATA or IMPORT PAINT DATA, then QUIT. Armored Core 4's
saves are only read. The schematics go to DESIGN's USER 01; one with parts you
do not own yet says "Missing Parts". Tuning that For Answer no longer has is
left out, as the game says. Importing again adds the schematics a second time.

## Regulations

The disc has regulations 1.00 to 1.20. The later ones (1.30, 1.40) came from
Xbox Live. The game downloads them from the Internet Archive when it starts
without them, checks the file, and keeps it in your player folder
(`regulations`); a notice says how it went. Choose one in OPTION > REGULATIONS.
Without a connection the game starts with the disc's and tries again next time.
`acfa_auto_regulations = false` in `acfa.toml` switches the download off.

If you have the save of your own console,
`python tools/fa_regulation.py <the REGULAT0000 package or a zip of it>` puts
it where the game finds it, and nothing is downloaded.

## Controller

An Xbox-compatible pad works as it did on the console. In SPLIT-SCREEN the
second pad is player 2: it presses START on the SPLIT SCREEN page to join.

## Mouse in the menus

| Mouse | Does |
|---|---|
| Point | Selects |
| Left click | Presses; on a setting's row, a click on an arrow steps it that way |
| Right click | Back (B) |
| Wheel | Up and down |
| Middle button | Y |
| Side button, back | X |
| Side button, forward | START; in a mission or AC TEST it opens the pause menu |

A list's scroll bar can be clicked or dragged, and the small arrows at the ends
of a list go one row on. The sliders of GAME SETTINGS can be clicked or dragged.

In ASSEMBLE and SHOP, pointing at a part selects it and a click on the selected
part equips or buys it; a click on a slot along the top goes to that slot.

In TUNE, a click on a group along the top goes to it, pointing at one of the
four rows goes into the group, a click on the bar sets it there (hold to drag
it), the arrows at its ends step the value and a click on the row keeps it.

In PAINT's COLORING, a click on a part in the strip along the top goes to it
(the arrows at its ends step one part, a click on the group's name over it
goes to the next group). In the colour editor, click or drag on a bar to set
it, click its arrows to step it, click the bar's name or its number to take
the colour, and click the title (RGB / HSV) to switch the two kinds of bars;
a click on a palette colour takes that colour. Saving a colour set or a
colour is the X button (the back side button), the question about the
stabilizers the Y button (the middle button).

In EDIT COLOR, click a colour set, then the one of its six colours to change;
or click one of the 36 colours. The bars work as in COLORING, and the PALETTE
button under a single colour's bars opens the preset colours.

EDIT IMAGE: click a layer for its menu (the wheel scrolls the layers), SELECT
a piece ("<<" and ">>" turn the pages), then on the picture drag the piece to
move it, turn the wheel to size it (Ctrl: width only, Alt: height only),
Shift + wheel to turn it, click a colour, middle or side button to flip it,
and click OK (or Back) in the list of keys.

DECAL: choose a part, a layer, SELECT and an image. On APPLY DECAL there is no
pointer: moving the mouse turns the part, Shift + moving moves it, Shift +
wheel rolls it, the wheel sizes the decal (Ctrl: width, Alt: height), the left
button applies and the right button goes back. MOUSE LOOK need not be on.

DESIGN: point at a schematic and click for its menu (the wheel scrolls the
list), click a folder's tab (ALL, USER 01, ...) to see that folder, and click
SWITCH in the top right corner (or the middle button) for the schematic's
sheet; a click on the sheet goes back. A click on NEW DESIGN saves the AC as a
new schematic. In FILE SETTINGS, AC NAME opens the keyboard and the arrows
beside CATEGORY choose the folder.

AC TEST starts with a click; its pause menu (CONTINUE, RESTART, TARGET SETTING,
QUIT TEST) and their questions take the mouse like any other.

MATCH RESULTS: click OK.

`acfa_mouse_menus = false` in `acfa.toml` turns the
mouse off in the menus altogether.

## Keyboard

Turn it on in SYSTEM, KEYBOARD / MOUSE, INPUT DEVICE (KEYBOARD, or KEY + CON to
keep the pad as well). KEY CONFIGURATION changes the keys. The rows there are
named after the controller's inputs, because what each input does in the game
is chosen on the game's own CONTROL OPTIONS and KEY ASSIGN screens. The
standard keys:

| Controller input | Key |
|---|---|
| Left stick | W A S D (press: F) |
| Right stick | Arrow keys, or the mouse with MOUSE LOOK on (press: V or middle button) |
| A | Right button or Enter |
| B | R or Backspace |
| X | Left button |
| Y | X |
| Left trigger / right trigger | Space / C |
| Left bumper / right bumper | Q / E |
| D-pad | Arrow keys |
| START | Esc or P |
| BACK | Tab |

MOUSE LOOK is off until you turn it on. It acts like a very precise right
stick, so how fast you can turn still depends on your AC's parts. While a menu
or a question is up (the pause question, say) the pointer is free.

## Window keys

F10 quits. F11 switches between fullscreen and a window. SYSTEM also has QUIT TO
DESKTOP.

## Multiplayer

There is no Xbox Live. MULTIPLAYER's ONLINE plays over the internet without it.

- **ONLINE** (new in 0.5.22; played between copies on one PC only, not
  between two PCs yet): PLAYER MATCH, then one player
  chooses CREATE MATCH and the others QUICK MATCH or CUSTOM MATCH. The port asks
  for the matchmaking server first; every match goes through one, and nobody
  joins by a host's address:
  - *The server:* the form starts with acmp.duckdns.org, the server for
    everybody, so there is nothing to type. For another one, type its address or
    choose it in SERVER LIST: the game keeps it from then on. QUICK MATCH takes a room
    that is listed there, CUSTOM MATCH shows the ones that meet the conditions
    you set, each with the ping of its host to the server ("-": the host plays
    an older version of the port). Anyone can run a server of their own: it is the one in the [Armored Core 4
    port's repository](https://github.com/gw2/armored-core-4-recomp/tree/main/server), and one server does for both games.
    The address is a name (mygame.duckdns.org) or an IP address. **Nobody who plays has to
    forward a port:** the server brings the players together, and passes the
    match on itself where their routers do not let them reach each other. The game
    speaks HTTPS with it and nothing else. A server that made its own certificate shows
    its fingerprint the first time: compare it with the one its host gives you, and
    choose TRUST. The server knows
    you by your pilot's name; `acfa_online_name` in `acfa.toml` sets another.
  - CREATE MATCH also asks for the PORT, the UDP port the game uses on the host's own PC (5003 at first; a free one is taken
    by itself if that is in use). Nobody else needs to know it.
  - *Co-op:* PARTNERSHIP on the ONLINE page, then one player creates and the
    other searches. In the story, PARTNERSHIP beside the mission list does the
    same for the mission you pick, and its rewards and progress count; the
    partner joins through ONLINE.
  - A room made with STATUS: PRIVATE is on the server's list like any other,
    marked PRIVATE. The server makes a password for it, which you are shown when
    the room is up (INVITE in the lobby shows it again): give it to the friends
    you want. They choose the room and type it. Each room gets a new one.
  - *RANKED MATCH:* choose 1 VS 1, 4 PILOTS or 8 PILOTS, and the server looks for
    opponents of about your rating. Everybody is then taken into the lobby. Only
    these matches count for LEADERBOARDS; for the next one, leave the lobby and
    choose RANKED MATCH again.
  - *SERVER LIST*, on the forms that ask for a server: the servers players run,
    the nearest first, with their ping. The one you choose is yours until you
    choose another. `acfa_online_directory` in `acfa.toml` is the server the list
    comes from; empty, there is no list.
  - In the lobby, MEMBERS has TRADE (schematics and images), KICK OUT, and
    MEMBER STATS, where a click on a pilot shows their record on the server.
    INVITE tells you what your friends need to find the room.
  - If the host leaves, the player with the best ping to the server is the new
    host. The game tells them so, and they get the host's menus: RULES, KICK OUT,
    INVITE and the start of the match. The others stay in the room, and new
    players can still join it. A fight that is going on is played to its end.
  - *Voice chat:* you hear the others from the start; your own microphone is off
    until you turn it on. SYSTEM, NETWORK, VOICE CHAT: OFF, OPEN MIC (always on
    in a room) or PUSH TO TALK (on while TALK BUTTON, BACK at first, is held).
    The PC's standard microphone is used. A sign beside a pilot in the lobby
    shows who speaks. In a lobby BACK also opens the game's MESSAGE window: with
    PUSH TO TALK on BACK, tap it for that and hold it to talk. To silence somebody, choose the pilot in the lobby, SHOW
    GAMER CARD, then MUTE (Y): neither of you hears the other until UNMUTE.
    Tested with made-up sounds between copies on one PC, not with a real
    microphone yet. SYSTEM LINK has no voice chat.
  - LEADERBOARDS asks which of the server's two rankings you want: 1 VS 1, or
    matches with more than two pilots. A pilot's page has a second half,
    statistics: shots fired, the parts and schematics used most, and the average
    AP left on a win.
- **SPLIT-SCREEN** works with two pads.
- **SYSTEM LINK** works between two copies of the game: one chooses CREATE
  MATCH, the other ENTER MATCH. It has been tested with two copies on one PC
  only, not between two PCs.
- **A host that is not on your local network:** the joining player opens
  SYSTEM, NETWORK (the System menu is on the SYSTEM LINK screen too), sets FIND
  MATCHES to BY ADDRESS and types the host's address under HOST ADDRESS; ENTER
  MATCH then looks there instead of on the local network. THIS PC on that page
  is the address a player on your own network would type. Tested between two
  copies on one PC only. For a host on the internet, the host's router has to
  let the game's UDP ports through to the host's PC (10001 to 10003 and 6001
  to 6005 were seen in use), and if the joining player is behind a router too,
  the host answers the address the joiner's game reports, which
  `acfa_net_announce` in `acfa.toml` can set to the joiner's public address.
  None of that has been tried: treat it as a starting point. A virtual LAN
  between the players' PCs avoids the router work.

A copy of the game must not be given the address 127.0.0.1 (`acfa_net_ip`):
the game takes it for "no network" and CREATE MATCH then never finishes.

**Windows Firewall.** The first time the game creates or looks for a SYSTEM
LINK or ONLINE match, Windows asks "Do you want to allow public and private networks to
access this app?" for `acfa.exe`. It is your decision: other PCs can only
reach a match you host if you allow it (private networks are enough at home).
The question comes up on top of the game, in the middle of the screen, and it
stays there, and comes back each time the game starts, until it is answered.

Current version: see [VERSION](VERSION) and [CHANGELOG.md](CHANGELOG.md).

## Two players, two saves

In SPLIT-SCREEN each player has saves of their own. Player 1's are the ones
the game always used; player 2's are in the folder `B13EBABEBABEBABF` beside
player 1's `B13EBABEBABEBABE` in `Saved Games\Armored Core For Answer`.
"Load P2 data?" lists player 2's game progress, and DESIGN for PLAYER 02 shows
player 2's schematics. SPLIT-SCREEN itself only loads, as on the console: to
play on, save, paint or make schematics as player 2, press START with the
second controller at PRESS START BUTTON. To give player 2 a save, copy a save folder there, or
unpack saves copied off an Xbox 360 with
`python tools\fa_console_save.py B13EBABEBABEBABF <GAMEDAT0000> <ASSMBLY0000> <PAINT0000>`.
