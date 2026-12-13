# What needs testing

The port is tested by scripts, on one PC. This is what that cannot show.

## Most wanted

1. **Playing it.** Nobody has played the game through in this port. Any mission, on a pad or with keyboard and mouse: does it start,
   play and end as it should?
2. **ONLINE between two PCs on different networks.** The host forwards UDP port 5003 and chooses PLAYER MATCH, CREATE MATCH; the
   other QUICK MATCH or CUSTOM MATCH and the host's address. Does the joiner find the room? Does the whole match run, and do both
   result screens say the same?
3. **The same through a matchmaking server** ([the Armored Core 4 port's](https://github.com/gw2/armored-core-4-recomp/blob/main/server/README.md)): is the room listed, with its
   pilots counted right, and is the result on the LEADERBOARD afterwards?
4. **Co-op through ONLINE**: PARTNERSHIP, and the story's missions with a partner, to the Mission Report.
5. **Four or more players, and team matches.** What two players who joined have for each other goes through the host.
6. **SYSTEM LINK between two PCs on one network.**
7. **SYSTEM, IMPORT DATA with Armored Core 4 saves of your own**: do the schematics and the paint come out right?
8. **Other hardware**: AMD and Intel graphics, Windows 10, pads that are not Xbox pads, screens wider than 21:9.

Everybody in an ONLINE match needs the same version (0.5.26 and later do not play with earlier ones).

## Known, and not worth reporting

- RANKED MATCH is not available: its classes and seasons were kept on Xbox Live.
- There is no voice chat.
- When the host leaves a room, the next player gets it, but nobody new can join it, and with three or more the others lose each
  other.

More is in [the roadmap](acfa/ROADMAP.md).

## How to report

Open an issue and say:

- the version (the `acfa/VERSION` file, or the title of the latest entry in `acfa/CHANGELOG.md`);
- what you did, what you expected, and what happened instead. A screenshot helps;
- for ONLINE: who hosted, by address or by server, and whether a router, a VPN or only a switch was in between. **Leave out IP addresses and
  server names**;
- graphics card, Windows version and pad, if it is about the picture or the controls.

Attach the log of that run (where `log_file` in `acfa.toml` points). With `log_level = "debug"` it says more, and for ONLINE
`acfa_log_net = true` says the most. The log of an ONLINE match has the other player's IP address in it: look for `[tunnel]` and
`online:` and blank the addresses before you post it. Never post `online_key.txt`: it is your identity on the server.

Do not attach files of the game.

## The tests there are

| What | How | Needs |
|---|---|---|
| ONLINE's protocol | `tools\test_tunnel.bat` | Visual Studio with Clang |
| The menus | `tools\fa_menu_suite.ps1` | the game, and nobody at the mouse |
| Two copies on one PC | `tools\fa_mp2.ps1 -Online` | the game, and nobody at the mouse |
