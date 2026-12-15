# Bugs found and not fixed yet

Each one says when it was found, what was run, and what was seen. Fixed ones are removed and named in acfa/CHANGELOG.md.

## Server: a pilot's page by name shows only one of two pilots with the same name

- Found 2026-12-15 (see BUGS.md of the Armored Core 4 repository, where the server is). For Answer's leaderboard (`game=acfa`) has
  the same two "Heero" pilots after `tools\fa_same_save_test.ps1 -Server acmp.duckdns.org`; a pilot's page by name reaches only one.
- Left as it is for now (2026-12-15): do not fix it now.

## ONLINE: a match can end at once as a DRAW (0:00, AP 0 / 0) when the direct path drops at the start

- Found 2026-12-15 by `tools\fa_same_save_test.ps1 -Server acmp.duckdns.org` (two copies on one PC on the same save, through the real
  menus and the server on the NAS over HTTPS). Seen once in three runs; the other two played a normal match.
- In that run the host's log says "player 2 is not reached directly any more: through the server again" 18 seconds after the two
  connected, as the match was starting; MATCH RESULTS then showed DRAW on both copies, MATCH TIME 0:00, AP 0 / 0, and the draw was
  reported to the server. Not looked into yet; not seen in Armored Core 4 so far.
