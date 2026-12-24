# Bugs found and not fixed yet

Each one says when it was found, what was run, and what was seen. Fixed ones are removed and named in acfa/CHANGELOG.md.

## SHOP > SELL: RB, then LB, crashed the game once (pad only); not seen again

- Found 2026-12-15 by the pad crawler (`tools\fa_goto.ps1 -Crawl`): one test copy with its own virtual pad, on a copy of the test
  save, through the real menus (ACSIS > SHOP > SELL), no mouse or keyboard.
- In SELL, RB moved the selection ("state: grid 0000 selected 5,0", the hand part hr0091 shown); about 6 s later, after LB, the game
  crashed: "Unhandled guest access violation: read of guest 0x01E10083", in sub_82736DB0 +0x1B0, called from sub_8291CAE0 (log of
  that run kept on the test PC as work\fa_crash_shop_sell_2026-12-15.log). hr0091's model is NOT missing: it is in
  bind\model\garage\parts_hand.bnd (the "not found" lines are the loose-file probe every part gets).
- 2026-12-18, the build of that day: not reproduced in 12 tries. 10 on the very save the crawler used (kept on the test PC in
  %USERPROFILE%\acfa_test_goto\B13EBABEBABEBABE): SELL, RB, then LB after 0, 0.1, 0.3, 0.6, 1, 1.5, 2.5 and 4 s, and RB/LB
  again; 2 on the current test save. hr0091 was shown each time; no crash.
- Watched from now on: the menu suite's pad group "pad: SHOP > SELL, RB and LB through every page" (tests\fa_menu_cases.ps1).
## Server: a pilot's page by name shows only one of two pilots with the same name

- Found 2026-12-15 (see BUGS.md of the Armored Core 4 repository, where the server is). For Answer's leaderboard (`game=acfa`) has
  the same two "Heero" pilots after `tools\fa_same_save_test.ps1 -Server acmp.duckdns.org`; a pilot's page by name reaches only one.
- Left as it was on 2026-12-15. Fixed in the server's code 2026-12-23 (branch anti-cheat of the Armored Core 4 repository): a name is given
  once, a second "Heero" becomes "Heero 2". The server's own tests pass; not tried in the games yet.

## ONLINE: a match can end at once as a DRAW (0:00, AP 0 / 0) when the direct path drops at the start

- Found 2026-12-15 by `tools\fa_same_save_test.ps1 -Server acmp.duckdns.org` (two copies on one PC on the same save, through the real
  menus and the server on the NAS over HTTPS). Seen once in three runs; the other two played a normal match.
- In that run the host's log says "player 2 is not reached directly any more: through the server again" 18 seconds after the two
  connected, as the match was starting; MATCH RESULTS then showed DRAW on both copies, MATCH TIME 0:00, AP 0 / 0, and the draw was
  reported to the server. Not seen in Armored Core 4 so far. That run's log was not kept.
- Cause, looked into 2026-12-23 (code, kept logs, and that day's network code replayed without the game): most likely a fault in how
  times were compared, not the direct path itself. A send could read the clock a millisecond after the check that followed it; the
  connection then looked unused for ages and was forgotten, the server's way as well as the direct one. The clue is "player 2" in a
  match of two: the host had already forgotten the player once and met them again as number 2. Replayed 300 times with a late clock
  in 5 of 100 sends (an assumed rate), that code gave the same "player 2" line 3 times (twice looked at closely: after 17 and 23 s,
  and the connection stayed dead), and the connection was dead at the end in 81; today's code never lost it.
- Fixed since, in both games: the fault on 2026-12-17 (ec7028f), and on 2026-12-18 (19162e0) a direct path that really drops as a
  connection opens (what it did not confirm is sent again through the server too). Not tested in the real game: a match whose direct
  path is cut on purpose as it starts.
