# The menu map of Armored Core: For Answer, for the pad: every screen, the
# controls on it, and how it is reached from the screen it opens from. Used by
# the "goto <SCREEN>" step (Fa-Goto in tools\fa_nav.ps1), the pad crawler
# (tools\fa_goto.ps1 -Crawl, which checks this map against the game) and the
# pad groups of tests\fa_menu_cases.ps1. Returns a list of screens:
#
#   Name     the screen's name (what "goto" takes)
#   Parent   the screen it is opened from (none: the mission menu, where the suite starts)
#   From     the control on the parent that opens it with A
#   Open     instead of plain A: moves after reaching From, "key=expect; key=expect" (expect: a control id that
#            must then be highlighted, or rx:<regex> for a log line)
#   Arrive   the control highlighted once it is open (rx:<regex>: a log line instead, for a screen that
#            highlights no control of the game's own, such as a grid)
#   Rows     its controls from top to bottom, "id LABEL": the D-pad's down and up go along them
#   Edges    other D-pad moves: @{ '<id>' = 'key=<id> key=<id>' }
#   Back     how it is left (default "b=<From>": B, and the parent's control is highlighted again)
#   ValueRows the rows whose value the D-pad's left and right change, "id rx" (rx: the log line a change writes)
#   Ranges   the value rows' lowest and highest value and whether one step past them goes round or stops, "lowest|highest|round"
#            (measured by the reading pass, tests\fa_menu_read.ps1, 2026-12-16)
#   Pages    the D-pad's right / left on the screen as it opens: "rx" of the log line a page change writes (the screen has pages, tabs or
#            slots). (2026-12-16: in For Answer LB / RB turn nothing on these screens; right / left move the part category or folder tab,
#            as the pictures of a probe run showed.)
#   NoPress  rows the crawler and the generic tests never press A on (they quit, load, or start something)
#   (The D-pad wraps round: down on the last row goes to the first, as the crawl of 2026-12-15 found.)
#   Checked  $true once tools\fa_goto.ps1 -Crawl has walked the screen in the game and found it as written here
#
# Ids are the game's control ids, as the log's "[acfa] state: dialog X focus <id>" lines give them.
# (The question every save list, delete and leave asks has 0001 OK and 0002 CANCEL; PAINT's has 0006 YES,
# 0007 NO, 0002 CANCEL.)
@(
    @{
        Name = 'MISSION'
        Arrive = '02BC'
        Rows = @('02C6 ACSIS', '02C8 SYSTEM', '02C9 PARTNERSHIP', '02C7 FREE PLAY')   # (PARTNERSHIP is greyed out with no partner, but the pad still highlights it; FREE PLAY is there once missions are cleared, as on the test save, 2026-12-17: up on ACSIS goes round to it)
        Edges = @{ '02BC' = 'right=02C6'; '02C6' = 'left=02BC'; '02C8' = 'left=02BC' }
        NoPress = @('02BC', '02C9', '02C7')     # (the missions: "start a mission" is a player path of its own; FREE PLAY is not in the map yet)
    }
    @{
        Name = 'ACSIS'; Parent = 'MISSION'; From = '02C6'; Arrive = '0384'
        Rows = @('0384 ASSEMBLE', '0385 TUNE', '0386 STABILIZER', '0387 PAINT', '0388 SHOP', '0389 DESIGN', '038A AC TEST', '038C OPTION')
        NoPress = @('038A')                     # (AC TEST starts the test field at once: a group of its own)
    }
    @{ Name = 'ASSEMBLE'; Parent = 'ACSIS'; From = '0384'; Arrive = 'rx:state: grid [0-9A-F]+ selected'; Pages = 'state: grid [0-9A-F]+ selected' }
    @{ Name = 'TUNE'; Parent = 'ACSIS'; From = '0385'; Arrive = 'rx:state: grid [0-9A-F]+ selected'; Pages = 'state: grid [0-9A-F]+ selected' }
    @{ Name = 'STABILIZER'; Parent = 'ACSIS'; From = '0386'; Arrive = 'rx:state: grid [0-9A-F]+ selected'; Pages = 'state: grid [0-9A-F]+ selected' }
    @{
        # Leaving PAINT asks "Apply new settings to craft?" (YES 0006, NO 0007, CANCEL 0002): NO keeps nothing.
        Name = 'PAINT'; Parent = 'ACSIS'; From = '0387'; Arrive = '1F40'
        Rows = @('1F40 COLORING', '1F46 EDIT COLOR', '1F42 EMBLEM', '1F41 DECAL', '1F43 EDIT IMAGE')
        Back = 'b=0006; right=0007; a=0387'
    }
    @{
        Name = 'COLORING'; Parent = 'PAINT'; From = '1F40'; Arrive = '1FB8'
        Rows = @('1FB8 COLOR SET', '1FB9 PATTERN', '1FBA MAIN', '1FBB SUB', '1FBC SUPPORT', '1FBD OPTIONAL', '1FBE JOINT', '1FBF DEVICE', '1FC0 EYE')
    }
    @{ Name = 'EDIT COLOR'; Parent = 'PAINT'; From = '1F46'; Arrive = '200A' }
    @{ Name = 'EMBLEM'; Parent = 'PAINT'; From = '1F42'; Arrive = '32C8' }
    @{ Name = 'DECAL'; Parent = 'PAINT'; From = '1F41'; Arrive = '2AF8'
       Rows = @('2AF8 HEAD', '2AF9 CORE', '2AFA R ARM', '2AFB L ARM', '2AFC LEGS', '2AFD (sixth part)') }
    @{ Name = 'EDIT IMAGE'; Parent = 'PAINT'; From = '1F43'; Arrive = '2EE0' }
    @{
        Name = 'SHOP'; Parent = 'ACSIS'; From = '0388'; Arrive = '0450'
        Rows = @('0450 BUY', '0452 SELL')
    }
    @{ Name = 'BUY'; Parent = 'SHOP'; From = '0450'; Arrive = 'rx:state: grid [0-9A-F]+ selected'; Pages = 'state: grid [0-9A-F]+ selected' }
    @{ Name = 'SELL'; Parent = 'SHOP'; From = '0452'; Arrive = 'rx:state: grid [0-9A-F]+ selected'; Pages = 'state: grid [0-9A-F]+ selected' }
    @{ Name = 'DESIGN'; Parent = 'ACSIS'; From = '0389'; Arrive = '1388'; Pages = 'state: design folder tab' }
    @{
        Name = 'OPTION'; Parent = 'ACSIS'; From = '038C'; Arrive = '2396'
        Rows = @('2396 PILOT NAME ENTRY', '2397 AC NAME ENTRY', '2398 COCKPIT', '2399 CONTROL OPTIONS', '239A REGULATIONS')
        NoPress = @('2396', '2397')             # (the name keyboards: a group of their own)
    }
    @{
        Name = 'COCKPIT'; Parent = 'OPTION'; From = '2398'; Arrive = '23A0'
        Rows = @('23A0 COCKPIT COLOR', '23A1 RADAR TYPE', '23A3 (the row under RADAR TYPE)')   # (23A3: found by the reading pass of 2026-12-16, up from the first row)
        ValueRows = @('23A0 state: selector 23A0 value', '23A1 state: selector 23A1 value')
        Ranges = @{ '23A0' = '0|21|round'; '23A1' = '0|1|round' }
    }
    @{
        Name = 'CONTROL OPTIONS'; Parent = 'OPTION'; From = '2399'; Arrive = '2333'
        Rows = @('2333 KEY TYPE', '2337 KEY ASSIGN', '2334 AUTO SIGHTING', '2335 AUTO BOOST', '2336 AUTO PURGE', '23B4 (the row under AUTO PURGE)')   # (23B4: up from the first row goes there, 2026-12-16)
        ValueRows = @('2333 state: value 2333', '2334 state: value 2334', '2335 state: value 2335', '2336 state: value 2336')   # (their values are labels: "state: value <row> <text>")
        Ranges = @{ '2333' = 'REGULAR-A|SIMPLE|round'; '2334' = 'OFF|ON|round'; '2335' = 'OFF|ON|round'; '2336' = 'OFF|ON|round' }
    }
    @{ Name = 'KEY ASSIGN'; Parent = 'CONTROL OPTIONS'; From = '2337'; Arrive = '238C' }
    @{
        Name = 'REGULATIONS'; Parent = 'OPTION'; From = '239A'; Arrive = '23AA'
        Rows = @('23AA REGULATION')
        ValueRows = @('23AA state: selector 23AA value')
        Ranges = @{ '23AA' = '0|3|round' }   # (the test save, ...BF, 2026-12-17: four regulations, 0 to 3, going round; it opens on 3, the one in use, as the log of a run showed)
    }
    @{
        Name = 'SYSTEM'; Parent = 'MISSION'; From = '02C8'; Arrive = '2328'
        Rows = @('2328 SAVE GAME', '2329 LOAD GAME', '232A DELETE', '2350 IMPORT DATA', '232B GAME SETTINGS', '2401 VIDEO OPTIONS',
                 '2402 KEYBOARD / MOUSE', '2403 NETWORK', '232E QUIT TO TITLE', '2400 QUIT TO DESKTOP')
        NoPress = @('232E', '2400', '2350')     # (they quit; IMPORT DATA reads another game's saves)
    }
    @{ Name = 'SAVE GAME'; Parent = 'SYSTEM'; From = '2328'; Arrive = '23F0' }
    @{ Name = 'LOAD GAME'; Parent = 'SYSTEM'; From = '2329'; Arrive = '23F0' }
    @{ Name = 'DELETE GAME'; Parent = 'SYSTEM'; From = '232A'; Arrive = '23F0' }
    @{
        Name = 'GAME SETTINGS'; Parent = 'SYSTEM'; From = '232B'; Arrive = '2332'
        Rows = @('2332 BRIGHTNESS', '233D MUSIC', '233E SOUND EFFECTS', '233F VOICE', '2338 VIBRATION', '2339 OK')   # (DEFAULT is right of OK)
        Edges = @{ '2339' = 'right=233A'; '233A' = 'left=2339' }
        ValueRows = @('233D state: slider [0-9A-F]+ value|selector 233D value', '2338 state: slider 233C value')   # (VIBRATION's bar is the slider 233C, the reading pass of 2026-12-16)
        Ranges = @{ '233D' = '0|100|stops'; '2338' = '0|100|stops' }
        NoPress = @('2339', '233A')
    }
    @{
        # The port's own pages: rows 2410.., OK 2430, DEFAULT 2431. A change writes "[acfa] state: page '<title>' row <n> value <v>".
        Name = 'VIDEO OPTIONS'; Parent = 'SYSTEM'; From = '2401'; Arrive = '2410'
        Rows = @('2410 DISPLAY MODE', '2411 RESOLUTION', '2412 ASPECT RATIO', '2413 FIELD OF VIEW', '2414 RENDER SCALE', '2415 ANTI-ALIASING',
                 '2416 TEXTURE FILTERING', '2417 VSYNC', '2418 FRAME RATE', '2419 VARIABLE REFRESH', '241A PERFORMANCE OVERLAY', '2430 OK')   # (DEFAULT is right of OK)
        Edges = @{ '2430' = 'right=2431'; '2431' = 'left=2430' }
        ValueRows = @("2413 state: page '[^']+' row 3 value", "241A state: page '[^']+' row 10 value")
        Ranges = @{ '2413' = 'GAME DEFAULT|140%|round'; '241A' = 'OFF|DEBUG|round' }
        NoPress = @('2430', '2431')
    }
    @{
        Name = 'KEYBOARD / MOUSE'; Parent = 'SYSTEM'; From = '2402'; Arrive = '2410'
        Rows = @('2410 INPUT DEVICE', '2411 MOUSE LOOK', '2412 MOUSE SPEED', '2413 VERTICAL SPEED', '2414 DEAD ZONE FIX', '2415 KEY CONFIGURATION', '2430 OK')   # (DEFAULT is right of OK)
        Edges = @{ '2430' = 'right=2431'; '2431' = 'left=2430' }
        ValueRows = @("2412 state: page '[^']+' row 2 value")
        Ranges = @{ '2412' = '1X|MAX|round' }
        NoPress = @('2415', '2430', '2431')     # (KEY CONFIGURATION waits for a key: the keyboard's)
    }
    @{
        Name = 'NETWORK'; Parent = 'SYSTEM'; From = '2403'; Arrive = '2410'
        Rows = @('2410 FIND MATCHES', '2411 HOST ADDRESS', '2412 THIS PC', '2413 VOICE CHAT', '2414 TALK BUTTON', '2430 OK')   # (DEFAULT is right of OK)
        Edges = @{ '2430' = 'right=2431'; '2431' = 'left=2430' }
        ValueRows = @("2410 state: page '[^']+' row 0 value", "2413 state: page '[^']+' row 3 value", "2414 state: page '[^']+' row 4 value")
        Ranges = @{ '2410' = 'LOCAL NETWORK|BY ADDRESS|round'; '2413' = 'OFF|PUSH TO TALK|round'; '2414' = 'BACK|RIGHT STICK PRESS|round' }
        NoPress = @('2411', '2430', '2431')     # (HOST ADDRESS opens the keyboard)
    }
)
