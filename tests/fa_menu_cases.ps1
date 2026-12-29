# The cases of tools\fa_menu_suite.ps1 (Armored Core: For Answer). This file
# returns a list of groups; a group enters a screen from the mission menu,
# runs its cases one after the other, and leaves again.
#
#   Input       how the group plays: 'Pad', 'Mouse' or 'Keyboard' (tools\fa_suite_rules.ps1). The suite runs the Pad groups;
#               the Mouse and Keyboard ones run only with -Mouse, -Keyboard or -All.
#               A step of another input in a group is refused, and the group with it.
#   Name        the group's name                    New: $true while the group has not been in a run of the whole suite (-New runs those)
#   Enter       steps to reach the screen from the mission menu
#   EnterFocus  the control id that must be highlighted once there
#   Leave       steps back to the mission menu      LeaveFocus: the highlight expected there
#   Cases       a list of cases:
#     Name       what is tried
#     Steps      separated by ';'. Pad: "goto <SCREEN>" (the shortest way by pad, tests\fa_menu_map.ps1), "focus <id>"
#                (D-pad to a control of the screen), "press <id>" (and A), "step <key>[=<id>|=rx:<regex>]" (one press and
#                what it must do; keys a b x y lb rb start back up down left right), "at <SCREEN>" (the screen the
#                game is now on), "stick L|R x y [ms]", "trigger L|R [ms]", "pause <id>", "pad:<keys>" (Nav-Keys' names).
#                Mouse: "hover x,y [ms]; click x,y [ms]; right [ms]; wheel n [ms]; middle; side; drag x,y x,y"
#                (positions in the menu's 1280x720 space; [ms] is the wait after the step). Keyboard: "kb:<keys>" (names as in
#                tools\nav.ps1, Nav-Strokes: "kb:enter,wait:0.5,shift+up,type:abc,lmb"), "kbto:<key>,<id>" (the key until <id> is
#                highlighted), "keyson" (INPUT DEVICE to KEY + CON), "usekeys" / "usepad" (what goto, focus, press, step and until
#                press from then on: the keys or the pad; a group starts with the pad), "restart keys" (booted with the keys alone).
#                "relaunched" (pad: the game has been told to restart itself: the copy it starts is taken over and booted).
#                Any: "wait ms", "waitlog <regex>".
#     Focus      the control id that must be highlighted afterwards     NotFocus: an id that must NOT be
#     LogRx      regular expressions that must match the game's log after the steps     NoLogRx: must not
#     LogCount   @(regex, least, most): how many lines of the game's log after the steps must match it
#     After      steps to run after the check (to put things back)     AfterFocus: the highlight expected then
#     Shot       a screenshot name (work\fa_suite_<name>.png) to look at afterwards
#     Short      $true: the case is in the short suite (-Short, the default of tools\run_tests.ps1 -Menus); every case is in the full one
#     Toml       @{ key = 'value' }: what the copy's own settings file must hold afterwards
#     Quits      $true: the game must close by itself after the steps, in order (exit code 0); the group's Leave is "restart"
#   Fresh       (a group) $true: it starts on a fresh copy of the test data      NextFresh: $true: so does whatever group comes after it
#   ShortOpen   (a group) $true: in the short suite the group at least opens its screen and closes it again
# Crash or assert text in the log fails a case by itself.
#
# Ids: mission menu 02BC first mission, 02C6 ACSIS, 02C8 SYSTEM, 02C9 PARTNERSHIP; ACSIS 0384 ASSEMBLE, 0385 TUNE,
# 0386 STABILIZER, 0387 PAINT, 0388 SHOP, 0389 DESIGN, 038A AC TEST, 038C OPTION; System menu 2328 SAVE GAME,
# 2329 LOAD GAME, 232A DELETE, 232B GAME SETTINGS, 2401 VIDEO OPTIONS, 2402 KEYBOARD / MOUSE, 2403 NETWORK, 232E QUIT TO TITLE,
# 2400 QUIT TO DESKTOP; the port's pages: rows 2410.., 2430 OK, 2431 DEFAULT; GAME SETTINGS rows 2332 233D 233E 233F
# 2338, 2339 OK, 233A DEFAULT; a prompt's buttons 0001, 0002.

# One hover case per button: Hovers 'SAVE GAME' 2328 250 133 ...
function Hovers([object[]]$list) {
    for ($i = 0; $i -lt $list.Count; $i += 4) {
        @{ Name = "$($list[$i]): the pointer highlights it"; Steps = "hover $($list[$i + 2]),$($list[$i + 3]) 500"; Focus = $list[$i + 1] }
    }
}
# What a case that clicks a row's right arrow and then its left one must show: the row's value after each, and the two not the same.
# $value: the log line up to the value. (Until 2026-12-19 these cases only checked that the mouse code gave the key.)
function ArrowPair([string]$id, [string]$value) { "(?s)right arrow of $id\b.*?$value ([^\r\n]+?)\s*[\r\n].*left arrow of $id\b.*?$value (?!\1\s*[\r\n])[^\r\n]+" }
# The pointer was there, in the game (a case that says pointing changes nothing): "x,y" as in the step, a pixel more or less.
function PointerAt([int]$x, [int]$y) { "pointer at ($(($x - 1)..($x + 1) -join '|')),($(($y - 1)..($y + 1) -join '|'))\b" }
# A question opened (its button highlighted), was closed with the right button (key 5800), and the highlight is back on $back.
function AskedAndBack([string]$back) { "(?s)state: opened dialog.*focus 000[1267]\b.*key 5800 given.*focus $back\b" }
# LEADERBOARDS got rows from the server; and the game stood still (it read no controller for a second or more, acfa_hooks.cpp).
$boardCame = 'ranking: [1-9]\d* rows given to the game'; $stoodStill = 'stall: the game read no controller for \d+ ms'
$toSystem = 'click 1050,177 3500'
$toAcsis = 'wait 1000; click 1050,132 5000; wait 1000'   # (the screens take no click for a moment after they open or come back: 2026-12-17)
# A row of the port's pages and of GAME SETTINGS: its arrows are at about 0.355 and 0.87 of its width (75 to 1205).
$leftArrow = 476; $rightArrow = 1058

@(
    @{
        Input = 'Mouse'; Name = 'Mission menu'
        Cases = @(Hovers @('ACSIS', '02C6', 1050, 132, 'SYSTEM', '02C8', 1050, 177, 'the first mission', '02BC', 400, 132)) + @(
            @{ Name = 'PARTNERSHIP: the pointer highlights it'; Steps = 'hover 1050,177 500; hover 1050,222 600'; Focus = '02C9' }   # (the test save, ...BF, has a partner: it is not greyed out)
            @{ Name = 'FREE PLAY: the pointer highlights it'; Steps = 'hover 1050,267 600'; Focus = '02C7' }   # (on the test save: missions cleared)
            @{ Name = 'the wheel moves the highlight down the side buttons'; Steps = 'hover 1050,132 500; hover 640,690 300; wheel -1 700'; Focus = '02C8' }
            @{ Name = 'the wheel moves it up again'; Steps = 'wheel 1 700'; Focus = '02C6' }
        )
    }
    @{
        Input = 'Mouse'; Name = 'ACSIS'
        Enter = $toAcsis; EnterFocus = '0384'
        Leave = 'right 5000'; LeaveFocus = '02C6'
        Cases = @(Hovers @('TUNE', '0385', 200, 180, 'STABILIZER', '0386', 200, 227, 'PAINT', '0387', 200, 274, 'SHOP', '0388', 200, 321,
                           'DESIGN', '0389', 200, 368, 'AC TEST', '038A', 200, 415, 'OPTION', '038C', 200, 462, 'ASSEMBLE', '0384', 200, 133)) + @(
            @{ Name = 'TUNE opens with a click and closes with a right click'; Steps = 'click 200,180 7000'; LogRx = 'press 0385'; After = 'hover 640,690 300; right 6000'; AfterFocus = '0385' }
            @{ Name = 'STABILIZER opens and closes'; Steps = 'wait 1500; click 200,227 7000'; LogRx = 'press 0386'; After = 'hover 640,690 300; right 6000'; AfterFocus = '0386' }
            @{ Name = 'SHOP opens and closes'; Steps = 'wait 1500; click 200,321 7000'; LogRx = 'press 0388'; After = 'hover 640,690 300; right 6000'; AfterFocus = '0388' }
            @{ Name = 'OPTION opens and closes'; Steps = 'wait 1500; click 200,462 7000'; LogRx = 'press 038C'; After = 'hover 640,690 300; right 6000'; AfterFocus = '038C' }
        )
    }
    @{
        Input = 'Mouse'; Name = 'ASSEMBLE'
        Enter = "$toAcsis; click 200,133 8000; hover 640,690 500"
        Leave = 'hover 640,690 300; right 6000; right 5000'; LeaveFocus = '02C6'
        Cases = @(
            # (the test save, ...BF: R ARM UNIT's list is long and scrolls, keeping the selection in its fourth row, at y 404, so the
            # pointer alone selects nothing there, only a click does: acfa_mouse_menu.cpp)
            @{ Name = 'a click on the part under the selected one selects it'; Steps = 'click 140,461 1500'; LogRx = 'grid [0-9A-F]+ by 0,1'; Shot = 'asm_part3' }
            @{ Name = 'a click on the part above the selected one selects it'; Steps = 'click 140,404 1500'; LogRx = 'grid [0-9A-F]+ by 0,-1' }   # (the selection moved down a row with the click above)
            @{ Name = 'pointing at a slot does not change the slot'; Steps = 'hover 305,155 900'; LogRx = (PointerAt 305 155); NoLogRx = 'grid [0-9A-F]+ by' }
            @{ Name = 'the side button (X) opens the sort list'; Steps = 'hover 640,690 300; side 2500'; LogRx = 'key 5802 given'; Focus = '04B0' }
            @{ Name = 'sort list: pointing at the third condition selects it'; Steps = 'hover 640,320 1200'; LogRx = 'list grid 04B0 by 0,2'; Shot = 'sort_list' }
            @{ Name = 'sort list: pointing at the last one shown leaves the list alone'; Steps = 'hover 640,558 900'; LogRx = (PointerAt 640 558); NoLogRx = 'list grid 04B0 by' }
            @{ Name = 'sort list: a click sorts by the condition'; Steps = 'click 640,320 2000'; LogRx = '(?s)click on list grid 04B0.*key 5801 given.*sorting, the part is at (\d+)\s.*sorted, the part is at (?!\1\s)\d+' }
            @{ Name = 'sort list: a right click closes it'; Steps = 'hover 640,690 300; right 2500'; LogRx = 'key 5800 given'; NotFocus = '04B0' }
            @{ Name = 'a click on the third slot goes to it'; Steps = 'click 305,155 1500'; LogRx = 'grid [0-9A-F]+ by 2,0'; Shot = 'asm_slot3' }
            @{ Name = 'a click on the second slot goes on by one'; Steps = 'click 222,155 1500'; LogRx = 'grid [0-9A-F]+ by 1,0' }
            @{ Name = 'the middle button (Y) switches the view, three times round'; Steps = 'middle 1500; middle 1500; middle 1500'
               LogRx = '(?s)key 5803 given.*parts view (\d).*key 5803 given.*parts view (?!\1)(\d).*key 5803 given.*parts view (?!\1|\2)\d'; Shot = 'asm_view' }
        )
    }
    @{
        Input = 'Mouse'; Name = 'TUNE'
        Enter = "$toAcsis; click 200,180 8000; hover 640,690 500"
        Leave = 'hover 640,690 300; right 6000; right 5000'; LeaveFocus = '02C6'
        Cases = @(
            @{ Name = 'pointing at a group does not change the group'; Steps = 'hover 305,155 900'; LogRx = (PointerAt 305 155); NoLogRx = 'grid [0-9A-F]+ by' }
            @{ Name = 'a click on the third group goes to it'; Steps = 'click 305,155 1500'; LogRx = 'grid [0-9A-F]+ by 2,0'; Shot = 'tune_group3' }
            @{ Name = 'pointing at the second row goes into the group and selects it'; Steps = 'hover 140,275 1500'; LogRx = 'grid [0-9A-F]+ by 0,1'; Shot = 'tune_row2' }
            @{ Name = "a click on the bar's right arrow is a step up"; Steps = 'click 679,276 900'; LogRx = "TUNE's right arrow" }
            @{ Name = "a click on the bar's left arrow is a step down"; Steps = 'click 205,276 900'; LogRx = "TUNE's left arrow" }
            @{ Name = 'a click on the row being tuned keeps the tuning'; Steps = 'click 140,275 2000'; LogRx = '(?s)click on the selected part.*state: opened dialog' }
        )
    }
    @{
        Input = 'Mouse'; Name = 'STABILIZER'
        Enter = "$toAcsis; click 200,227 8000; hover 640,690 500"
        Leave = 'hover 640,690 300; right 6000; right 5000'; LeaveFocus = '02C6'
        Cases = @(
            @{ Name = 'a click on the third place goes to it'; Steps = 'click 305,155 1500'; LogRx = 'grid [0-9A-F]+ by 2,0'; Shot = 'stab_place3' }
            @{ Name = 'a click on the second stabilizer selects it'; Steps = 'click 140,290 1500'; LogRx = 'grid [0-9A-F]+ by 0,1'; Shot = 'stab_part2' }   # (the test save's list is long and scrolls: only a click selects)
        )
    }
    @{
        Input = 'Mouse'; Name = 'SHOP'
        Enter = "$toAcsis; click 200,321 7000"; EnterFocus = '0450'
        Leave = 'hover 640,690 300; right 5000; right 5000'; LeaveFocus = '02C6'
        Cases = @(Hovers @('SELL', '0452', 200, 187, 'BUY', '0450', 200, 133)) + @(
            @{ Name = 'BUY opens its parts'; Steps = 'click 200,133 8000; hover 640,690 500'; LogRx = 'press 0450', 'class 82068938' }
            # (the test save, ...BF: BUY has nothing for R ARM UNIT, the first slot; L ARM UNIT, the second, has parts)
            @{ Name = 'BUY: a click on the second slot goes to it'; Steps = 'click 222,155 1500'; LogRx = 'grid [0-9A-F]+ by 1,0' }
            @{ Name = 'BUY: a click on the third part selects it'; Steps = 'click 140,347 1500'; LogRx = 'grid [0-9A-F]+ by 0,2'; Shot = 'shop_part3' }
            @{ Name = 'BUY: a click on the fourth slot goes on by three'; Steps = 'click 388,155 1500'; LogRx = 'grid [0-9A-F]+ by 3,0' }   # (the row of slots scrolls: the selected one is always first)
            @{ Name = 'BUY closes with a right click'; Steps = 'hover 640,690 300; right 5000'; Focus = '0450' }
        )
    }
    @{
        # SHOP for real, on the test save (...BF; the copy is the run's own and nothing is saved: the suite never saves the game):
        # the spare left arm rifle (GAN02-NSS-WR, 100000 C) is sold, then GAN01-SS-LUS1 (STABILIZER: LEGS UPPER, 2000 C) is
        # bought with the funds. The questions' buttons are 0001 OK and 0002 CANCEL, the notices' OK is 0001.
        Input = 'Mouse'; Name = 'SHOP: SELL and BUY'; New = $true
        Enter = "$toAcsis; wait 1500; click 200,321 7000"; EnterFocus = '0450'
        Leave = 'hover 640,690 300; right 5000; right 5000'; LeaveFocus = '02C6'
        Cases = @(
            @{ Name = 'SELL opens its parts'; Steps = 'click 200,187 8000; hover 640,690 500'; LogRx = 'press 0452', 'opened dialog'; Shot = 'shop_sell' }
            @{ Name = 'SELL: a click on the second slot goes to it'; Steps = 'click 222,155 2000'; LogRx = 'grid [0-9A-F]+ by 1,0'; Shot = 'shop_sell_larm' }
            @{ Name = 'SELL: a click on the part asks'; Steps = 'click 140,235 3000'; LogRx = 'click on the selected part', 'opened dialog'; Focus = '0001'; Shot = 'shop_sell_ask' }
            @{ Name = 'sell: CANCEL under the pointer'; Steps = 'hover 746,441 600'; Focus = '0002' }
            @{ Name = 'sell: OK under the pointer'; Steps = 'hover 535,441 600'; Focus = '0001' }
            @{ Name = 'sell: CANCEL keeps the part'; Steps = 'click 746,441 2500'; LogRx = 'press 0002'; Focus = '0000' }
            @{ Name = 'sell: a right click closes the question and stays in SELL'; Steps = 'click 140,235 3000; hover 640,690 300; right 2500'; LogRx = (AskedAndBack '0000'); NoLogRx = 'focus 0452'; Focus = '0000' }
            @{ Name = 'sell: OK sells the part'; Steps = 'click 140,235 3000; click 535,441 4000'; LogRx = 'press 0001'; Focus = '0001'; Shot = 'shop_sold' }
            @{ Name = 'sell: the notice''s OK'; Steps = 'click 640,383 2500'; LogRx = 'press 0001'; Focus = '0000'; Shot = 'shop_sold_after' }
            @{ Name = 'SELL closes with a right click'; Steps = 'hover 640,690 300; right 5000'; Focus = '0452' }
            # (the test save, ...BF, has more left arm parts to sell; BUY has nothing for R ARM UNIT, the slot it opens on, so "nothing
            # there" is checked in BUY. L ARM UNIT's parts, the second slot, are bought from.)
            @{ Name = 'BUY opens on its first slot'; Steps = 'wait 1500; click 200,133 8000; hover 640,690 500'; LogRx = '(?s)press 0450.*grid 0000 selected 0,0'; Focus = '0000' }
            @{ Name = 'BUY: where there is nothing to buy a click says so'; Steps = 'click 140,235 3000'; LogRx = 'opened dialog'; Focus = '0001'; Shot = 'shop_buy_none'
               After = 'click 640,383 2500'; AfterFocus = '0000' }
            @{ Name = 'BUY: its second slot'; Steps = 'click 222,155 2000'; LogRx = 'grid [0-9A-F]+ by 1,0'; Shot = 'shop_buy_larm' }
            @{ Name = 'BUY: a click on the first part asks'; Steps = 'click 140,235 3000'; LogRx = 'click on the selected part', 'opened dialog'; Focus = '0001'; Shot = 'shop_buy_ask' }
            @{ Name = 'buy: CANCEL under the pointer'; Steps = 'hover 746,441 600'; Focus = '0002' }
            @{ Name = 'buy: OK under the pointer'; Steps = 'hover 535,441 600'; Focus = '0001' }
            @{ Name = 'buy: CANCEL buys nothing'; Steps = 'click 746,441 2500'; LogRx = 'press 0002'; Focus = '0000' }
            @{ Name = 'buy: a right click closes the question and stays in BUY'; Steps = 'click 140,235 3000; hover 640,690 300; right 2500'; LogRx = (AskedAndBack '0000'); NoLogRx = 'focus 0450'; Focus = '0000' }
            @{ Name = 'buy: OK buys the part'; Steps = 'click 140,235 3000; click 535,441 4000'; LogRx = 'press 0001'; Focus = '0001'; Shot = 'shop_bought' }
            @{ Name = 'buy: the notice''s OK'; Steps = 'click 640,383 2500'; LogRx = 'press 0001'; Focus = '0000'; Shot = 'shop_bought_after' }
            @{ Name = 'BUY closes with a right click'; Steps = 'hover 640,690 300; right 5000'; Focus = '0450' }
        )
    }
    @{
        Input = 'Mouse'; Name = 'OPTION: typing a pilot name with clicks'; New = $true   # (the keys' places: BuildKeys, acfa_keyboard.cpp)
        Fresh = $true
        Enter = "$toAcsis; click 200,462 7000"
        Leave = 'hover 640,695 300; right 5000; right 5000'; LeaveFocus = '02C6'   # (the next group begins on the mission menu, whichever it is)
        Cases = @(
            @{ Name = 'PILOT NAME ENTRY: a click opens the on-screen keyboard'; Steps = 'click 200,133 2000'; LogRx = "overlay: keyboard, key \S+, text '" }
            @{ Name = 'clicks on DELETE empty the name'; Steps = "$('click 730,553 250; ' * 16)wait 300"; LogRx = "overlay: keyboard, key DELETE, text ''" }
            @{ Name = 'clicks on SHIFT and the keys type a name'; Steps = 'click 314,553 400; click 760,491 400; click 920,375 400; click 760,375 400; click 600,317 600'; LogRx = "overlay: keyboard, key 5, text 'Mou5'" }
            @{ Name = 'a click on CANCEL closes it and keeps nothing'; Steps = 'click 863,553 1500'; LogRx = 'overlay: closed \(cancelled\)'; Focus = '2396' }
            @{ Name = 'a name typed and kept with a click on OK'; Steps = "click 200,133 2000; $('click 730,553 250; ' * 16)click 760,491 400; click 600,317 600; click 981,553 1500"; LogRx = @("text 'm5'", 'overlay: closed \(accepted\)') }
            @{ Name = 'opened again it is the new name'; Steps = 'wait 1000; click 200,133 2000'; LogRx = "overlay: keyboard, key \S+, text 'm5'"; After = 'click 863,553 1500'; AfterFocus = '2396' }
        )
    }
    @{
        Input = 'Mouse'; Name = 'OPTION'
        Enter = "$toAcsis; click 200,462 7000"
        Leave = 'hover 640,695 300; right 5000; right 5000'; LeaveFocus = '02C6'
        Cases = @(Hovers @('PILOT NAME ENTRY', '2396', 200, 133, 'AC NAME ENTRY', '2397', 200, 187, 'COCKPIT', '2398', 200, 241,
                           'CONTROL OPTIONS', '2399', 200, 295, 'REGULATIONS', '239A', 200, 349)) + @(
            @{ Name = 'COCKPIT opens'; Steps = 'click 200,241 6000'; LogRx = 'press 2398'; Focus = '23A0' }
            @{ Name = 'COCKPIT: RADAR TYPE, a click on the right arrow, then on the left'; Steps = 'click 791,181 1500; click 620,181 1500'
               LogRx = (ArrowPair '23A1' 'selector 23A1 value'); Shot = 'cockpit' }
            @{ Name = 'COCKPIT: COCKPIT COLOR, right arrow, then left'; Steps = 'click 791,133 1500; click 620,133 1500'; LogRx = (ArrowPair '23A0' 'selector 23A0 value') }
            @{ Name = 'COCKPIT closes with a right click'; Steps = 'hover 640,695 300; right 5000'; Focus = '2398' }
            @{ Name = 'CONTROL OPTIONS opens'; Steps = 'click 200,295 6000'; LogRx = 'press 2399'; Focus = '2333' }
            @{ Name = 'CONTROL OPTIONS: KEY TYPE, right arrow, then left'; Steps = 'click 791,148 1500; click 620,148 1500'; LogRx = (ArrowPair '2333' 'value 2333'); Shot = 'control_options' }
            @{ Name = 'CONTROL OPTIONS: AUTO SIGHTING, right arrow, then left'; Steps = 'click 791,272 1500; click 620,272 1500'; LogRx = (ArrowPair '2334' 'value 2334') }
            @{ Name = 'CONTROL OPTIONS: AUTO BOOST, right arrow, then left'; Steps = 'click 791,325 1500; click 620,325 1500'; LogRx = (ArrowPair '2335' 'value 2335') }
            @{ Name = 'CONTROL OPTIONS: AUTO PURGE, right arrow, then left'; Steps = 'click 791,378 1500; click 620,378 1500'; LogRx = (ArrowPair '2336' 'value 2336') }
            @{ Name = 'CONTROL OPTIONS: the pointer highlights KEY ASSIGN'; Steps = 'hover 218,201 600'; Focus = '2337' }
            @{ Name = 'KEY ASSIGN opens'; Steps = 'click 218,201 6000'; LogRx = 'press 2337'; Focus = '238C' }
            @{ Name = 'KEY ASSIGN: pointing at the third action selects it'; Steps = 'hover 300,275 1200'; LogRx = 'list grid 238C by 0,2'; Shot = 'key_assign' }
            @{ Name = 'KEY ASSIGN: pointing at the last action shown leaves the list alone'; Steps = 'hover 300,467 900'; LogRx = (PointerAt 300 467); NoLogRx = 'list grid 238C by' }
            @{ Name = 'KEY ASSIGN: the right arrow of the third action, then the left'; Steps = 'click 655,275 1500; click 500,275 1500'
               LogRx = 'right arrow of list grid 238C', 'left arrow of list grid 238C' }
            @{ Name = 'KEY ASSIGN closes with a right click'; Steps = 'hover 640,695 300; right 5000'; Focus = '2337' }
            @{ Name = 'CONTROL OPTIONS closes with a right click'; Steps = 'hover 640,695 300; right 5000'; Focus = '2399' }
            @{ Name = 'REGULATIONS opens'; Steps = 'click 200,349 6000'; LogRx = 'press 239A'; Focus = '23AA' }
            @{ Name = 'REGULATIONS: a click on the right arrow, then on the left'; Steps = 'click 791,148 2000; click 620,148 2000'; LogRx = (ArrowPair '23AA' 'selector 23AA value'); Shot = 'regulations' }
            @{ Name = 'REGULATIONS closes with a right click'; Steps = 'hover 640,695 300; right 5000'; Focus = '239A' }
        )
    }
    @{
        # Since 0.5.13 PAINT makes its paint data without asking, so its menu is up at once. Leaving it asks "Apply new
        # settings to craft?" (YES 0006, NO 0007, CANCEL 0002); NO goes back to ACSIS and keeps nothing
        # (a right click there leaves ACSIS for the mission menu).
        Input = 'Mouse'; Name = 'PAINT'
        Enter = "$toAcsis; click 200,274 8000"; EnterFocus = '1F40'
        Leave = 'hover 640,695 300; right 3000; click 640,383 6000; hover 640,695 300; right 5000'; LeaveFocus = '02C6'
        Cases = @(Hovers @('EDIT COLOR', '1F46', 200, 187, 'EMBLEM', '1F42', 200, 241, 'DECAL', '1F41', 200, 295, 'EDIT IMAGE', '1F43', 200, 349,
                           'COLORING', '1F40', 200, 133)) + @(
            @{ Name = 'COLORING opens'; Steps = 'click 200,133 3000'; Focus = '1FB8'; Shot = 'paint_coloring' }
            @{ Name = 'a right click goes back to PAINT'; Steps = 'hover 640,695 300; right 3000'; Focus = '1F40' }
            @{ Name = 'a right click asks whether to apply'; Steps = 'hover 640,695 300; right 3000'; Focus = '0006'; Shot = 'paint_apply' }
        ) + @(Hovers @('NO', '0007', 640, 383, 'CANCEL', '0002', 850, 383, 'YES', '0006', 430, 383)) + @(
            @{ Name = 'CANCEL stays in PAINT'; Steps = 'click 850,383 3000'; LogRx = 'press 0002'; Focus = '1F40' }
        )
    }
    @{
        # PAINT > COLORING. Its buttons tell their dialog's script they were pressed (not the scene); the strip of
        # parts along the top is the script's own; the colour editor's bars and palette are panels inside a dialog.
        # The log lines "state: grid <id> selected x,y" and "state: slider <id> value n" are what the game holds.
        Input = 'Mouse'; Name = 'PAINT: COLORING'
        Enter = "$toAcsis; click 200,274 8000; click 200,133 5000"; EnterFocus = '1FB8'
        Leave = 'hover 640,695 300; right 3000; right 3000; click 640,383 6000; hover 640,695 300; right 5000'; LeaveFocus = '02C6'
        Cases = @(Hovers @('PATTERN', '1FB9', 190, 273, 'MAIN', '1FBA', 190, 331, 'SUB', '1FBB', 190, 377, 'SUPPORT', '1FBC', 190, 423,
                           'OPTIONAL', '1FBD', 190, 469, 'JOINT', '1FBE', 190, 515, 'DEVICE', '1FBF', 190, 561, 'EYE', '1FC0', 190, 607,
                           'COLOR SET', '1FB8', 190, 227)) + @(
            @{ Name = 'COLOR SET opens its grid'; Steps = 'click 190,227 2500'; LogRx = 'press 1FB8', '1FB8 told its dialog it was pressed'; Focus = '1FC2'; Shot = 'col_colorset' }
            @{ Name = 'COLOR SET: pointing at a colour set selects it'; Steps = 'hover 310,537 800'; LogRx = 'grid 1FC2 selected 1,1' }
            @{ Name = 'COLOR SET: the wheel goes down a row'; Steps = 'wheel -1 800'; LogRx = 'grid 1FC2 selected 1,2' }
            @{ Name = 'COLOR SET: a right click leaves it'; Steps = 'hover 640,695 300; right 2500'; Focus = '1FB8' }
            @{ Name = 'COLOR SET: a click on a colour set takes it'; Steps = 'click 190,227 2500; click 460,537 2500'; LogRx = 'grid 1FC2 selected 2,1', 'click on list grid 1FC2'; Focus = '1FB8'; Shot = 'col_colorset_taken' }
            @{ Name = 'PATTERN opens its grid'; Steps = 'click 190,273 2500'; LogRx = 'press 1FB9'; Focus = '1FCC'; Shot = 'col_pattern' }
            @{ Name = 'PATTERN: pointing at a pattern selects it'; Steps = 'hover 333,583 800'; LogRx = 'grid 1FCC selected 2,1' }
            @{ Name = 'PATTERN: a right click leaves it'; Steps = 'hover 640,695 300; right 2500'; Focus = '1FB9' }
            @{ Name = 'PATTERN: a click on a pattern takes it'; Steps = 'click 190,273 2500; click 234,517 2500'; LogRx = 'grid 1FCC selected 1,0', 'click on list grid 1FCC'; Focus = '1FB9'; Shot = 'col_pattern_taken' }
            @{ Name = 'MAIN opens the colour editor'; Steps = 'click 190,331 2500'; LogRx = 'press 1FBA', 'slider 0099 value'; Focus = '1FD6'; Shot = 'col_editor' }
            @{ Name = 'editor: a click on the GREEN bar sets it'; Steps = 'click 450,504 800'; LogRx = 'slider 0097 value 128' }
            @{ Name = 'editor: the GREEN bar, left arrow'; Steps = 'click 285,504 800'; LogRx = 'slider 0097 value 127' }
            @{ Name = 'editor: the GREEN bar, right arrow'; Steps = 'click 610,504 800'; LogRx = 'slider 0097 value 128' }
            @{ Name = 'editor: a drag along the RED bar'; Steps = 'drag 360,463 525,463 800'; LogRx = 'slider 0099 value 191' }
            @{ Name = 'editor: a click at the end of the BLUE bar'; Steps = 'click 600,545 800'; LogRx = 'slider 0098 value 255'; Shot = 'col_editor_rgb' }
            @{ Name = 'editor: a click on the title goes to HSV'; Steps = 'click 130,465 1500'; LogRx = 'the bars. title'; Focus = '1FD7'; Shot = 'col_editor_hsv' }
            @{ Name = 'editor: the H bar'; Steps = 'click 450,463 800'; LogRx = 'slider 1FE3 value 50' }
            @{ Name = 'editor: the S bar'; Steps = 'click 375,504 800'; LogRx = 'slider 1FE4 value 25' }
            @{ Name = 'editor: the V bar'; Steps = 'click 525,545 800'; LogRx = 'slider 1FE5 value 75' }
            @{ Name = 'editor: a click on the title goes back to RGB'; Steps = 'click 130,465 1500'; Focus = '1FD6' }
            @{ Name = 'editor: pointing at a palette colour selects it'; Steps = 'hover 500,600 800'; LogRx = 'highlight to panel 1FD8', 'grid 8354 selected 7,0'; Focus = '1FD8' }
            @{ Name = "editor: the palette's right arrow"; Steps = 'click 676,600 800'; LogRx = 'grid 8354 selected 12,0' }
            @{ Name = "editor: the palette's left arrow"; Steps = 'click 204,600 800'; LogRx = 'grid 8354 selected 11,0' }
            @{ Name = 'editor: a right click leaves it'; Steps = 'hover 640,695 300; right 2500'; Focus = '1FBA' }
            @{ Name = "editor: a click on a bar's name takes the colour"; Steps = 'click 190,331 2500; click 450,463 800; click 215,463 2500'; LogRx = 'slider 0099 value 128', 'row \(A\)'; Focus = '1FBA'; Shot = 'col_main_taken' }
            @{ Name = 'editor: a click on a palette colour takes it'; Steps = 'click 190,377 2500; click 500,600 2500'; LogRx = 'click on list grid 8354'; Focus = '1FBB'; Shot = 'col_sub_taken' }
            @{ Name = 'editor: the X button opens SAVE COLOR PALETTE'; Steps = 'click 190,423 2500; hover 450,463 800; side 2500'; Focus = '2009'; Shot = 'col_palette_save' }
            @{ Name = 'palette save: pointing at a place selects it'; Steps = 'hover 422,458 800'; LogRx = 'grid 2009 selected 1,1' }
            @{ Name = 'palette save: a right click leaves it'; Steps = 'hover 640,695 300; right 2500'; Focus = '1FD6' }
            @{ Name = 'palette save: a click on a place saves the colour there'; Steps = 'hover 450,463 800; side 2500; click 422,458 2500; click 422,458 2500; hover 640,695 300; right 2500'
               LogRx = '(?s)click on list grid 2009((?!opened dialog).)*click on list grid 2009.*state: opened dialog.*focus 000\d.*focus 2009'; Focus = '2009'; Shot = 'col_palette_saved' }
            @{ Name = 'and the editor is left'; Steps = 'hover 640,695 300; right 2500; right 2500'; Focus = '1FBC' }
            @{ Name = 'the X button opens SAVE COLOR SET'; Steps = 'side 2500'; Focus = '2008'; Shot = 'col_set_save' }
            @{ Name = 'colour set save: pointing at a place selects it'; Steps = 'hover 564,468 800'; LogRx = 'grid 2008 selected 1,2' }
            @{ Name = 'colour set save: a right click leaves it'; Steps = 'hover 640,695 300; right 2500'; Focus = '1FBC' }
            @{ Name = 'colour set save: a click on a place saves the set there'; Steps = 'side 2500; click 564,468 2500; click 564,468 2500; hover 640,695 300; right 2500'
               LogRx = '(?s)click on list grid 2008((?!opened dialog).)*click on list grid 2008.*state: opened dialog.*focus 000\d.*focus 2008'; Focus = '2008'; Shot = 'col_set_saved' }
            @{ Name = 'and SAVE COLOR SET is left'; Steps = 'hover 640,695 300; right 2500'; Focus = '1FBC' }
            @{ Name = 'the middle button asks about the stabilizers'; Steps = 'middle 2500'; Focus = '1FF4'; Shot = 'col_stabilizer' }
            @{ Name = 'stabilizers: CANCEL under the pointer'; Steps = 'hover 750,572 600'; Focus = '1FF6' }
            @{ Name = 'stabilizers: OK under the pointer'; Steps = 'hover 528,572 600'; Focus = '1FF4' }
            @{ Name = 'stabilizers: CANCEL closes the question'; Steps = 'click 750,572 2500'; LogRx = 'press 1FF6'; Focus = '1FBC' }
            @{ Name = 'stabilizers: OK closes the question'; Steps = 'middle 2500; click 528,572 2500'; LogRx = 'press 1FF4'; Focus = '1FBC' }
            @{ Name = 'strip: a click on the third part'; Steps = 'click 303,165 1500'; LogRx = 'grid 0000 selected 2,0'; Shot = 'col_strip' }
            @{ Name = "strip: the right arrow"; Steps = 'click 684,165 1500'; LogRx = 'the last arrow of list 0000', 'grid 0000 selected 3,0' }
            @{ Name = "strip: the left arrow"; Steps = 'click 88,165 1500'; LogRx = 'the first arrow of list 0000', 'grid 0000 selected 2,0' }
            @{ Name = "strip: a click on the group's name goes to the next group"; Steps = 'click 250,123 1500'; LogRx = 'group name', 'grid 0000 selected 4,0'; Shot = 'col_strip_group' }
        )
    }
    @{
        # PAINT > EDIT COLOR: the player's own colour sets (16, six colours each) and colours (36). Both grids are
        # panels of buttons. A click on a set chooses it; then one of its six colours is picked (the script's
        # selection: "state: colour set place n") and edited with the bars. A click on a colour edits that colour,
        # with the PALETTE button under the bars for the preset colours.
        Input = 'Mouse'; Name = 'PAINT: EDIT COLOR'
        Enter = "$toAcsis; click 200,274 8000; click 200,187 5000"; EnterFocus = '200A'
        Leave = 'hover 640,695 300; right 3000; right 3000; click 640,383 6000; hover 640,695 300; right 5000'; LeaveFocus = '02C6'
        Cases = @(
            @{ Name = 'pointing at the second colour set'; Steps = 'hover 540,174 800'; LogRx = 'panel 200A focus 2135' }
            @{ Name = 'pointing at the last colour set'; Steps = 'hover 940,306 800'; LogRx = 'panel 200A focus 2143' }
            @{ Name = 'pointing at the second colour'; Steps = 'hover 337,421 800'; LogRx = 'panel 200B focus 2167'; Focus = '200B' }
            @{ Name = 'pointing at the last colour'; Steps = 'hover 1010,531 800'; LogRx = 'panel 200B focus 2189' }
            @{ Name = 'a click on a colour set chooses it'; Steps = 'hover 540,218 600; click 540,218 2500'; LogRx = 'panel 200A focus 2139', '2139 told its dialog it was pressed'; Focus = '200A'; Shot = 'ec_set' }
            @{ Name = 'set: pointing at its fourth colour selects it'; Steps = 'hover 570,218 1200'; LogRx = 'colour set place 3' }
            @{ Name = 'set: pointing at its sixth colour selects it'; Steps = 'hover 618,218 1200'; LogRx = 'colour set place 5'; Shot = 'ec_set_sixth' }
            @{ Name = 'set: a click on its first colour opens the bars'; Steps = 'click 470,218 2500'; LogRx = 'colour set place 0'; Focus = '1FD8'; Shot = 'ec_set_bars' }
            @{ Name = 'set bars: a click on the GREEN bar sets it'; Steps = 'click 700,504 800'; LogRx = 'slider 0097 value 122' }
            @{ Name = 'set bars: the GREEN bar, left arrow'; Steps = 'click 541,504 800'; LogRx = 'slider 0097 value 121' }
            @{ Name = 'set bars: the GREEN bar, right arrow'; Steps = 'click 866,504 800'; LogRx = 'slider 0097 value 122' }
            @{ Name = 'set bars: a drag along the RED bar'; Steps = 'drag 600,463 781,463 800'; LogRx = 'slider 0099 value 191' }
            @{ Name = 'set bars: a click on the title goes to HSV'; Steps = 'click 381,465 1500'; LogRx = 'the bars. title', 'slider 1FE3 value'; Shot = 'ec_set_hsv' }
            @{ Name = 'set bars: the H bar'; Steps = 'click 706,463 800'; LogRx = 'slider 1FE3 value 50' }
            @{ Name = 'set bars: a click on the title goes back to RGB'; Steps = 'click 381,465 1500'; LogRx = 'the bars. title' }
            @{ Name = 'set bars: pointing at a palette colour selects it'; Steps = 'hover 700,600 800'; LogRx = 'grid 8354 selected 6,0' }
            @{ Name = "set bars: the palette's right arrow"; Steps = 'click 934,600 800'; LogRx = 'grid 8354 selected 12,0' }
            @{ Name = "set bars: the palette's left arrow"; Steps = 'click 458,600 800'; LogRx = 'grid 8354 selected 11,0' }
            @{ Name = 'set bars: a right click leaves them, the set still chosen'; Steps = 'hover 640,695 300; right 2500'; Focus = '200A' }
            @{ Name = "set: its second colour, a click on a bar's name takes the colour"; Steps = 'click 520,218 2500; click 700,504 800; click 471,463 2500'; LogRx = 'colour set place 1', 'slider 0097 value 122', 'row \(A\)'; Focus = '200A'; Shot = 'ec_set_taken' }
            @{ Name = 'set: its third colour, a click on a palette colour takes it'; Steps = 'click 543,218 2500; click 700,600 2500'; LogRx = 'colour set place 2', 'click on list grid 8354'; Focus = '200A'; Shot = 'ec_set_palette' }
            @{ Name = 'set: its fifth colour, the X button opens SAVE COLOR PALETTE'; Steps = 'click 602,218 2500; hover 700,463 800; side 2500'; LogRx = 'colour set place 4'; Focus = '2009'; Shot = 'ec_palette_save' }
            @{ Name = 'palette save: pointing at a place selects it'; Steps = 'hover 422,458 800'; LogRx = 'grid 2009 selected 1,1' }
            @{ Name = 'palette save: a right click leaves it'; Steps = 'hover 640,695 300; right 2500'; Focus = '1FD8' }
            @{ Name = 'palette save: a click on a place saves the colour there'; Steps = 'hover 700,463 800; side 2500; click 472,458 2500; click 472,458 2500; hover 640,695 300; right 2500'
               LogRx = '(?s)click on list grid 2009((?!opened dialog).)*click on list grid 2009.*state: opened dialog.*focus 000\d.*focus 2009'; Focus = '2009'; Shot = 'ec_palette_saved' }
            @{ Name = 'and the bars are left'; Steps = 'hover 640,695 300; right 2500; right 2500'; Focus = '200A' }
            @{ Name = 'set: a right click lets the set go'; Steps = 'hover 640,695 300; right 2500; hover 340,174 800'; LogRx = 'panel 200A focus 2134' }
            @{ Name = 'a click on a colour opens its bars'; Steps = 'hover 337,421 600; click 337,421 3000'; LogRx = '2167 told its dialog it was pressed'; Focus = '1FD6'; Shot = 'ec_colour_bars' }
            @{ Name = 'colour bars: a click on the GREEN bar sets it'; Steps = 'click 700,504 800'; LogRx = 'slider 0097 value 122' }
            @{ Name = 'colour bars: a click on the title goes to HSV'; Steps = 'click 381,465 1500'; LogRx = 'the bars. title', 'slider 1FE3 value' }
            @{ Name = 'colour bars: the V bar'; Steps = 'click 781,545 800'; LogRx = 'slider 1FE5 value 75' }
            @{ Name = 'colour bars: a click on the title goes back to RGB'; Steps = 'click 381,465 1500'; LogRx = 'the bars. title' }
            @{ Name = 'colour bars: pointing at PALETTE'; Steps = 'hover 640,600 800'; LogRx = 'panel 1FD6 focus 1FD8' }
            @{ Name = 'colour bars: PALETTE opens the preset colours'; Steps = 'click 640,600 2500'; LogRx = 'click on PALETTE'; Focus = '1FEA'; Shot = 'ec_preset' }
            @{ Name = 'preset colours: pointing at one selects it'; Steps = 'hover 471,555 800'; LogRx = 'grid 1FC2 selected 2,1' }
            @{ Name = 'preset colours: a right click leaves them'; Steps = 'hover 640,695 300; right 2500'; Focus = '1FD6' }
            @{ Name = 'preset colours: a click on one loads it'; Steps = 'click 640,600 2500; click 521,555 2500'; LogRx = 'grid 1FC2 selected 3,1', 'click on list grid 1FC2'; Focus = '1FD6'; Shot = 'ec_preset_loaded' }
            @{ Name = "colour bars: a click on a bar's name takes the colour"; Steps = 'click 471,463 2500'; LogRx = 'row \(A\)'; Focus = '200B'; Shot = 'ec_colour_taken' }
            @{ Name = 'colour bars: a right click leaves them'; Steps = 'hover 403,421 600; click 403,421 3000; hover 640,695 300; right 2500'; LogRx = '2168 told its dialog it was pressed'; Focus = '200B' }
        )
    }
    @{
        # PAINT > EDIT IMAGE, EMBLEM, DECAL: scenes that keep a dialog of their own, which the port finds through the
        # scene (AcfaNoteDialog). EDIT IMAGE comes first: it makes an image (one piece on layer 15), which EMBLEM and
        # DECAL then have in their lists. The suite puts the paint data back afterwards.
        # Log lines: "state: layers <id> row n" (the layer selected), "state: piece at x,y size w,h turned r colour c".
        # (DECAL's APPLY DECAL screen has a group of its own, below.)
        Input = 'Mouse'; Name = 'PAINT: EDIT IMAGE'
        Enter = "$toAcsis; click 200,274 8000; click 200,349 5000"; EnterFocus = '2EE0'
        Leave = 'hover 640,695 300; right 3000; right 3000; click 640,383 6000; hover 640,695 300; right 5000'; LeaveFocus = '02C6'
        Cases = @(
            @{ Name = 'a click on NEW IMAGE opens its menu'; Steps = 'click 228,172 3000'; LogRx = 'click on list grid 2EE0'; Focus = '2EEA'; Shot = 'image_menu' }
            @{ Name = 'menu: COPY under the pointer'; Steps = 'hover 420,372 600'; Focus = '2EEB' }
            @{ Name = 'menu: DELETE under the pointer'; Steps = 'hover 420,425 600'; Focus = '2EEC' }
            @{ Name = 'menu: EDIT under the pointer'; Steps = 'hover 420,319 600'; Focus = '2EEA' }
            @{ Name = 'menu: a right click closes it'; Steps = 'hover 640,695 300; right 2500'; Focus = '2EE0' }
            @{ Name = 'menu: COPY does nothing for NEW IMAGE'; Steps = 'click 228,172 3000; click 420,372 3000'; LogRx = 'press 2EEB'; Focus = '2EEB'; Shot = 'image_copy' }
            @{ Name = 'menu: DELETE does nothing for NEW IMAGE'; Steps = 'click 420,425 3000'; LogRx = 'press 2EEC'; Focus = '2EEC'; Shot = 'image_delete' }
            @{ Name = 'menu: EDIT opens the layers'; Steps = 'click 420,319 5000'; LogRx = 'press 2EEA', 'layers 2EF4 row 15'; Focus = '2EF4'; Shot = 'image_layers' }
            @{ Name = 'layers: pointing does not move the selection'; Steps = 'hover 208,220 1000'; LogRx = (PointerAt 208 220); NoLogRx = 'layers 2EF4 row' }
            @{ Name = 'layers: the wheel goes up a layer'; Steps = 'wheel 1 1000'; LogRx = 'layers 2EF4 row 14' }
            @{ Name = 'layers: the wheel goes down a layer'; Steps = 'wheel -1 1000'; LogRx = 'layers 2EF4 row 15' }
            @{ Name = 'layers: a click on a layer selects it and opens its menu'; Steps = 'click 208,440 3000'; LogRx = 'click on list 2EF4 row 14'; Focus = '2EFE'; Shot = 'image_layer_menu' }
            @{ Name = 'layer menu: a right click closes it'; Steps = 'hover 640,695 300; right 2500'; Focus = '2EF4' }
            @{ Name = 'layer menu: SELECT opens the pieces'; Steps = 'click 208,440 3000; click 566,266 4000'; LogRx = 'press 2EFE'; Focus = '2F08'; Shot = 'image_pieces' }
            @{ Name = 'pieces: pointing at one selects it'; Steps = 'hover 968,302 800'; LogRx = 'grid 2F08 selected 1,1' }
            @{ Name = 'pieces: ">>" turns the page'; Steps = 'click 1147,150 1500'; LogRx = 'next page', 'grid 2F08 selected 0,0'; Shot = 'image_pieces_next' }
            @{ Name = 'pieces: "<<" turns it back'; Steps = 'click 899,150 1500'; LogRx = 'previous page'; Shot = 'image_pieces_back' }
            @{ Name = 'pieces: a right click leaves them'; Steps = 'hover 640,695 300; right 2500'; Focus = '2EFE' }
            @{ Name = 'pieces: a click on one puts it on the picture'; Steps = 'click 566,266 4000; click 968,229 4000'; LogRx = 'click on list grid 2F08', 'piece at 0,0 size 32,32 turned 0 colour 0'; Shot = 'image_piece' }
            @{ Name = 'piece: a drag moves it'; Steps = 'drag 500,300 630,370 1000'; LogRx = 'piece at 65,35 size 32,32'; Shot = 'image_piece_moved' }   # (130,70: whole pixels in the 1152x648 test window, 0.9 of the menu space)
            @{ Name = 'piece: the wheel makes it smaller'; Steps = 'wheel -8 1000'; LogRx = 'piece at 65,35 size 24,24' }
            @{ Name = 'piece: the wheel makes it bigger'; Steps = 'wheel 2 1000'; LogRx = 'piece at 65,35 size 26,26' }
            @{ Name = 'piece: a click on a colour takes it'; Steps = 'click 957,570 2000'; LogRx = 'colour 2 \(2 steps\)', 'size 26,26 turned 0 colour 2'; Shot = 'image_piece_red' }
            @{ Name = 'piece: a click on the last colour'; Steps = 'click 1171,570 2500'; LogRx = 'turned 0 colour 7' }
            @{ Name = 'piece: a click on the first colour'; Steps = 'click 871,570 3000'; LogRx = 'turned 0 colour 0' }
            @{ Name = 'piece: the middle button flips it (Y)'; Steps = 'middle 1000'; LogRx = 'colour 0 flip 2' }
            @{ Name = 'piece: the side button flips it (X)'; Steps = 'side 1000'; LogRx = 'colour 0 flip 3' }
            @{ Name = 'piece: Shift and the wheel turn it, and leave its size'; Steps = 'with shift wheel 2 900'; LogRx = 'size 26,26 turned 128 colour 0' }
            @{ Name = 'piece: the other way it turns back'; Steps = 'with shift wheel -2 900'; LogRx = 'size 26,26 turned 0 colour 0' }
            @{ Name = 'piece: Ctrl and the wheel change its width alone'; Steps = 'with ctrl wheel 2 900'; LogRx = 'size 28,26 turned 0' }
            @{ Name = 'piece: Alt and the wheel change its height alone'; Steps = 'with alt wheel 3 900'; LogRx = 'size 28,29 turned 0' }
            @{ Name = 'piece: a click on Back in the list of keys goes back to the pieces'; Steps = 'click 1000,481 3000'; LogRx = 'piece editor, Back'; Focus = '2F08' }
            @{ Name = 'piece: a right click goes back too'; Steps = 'click 968,229 4000; hover 640,695 300; right 3000'; LogRx = 'piece at'; Focus = '2F08' }
            @{ Name = 'piece: a click on OK puts it on the layer'; Steps = 'click 968,229 4000; drag 500,300 600,400 800; click 957,570 2000; click 1000,434 4000'; LogRx = 'piece at 50,50', 'colour 2', 'piece editor, OK'; Focus = '2EF4'; Shot = 'image_layer_set' }
            @{ Name = 'layer menu, with a piece on the layer: EDIT under the pointer'; Steps = 'click 208,440 3000; hover 566,319 600'; Focus = '2EFF' }
            @{ Name = 'layer menu: LEVEL UP under the pointer'; Steps = 'hover 566,372 600'; Focus = '2F00' }
            @{ Name = 'layer menu: LEVEL DOWN under the pointer'; Steps = 'hover 566,425 600'; Focus = '2F01' }
            @{ Name = 'layer menu: REMOVE under the pointer'; Steps = 'hover 566,478 600'; Focus = '2F02' }
            @{ Name = 'layer menu: SELECT under the pointer'; Steps = 'hover 566,266 600'; Focus = '2EFE' }
            @{ Name = 'layer menu: EDIT opens the piece again'; Steps = 'click 566,319 4000'; LogRx = 'press 2EFF', 'piece at 50,50 size 32,32 turned 0 colour 2 flip 0'; Shot = 'image_piece_edit' }
            @{ Name = 'and OK keeps it'; Steps = 'click 1000,434 4000'; LogRx = 'piece editor, OK'; Focus = '2EF4' }
            @{ Name = 'layer menu: LEVEL UP moves the piece up a layer (the menu stays)'; Steps = 'click 208,440 3000; click 566,372 3000'; LogRx = 'press 2F00'; Focus = '2F00'; Shot = 'image_level_up' }
            @{ Name = 'layer menu: LEVEL DOWN moves it down again'; Steps = 'click 566,425 3000'; LogRx = 'press 2F01'; Focus = '2F01'; Shot = 'image_level_down' }
            @{ Name = 'layer menu: REMOVE asks'; Steps = 'click 566,478 3000'; LogRx = 'press 2F02'; Focus = '0006'; Shot = 'image_remove' }
            @{ Name = 'remove: NO under the pointer'; Steps = 'hover 746,384 600'; Focus = '0007' }
            @{ Name = 'remove: YES under the pointer'; Steps = 'hover 534,384 600'; Focus = '0006' }
            @{ Name = 'remove: NO keeps the layer'; Steps = 'click 746,384 3000'; LogRx = 'press 0007'; Focus = '2F02' }
            @{ Name = 'remove: YES empties the layer'; Steps = 'click 566,478 3000; click 534,384 4000; click 566,319 3000'; LogRx = '(?s)press 0006.*focus 2F02.*press 2EFF'; NoLogRx = '(?s)press 2EFF.*piece at'; Shot = 'image_removed' }
            @{ Name = 'a piece is put on the layer again'; Steps = 'hover 640,695 300; right 2500; click 208,440 3000; click 566,266 4000; click 968,229 4000; click 957,570 2000; click 1000,434 4000'; LogRx = 'piece editor, OK'; Focus = '2EF4'; Shot = 'image_again' }
            @{ Name = 'layers: a right click asks whether to apply the changes'; Steps = 'hover 640,695 300; right 3000'; Focus = '0006'; Shot = 'image_apply' }
            @{ Name = 'apply: NO under the pointer'; Steps = 'hover 640,383 600'; Focus = '0007' }
            @{ Name = 'apply: CANCEL under the pointer'; Steps = 'hover 850,383 600'; Focus = '0002' }
            @{ Name = 'apply: YES under the pointer'; Steps = 'hover 430,383 600'; Focus = '0006' }
            @{ Name = 'apply: CANCEL stays in the layers'; Steps = 'click 850,383 3000'; LogRx = 'press 0002'; Focus = '2EF4' }
            @{ Name = 'apply: YES keeps the image and goes back to the images'; Steps = 'hover 640,695 300; right 3000; click 430,383 5000'; LogRx = 'press 0006'; Focus = '2EE0'; Shot = 'image_kept' }
            @{ Name = 'images: pointing at NEW IMAGE, now the second'; Steps = 'hover 310,172 800'; LogRx = 'grid 2EE0 selected 1,0' }
            @{ Name = 'images: pointing at the image'; Steps = 'hover 228,172 800'; LogRx = 'grid 2EE0 selected 0,0' }
            @{ Name = 'image: COPY, then a click on where the copy goes, asks'; Steps = 'click 228,172 3000; click 420,372 3000; click 310,172 4000'; LogRx = 'press 2EEB'; Focus = '0006'; Shot = 'image_copy_ask' }
            @{ Name = 'copy: NO under the pointer'; Steps = 'hover 746,384 600'; Focus = '0007' }
            @{ Name = 'copy: NO makes none'; Steps = 'click 746,384 3000'; LogRx = 'press 0007'; Focus = '2EE0'; Shot = 'image_copy_no' }
            @{ Name = 'copy: YES makes the copy'; Steps = 'click 310,172 4000; click 534,384 4000'; LogRx = 'press 0006'; Focus = '2EE0'; Shot = 'image_copied' }
            @{ Name = 'the copy: DELETE asks'; Steps = 'click 310,172 3000; click 420,425 3000'; LogRx = 'press 2EEC'; Focus = '0006'; Shot = 'image_delete_ask' }
            @{ Name = 'delete: NO keeps the copy'; Steps = 'click 746,384 3000'; LogRx = 'press 0007'; Focus = '2EEC'; Shot = 'image_delete_no' }
            @{ Name = 'delete: YES deletes it'; Steps = 'click 420,425 3000; click 534,384 4000'; LogRx = 'press 0006'; Focus = '2EE0'; Shot = 'image_deleted' }
        )
    }
    @{
        # The test save, ...BF: EMBLEM's list (32C8, six across, "state: grid 32C8 selected <across>,<down>") holds the
        # player's images in ten rows, REMOVE IMAGE third in the last (2,9); six rows show at a time. No emblem is set.
        # The wheel goes a row at a time and round from the last row to the first. The group does not depend on any other.
        Input = 'Mouse'; Name = 'PAINT: EMBLEM'
        Enter = "$toAcsis; click 200,274 8000; click 200,241 5000"; EnterFocus = '32C8'
        Leave = 'hover 640,695 300; right 3000; click 640,383 6000; hover 640,695 300; right 5000'; LeaveFocus = '02C6'
        Cases = @(
            @{ Name = 'pointing at the second image selects it'; Steps = 'hover 310,172 800'; LogRx = 'grid 32C8 selected 1,0' }
            @{ Name = 'pointing at the first selects it'; Steps = 'hover 228,172 800'; LogRx = 'grid 32C8 selected 0,0' }
            @{ Name = 'pointing at the first of the second row selects it'; Steps = 'hover 228,246 800'; LogRx = 'grid 32C8 selected 0,1' }
            @{ Name = 'the wheel moves the selection down a row'; Steps = 'hover 1240,500 300; wheel -1 800'; LogRx = 'grid 32C8 selected 0,2' }
            @{ Name = 'the wheel goes on to the last row'; Steps = 'wheel -3 800; wheel -3 800; wheel -1 800'; LogRx = 'grid 32C8 selected 0,9'; Shot = 'emblem_last_row' }
            @{ Name = 'the wheel goes round from the last row to the first'; Steps = 'wheel -1 800'; LogRx = 'grid 32C8 selected 0,0' }
            @{ Name = 'and round from the first back to the last'; Steps = 'wheel 1 800'; LogRx = 'grid 32C8 selected 0,9' }
            @{ Name = 'pointing at REMOVE IMAGE selects it'; Steps = 'hover 392,542 800'; LogRx = 'grid 32C8 selected 2,9' }
            @{ Name = 'a click on REMOVE IMAGE, with no emblem set, says so'; Steps = 'click 392,542 3000'; LogRx = 'click on list grid 32C8'; Focus = '0001'; Shot = 'emblem_none' }
            @{ Name = 'OK closes the notice'; Steps = 'click 640,383 2500'; LogRx = 'press 0001'; Focus = '32C8' }
            @{ Name = 'a right click closes the notice too'; Steps = 'click 392,542 3000; hover 640,695 300; right 2500'; LogRx = (AskedAndBack '32C8'); Focus = '32C8' }
            @{ Name = 'a click on an image makes it the emblem'; Steps = 'click 228,172 5000'; LogRx = 'click on list grid 32C8'; Focus = '1F42'; Shot = 'emblem_set' }
            @{ Name = 'EMBLEM again opens on the emblem (the fifth row); the wheel down to the last row, and a click on REMOVE IMAGE asks'; Steps = 'click 200,241 5000; hover 1240,500 300; wheel -3 800; wheel -2 800; click 392,542 4000'; LogRx = 'grid 32C8 selected 0,4', 'grid 32C8 selected 0,9', 'grid 32C8 selected 2,9', 'click on list grid 32C8'; Focus = '0001'; Shot = 'emblem_remove_ask' }
            @{ Name = 'remove: CANCEL under the pointer'; Steps = 'hover 745,383 600'; Focus = '0002' }
            @{ Name = 'remove: CANCEL keeps the emblem'; Steps = 'click 745,383 3000'; LogRx = 'press 0002'; Focus = '32C8' }
            @{ Name = 'remove: OK takes the emblem off'; Steps = 'click 392,542 4000; click 535,383 5000'; LogRx = 'press 0001'; Focus = '1F42'; Shot = 'emblem_removed' }
        )
    }
    @{
        # DECAL: a part, a layer of it, an image for the layer, and APPLY DECAL, which has no dialog and no pointer:
        # the wheel sizes the decal ("state: decal size w,h"), the left button applies, the right one goes back.
        # (turning, moving and rolling the part there: the group "PAINT: DECAL, the view on APPLY DECAL")
        Input = 'Mouse'; Name = 'PAINT: DECAL'
        Enter = "$toAcsis; click 200,274 8000; click 200,295 5000"; EnterFocus = '2AF8'
        Leave = 'hover 640,695 300; right 3000; right 3000; click 640,383 6000; hover 640,695 300; right 5000'; LeaveFocus = '02C6'
        Cases = @(Hovers @('CORE', '2AF9', 190, 187, 'R ARM', '2AFA', 190, 241, 'L ARM', '2AFB', 190, 295, 'LEGS', '2AFC', 190, 349,
                           'REMOVE ALL', '2AFD', 190, 414, 'HEAD', '2AF8', 190, 133)) + @(
            @{ Name = 'REMOVE ALL asks'; Steps = 'click 190,414 3000'; LogRx = 'press 2AFD'; Focus = '0006'; Shot = 'decal_remove_all' }
            @{ Name = 'REMOVE ALL: NO under the pointer'; Steps = 'hover 745,383 600'; Focus = '0007' }
            @{ Name = 'REMOVE ALL: YES under the pointer'; Steps = 'hover 535,383 600'; Focus = '0006' }
            @{ Name = 'REMOVE ALL: NO closes the question'; Steps = 'click 745,383 2500'; LogRx = 'press 0007'; Focus = '2AFD' }
            @{ Name = 'REMOVE ALL: YES closes the question'; Steps = 'click 190,414 3000; click 535,383 3000'; LogRx = 'press 0006'; Focus = '2AFD'; Shot = 'decal_removed' }
            @{ Name = "HEAD opens its layers"; Steps = 'click 190,133 4000'; LogRx = 'press 2AF8', 'layers 2B02 row 7'; Focus = '2B02'; Shot = 'decal_head' }
            @{ Name = "HEAD: a right click goes back"; Steps = 'hover 640,695 300; right 3000'; Focus = '2AF8' }
            @{ Name = "R ARM opens its layers, a right click goes back"; Steps = 'click 190,241 4000; hover 640,695 300; right 3000'; LogRx = 'press 2AFA', 'focus 2B02'; Focus = '2AFA' }
            @{ Name = "L ARM opens its layers, a right click goes back"; Steps = 'click 190,295 4000; hover 640,695 300; right 3000'; LogRx = 'press 2AFB', 'focus 2B02'; Focus = '2AFB' }
            @{ Name = "LEGS opens its layers, a right click goes back"; Steps = 'click 190,349 4000; hover 640,695 300; right 3000'; LogRx = 'press 2AFC', 'focus 2B02'; Focus = '2AFC' }
            @{ Name = "CORE opens its layers"; Steps = 'click 190,187 4000'; LogRx = 'press 2AF9', 'layers 2B02 row 7'; Focus = '2B02' }
            @{ Name = 'layers: pointing does not move the selection'; Steps = 'hover 208,220 1000'; LogRx = (PointerAt 208 220); NoLogRx = 'layers 2B02 row' }
            @{ Name = 'layers: the wheel goes up a layer'; Steps = 'wheel 1 1000'; LogRx = 'layers 2B02 row 6' }
            @{ Name = 'layers: the wheel goes down a layer'; Steps = 'wheel -1 1000'; LogRx = 'layers 2B02 row 7' }
            @{ Name = 'layers: a click on a layer selects it and opens its menu'; Steps = 'click 208,440 3000'; LogRx = 'click on list 2B02 row 6'; Focus = '2B0C'; Shot = 'decal_layer_menu' }
            @{ Name = 'layer menu: a right click closes it'; Steps = 'hover 640,695 300; right 2500'; Focus = '2B02' }
            @{ Name = 'layer menu: SELECT opens the images'; Steps = 'click 208,440 3000; click 504,266 4000'; LogRx = 'press 2B0C'; Focus = '2B16'; Shot = 'decal_images' }
            @{ Name = 'images: a click on the image opens APPLY DECAL'; Steps = 'click 228,172 5000'; LogRx = 'click on list grid 2B16', 'APPLY DECAL is up', 'decal size 128,128'; Shot = 'decal_apply' }
            @{ Name = 'apply: the wheel makes the decal smaller'; Steps = 'wheel -12 1500'; LogRx = 'decal size 80,80'; Shot = 'decal_small' }
            @{ Name = 'apply: the wheel makes it bigger'; Steps = 'wheel 3 1000'; LogRx = 'decal size 92,92' }
            @{ Name = 'apply: the right button goes back to the layers'; Steps = 'right 3000'; LogRx = 'APPLY DECAL is over'; Focus = '2B02' }
            @{ Name = 'apply: the left button applies'; Steps = 'click 208,440 3000; click 504,266 4000; click 228,172 5000; click 640,400 5000'; LogRx = 'APPLY DECAL is up', 'key 5801 given'; Shot = 'decal_applied' }
            @{ Name = 'apply: the left button again asks'; Steps = 'click 640,400 4000'; Focus = '0006'; Shot = 'decal_ask' }
            @{ Name = 'apply question: NO under the pointer'; Steps = 'hover 745,383 600'; Focus = '0007' }
            @{ Name = 'apply question: NO goes back to the part'; Steps = 'click 745,383 3000'; LogRx = '(?s)press 0007.*dialog 00000000 focus 0000'; NoLogRx = 'APPLY DECAL is over' }
            @{ Name = 'apply question: YES puts the decal on the layer'; Steps = 'click 640,400 4000; click 640,400 4000; click 535,383 5000'; LogRx = 'press 0006', 'APPLY DECAL is over'; Focus = '2B02'; Shot = 'decal_on_layer' }
            @{ Name = 'layer menu, with a decal on the layer: MOVE under the pointer'; Steps = 'click 208,440 3000; hover 504,319 600'; Focus = '2B0D' }
            @{ Name = 'layer menu: LEVEL UP under the pointer'; Steps = 'hover 504,372 600'; Focus = '2B0E' }
            @{ Name = 'layer menu: LEVEL DOWN under the pointer'; Steps = 'hover 504,425 600'; Focus = '2B0F' }
            @{ Name = 'layer menu: REMOVE under the pointer'; Steps = 'hover 504,478 600'; Focus = '2B10' }
            @{ Name = 'layer menu: SELECT under the pointer'; Steps = 'hover 504,266 600'; Focus = '2B0C' }
            @{ Name = 'layer menu: MOVE opens APPLY DECAL'; Steps = 'click 504,319 5000'; LogRx = 'press 2B0D', 'APPLY DECAL is up'; Shot = 'decal_move' }
            @{ Name = 'and the right button leaves it'; Steps = 'right 3000'; LogRx = 'APPLY DECAL is over'; Shot = 'decal_move_back' }
            @{ Name = 'layer menu: LEVEL UP moves the decal up a layer (the menu stays)'; Steps = 'click 208,440 3000; click 504,372 3000'; LogRx = 'press 2B0E'; Focus = '2B0E'; Shot = 'decal_level_up' }
            @{ Name = 'layer menu: LEVEL DOWN moves it down again'; Steps = 'click 504,425 3000'; LogRx = 'press 2B0F'; Focus = '2B0F'; Shot = 'decal_level_down' }
            @{ Name = 'layer menu: REMOVE asks'; Steps = 'click 504,478 3000'; LogRx = 'press 2B10'; Focus = '0006'; Shot = 'decal_remove' }
            @{ Name = 'remove: NO keeps the decal'; Steps = 'click 746,384 3000'; LogRx = 'press 0007'; Focus = '2B10' }
            @{ Name = 'remove: YES takes it off the layer'; Steps = 'click 504,478 3000; click 534,384 4000; click 504,319 4000'; LogRx = '(?s)press 0006.*focus 2B10.*press 2B0D'; NoLogRx = 'APPLY DECAL is up'; Shot = 'decal_layer_removed' }
            @{ Name = 'and the layers are left for the parts'; Steps = 'hover 640,695 300; right 2500; right 3000'; Focus = '2AF9' }
        )
    }
    @{
        # DESIGN: the list of schematics (1388), the row of folders over it ("state: design folder tab N", 0 ALL, 1 to 5
        # USER 01 to 05, 6 TRADE, 7 COMPANY, 8 ENEMY), a schematic's sheet (the SWITCH hint, the middle button), its menu
        # (138E OVERWRITE, 1389 LOAD, 138B DELETE, 138C PROPERTY) and FILE SETTINGS (1398 AC NAME, 1399 CATEGORY
        # "state: selector 1399 value N", 0 for USER 01, 139B OK, 139C CANCEL).
        # The test save, ...BF: DESIGN opens on USER 01, which holds the player's own schematic "Strayed" (Heero) and then
        # NEW DESIGN; USER 02 to USER 05 hold only NEW DESIGN; TRADE is empty. The group makes a schematic in USER 02,
        # renames it, moves it to USER 03, overwrites and deletes it; the suite puts the player's schematic data back
        # afterwards. NOT tested: OVERWRITE, DELETE and LOAD answered with OK on the player's own schematic (they would
        # change it or the AC); those answers are tested on the schematic the group makes.
        Input = 'Mouse'; Name = 'DESIGN'
        Enter = "$toAcsis; click 200,368 8000"; EnterFocus = '1388'
        Leave = 'hover 640,695 300; right 6000; right 5000'; LeaveFocus = '02C6'
        Cases = @(
            @{ Name = 'pointing at NEW DESIGN (the second row of USER 01) selects it'; Steps = 'hover 640,341 800'; LogRx = 'grid 1388 selected 0,1' }
            @{ Name = 'pointing under the last row leaves the list alone'; Steps = 'hover 640,450 800'; LogRx = (PointerAt 640 450); NoLogRx = 'grid 1388 selected', 'list grid 1388 by'; Shot = 'design_list' }
            @{ Name = 'pointing at the first (the player''s schematic) selects it'; Steps = 'hover 640,233 800'; LogRx = 'grid 1388 selected 0,0' }
            @{ Name = 'the wheel moves the selection down a row'; Steps = 'hover 1240,400 300; wheel -1 700'; LogRx = 'wheel, list grid 1388 by 0,1', 'grid 1388 selected 0,1' }
            @{ Name = 'the wheel stops at the end of the list (the highlight does not go to the tabs)'; Steps = 'wheel -1 700'; NoLogRx = 'wheel, list grid', 'focus 0097'; Focus = '1388'; Shot = 'design_list_end' }
            @{ Name = 'the wheel goes back up to the first'; Steps = 'wheel 1 700'; LogRx = 'wheel, list grid 1388 by 0,-1', 'grid 1388 selected 0,0' }
            @{ Name = 'the wheel stops at the top of the list'; Steps = 'wheel 1 700'; NoLogRx = 'wheel, list grid', 'focus 0097'; Focus = '1388' }
            @{ Name = 'a click on SWITCH shows the schematic''s sheet'; Steps = 'click 1000,58 2500'; LogRx = 'click on SWITCH \(Y\)', 'key 5803 given'; Focus = '0000'; Shot = 'design_sheet' }
            @{ Name = 'a click on the sheet goes back to the list'; Steps = 'click 600,400 2500'; LogRx = "click on the schematic's sheet", 'key 5803 given'; Focus = '1388' }
            @{ Name = 'the middle button shows the sheet too'; Steps = 'hover 1240,400 300; middle 2500'; LogRx = 'key 5803 given'; Focus = '0000' }
            @{ Name = 'and the middle button goes back'; Steps = 'middle 2500'; LogRx = 'key 5803 given'; Focus = '1388' }
            @{ Name = 'a click on the player''s schematic opens its menu'; Steps = 'hover 640,233 800; click 640,233 2500'; LogRx = 'click on list grid 1388', 'opened dialog'; Shot = 'design_menu' }
        ) + @(Hovers @('menu: LOAD', '1389', 640, 327, 'menu: DELETE', '138B', 640, 380, 'menu: PROPERTY', '138C', 640, 433, 'menu: OVERWRITE', '138E', 640, 274)) + @(
            @{ Name = 'menu: the wheel moves the highlight down'; Steps = 'hover 640,695 300; wheel -1 700'; Focus = '1389' }
            @{ Name = 'menu: OVERWRITE asks'; Steps = 'click 640,274 2500'; LogRx = 'press 138E'; Focus = '0001'; Shot = 'design_own_overwrite' }
            @{ Name = 'overwrite: CANCEL keeps the schematic'; Steps = 'click 745,383 2500'; LogRx = 'press 0002'; Focus = '138E' }
            @{ Name = 'menu: DELETE asks'; Steps = 'click 640,380 2500'; LogRx = 'press 138B'; Focus = '0001'; Shot = 'design_own_delete' }
            @{ Name = 'delete: a right click keeps the schematic'; Steps = 'hover 640,695 300; right 2500'; Focus = '138B' }
            @{ Name = 'menu: PROPERTY opens FILE SETTINGS, on USER 01'; Steps = 'click 640,433 3000'; LogRx = 'press 138C', 'selector 1399 value 0'; Focus = '1399'; Shot = 'design_own_property' }
            @{ Name = 'settings: CANCEL closes them'; Steps = 'click 745,447 2500'; LogRx = 'press 139C'; Focus = '138C' }
            @{ Name = 'menu: LOAD asks'; Steps = 'click 640,327 2500'; LogRx = 'press 1389'; Focus = '0001'; Shot = 'design_load_ask' }
            @{ Name = 'load: CANCEL under the pointer'; Steps = 'hover 745,443 600'; Focus = '0002' }
            @{ Name = 'load: OK under the pointer'; Steps = 'hover 535,443 600'; Focus = '0001' }
            @{ Name = 'load: CANCEL keeps the AC'; Steps = 'click 745,443 2500'; LogRx = 'press 0002'; Focus = '1389' }
            @{ Name = 'load: a right click closes the question too'; Steps = 'click 640,327 2500; hover 640,695 300; right 2500'; LogRx = (AskedAndBack '1389'); Focus = '1389' }
            @{ Name = 'a right click closes the menu'; Steps = 'hover 640,695 300; right 2500'; Focus = '1388' }
            @{ Name = 'pointing at a tab does not change the folder'; Steps = 'hover 889,136 800'; LogRx = (PointerAt 889 136); NoLogRx = 'design folder tab' }
            @{ Name = 'a click on TRADE shows that folder'; Steps = 'click 889,136 1500'; LogRx = 'click on tab 6; state: design folder tab 6'; Shot = 'design_trade' }
            @{ Name = 'a click on COMPANY'; Steps = 'click 1014,136 1500'; LogRx = 'click on tab 7; state: design folder tab 7'; Shot = 'design_company' }
            @{ Name = 'a click on ENEMY'; Steps = 'click 1139,136 1500'; LogRx = 'click on tab 8; state: design folder tab 8' }
            @{ Name = 'a click on USER 05 (four folders back)'; Steps = 'click 764,136 1500'; LogRx = 'click on tab 5; state: design folder tab 5' }
            @{ Name = 'a click on USER 04'; Steps = 'click 639,136 1500'; LogRx = 'click on tab 4; state: design folder tab 4' }
            @{ Name = 'a click on USER 03'; Steps = 'click 514,136 1500'; LogRx = 'click on tab 3; state: design folder tab 3' }
            @{ Name = 'a click on USER 01'; Steps = 'click 264,136 1500'; LogRx = 'click on tab 1; state: design folder tab 1' }
            @{ Name = 'a click on ALL'; Steps = 'click 139,136 1500'; LogRx = 'click on tab 0; state: design folder tab 0'; Shot = 'design_all' }
            @{ Name = 'a click on the tab the list is on changes nothing'; Steps = 'click 139,136 1500'; LogRx = 'click on tab 0; state: design folder tab 0' }
            @{ Name = 'a click on USER 02, which has only NEW DESIGN'; Steps = 'click 389,136 1500'; LogRx = 'click on tab 2; state: design folder tab 2'; Shot = 'design_user02' }
            @{ Name = 'SWITCH does nothing on NEW DESIGN'; Steps = 'click 1000,58 1500'; NoLogRx = 'opened dialog'; Focus = '1388' }
            @{ Name = 'a click on NEW DESIGN makes a schematic of the AC, without a menu'; Steps = 'click 640,233 3500; hover 640,341 900; hover 640,233 600'; LogRx = '(?s)click on list grid 1388.*list grid 1388 by 0,1.*grid 1388 selected 0,1'; NoLogRx = 'opened dialog'; Shot = 'design_new' }
            @{ Name = 'NEW DESIGN is now the second row'; Steps = 'hover 640,341 800'; LogRx = 'grid 1388 selected 0,1'; After = 'hover 640,233 800' }
            @{ Name = 'the new schematic''s sheet'; Steps = 'click 1000,58 2500'; LogRx = 'click on SWITCH \(Y\)'; Focus = '0000'; Shot = 'design_new_sheet'; After = 'click 600,400 2500'; AfterFocus = '1388' }
            @{ Name = 'its menu, and PROPERTY opens FILE SETTINGS, on USER 02'; Steps = 'click 640,233 2500; click 640,433 3000'; LogRx = 'press 138C', 'selector 1399 value 1'; Shot = 'design_settings' }
        ) + @(Hovers @('settings: AC NAME', '1398', 450, 308, 'settings: OK', '139B', 534, 447, 'settings: CANCEL', '139C', 745, 447, 'settings: CATEGORY', '1399', 800, 362)) + @(
            @{ Name = 'settings: CATEGORY''s right arrow'; Steps = 'click 880,362 800'; LogRx = 'right arrow of 1399', 'selector 1399 value 2' }
            @{ Name = 'settings: the right arrow again'; Steps = 'click 880,362 800'; LogRx = 'right arrow of 1399', 'selector 1399 value 3' }
            @{ Name = 'settings: the left arrow'; Steps = 'click 745,362 800'; LogRx = 'left arrow of 1399', 'selector 1399 value 2'; Shot = 'design_settings_user03' }
            @{ Name = 'settings: CANCEL leaves the schematic where it was'; Steps = 'click 745,447 2500'; LogRx = 'press 139C'; Focus = '138C' }
            @{ Name = 'settings: a right click closes them too'; Steps = 'click 640,433 3000; hover 640,695 300; right 2500'; LogRx = 'selector 1399 value 1'; Focus = '138C' }
            @{ Name = 'settings: AC NAME opens the keyboard'; Steps = 'click 640,433 3000; click 450,308 3500'; LogRx = 'press 1398'; Focus = '0000'; Shot = 'design_keyboard' }
            @{ Name = 'keyboard: a letter and OK'; Steps = 'click 359,493 800; click 980,553 3000'; Focus = '1398'; Shot = 'design_renamed' }
            @{ Name = 'settings: USER 03 and OK move the schematic'; Steps = 'click 880,362 800; click 534,447 3500'; LogRx = 'selector 1399 value 2', 'press 139B'; Focus = '1388'; Shot = 'design_moved_from' }
            @{ Name = 'USER 02 has only NEW DESIGN again'; Steps = 'hover 640,341 800'; LogRx = (PointerAt 640 341); NoLogRx = 'list grid 1388 by' }
            @{ Name = 'USER 03 has the schematic: a click on it opens its menu'; Steps = 'click 514,136 1500; click 640,233 2500'; LogRx = 'design folder tab 3', 'opened dialog'; Shot = 'design_moved_to' }
            @{ Name = 'menu: OVERWRITE asks'; Steps = 'click 640,274 2500'; LogRx = 'press 138E'; Focus = '0001'; Shot = 'design_overwrite_ask' }
            @{ Name = 'overwrite: CANCEL'; Steps = 'click 745,383 2500'; LogRx = 'press 0002'; Focus = '138E' }
            @{ Name = 'overwrite: OK saves the AC over it and closes the menu'; Steps = 'click 640,274 2500; click 535,383 3500'; LogRx = 'press 0001'; Focus = '1388'; Shot = 'design_overwritten' }
            @{ Name = 'menu: DELETE asks'; Steps = 'click 640,233 2500; click 640,380 2500'; LogRx = 'press 138B'; Focus = '0001'; Shot = 'design_delete_ask' }
            @{ Name = 'delete: CANCEL keeps it'; Steps = 'click 745,383 2500'; LogRx = 'press 0002'; Focus = '138B' }
            @{ Name = 'delete: OK takes it away and closes the menu'; Steps = 'click 640,380 2500; click 535,383 3500'; LogRx = 'press 0001'; Focus = '1388'; Shot = 'design_deleted' }
            @{ Name = 'USER 03 has only NEW DESIGN again'; Steps = 'hover 640,341 800'; LogRx = (PointerAt 640 341); NoLogRx = 'list grid 1388 by' }
            @{ Name = 'back to USER 01'; Steps = 'click 264,136 1500'; LogRx = 'design folder tab 1' }
        )
    }
    @{
        # AC TEST: the click on it in ACSIS starts the test field at once. Its pause menu (START; 2774 CONTINUE,
        # 2775 RESTART, 2776 TARGET SETTING, 2778 QUIT TEST) and TARGET SETTING (277E NO TARGET, 2781 MT, 2782 NORMAL,
        # 2783 NEXT; each asks "Change test settings?") are buttons. The menus are drawn wider over the field
        # than in the garage: the positions here are where the buttons are on the screen (question: OK 498, CANCEL 780).
        # The pause menu is opened with the pad's START ("pause 2774"). NOT tested: anything in the field itself.
        Input = 'Mouse'; Name = 'AC TEST'; New = $true
        Enter = "$toAcsis; click 200,415 12000; pause 2774"; EnterFocus = '2774'
        Leave = 'click 640,434 3000; click 498,383 10000; hover 640,690 300; right 5000'; LeaveFocus = '02C6'
        Cases = @(Hovers @('RESTART', '2775', 640, 328, 'TARGET SETTING', '2776', 640, 381, 'QUIT TEST', '2778', 640, 434, 'CONTINUE', '2774', 640, 275)) + @(
            @{ Name = 'the wheel moves the highlight down'; Steps = 'hover 640,695 300; wheel -1 700'; Focus = '2775'; Shot = 'actest_menu' }
            @{ Name = 'CONTINUE closes the menu'; Steps = 'click 640,275 2500'; LogRx = 'press 2774', 'dialog 00000000 focus 0000'; After = 'wait 1000; pause 2774'; AfterFocus = '2774' }
            @{ Name = 'a right click closes the menu too'; Steps = 'hover 640,695 300; right 2500'; LogRx = 'dialog 00000000 focus 0000'; After = 'wait 1000; pause 2774'; AfterFocus = '2774' }
            @{ Name = 'RESTART asks'; Steps = 'click 640,328 3000'; LogRx = 'press 2775'; Focus = '0002'; Shot = 'actest_restart_ask' }
            @{ Name = 'restart: OK under the pointer'; Steps = 'hover 498,383 600'; Focus = '0001' }
            @{ Name = 'restart: CANCEL under the pointer'; Steps = 'hover 780,383 600'; Focus = '0002' }
            @{ Name = 'restart: CANCEL goes back to the menu'; Steps = 'click 780,383 2500'; LogRx = 'press 0002'; Focus = '2775' }
            @{ Name = 'restart: a right click closes the question too'; Steps = 'click 640,328 3000; hover 640,695 300; right 2500'; LogRx = (AskedAndBack '2775'); Focus = '2775' }
            @{ Name = 'restart: OK starts the test again'; Steps = 'click 640,328 3000; click 498,383 3000'; LogRx = 'press 0001', 'dialog 00000000 focus 0000'; Shot = 'actest_restarted'
               After = 'wait 4000; pause 2774'; AfterFocus = '2774' }
            @{ Name = 'TARGET SETTING opens'; Steps = 'click 640,381 3000'; LogRx = 'press 2776', 'opened dialog'; Shot = 'actest_targets' }
        ) + @(Hovers @('targets: NO TARGET', '277E', 460, 260, 'targets: NORMAL', '2782', 460, 374, 'targets: NEXT', '2783', 460, 429, 'targets: MT', '2781', 460, 317)) + @(
            @{ Name = 'targets: MT asks'; Steps = 'click 460,317 2500'; LogRx = 'press 2781'; Focus = '0002'; Shot = 'actest_change_ask' }
            @{ Name = 'targets: CANCEL leaves the targets'; Steps = 'click 780,383 2500'; LogRx = 'press 0002'; Focus = '2781' }
            @{ Name = 'targets: a right click goes back to the menu'; Steps = 'hover 640,695 300; right 2500'; Focus = '2776' }
            @{ Name = 'targets: NORMAL and OK start the test with them'; Steps = 'click 640,381 3000; click 460,374 2500; click 498,383 3000'; LogRx = 'press 2782', 'press 0001', 'dialog 00000000 focus 0000'; Shot = 'actest_normal'
               After = 'wait 4000; pause 2774'; AfterFocus = '2774' }
            @{ Name = 'targets: NEXT and OK'; Steps = 'click 640,381 3000; click 460,429 2500; click 498,383 3000'; LogRx = 'press 2783', 'press 0001', 'dialog 00000000 focus 0000'; Shot = 'actest_next'
               After = 'wait 4000; pause 2774'; AfterFocus = '2774' }
            @{ Name = 'targets: NO TARGET and OK'; Steps = 'click 640,381 3000; click 460,260 2500; click 498,383 3000'; LogRx = 'press 277E', 'press 0001', 'dialog 00000000 focus 0000'; Shot = 'actest_none'
               After = 'wait 4000; pause 2774'; AfterFocus = '2774' }
            @{ Name = 'targets: MT and OK (as it was)'; Steps = 'click 640,381 3000; click 460,317 2500; click 498,383 3000'; LogRx = 'press 2781', 'press 0001', 'dialog 00000000 focus 0000'; Shot = 'actest_mt'
               After = 'wait 4000; pause 2774'; AfterFocus = '2774' }
            @{ Name = 'QUIT TEST asks'; Steps = 'click 640,434 3000'; LogRx = 'press 2778'; Focus = '0002'; Shot = 'actest_quit_ask' }
            @{ Name = 'quit: CANCEL stays in the test'; Steps = 'click 780,383 2500'; LogRx = 'press 0002'; Focus = '2778' }
        )
    }
    @{
        Input = 'Mouse'; Name = 'System menu'
        Enter = $toSystem; EnterFocus = '2328'
        Leave = 'right 4000'; LeaveFocus = '02C8'
        Cases = @(Hovers @('LOAD GAME', '2329', 250, 180, 'DELETE', '232A', 250, 227, 'IMPORT DATA', '2350', 250, 274, 'GAME SETTINGS', '232B', 250, 321, 'VIDEO OPTIONS', '2401', 250, 368,
                           'KEYBOARD / MOUSE', '2402', 250, 415, 'NETWORK', '2403', 250, 462, 'QUIT TO TITLE', '232E', 250, 509, 'QUIT TO DESKTOP', '2400', 250, 556,
                           'SAVE GAME', '2328', 250, 133)) + @(
            @{ Name = 'the wheel moves the highlight down'; Steps = 'hover 640,690 300; wheel -1 700'; Focus = '2329' }
            @{ Name = 'the wheel moves it up'; Steps = 'wheel 1 700'; Focus = '2328' }
            @{ Name = 'QUIT TO DESKTOP asks, and a right click on the question keeps the game'; Steps = 'click 250,556 2500'; LogRx = 'press 2400'; After = 'hover 640,690 300; right 2500'; AfterFocus = '2400'; Shot = 'quit_desktop' }
            @{ Name = 'QUIT TO TITLE asks, and a right click on the question stays'; Steps = 'click 250,509 2500'; LogRx = 'press 232E'; After = 'hover 640,690 300; right 2500'; AfterFocus = '232E' }
        )
    }
    @{
        Input = 'Mouse'; Name = 'VIDEO OPTIONS'
        Enter = "$toSystem; click 250,368 2500; hover 640,690 500"
        Leave = 'hover 640,690 300; right 3000; right 4000'; LeaveFocus = '02C8'
        Cases = @(Hovers @('DISPLAY MODE', '2410', 200, 129, 'RESOLUTION', '2411', 200, 170, 'ASPECT RATIO', '2412', 200, 211, 'FIELD OF VIEW', '2413', 200, 252,
                           'RENDER SCALE', '2414', 200, 293, 'ANTI-ALIASING', '2415', 200, 334, 'TEXTURE FILTERING', '2416', 200, 375, 'VSYNC', '2417', 200, 416,
                           'FRAME RATE', '2418', 200, 457, 'VARIABLE REFRESH', '2419', 200, 498, 'PERFORMANCE OVERLAY', '241A', 200, 539,
                           'OK', '2430', 175, 607, 'DEFAULT', '2431', 385, 607)) + @(
            @{ Name = 'PERFORMANCE OVERLAY: a click on the right arrow steps it'; Steps = "click $rightArrow,539 900"; LogRx = '(?s)right arrow of 241A.*row 10 value FPS'; Shot = 'vid_overlay' }
            @{ Name = 'PERFORMANCE OVERLAY: a click on the left arrow steps it back'; Steps = "click $leftArrow,539 900"; LogRx = '(?s)left arrow of 241A.*row 10 value OFF' }
            @{ Name = 'FIELD OF VIEW: right arrow, then left arrow'; Steps = "click $rightArrow,252 900; click $leftArrow,252 900"; LogRx = (ArrowPair '2413' 'row 3 value') }
        )
    }
    @{
        Input = 'Mouse'; Name = 'KEYBOARD / MOUSE'
        Enter = "$toSystem; click 250,415 2500; hover 640,690 500"
        Leave = 'hover 640,690 300; right 3000; right 4000'; LeaveFocus = '02C8'
        Cases = @(Hovers @('INPUT DEVICE', '2410', 200, 129, 'MOUSE LOOK', '2411', 200, 170, 'MOUSE SPEED', '2412', 200, 211, 'VERTICAL SPEED', '2413', 200, 252,
                           'DEAD ZONE FIX', '2414', 200, 293, 'KEY CONFIGURATION', '2415', 200, 334, 'OK', '2430', 175, 607, 'DEFAULT', '2431', 385, 607)) + @(
            @{ Name = 'MOUSE SPEED: right arrow, then left arrow'; Steps = "click $rightArrow,211 900; click $leftArrow,211 900"; LogRx = (ArrowPair '2412' 'row 2 value') }
        )
    }
    @{
        Input = 'Mouse'; Name = 'NETWORK'
        Enter = "$toSystem; click 250,462 2500; hover 640,690 500"
        Leave = 'hover 640,690 300; right 3000; right 4000'; LeaveFocus = '02C8'
        Cases = @(Hovers @('FIND MATCHES', '2410', 200, 129, 'HOST ADDRESS', '2411', 200, 170, 'THIS PC', '2412', 200, 211, 'VOICE CHAT', '2413', 200, 252, 'TALK BUTTON', '2414', 200, 293, 'OK', '2430', 175, 607, 'DEFAULT', '2431', 385, 607)) + @(
            @{ Name = 'FIND MATCHES: right arrow, then left arrow (back to where it was)'; Steps = "click $rightArrow,129 900; click $leftArrow,129 900"; LogRx = (ArrowPair '2410' 'row 0 value'); Shot = 'network' }
            @{ Name = 'VOICE CHAT: right arrow, then left arrow (back to where it was)'; Steps = "click $rightArrow,252 900; click $leftArrow,252 900"; LogRx = (ArrowPair '2413' 'row 3 value') }
            @{ Name = 'TALK BUTTON: right arrow, then left arrow (back to where it was)'; Steps = "click $rightArrow,293 900; click $leftArrow,293 900"; LogRx = (ArrowPair '2414' 'row 4 value') }
        )
    }
    @{
        Input = 'Mouse'; Name = 'GAME SETTINGS'
        Enter = "$toSystem; click 250,321 4000; hover 640,690 500"
        Leave = 'hover 640,690 300; right 3000; right 4000'; LeaveFocus = '02C8'
        Cases = @(Hovers @('BRIGHTNESS', '2332', 200, 148, 'MUSIC', '233D', 200, 201, 'SOUND EFFECTS', '233E', 200, 254, 'VOICE', '233F', 200, 307,
                           'VIBRATION', '2338', 200, 360, 'OK', '2339', 175, 431, 'DEFAULT', '233A', 386, 431))
    }
    @{
        Input = 'Mouse'; Name = 'SAVE GAME'
        Fresh = $true   # (starts from the fresh test data: the copy is started again first, see tools\fa_menu_suite.ps1)
        Enter = "$toSystem; click 250,133 4000"; EnterFocus = '23F0'
        Leave = 'hover 1240,400 300; right 3000; right 4000'; LeaveFocus = '02C8'
        Cases = @(
            @{ Name = 'pointing at slot 2 selects it'; Steps = 'hover 640,310 700'; LogRx = 'list 23F0 row 1' }
            @{ Name = 'a click on slot 2 asks "Save game progress." and CANCEL keeps the slot empty'; Steps = 'click 640,310 2500'; LogRx = 'click on list 23F0 row 1'; Focus = '0001'; Shot = 'save_ask'
               After = 'click 745,383 2500'; AfterFocus = '23F0' }
        )
    }
    @{
        Input = 'Mouse'; Name = 'DELETE GAME'
        Fresh = $true   # (starts from the fresh test data: the copy is started again first, see tools\fa_menu_suite.ps1)
        Enter = "$toSystem; click 250,227 4000"; EnterFocus = '23F0'
        Leave = 'hover 1240,400 300; right 3000; right 4000'; LeaveFocus = '02C8'
        Cases = @(
            @{ Name = 'pointing at slot 3 selects it'; Steps = 'hover 640,420 700'; LogRx = 'list 23F0 row 2'; Shot = 'delete_list' }
            @{ Name = 'pointing at slot 1 selects it'; Steps = 'hover 640,200 700'; LogRx = 'list 23F0 row 0' }
        )
    }
    @{
        Input = 'Mouse'; Name = 'LOAD GAME (from the System menu)'
        Fresh = $true   # (starts from the fresh test data: the copy is started again first, see tools\fa_menu_suite.ps1)
        Enter = "$toSystem; click 250,180 4000"; EnterFocus = '23F0'
        Leave = 'hover 640,690 300; right 3000; right 4000'; LeaveFocus = '02C8'
        Cases = @(
            @{ Name = 'pointing at slot 3 selects it'; Steps = 'hover 640,420 700'; LogRx = 'list 23F0 row 2'; Shot = 'load_row3' }
            @{ Name = 'pointing at slot 2 selects it'; Steps = 'hover 640,310 700'; LogRx = 'list 23F0 row 1' }
            @{ Name = 'pointing at slot 4, the last one shown, leaves the list alone (it would scroll on)'; Steps = 'hover 640,530 700'; NoLogRx = 'list 23F0 row' }
            @{ Name = 'the wheel moves the selection down a row'; Steps = 'hover 1240,400 300; wheel -1 700'; LogRx = '(?s)key 5811 given.*list 23F0 row 2' }
            @{ Name = 'the wheel moves it up again'; Steps = 'wheel 1 700'; LogRx = '(?s)key 5810 given.*list 23F0 row 1' }
            @{ Name = 'pointing at slot 1 selects it'; Steps = 'hover 640,200 700'; LogRx = 'list 23F0 row 0' }
        )
    }
)

# --- scroll bars, the arrows at the ends of a list, sliders, APPLY DECAL's view, the pause menu's button (Input = 'Mouse') ---
# The bar and the arrows are found by the same code for every list (acfa_mouse_menu.cpp, ScrollParts), so each kind of list is tried here
# once: a click at the bar's foot goes to the last row, a drag with the button held to its top goes back to the first, and each arrow is
# one row. "the scroll bar of list <id> to row <n> of <of>" is the mouse code's word, the "state:" line the game's own list.
$barEnd = { param($id) "the scroll bar of list $id to row (\d+) of \1\b" }
$barTop = { param($id) "the scroll bar of list $id to row 1 of \d+" }
foreach ($l in @(
        @{ Name = 'SAVE GAME'; Id = '23F0'; X = 1200; Top = 141; Foot = 599; Up = '628,140'; Down = '628,600'; Say = 'state: list 23F0 row'
           Enter = "$toSystem; click 250,133 4000"; Leave = 'hover 1240,400 300; right 3000; right 4000'; Back = '02C8' }
        @{ Name = 'LOAD GAME'; Id = '23F0'; X = 1200; Top = 141; Foot = 599; Up = '628,140'; Down = '628,600'; Say = 'state: list 23F0 row'
           Enter = "$toSystem; click 250,180 4000"; Leave = 'hover 1240,400 300; right 3000; right 4000'; Back = '02C8' }
        @{ Name = 'DELETE GAME'; Id = '23F0'; X = 1200; Top = 141; Foot = 599; Up = '628,140'; Down = '628,600'; Say = 'state: list 23F0 row'
           Enter = "$toSystem; click 250,227 4000"; Leave = 'hover 1240,400 300; right 3000; right 4000'; Back = '02C8' }
        @{ Name = 'KEY ASSIGN'; Id = '238C'; X = 80; Top = 149; Foot = 497; Up = '378,147'; Down = '378,499'; Say = 'state: grid 238C selected 0,'
           Enter = "$toAcsis; click 200,462 7000; click 200,295 6000; click 218,201 6000"; Leave = 'hover 640,695 300; right 5000; right 5000; right 5000; right 5000'; Back = '02C6' }
        @{ Name = 'the sort list'; Id = '04B0'; X = 484; Top = 199; Foot = 586; Up = '639,198'; Down = '639,587'; Say = 'state: grid 04B0 selected 0,'
           Enter = "$toAcsis; click 200,133 8000; hover 640,690 500; side 2500"; Leave = 'hover 640,690 300; right 2500; right 6000; right 5000'; Back = '02C6' }
        @{ Name = 'DESIGN'; Id = '1388'; X = 1200; Top = 169; Foot = 622; Up = '629,168'; Down = '629,623'; Say = 'state: grid 1388 selected 0,'; UpFromFoot = $true
           Enter = "$toAcsis; click 200,368 8000; click 1014,136 2000"; Leave = 'hover 640,695 300; right 6000; right 5000'; Back = '02C6' }
    )) {
    @{
        Input = 'Mouse'; Name = "scroll bar: $($l.Name)"; New = $true
        Enter = $l.Enter; EnterFocus = $l.Id; Leave = $l.Leave; LeaveFocus = $l.Back
        Cases = @(
            @{ Name = 'a click at the foot of the bar goes to the last row'; Steps = "click $($l.X),$($l.Foot) 900"; LogRx = (& $barEnd $l.Id), "$($l.Say) *[1-9]"; Shot = "bar_$($l.Name -replace '\W', '_')" }
            @{ Name = 'the bar dragged to its top goes back to the first row, by the rows between'; Steps = "drag $($l.X),$($l.Foot) $($l.X),$($l.Top) 900"; LogRx = (& $barTop $l.Id), "(?s)$($l.Say) *[1-9].*$($l.Say) *0\b" }
            @{ Name = 'the drag goes on with the pointer beside the bar'; Steps = "drag $($l.X),$($l.Top) 640,$($l.Foot) 900"; LogRx = (& $barEnd $l.Id); After = "drag $($l.X),$($l.Foot) $($l.X),$($l.Top) 900" }
            @{ Name = 'the arrow under the list is one row on'; Steps = "click $($l.Down) 900"; LogRx = "last arrow of list $($l.Id)", "$($l.Say) *1\b" }
            # (DESIGN shows this arrow only when there are rows above the ones shown: it is tried from the last row)
            $(if ($l.UpFromFoot) { @{ Name = 'the arrow over the list is one row back, from the last row'; Steps = "click $($l.X),$($l.Foot) 900; click $($l.Up) 900"; LogRx = "(?s)to row (\d+) of \1\b.*first arrow of list $($l.Id).*$($l.Say) *[1-9]" } }
              else { @{ Name = 'the arrow over the list is one row back'; Steps = "click $($l.Up) 900"; LogRx = "first arrow of list $($l.Id)", "$($l.Say) *0\b" } })
            @{ Name = 'pointing at the bar and the arrows changes nothing'; Steps = "hover $($l.X),$($l.Foot) 600; hover $($l.Down) 600"; NoLogRx = 'the scroll bar of', 'arrow of list'; After = 'hover 1270,700 300' }
        )
    }
}
@{
    Input = 'Mouse'; Name = 'scroll bar: the slots past the fourth'; New = $true
    Enter = "$toSystem; click 250,133 4000"; EnterFocus = '23F0'
    Leave = 'hover 1240,400 300; right 3000; right 4000'; LeaveFocus = '02C8'
    Cases = @(
        @{ Name = 'the last slot, reached with the bar, is asked for by a click'; Steps = 'click 1200,599 900; click 640,530 2500'; LogRx = '(?s)to row (\d+) of \1\b.*click on list 23F0 row ([5-9]|\d\d)'; Focus = '0001'; Shot = 'bar_last_slot'
           After = 'click 745,383 2500'; AfterFocus = '23F0' }
    )
}
@{
    Input = 'Mouse'; Name = 'slot row arrows: ASSEMBLE'; New = $true
    Enter = "$toAcsis; click 200,133 8000; hover 640,690 500"
    Leave = 'hover 640,690 300; right 6000; right 5000'; LeaveFocus = '02C6'
    Cases = @(
        @{ Name = 'the arrow at the right end of the slots is one slot on'; Steps = 'click 688,164 1500'; LogRx = "the part strip's right arrow", '(?s)grid [0-9A-F]+ selected'; Shot = 'asm_arrow_on' }
        @{ Name = 'the arrow at the left end is one slot back'; Steps = 'click 88,164 1500'; LogRx = "the part strip's left arrow", 'grid [0-9A-F]+ selected'; Shot = 'asm_arrow_back' }
    )
}
# GAME SETTINGS: the bar of a row (505 to 1024 across) is 0 to 100; the script puts each value into use as it does for a pad's step.
$sliders = @(@('BRIGHTNESS', '2332', 148), @('MUSIC', '233D', 201), @('SOUND EFFECTS', '233E', 254), @('VOICE', '233F', 307), @('VIBRATION', '2338', 360))
@{
    Input = 'Mouse'; Name = 'GAME SETTINGS: the sliders and OK, DEFAULT'; New = $true; NextFresh = $true
    Enter = "$toSystem; click 250,321 4000; hover 640,690 500"
    Leave = 'hover 640,690 300; right 4000'; LeaveFocus = '02C8'
    Cases = @($sliders | ForEach-Object {
            @{ Name = "$($_[0]): a click in the middle of its bar sets it"; Steps = "click 900,$($_[2]) 900; click 764,$($_[2]) 1200"; LogRx = "the slider of row $($_[1]) taken at (49|50|51)", "state: slider [0-9A-F]+ value (49|50|51)\b"; Focus = $_[1]; Shot = "slider_$($_[1])" }
            @{ Name = "$($_[0]): dragged to its right end, and on past it, it is full"; Steps = "drag 764,$($_[2]) 1100,$($_[2]) 1200"; LogRx = '(?s)state: slider [0-9A-F]+ value 100\b(?!.*state: slider [0-9A-F]+ value (?!100\b))'; Focus = $_[1] }
            @{ Name = "$($_[0]): dragged to its left end it is 0"; Steps = "drag 900,$($_[2]) 495,$($_[2]) 1200"; LogRx = '(?s)state: slider [0-9A-F]+ value 0\b(?!.*state: slider [0-9A-F]+ value (?!0\b))'; Focus = $_[1] }
        }) + @(
        @{ Name = 'MUSIC: its right arrow and its left one still step it'; Steps = "click $rightArrow,201 900; click $leftArrow,201 900"; LogRx = '(?s)right arrow of 233D.*slider [0-9A-F]+ value 1\b.*left arrow of 233D.*slider [0-9A-F]+ value 0\b' }
        @{ Name = 'DEFAULT asks, and CANCEL keeps the values'; Steps = 'click 386,431 2500'; LogRx = 'press 233A'; Focus = '0001'; After = 'click 745,383 2500'; AfterFocus = '233A'; Shot = 'gs_default' }
        @{ Name = 'DEFAULT and OK put them back'; Steps = 'click 386,431 2500; click 535,383 2500'; LogRx = 'press 0001', 'state: slider [0-9A-F]+ value [1-9]'; Focus = '233A' }
        @{ Name = 'OK keeps the settings and closes them'; Steps = 'click 764,201 1200; click 175,431 4000'; LogRx = 'press 2339'; Focus = '232B' }
        @{ Name = 'opened again MUSIC is where it was put (its right arrow goes one on)'; Steps = "click 250,321 4000; click $rightArrow,201 900"; LogRx = 'slider [0-9A-F]+ value (50|51|52)\b'; After = 'click 386,431 2500; click 535,383 2500; click 175,431 4000'; AfterFocus = '232B' }
    )
}
# APPLY DECAL with INPUT DEVICE and MOUSE LOOK as they come (off): "decal view turned to" is the view's own matrix, "moved to" its place.
@{
    Input = 'Mouse'; Name = 'PAINT: DECAL, the view on APPLY DECAL'; New = $true
    Enter = "$toAcsis; click 200,274 8000; click 200,295 5000"; EnterFocus = '2AF8'
    Leave = 'hover 640,695 300; right 3000; right 3000; right 3000; click 640,383 6000; hover 640,695 300; right 5000'; LeaveFocus = '02C6'
    Cases = @(
        @{ Name = 'APPLY DECAL opens'; Steps = 'click 190,133 4000; click 208,440 3000; click 504,266 4000; click 228,172 5000'; LogRx = 'APPLY DECAL is up', 'decal size 128,128' }
        @{ Name = 'moving the mouse right turns the part'; Steps = 'turn 200,0 800'; LogRx = 'decal view turned to'; NoLogRx = 'decal view moved to'; Shot = 'decal_turned' }
        @{ Name = 'and left turns it back'; Steps = 'turn -200,0 800'; LogRx = 'decal view turned to' }
        @{ Name = 'moving it down tilts the part'; Steps = 'turn 0,120 800'; LogRx = 'decal view turned to'; After = 'turn 0,-120 800' }
        @{ Name = 'with Shift held it moves the part'; Steps = 'with shift turn 150,60 800'; LogRx = 'decal view moved to'; NoLogRx = 'decal view turned to'; Shot = 'decal_moved'; After = 'with shift turn -150,-60 800' }
        @{ Name = 'Shift and the wheel roll the part, and leave the decal''s size'; Steps = 'with shift wheel 3 900'; LogRx = 'the part rolled by', 'decal view turned to'; NoLogRx = 'decal size'; Shot = 'decal_rolled' }
        @{ Name = 'the other way it rolls back'; Steps = 'with shift wheel -3 900'; LogRx = 'the part rolled by -', 'decal view turned to'; NoLogRx = 'decal size' }
        @{ Name = 'Ctrl and the wheel change its width alone'; Steps = 'with ctrl wheel -2 900'; LogRx = 'decal size 120,128' }
        @{ Name = 'Alt and the wheel change its height alone'; Steps = 'with alt wheel -4 900'; LogRx = 'decal size 120,112' }
        @{ Name = 'the wheel stops at the game''s own largest size, 256'; Steps = 'wheel 40 900; wheel 5 900'; LogRx = 'decal size 256,256'; NoLogRx = 'decal size (25[7-9]|2[6-9]\d|[3-9]\d\d)' }
        @{ Name = 'the right button goes back to the layers'; Steps = 'right 3000'; LogRx = 'APPLY DECAL is over'; Focus = '2B02' }
    )
}
# The pause menu by the forward side button, in AC TEST and in a mission (in a mission START asks whether to leave it, with CANCEL first).
@{
    Input = 'Mouse'; Name = 'the forward side button: AC TEST''s menu'; New = $true
    Enter = "$toAcsis; click 200,415 12000"
    Leave = 'click 640,434 3000; click 498,383 10000; hover 640,690 300; right 5000'; LeaveFocus = '02C6'
    Cases = @(
        @{ Name = 'it opens the menu'; Steps = 'forward 2500'; LogRx = 'forward side button \(START\) in a mission', 'key 5814 given'; Focus = '2774'; Shot = 'forward_actest' }
        @{ Name = 'over the open menu it is START, which the game takes no notice of there; a right click closes it'; Steps = 'forward 1500; right 1500'; LogRx = '(?s)key 5814 given.*key 5800 given.*dialog 00000000 focus 0000' }
        @{ Name = 'the other buttons open nothing there'; Steps = 'side 800; middle 800; right 800'; NoLogRx = 'state: opened dialog', 'key 58\d\d given' }
        @{ Name = 'and it opens the menu once more'; Steps = 'forward 2500'; Focus = '2774' }
    )
}
@{
    Input = 'Mouse'; Name = 'the forward side button: a mission, and its questions'; New = $true
    Enter = 'wait 1000; hover 400,132 500'; EnterFocus = '02BC'
    Leave = 'restart'; LeaveFocus = '02BC'
    Cases = @(
        @{ Name = 'a click on the first mission plays its briefing'; Steps = 'click 400,132 3000'; LogRx = 'movie open: .*brf_' }
        @{ Name = 'a click skips the briefing, and a click on OK starts the mission'; Steps = 'click 900,600 1000; waitlog focus 0001; wait 2500; click 535,383 1000; waitlog picture: gameplay'; LogRx = 'press 0001', 'picture: gameplay'; Shot = 'mission_accept' }
        @{ Name = 'it asks whether to leave the mission (CANCEL first)'; Steps = 'wait 4000; forward 2500'; LogRx = 'key 5814 given'; Focus = '0002'; Shot = 'forward_mission' }
        @{ Name = 'pause: OK under the pointer'; Steps = 'hover 535,409 600'; Focus = '0001' }
        @{ Name = 'pause: CANCEL under the pointer'; Steps = 'hover 745,409 600'; Focus = '0002' }
        @{ Name = 'pause: a click on CANCEL goes on with the mission'; Steps = 'click 745,409 2000'; LogRx = 'press 0002', 'dialog 00000000 focus 0000' }
        @{ Name = 'pause: a right click goes on with it too'; Steps = 'forward 2500; hover 640,695 300; right 2000'; LogRx = '(?s)focus 0002.*key 5800 given.*dialog 00000000 focus 0000' }
        @{ Name = 'pause: a click on OK abandons it: MISSION FAILED asks whether to try again'; Steps = 'forward 2500; click 535,409 1000; waitlog focus 02FB; wait 1500'; LogRx = 'press 0001'; Focus = '02FB'; Shot = 'mission_failed'; After = 'hover 3,3 600; hover 640,695 300' }
    )
}
# The title menu, NEW GAME, MULTIPLAYER and the ONLINE forms with the mouse alone (the game is started again afterwards). A click at PRESS
# START after QUIT TO TITLE went to MULTI (2026-12-26): "title state 12" with no title menu before it. The forms, their keyboard and their
# lists are the port's own overlay, read from its "overlay: ..." line; HOST starts a room on the server the game is set to.
$toTitle = "$toSystem; click 250,509 2500; click 535,383 9000; click 640,300 3500"
$toMulti = "$toTitle; click 640,508 3000; click 745,472 3000"
$toOnline = "$toMulti; click 218,133 5000"
@{
    Input = 'Mouse'; Name = 'title menu and NEW GAME (leaves the mission menu: the game is started again afterwards)'; New = $true
    Enter = $toSystem; EnterFocus = '2328'
    Leave = 'restart'; LeaveFocus = '02BC'
    Cases = @(
        @{ Name = 'QUIT TO TITLE and OK, and a click at PRESS START brings up the title menu'; Steps = 'click 250,509 2500; click 535,383 9000; click 640,300 3500'; LogRx = 'PRESS START taken', '(?m)focus 01F[456]\s*$'; NoLogRx = 'title state 12'; Shot = 'title_menu' }
        @{ Name = 'NEW GAME under the pointer'; Steps = 'hover 640,440 600'; Focus = '01F4' }
        @{ Name = 'LOAD GAME under the pointer'; Steps = 'hover 640,474 600'; Focus = '01F5' }
        @{ Name = 'MULTIPLAYER under the pointer'; Steps = 'hover 640,508 600'; Focus = '01F6' }
        @{ Name = 'the wheel moves the highlight up'; Steps = 'hover 640,640 300; wheel 1 700'; Focus = '01F5' }
        @{ Name = 'MULTIPLAYER asks whether to load the game'; Steps = 'click 640,508 3000'; LogRx = 'press 01F6'; Focus = '0006'; Shot = 'title_multi_ask' }
        @{ Name = 'load game: NO, then YES, under the pointer'; Steps = 'hover 745,472 600; hover 535,472 600'; LogRx = '(?s)focus 0007.*focus 0006' }
        @{ Name = 'NO goes to MULTI'; Steps = 'click 745,472 3000'; LogRx = 'press 0007'; Focus = '1B58'; Shot = 'multi_menu' }
        @{ Name = 'MULTI: SYSTEM LINK, SPLIT-SCREEN and ONLINE under the pointer'; Steps = 'hover 218,186 600; hover 218,239 600; hover 218,133 600'; LogRx = '(?s)focus 1B59.*focus 1B5A.*focus 1B58' }
        @{ Name = 'a right click asks whether to go back to the title, and a click on OK goes to the title menu'; Steps = 'hover 640,640 300; right 2000; click 535,383 6000'; LogRx = 'press 0001'; Focus = '01F6'; Shot = 'title_again' }
        @{ Name = 'NEW GAME starts with GAME SETTINGS'; Steps = 'click 640,440 8000'; LogRx = 'press 01F4'; Focus = '0001'; Shot = 'newgame_settings' }
        @{ Name = 'new game: OK closes the note'; Steps = 'click 640,383 2500'; LogRx = 'press 0001'; Focus = '2332' }
        @{ Name = 'new game: a slider answers there too'; Steps = 'click 764,201 1200'; LogRx = 'slider [0-9A-F]+ value (49|50|51)\b' }
        @{ Name = 'new game: OK keeps the settings and goes on'; Steps = 'click 175,431 5000'; LogRx = 'press 2339'; Shot = 'newgame_next' }
    )
}
@{
    Input = 'Mouse'; Name = 'the ONLINE forms (leaves the mission menu: the game is started again afterwards)'; New = $true
    Enter = $toOnline; EnterFocus = '1B6C'
    Leave = 'restart'; LeaveFocus = '02BC'
    Cases = @(
        @{ Name = 'ONLINE: every button under the pointer'; Steps = 'hover 218,186 600; hover 218,239 600; hover 218,292 600; hover 218,345 600; hover 218,398 600; hover 218,133 600'; LogRx = '(?s)focus 1B6D.*focus 1B71.*focus 1B6F.*focus 1B5D.*focus 1B5C.*focus 1B6C' }
        @{ Name = 'PLAYER MATCH opens, and its three buttons under the pointer'; Steps = 'click 218,186 3000; hover 218,186 600; hover 218,239 600; hover 218,133 600'; LogRx = '(?s)press 1B6D.*focus 1B76.*focus 1B77.*focus 1B7A' }
        @{ Name = 'CREATE MATCH brings up the host form'; Steps = 'click 218,239 4000'; LogRx = 'press 1B77', 'overlay: host form' }
        @{ Name = 'host form: pointing at each row and button'; Steps = 'hover 640,240 500; hover 640,304 500; hover 564,397 500; hover 784,397 500; hover 344,397 500'; LogRx = '(?s)row 0 col.*row 1 col.*row 2 col 1.*row 2 col 2.*row 2 col 0'; Shot = 'form_host' }
        @{ Name = 'host form: a click on PORT opens the numpad'; Steps = 'click 640,304 1500'; LogRx = "editing PORT on the numpad" ; Shot = 'form_port' }
        @{ Name = 'numpad: a right click closes it, and the form stays'; Steps = 'hover 640,640 300; right 1200'; LogRx = 'overlay: host form, row 1 col 0'; NoLogRx = 'overlay: closed' }
        @{ Name = 'host form: a click on SERVER opens the keyboard, and a right click closes it'; Steps = 'click 640,240 1500; hover 640,680 300; right 1200'; LogRx = '(?s)editing SERVER on the keyboard.*overlay: host form, row 0 col 0'; NoLogRx = 'overlay: closed' }
        @{ Name = 'host form: SERVER''s keyboard has a ":", and a click types it; a right click leaves the server as it was'; Steps = 'click 640,240 1500; click 536,553 700; hover 640,680 300; right 1200'; LogRx = "(?s)editing SERVER on the keyboard, key \S+, text '([^']*)'.*editing SERVER on the keyboard, key :, text '\1:'.*overlay: host form, row 0 col 0, server '\1'" }
        @{ Name = 'host form: a right click closes it'; Steps = 'hover 640,640 300; right 2500'; LogRx = 'overlay: closed \(cancelled\)'; Focus = '1B77' }
        @{ Name = 'CUSTOM MATCH brings up the connect form, and CANCEL closes it'; Steps = 'click 218,186 4000; click 564,333 2500'; LogRx = '(?s)overlay: connect form.*overlay: closed \(cancelled\)'; Focus = '1B76'; Shot = 'form_connect' }
        @{ Name = 'connect form: SERVER LIST lists the servers, and a right click goes back to the form'; Steps = 'click 218,186 4000; click 784,333 5000; hover 1200,680 300; right 2500'; LogRx = "(?s)overlay: SERVER LIST, .*overlay: connect form"; After = 'hover 640,680 300; right 2500'; AfterFocus = '1B76' }
        @{ Name = 'a right click leaves PLAYER MATCH'; Steps = 'hover 640,680 300; right 3000'; Focus = '1B6D' }
        @{ Name = 'PARTNERSHIP opens, its two buttons under the pointer, and a right click leaves it'; Steps = 'click 218,239 3000; hover 243,191 600; hover 243,138 600; hover 640,680 300; right 3000'; LogRx = '(?s)press 1B71.*focus 1B77.*focus 1B76'; Focus = '1B71' }
        @{ Name = 'SYSTEM opens, and a right click goes back to ONLINE'; Steps = 'click 218,398 4000; hover 640,690 300; right 4000'; LogRx = '(?s)press 1B5C.*focus 2329'; Focus = '1B5C' }
        @{ Name = 'RANKED MATCH brings up its form; a click on MATCH steps it on'; Steps = 'click 218,133 4000; click 640,304 800'; LogRx = "(?s)overlay: ranked form.*match '1 VS 1'.*match '4 PILOTS'"; Shot = 'form_ranked' }
        @{ Name = 'ranked form: a right click closes it, and nothing is searched for'; Steps = 'hover 640,680 300; right 2500'; LogRx = 'overlay: closed \(cancelled\)'; NoLogRx = 'waiting for a ranked match'; Focus = '1B6C' }
        @{ Name = 'LEADERBOARDS asks which ranking; a click on 1 VS 1 opens it'; Steps = 'click 218,292 4000; click 640,236 5000'; LogRx = "overlay: LEADERBOARDS, row 0", $boardCame; Shot = 'form_boards' }
        @{ Name = 'a click on the first pilot opens the pilot''s page'; Steps = 'click 640,244 4000'; LogRx = 'overlay: pilot page'; Shot = 'form_pilot' }
        @{ Name = 'pilot page: STATISTICS, then a right click goes back'; Steps = 'click 564,593 1200; hover 1200,680 300; right 2500'; LogRx = 'overlay: pilot statistics' }
    )
}
@{
    Input = 'Mouse'; Name = 'CREATE MATCH, the lobby, RULES and MEMBERS (leaves the mission menu: the game is started again afterwards)'; New = $true
    Enter = "$toOnline; click 218,186 3000; click 218,239 4000"
    Leave = 'restart'; LeaveFocus = '02BC'
    Cases = @(
        @{ Name = 'HOST on the host form opens CREATE MATCH'; Steps = 'click 344,397 5000'; LogRx = 'overlay: closed \(accepted\)', '(?m)focus 1B\w\w\s*$' }
        @{ Name = 'create match: every row under the pointer'; Steps = 'hover 250,165 500; hover 250,204 500; hover 250,243 500; hover 250,290 500; hover 250,368 500; hover 250,407 500; hover 250,445 500; hover 250,484 500; hover 250,523 500; hover 203,562 500; hover 175,607 500'
           LogRx = '(?s)focus 1B80.*focus 1B83.*focus 1B88.*focus 1B81.*focus 1B7E.*focus 1B7F.*focus 1B86.*focus 1B87.*focus 1B85.*focus 1B7C.*focus 1BB2'; Shot = 'create_match' }
        @{ Name = 'create match: TIME, its right arrow and its left one'; Steps = 'click 793,445 900; click 475,445 900'; LogRx = '(?s)right arrow of 1B86.*left arrow of 1B86' }
        @{ Name = 'create match: MAP, its right arrow and its left one'; Steps = 'click 793,523 900; click 475,523 900'; LogRx = '(?s)right arrow of 1B85.*left arrow of 1B85' }
        @{ Name = 'create match: OK opens the lobby'; Steps = 'click 175,607 9000'; LogRx = 'press 1BB2'; NotFocus = '1BB2'; Shot = 'lobby' }
        @{ Name = 'lobby: RULES and MEMBERS under the pointer'; Steps = 'hover 218,268 600; hover 218,313 600; hover 218,268 600'; LogRx = '(?s)focus 1B96.*focus 1B95'; Focus = '1B95' }
        @{ Name = 'RULES opens SELECT RULES, on TYPE'; Steps = 'click 218,268 4000'; LogRx = 'press 1B95'; Focus = '1B81'; Shot = 'lobby_rules' }
        @{ Name = 'rules: BULLETS and TIME under the pointer'; Steps = 'hover 420,322 600; hover 420,406 600'; LogRx = '(?s)focus 1B7E.*focus 1B86' }
        @{ Name = 'rules: TARGET, greyed out, is passed over'; Steps = 'hover 420,280 600'; NoLogRx = 'focus 1B89'; Focus = '1B86' }
        @{ Name = 'rules: a right click leaves them'; Steps = 'hover 1240,680 300; right 3000'; Focus = '1B95' }
        @{ Name = 'MEMBERS opens its menu, on TRADE'; Steps = 'click 218,313 4000'; LogRx = 'press 1B96'; Focus = '1B8D'; Shot = 'lobby_members' }
        @{ Name = 'members: MEMBER STATS, KICK OUT, INVITE and TRADE under the pointer'; Steps = 'hover 257,187 600; hover 257,230 600; hover 257,273 600; hover 257,145 600'; LogRx = '(?s)focus 1B8E.*focus 1B8F.*focus 1B93.*focus 1B8D' }
        @{ Name = 'members: a right click leaves them'; Steps = 'hover 1240,680 300; right 3000'; Focus = '1B96' }
        @{ Name = 'a right click in the lobby asks whether to leave it, on CANCEL'; Steps = 'hover 1240,680 300; right 2500'; LogRx = 'key 5800 given'; Focus = '0002'; Shot = 'lobby_left' }
        @{ Name = 'lobby: a click on OK leaves it'; Steps = 'click 535,383 5000'; LogRx = 'press 0001'; NotFocus = '1B96'; Shot = 'lobby_out' }
    )
}
# FREE PLAY: its three buttons, the list of missions (the medals beside it are the game's display of them, no buttons) and ORDER MATCH's.
@{
    Input = 'Mouse'; Name = 'FREE PLAY'; New = $true
    Enter = 'wait 1000; click 1050,267 5000'; EnterFocus = '07D0'
    Leave = 'hover 640,690 300; right 5000'; LeaveFocus = '02C7'
    Cases = @(
        @{ Name = 'HARD, ORDER MATCH and NORMAL under the pointer'; Steps = 'hover 233,194 600; hover 233,256 600; hover 233,132 600'; LogRx = '(?s)focus 07D1.*focus 07D2.*focus 07D0' }
        @{ Name = 'a click on NORMAL opens its missions'; Steps = 'click 233,132 2500'; LogRx = 'press 07D0'; Focus = '0BBA'; Shot = 'free_list' }
        @{ Name = 'missions: pointing at the fourth selects it'; Steps = 'hover 400,275 1200'; LogRx = 'grid 0BBA selected 0,3' }
        @{ Name = 'missions: pointing at the fifth and sixth does not run the list on'; Steps = 'hover 400,318 500; hover 400,361 500; hover 400,330 700'; NoLogRx = 'list grid 0BBA by' }
        @{ Name = 'missions: the arrow below the list brings up the next ones'; Steps = 'click 478,383 900; click 478,383 900; click 478,383 900; click 478,383 900'; LogRx = 'grid 0BBA selected 0,[4-9]'; Shot = 'free_arrow' }
        @{ Name = 'missions: the wheel goes back up'; Steps = 'hover 400,345 300; wheel 6 1500'; LogRx = 'grid 0BBA selected 0,\d' }
        @{ Name = 'missions: a click plays the briefing, a click skips it, and the question comes up'; Steps = 'click 400,275 3000; click 640,560 3000'; LogRx = 'movie open: .*brf_', 'dialog \w+ focus 0001'; Focus = '0001'; Shot = 'free_ask' }
        @{ Name = 'accept: CANCEL goes back to the list'; Steps = 'click 745,383 4000'; LogRx = 'press 0002'; Focus = '0BBA' }
        @{ Name = 'missions: a right click goes back to the three buttons'; Steps = 'hover 640,690 300; right 2500'; Focus = '07D0' }
        @{ Name = 'ORDER MATCH opens its list, and a right click leaves it'; Steps = 'click 233,256 2500'; LogRx = 'press 07D2'; NotFocus = '07D2'; Shot = 'free_order'; After = 'hover 640,690 300; right 2500'; AfterFocus = '07D2' }
    )
}
# IMPORT DATA: its question answered with the mouse (nothing is imported here).
@{
    Input = 'Mouse'; Name = 'IMPORT DATA'; New = $true
    Enter = $toSystem; EnterFocus = '2328'
    Leave = 'hover 640,690 300; right 4000'; LeaveFocus = '02C8'
    Cases = @(
        @{ Name = 'a click on it asks whether to import'; Steps = 'click 250,274 6000'; LogRx = 'press 2350'; Focus = '0001'; Shot = 'import_ask' }
        @{ Name = 'import: CANCEL, then OK, under the pointer'; Steps = 'hover 745,427 600; hover 535,427 600'; LogRx = '(?s)focus 0002.*focus 0001' }
        @{ Name = 'import: CANCEL says so, and OK goes back to SYSTEM'; Steps = 'click 745,427 3000; click 640,383 4000'; LogRx = '(?s)press 0002.*press 0001'; Focus = '2350'; Shot = 'import_cancel' }
    )
}

# The mouse's other tests: the last groups of this file (every value of every setting, KEY CONFIGURATION, a part equipped, a tuning kept, a schematic
# loaded, a game saved, deleted and loaded); a NEW GAME to its first mission's report, tests\fa_new_game_mouse_test.ps1; PARTNERSHIP's screens,
# tests\fa_coop_mouse_test.ps1; SPLIT-SCREEN, tests\fa_split_results_test.ps1; an ONLINE match, the lobby with another player in it and TRADE,
# tests\fa_mouse_match_test.ps1. NOT tried: DISPLAY MODE's arrows (they go full screen, which no test does) and RESOLUTION's (they change the
# size of the window the clicks are measured in).

# --- the pad -----------------------------------------------------------------------------------------------------
# One group for every screen of the menu map (tests\fa_menu_map.ps1), made from the map: the screen is reached by pad
# ("goto"), every row is reached with the D-pad down and back up, up on the first row goes round to the last and down on
# the last back to the first, each value row is changed with right and back with left, LB / RB turn its pages, and it
# closes with B (the parent's control highlighted again) and opens again with A. The groups follow the map's order, so
# the way from one to the next is short; nothing leaves to the mission menu.
# The short suite (Short = $true; tools\menu_scope.ps1): the ends of each screen and one of each kind of control: the
# first row, up round to the last row and down round to the first, the first value row's right and left, RB and LB, and
# B (which closes the screen; PAINT's question on the way is answered). The rows between, the other value rows, the
# D-pad's other moves and A again are the full suite's.
# The extremes of a value row (its lowest and highest, one step past each) come from the map's Ranges, measured by the
# reading pass (tests\fa_menu_read.ps1). NOT here: LB on a screen's first page and RB on its last (the reading pass found
# that LB / RB move a grid's selection round, with no first or last page), and the values of rows that log no value.
$map = @(& "$PSScriptRoot\fa_menu_map.ps1")
$byName = @{}; foreach ($s in $map) { $byName[$s.Name] = $s }
foreach ($s in $map) {
    $ids = @($s.Rows | ForEach-Object { ($_ -split '\s+', 2)[0] })
    $labels = @{}; foreach ($r in $s.Rows) { $p = $r -split '\s+', 2; $labels[$p[0]] = $p[1] }
    $cases = @()
    if ($ids.Count -gt 1) {
        $first = $ids[0]; $last = $ids[-1]
        $cases += @{ Name = "the D-pad reaches $($labels[$first]), the first row"; Steps = "focus $first"; Focus = $first; Short = $true }
        for ($i = 1; $i -lt $ids.Count; $i++) { $cases += @{ Name = "down reaches $($labels[$ids[$i]])"; Steps = "step down=$($ids[$i])"; Focus = $ids[$i] } }
        for ($i = $ids.Count - 2; $i -ge 0; $i--) { $cases += @{ Name = "up reaches $($labels[$ids[$i]])"; Steps = "step up=$($ids[$i])"; Focus = $ids[$i] } }
        $cases += @{ Name = "up on the first row goes round to $($labels[$last]), the last"; Steps = "step up=$last"; Focus = $last; Short = $true }
        $cases += @{ Name = "down on the last row goes round to $($labels[$first]), the first"; Steps = "step down=$first"; Focus = $first; Short = $true }
    }
    if ($s.Edges) {
        foreach ($k in $s.Edges.Keys) {
            foreach ($m in ($s.Edges[$k] -split '\s+')) {
                if (-not $m) { continue }
                $kv = $m -split '='
                $cases += @{ Name = "from $k, $($kv[0]) reaches $($kv[1])"; Steps = "focus $k; step $($kv[0])=$($kv[1])"; Focus = $kv[1] }
            }
        }
    }
    $firstValue = $true
    foreach ($v in @($s.ValueRows)) {
        if (-not $v) { continue }
        $p = $v -split '\s+', 2
        $cases += @{ Name = "$($labels[$p[0]]): right changes its value"; Steps = "focus $($p[0]); $(if ($firstValue) { 'wait 1000; ' })step right"; LogRx = $p[1]; Focus = $p[0]; Short = $firstValue }   # (a screen just opened takes no press for a moment: 2026-12-17, REGULATIONS)
        $cases += @{ Name = "$($labels[$p[0]]): left changes it back"; Steps = 'step left'; LogRx = $p[1]; Focus = $p[0]; Short = $firstValue }
        $firstValue = $false
    }
    # The extremes of each value row whose range the reading pass found (the map's Ranges: "lowest|highest|round" or "...|stops"):
    # left to its lowest, one more left (round: to its highest; stops: nothing changes), right to its highest, one more
    # right. "until" presses only until the value is reached.
    foreach ($v in @($s.ValueRows)) {
        if (-not $v -or -not $s.Ranges) { continue }
        $p = $v -split '\s+', 2
        if (-not $s.Ranges[$p[0]]) { continue }
        $lo, $hi, $how = $s.Ranges[$p[0]] -split '\|'
        $at = { param($val) "(?:$($p[1])) $([regex]::Escape($val))\s*$" }
        $cases += @{ Name = "$($labels[$p[0]]): left to its lowest ($lo)"; Steps = "focus $($p[0]); step right; until left 160 $(& $at $lo)"; Focus = $p[0]; Short = $true }
        if ($how -eq 'round') { $cases += @{ Name = "$($labels[$p[0]]): one more left goes round to its highest ($hi)"; Steps = 'step left'; LogRx = "(?m)$(& $at $hi)"; Focus = $p[0]; Short = $true } }
        else { $cases += @{ Name = "$($labels[$p[0]]): one more left changes nothing (it stays at $lo)"; Steps = 'step left'; LogRx = 'pad 1: buttons=0004'; NoLogRx = $p[1]; Focus = $p[0]; Short = $true } }
        $cases += @{ Name = "$($labels[$p[0]]): right to its highest ($hi)"; Steps = "step left; until right 160 $(& $at $hi)"; Focus = $p[0]; Short = $true }
        if ($how -eq 'round') { $cases += @{ Name = "$($labels[$p[0]]): one more right goes round to its lowest ($lo)"; Steps = 'step right'; LogRx = "(?m)$(& $at $lo)"; Focus = $p[0]; Short = $true } }
        else { $cases += @{ Name = "$($labels[$p[0]]): one more right changes nothing (it stays at $hi)"; Steps = 'step right'; LogRx = 'pad 1: buttons=0008'; NoLogRx = $p[1]; Focus = $p[0]; Short = $true } }
    }
    if ($s.Pages) {
        $cases += @{ Name = 'right turns to the next page'; Steps = 'wait 1000; step right'; LogRx = $s.Pages; Short = $true }   # (as above: 2026-12-17, DESIGN)
        $cases += @{ Name = 'left turns back'; Steps = 'step left'; LogRx = $s.Pages; Short = $true }
    }
    if ($s.Parent) {
        $cases += @{ Name = "B closes it ($($s.From) on $($s.Parent) highlighted again)"; Steps = "goto $($s.Parent)"; Focus = $s.From; Short = $true }
        $cases += @{ Name = 'A opens it again'; Steps = "goto $($s.Name)"; Focus = $(if ($s.Arrive -notlike 'rx:*') { $s.Arrive }) }
    }
    # (the groups come in any order: after one on a screen opened from this one, B leads back here with that screen's control highlighted,
    # as the game means it; "goto" itself checks the control a screen highlights when it is opened)
    $toFirst = if ($ids -contains $s.Arrive -or ($s.Edges -and $s.Edges.Contains($s.Arrive))) { "; focus $($s.Arrive)" } else { '' }
    @{
        Input = 'Pad'; Name = "pad: $($s.Name)"; New = $true; ShortOpen = $true
        Enter = "goto $($s.Name)$toFirst"; EnterFocus = $(if ($s.Arrive -notlike 'rx:*') { $s.Arrive })
        Cases = $cases
    }
    # (the same screen, every row, value and page of it, with the arrow keys, Enter and Backspace: INPUT DEVICE on KEY + CON)
    @{
        Input = 'Keyboard'; Name = "keys: $($s.Name)"; New = $true
        Enter = "keyson; usekeys; goto $($s.Name)$toFirst"; EnterFocus = $(if ($s.Arrive -notlike 'rx:*') { $s.Arrive })
        Cases = @($cases | ForEach-Object { $k = $_.Clone(); $k.Remove('Short'); $k.Name = $k.Name -creplace 'the D-pad reaches', 'the arrow keys reach' -creplace '^B closes it', 'Backspace closes it' -creplace '^A opens it', 'Enter opens it'; $k })
    }
}

# --- the player's paths, by pad: a real save, delete and load (in the copy's own save folder, never the player's) ---
# A save into slot 2 must make GAMEDAT0001 in the copy's save folder, deleting slot 2 must take it away again, and loading
# slot 1 must read the save (the game mounts it) and say so. (The questions: OK 0001, CANCEL 0002; after a save or a delete a
# notice with OK 0001 is up, and A on it goes back to the list.)
@{
    Input = 'Pad'; Name = 'pad: player paths: save, delete, load'; New = $true
    Fresh = $true   # (starts from the fresh test data: the copy is started again first, see tools\fa_menu_suite.ps1)
    Enter = 'goto SAVE GAME'; EnterFocus = '23F0'
    Cases = @(
        @{ Short = $true; Name = 'SAVE GAME: slot 2 asks to save there'; Steps = 'step down; until up 40 state: list 23F0 row 0\s*$; step down=rx:list.23F0.row.1; step a=0001'; Focus = '0001' }
        @{ Short = $true; Name = 'SAVE GAME: OK saves into slot 2 (GAMEDAT0001 is written)'; Steps = 'step a'; Exists = 'GAMEDAT0001'; Focus = '0001' }
        @{ Short = $true; Name = 'SAVE GAME: the notice afterwards closes with A'; Steps = 'step a=23F0; wait 1500'; Focus = '23F0' }
        @{ Short = $true; Name = 'DELETE GAME: slot 2 asks to delete it'; Steps = 'goto DELETE GAME; step down; until up 40 state: list 23F0 row 0\s*$; step down=rx:list.23F0.row.1; step a=0001'; Focus = '0001' }
        @{ Short = $true; Name = 'DELETE GAME: OK deletes slot 2 (GAMEDAT0001 is gone)'; Steps = 'step a'; Missing = 'GAMEDAT0001'; Focus = '0001' }
        @{ Short = $true; Name = 'DELETE GAME: the notice afterwards closes with A'; Steps = 'step a=23F0; wait 1500'; Focus = '23F0' }
        @{ Short = $true; Name = 'LOAD GAME: slot 1 asks to load it'; Steps = 'goto LOAD GAME; step down; until up 40 state: list 23F0 row 0\s*$; step a=0001'; Focus = '0001' }
        @{ Short = $true; Name = 'LOAD GAME: OK loads it (the save is read, then a notice)'; Steps = 'step a'; LogRx = 'Registered symbolic link: con:'; Focus = '0001' }
        @{ Short = $true; Name = 'LOAD GAME: the notice closes with A, and the game goes on'; Steps = 'step a=rx:focus.(2329|23F0|02BC); wait 1500'; NotFocus = '0001' }
    )
}

# --- an option kept after a restart, by pad ---
# PERFORMANCE OVERLAY set to FPS and kept with OK (the port's page saves it), the game closed and started again (a planned
# restart, on the same copy of the save), and PERFORMANCE OVERLAY still FPS there: left turns it OFF.
@{
    Input = 'Pad'; Name = 'pad: player paths: an option kept after a restart'; New = $true
    Fresh = $true   # (starts from the fresh test data: the copy is started again first, see tools\fa_menu_suite.ps1)
    Enter = 'goto VIDEO OPTIONS'; EnterFocus = '2410'
    Cases = @(
        @{ Short = $true; Name = 'PERFORMANCE OVERLAY set to FPS'; Steps = "focus 241A; until right 8 state: page '[^']+' row 10 value FPS\s*$"; Focus = '241A' }
        @{ Short = $true; Name = 'OK keeps it'; Steps = 'focus 2430; step a; wait 1500'; LogRx = 'settings kept and saved' }
        @{ Short = $true; Name = 'the game is closed and started again (a planned restart)'; Steps = 'restart'; Focus = '02BC' }
        @{ Short = $true; Name = 'after the restart PERFORMANCE OVERLAY is still FPS (left turns it OFF)'; Steps = "goto VIDEO OPTIONS; focus 241A; step left"; LogRx = "(?m)state: page '[^']+' row 10 value OFF\s*$" }
    )
    Leave = 'goto MISSION'; LeaveFocus = '02C8'   # (off the page: the next group on this copy may open the same one and expects its first row)
}

# --- one press is one step with VSYNC off, by pad ---
# The game counts how long a button is held in frames, meant for 60 a second: a quarter of a second (15 frames) until a held one
# acts again, then every second frame. In Armored Core 4 the menus ran at hundreds of frames a second with VSYNC off, and one press
# of a direction acted up to 13 times (2026-12-20). VSYNC is turned OFF on VIDEO OPTIONS (it takes effect at once), then one press
# of Down and of Up must move the highlight one row ("state: dialog <id> focus <id>" once), and Down held for a second must go on
# at the console's pace: 22 rows or so (12 to 30). VSYNC is put back ON before the group leaves (no change is left).
$focusLine = 'state: dialog [0-9A-F]+ focus [0-9A-F]+'
@{
    Input = 'Pad'; Name = 'pad: VSYNC off, one press is one step'; New = $true
    Enter = 'goto VIDEO OPTIONS'; EnterFocus = '2410'
    Cases = @(
        @{ Short = $true; Name = 'VSYNC set to OFF'; Steps = "wait 1000; focus 2417; until right 2 state: page '[^']+' row 7 value OFF\s*$"; Focus = '2417' }
        @{ Short = $true; Name = 'VSYNC off: one press of Down is one step'; Steps = 'pad:s,wait:0.6'; Focus = '2418'; LogCount = @($focusLine, 1, 1) }
        @{ Short = $true; Name = 'VSYNC off: one press of Up is one step back'; Steps = 'pad:w,wait:0.6'; Focus = '2417'; LogCount = @($focusLine, 1, 1) }
        @{ Short = $true; Name = 'VSYNC off: Down held for a second goes on at its usual pace (12 to 30 rows)'; Steps = 'pad:hold:s:1000,wait:0.8'
           LogCount = @($focusLine, 12, 30) }
    )
    Leave = "focus 2417; until left 2 state: page '[^']+' row 7 value ON\s*$; goto MISSION"; LeaveFocus = '02C8'
}
# The menus stay at 60 frames a second whatever VSYNC is (the game holds them there), but a mission runs at FRAME RATE, up to the display's
# fastest: there the same count went faster. FRAME RATE is set to 144 or more and kept with OK, the first mission is started, and on the
# question START brings up (CANCEL 0002 first) one press of Left and of Right must move the highlight once, and Left held for a second
# must go on at the console's pace.
@{
    Input = 'Pad'; Name = 'pad: FRAME RATE 144 or more, one press is one step in a mission'; New = $true
    NextFresh = $true   # (it keeps a FRAME RATE and leaves the game in the mission)
    Enter = 'goto VIDEO OPTIONS'; EnterFocus = '2410'
    Cases = @(
        @{ Short = $true; Name = 'FRAME RATE set to 144 or more, and kept with OK'; Steps = "wait 1000; focus 2418; until right 12 state: page '[^']+' row 8 value (?:1[4-9]\d|2\d\d)\s*$; focus 2430; step a; wait 1500"; LogRx = 'settings kept and saved' }
        @{ Short = $true; Name = 'the first mission started'; Steps = 'goto MISSION; focus 02BC; step a; waitlog movie open: .*brf_; step a; waitlog focus 0001; wait 2500; step a; waitlog picture: gameplay; wait 3000'; LogRx = 'picture: gameplay' }
        @{ Short = $true; Name = 'START asks to leave the mission (CANCEL first)'; Steps = 'step start=0002'; Focus = '0002' }
        @{ Short = $true; Name = 'in the mission: one press of Left is one step'; Steps = 'pad:a,wait:0.6'; LogCount = @($focusLine, 1, 1) }
        @{ Short = $true; Name = 'in the mission: one press of Right is one step'; Steps = 'pad:d,wait:0.6'; LogCount = @($focusLine, 1, 1) }
        # (a press of 0.15 s: under the quarter of a second before a held button acts again, but longer than 15 frames at 144 a second)
        @{ Short = $true; Name = 'in the mission: a slower press of Left (0.15 s) is one step too'; Steps = 'pad:hold:a:150,wait:0.6'; LogCount = @($focusLine, 1, 1) }
        @{ Short = $true; Name = 'in the mission: Left held for a second goes on at its usual pace (12 to 30 steps)'; Steps = 'pad:hold:a:1000,wait:0.8'
           LogCount = @($focusLine, 12, 30) }
    )
}

# --- a part changed, by pad ---
# ASSEMBLE opens with its part list on the part the AC has (on the test save, ...BF: row 62 of R ARM UNIT's list, "grid 0000 selected
# 0,62"); down and A take the next part, B leaves (no question: the change is kept), and ASSEMBLE opened again is on the new part, a
# row further down. ACSIS takes no press for a moment after it comes back (2026-12-17: an A right away did nothing), so A waits.
@{
    Input = 'Pad'; Name = 'pad: player paths: a part changed'; New = $true
    Fresh = $true   # (starts from the fresh test data: the copy is started again first, see tools\fa_menu_suite.ps1)
    Enter = 'goto ASSEMBLE'
    Cases = @(
        @{ Short = $true; Name = 'ASSEMBLE opens on the part the AC has'; Steps = 'wait 1500; step b=0384; at ACSIS; wait 1500; step a; wait 2500'; LogRx = '(?m)grid 0000 selected 0,62\s*$' }
        @{ Short = $true; Name = 'down and A take the next part'; Steps = 'step down=rx:grid.0000.selected.0,63; step a; wait 2000' }
        @{ Short = $true; Name = 'B leaves ASSEMBLE (no question)'; Steps = 'step b=0384; at ACSIS'; Focus = '0384' }
        @{ Short = $true; Name = 'ASSEMBLE opened again is on the new part'; Steps = 'wait 1500; step a; wait 2500'; LogRx = '(?m)grid 0000 selected 0,63\s*$'; NoLogRx = '(?m)grid 0000 selected 0,62\s*$' }
    )
    Leave = 'step b=0384; at ACSIS'; LeaveFocus = '0384'   # (back on ACSIS, so the next group knows where the game is)
}

# --- SHOP > SELL, RB and LB through every page, by pad (BUGS.md: on 2026-12-15 the pad crawler's LB after RB crashed the game in
# SELL; not seen again since, so it is watched here). RB and LB turn SELL's pages; the game must still be in SELL after each. ---
@{
    Input = 'Pad'; Name = 'pad: SHOP > SELL, RB and LB through every page'; New = $true
    Enter = 'goto SELL'
    Cases = @(
        @{ Short = $true; Name = 'RB turns the pages, eight times (round the end), and SELL is still up'; Steps = ('wait 1500; ' + ((1..8 | ForEach-Object { 'pad:pad:RightShoulder; wait 900' }) -join '; ')); LogRx = 'grid 0000 selected [1-9]\d*,0'; Focus = '0000' }
        @{ Short = $true; Name = 'LB turns them back, eight times, and SELL is still up'; Steps = (((1..8 | ForEach-Object { 'pad:pad:LeftShoulder; wait 900' }) -join '; ')); LogRx = 'grid 0000 selected'; Focus = '0000' }
        @{ Short = $true; Name = 'RB then LB at once, four times, and SELL is still up'; Steps = (((1..4 | ForEach-Object { 'pad:pad:RightShoulder; pad:pad:LeftShoulder; wait 900' }) -join '; ')); LogRx = ('(?s)' + ((@('buttons=0200', 'buttons=0100') * 4) -join '.*') + '.*grid 0000 selected'); Focus = '0000' }
    )
    Leave = 'step b=0452; at SHOP'; LeaveFocus = '0452'
}

# --- LEADERBOARDS, by pad (leaves the mission menu: the game is started again afterwards) ---
# Armored Core 4 stood still for 3 s each time its ranking opened (2026-12-19). The game says so when it reads no controller for a second
# or more ("stall: ..."), and the list must really have come from acmp.duckdns.org (Fa-LaunchTest), so that one that never came does not
# pass for a quick one.
@{
    Input = 'Pad'; Name = 'pad: LEADERBOARDS (leaves the mission menu: the game is started again afterwards)'; New = $true
    Enter = 'goto SYSTEM'
    Cases = @(
        @{ Name = 'to the ONLINE menu'; Steps = 'focus 232E; step a=0002; step left=0001; pad:space,wait:9; pad:enter,wait:3; step down=01F5; step down=01F6; step a=0006; step right=0007; step a=1B58; step a=1B6C'; LogRx = 'online: on'; Focus = '1B6C' }
        @{ Name = 'LEADERBOARDS asks which of the two rankings'; Steps = 'wait 1500; step down=1B6D; step down=1B71; step down=1B6F; pad:space,wait:2'; LogRx = "overlay: LEADERBOARDS, row 0, button -?\d+, of 2: '1 VS 1'"; NoLogRx = $stoodStill }
        @{ Name = 'down goes to MORE THAN 2 PILOTS, up back to 1 VS 1'; Steps = 'padovl:s,row 1 ; padovl:w,row 0 '; LogRx = "overlay: LEADERBOARDS, row 1, button -?\d+, of 2: 'MORE THAN 2 PILOTS'" }
        @{ Name = '1 VS 1 opens the server''s ranking, and the game does not stand still'; Steps = 'pad:space,wait:5'; LogRx = $boardCame; NoLogRx = $stoodStill }
        @{ Name = 'A on the first pilot opens the pilot''s page, X its statistics: shots, parts, schematics; X again the matches, B closes it'; Steps = 'wait 1000; pad:space,wait:4; padovl:l,statistics; padovl:l,pilot page; pad:backspace,wait:1.5'
           LogRx = @("overlay: pilot page, row \d+, button -?\d+, '[^']+'", "overlay: pilot statistics, .*, '[^']+', shots [1-9]\d*, average AP \d+, parts '[^']+' x[1-9].*, schematics '[^']+' x[1-9]", 'overlay: closed') }
        @{ Name = 'B, and OK, leave it for the ONLINE menu, and the game does not stand still'; Steps = 'step b=0001; step a=1B6F'; Focus = '1B6F'; NoLogRx = $stoodStill }
        @{ Name = 'opened a second time it does not stand still either'; Steps = 'wait 1500; pad:space,wait:2; pad:space,wait:5'; LogRx = $boardCame; NoLogRx = $stoodStill }
    )
    Leave = 'restart'; LeaveFocus = '02BC'
}

# --- the title menu and the ONLINE forms, by pad (leaves the mission menu: the game is started again afterwards) ---
# SYSTEM > QUIT TO TITLE (OK), START at PRESS START, MULTIPLAYER (NO to loading), ONLINE, PLAYER MATCH, then CREATE MATCH's host form
# and CUSTOM MATCH's connect form. The forms, their keyboard and numpad are the port's own overlay (acfa\src\acfa_keyboard.cpp): read
# from its "overlay: ..." line (acfa_log_state) and moved in with the pad as a player does (padovl, padkey), as in Armored Core 4's suite.
# Buttons: 01F4 NEW GAME, 01F5 LOAD GAME, 01F6 MULTIPLAYER; MULTI 1B58 ONLINE; ONLINE 1B6C, 1B6D PLAYER MATCH; its page 1B7A QUICK MATCH,
# 1B76 CUSTOM MATCH, 1B77 CREATE MATCH.
@{
    Input = 'Pad'; Name = 'pad: title menu and the ONLINE forms (leaves the mission menu: the game is started again afterwards)'; New = $true
    Enter = 'goto SYSTEM'
    Cases = @(
        @{ Name = 'QUIT TO TITLE asks'; Steps = 'focus 232E; step a=0002'; Focus = '0002' }
        @{ Name = 'OK goes to the title, START at PRESS START brings up its menu'; Steps = 'step left=0001; pad:space,wait:9; pad:enter,wait:3'; Focus = '01F4' }
        @{ Name = 'down to MULTIPLAYER'; Steps = 'step down=01F5; step down=01F6'; Focus = '01F6' }
        @{ Name = 'MULTIPLAYER asks whether to load the game'; Steps = 'step a=0006'; Focus = '0006' }
        @{ Name = 'NO goes to MULTI'; Steps = 'step right=0007; step a=1B58'; Focus = '1B58' }
        @{ Name = 'ONLINE'; Steps = 'step a=1B6C'; LogRx = 'online: on'; Focus = '1B6C' }
        @{ Name = 'PLAYER MATCH lists QUICK / CUSTOM / CREATE MATCH'; Steps = 'step down=1B6D; step a=1B7A'; Focus = '1B7A' }
        @{ Name = 'CREATE MATCH brings up the host form'; Steps = 'step down=1B76; step down=1B77; pad:space,wait:3.5'; LogRx = "overlay: host form, row \d col \d, server '[^']*', port \d+" }
        @{ Name = 'host form: A on SERVER opens the keyboard'; Steps = 'padovl:w,row 0 ; pad:space,wait:2'; LogRx = 'overlay: host form, editing SERVER on the keyboard' }
        @{ Name = 'keyboard: B closes it and leaves the host form as it was'; Steps = 'pad:backspace,wait:1.8'; LogRx = 'overlay: host form, row 0 col 0' }
        @{ Name = 'host form: A on PORT opens the numpad'; Steps = 'padovl:s,row 1 ; pad:space,wait:2'; LogRx = "overlay: host form, editing PORT on the numpad, key \S+, text '\d+'" }
        @{ Name = 'numpad: DELETE four times empties the port'; Steps = 'padkey:DELETE; pad:space,wait:0.4,space,wait:0.4,space,wait:0.4,space,wait:0.8'; LogRx = "editing PORT on the numpad, key DELETE, text ''" }
        @{ Name = 'numpad: the keys 5, 0, 0, 3 type the port back'; Steps = 'padkey:5; pad:space,wait:0.4; padkey:0; pad:space,wait:0.4,space,wait:0.4; padkey:3; pad:space,wait:0.8'; LogRx = "editing PORT on the numpad, key 3, text '5003'" }
        @{ Name = 'numpad: OK keeps the port and shows it on the form'; Steps = 'padkey:OK; pad:space,wait:2'; LogRx = "overlay: host form, row \d col \d, server '[^']*', port 5003" }
        @{ Name = 'host form: PORT, DELETE and CANCEL leave the port as it was'; Steps = 'padovl:s,row 1 ; pad:space,wait:1.5; padkey:DELETE; pad:space,wait:0.4; padkey:CANCEL; pad:space,wait:1.5'; LogRx = @("key DELETE, text '500'", "overlay: host form, row 1 col 0, server '[^']*', port 5003") }
        @{ Name = 'host form: CANCEL closes it'; Steps = 'padovl:s,row 2 ; padovl:d,col 1; pad:space,wait:1.8'; LogRx = 'overlay: closed \(cancelled\)' }
        @{ Name = 'CUSTOM MATCH brings up the connect form'; Steps = 'step up=1B76; pad:space,wait:3.5'; LogRx = "overlay: connect form, row \d col \d, server '[^']*', port \d+" }
        @{ Name = 'connect form: A on SERVER opens the keyboard'; Steps = 'padovl:w,row 0 ; pad:space,wait:2'; LogRx = 'overlay: connect form, editing SERVER on the keyboard' }
        @{ Name = 'keyboard: a key types into the entry'; Steps = 'padkey:a; pad:space,wait:1'; LogRx = "editing SERVER on the keyboard, key a, text '[^']*a'" }
        @{ Name = 'keyboard: DELETE removes it again'; Steps = 'padkey:DELETE; pad:space,wait:1'; LogRx = "editing SERVER on the keyboard, key DELETE, text '([^']*[^a'])?'" }
        @{ Name = 'keyboard: B closes it and leaves the form as it was'; Steps = 'pad:backspace,wait:1.8'; LogRx = 'overlay: connect form, row 0 col 0' }
        @{ Name = 'an address with a port, 192.168.1.20:8444, typed with the pad alone; OK puts it on the form'
           Steps = ('padovl:w,row 0 ; pad:space,wait:1.5; padkey:DELETE; pad:' + ((@('space,wait:0.2') * 24) -join ',') + '; ' + ((@('192.168.1.20:8444'.ToCharArray() | ForEach-Object { "padkey:$_; pad:space,wait:0.4" })) -join '; ') + '; padkey:OK; pad:space,wait:1.5')
           LogRx = @("editing SERVER on the keyboard, key :, text '192\.168\.1\.20:'", "overlay: connect form, row 0 col 0, server '192\.168\.1\.20:8444'") }
        # (the form starts with the server it was last given: it is emptied first, on the keys, as a player would)
        @{ Name = 'connect form: CONNECT with no server does not leave the form'; Steps = ('padovl:w,row 0 ; pad:space,wait:1.5; padkey:DELETE; pad:' + ((1..24 | ForEach-Object { 'space,wait:0.2' }) -join ',') + '; padkey:OK; pad:space,wait:1.5; padovl:s,row 1 ; padovl:a,col 0; pad:space,wait:2.5'); LogRx = "overlay: connect form, row 1 col 0, server '', port \d+, error '.+'" }
        @{ Name = 'connect form: SERVER LIST shows the servers, each with its ping'; Steps = 'padovl:d,col 2; pad:space,wait:6'; LogRx = "overlay: SERVER LIST, row 0, button -?\d+, of [1-9]\d*: '[^']+' '[^']+' '\d+ ms'" }
        @{ Name = 'a server chosen there is on the form'; Steps = 'pad:space,wait:3'; LogRx = "overlay: connect form, row \d col \d, server '[^']+'" }
        @{ Name = 'connect form: CANCEL closes it'; Steps = 'padovl:s,row 1 ; padovl:d,col 1; pad:space,wait:1.8'; LogRx = 'overlay: closed \(cancelled\)' }
        @{ Name = 'RANKED MATCH brings up its form, on 1 VS 1'; Steps = 'step b=1B6D; step up=1B6C; pad:space,wait:3.5'; LogRx = "overlay: ranked form, row \d col \d, server '[^']*', port \d+, error '[^']*', match '1 VS 1'" }
        @{ Name = 'ranked form: MATCH goes right to 4 PILOTS and 8 PILOTS, and left again'; Steps = "padovl:w,row 0 ; padovl:s,row 1 ; padovl:d,match '4 PILOTS'; padovl:d,match '8 PILOTS'; padovl:a,match '4 PILOTS'; padovl:a,match '1 VS 1'"; LogRx = "match '8 PILOTS'" }
        @{ Name = 'ranked form: B closes it, and nothing is searched for'; Steps = 'pad:backspace,wait:1.8'; LogRx = 'overlay: closed \(cancelled\)'; NoLogRx = 'waiting for a ranked match' }
    )
    Leave = 'restart'; LeaveFocus = '02BC'
}

# --- QUIT TO DESKTOP, by pad: the question, CANCEL, and OK, which closes the game ---
@{
    Input = 'Pad'; Name = 'pad: player paths: QUIT TO DESKTOP (the game closes, and is started again afterwards)'; New = $true
    Enter = 'goto SYSTEM'
    Cases = @(
        @{ Name = 'QUIT TO TITLE has its own help line'; Steps = 'focus 2403; step down=232E; wait 600'; LogRx = 'state: help 232E \S'; Focus = '232E' }
        @{ Name = 'QUIT TO DESKTOP has its own help line'; Steps = 'step down=2400; wait 600'; LogRx = 'state: help 2400 Close the game and return to the desktop'; Focus = '2400' }
        @{ Short = $true; Name = 'QUIT TO DESKTOP asks (CANCEL first)'; Steps = 'focus 2400; step a=0002'; LogRx = 'QUIT TO DESKTOP selected; asking for confirmation'; Focus = '0002' }
        @{ Short = $true; Name = 'CANCEL keeps the game'; Steps = 'step a=2400; wait 1500'; Focus = '2400'; NoLogRx = 'QUIT TO DESKTOP confirmed' }
        @{ Short = $true; Name = 'OK closes the game, in order'; Steps = 'step a=0002; step left=0001; pad:space'; LogRx = 'QUIT TO DESKTOP confirmed'; Quits = $true }
    )
    Leave = 'restart'; LeaveFocus = '02BC'
}

# --- VIDEO OPTIONS: a change that needs a restart, by pad ---
# RENDER SCALE and ANTI-ALIASING are read when the game starts: OK keeps them and asks "Restart now?". CANCEL goes on without; OK closes the
# game, which starts itself again some seconds later, with the new value in use.
@{
    Input = 'Pad'; Name = 'pad: player paths: VIDEO OPTIONS, a change that needs a restart'; New = $true
    Fresh = $true; NextFresh = $true
    Enter = 'goto VIDEO OPTIONS'; EnterFocus = '2410'
    Cases = @(
        @{ Short = $true; Name = 'ANTI-ALIASING to FXAA, and OK asks to restart'; Steps = "wait 1000; focus 2415; until right 3 state: page '[^']+' row 5 value FXAA\s*$; focus 2430; step a=rx:focus.000[12]"; LogRx = 'settings kept and saved'; Toml = @{ swap_post_effect = '"fxaa"' } }
        @{ Short = $true; Name = 'OK: the game closes, starts itself again and goes on to the mission menu'; Steps = 'until left 3 focus 0001\s*$; pad:space; relaunched'; Focus = '02BC' }
        @{ Short = $true; Name = 'ANTI-ALIASING is still FXAA (right goes on to FXAA HIGH)'; Steps = 'goto VIDEO OPTIONS; wait 1000; focus 2415; step right'; LogRx = "(?m)state: page '[^']+' row 5 value FXAA HIGH\s*$" }
        @{ Short = $true; Name = 'CANCEL on the question goes on without a restart'; Steps = 'focus 2430; step a=rx:focus.000[12]; until right 3 focus 0002\s*$; step a; wait 2500'; LogRx = 'settings kept and saved'; NoLogRx = 'restart confirmed'; Toml = @{ swap_post_effect = '"fxaa_extreme"' } }
    )
}

# --- PILOT NAME ENTRY's on-screen keyboard, by pad ---
@{
    Input = 'Pad'; Name = 'pad: typing a pilot name'; New = $true
    Fresh = $true
    Enter = 'goto OPTION; focus 2396'; EnterFocus = '2396'
    Cases = @(
        @{ Short = $true; Name = 'PILOT NAME ENTRY: A opens the on-screen keyboard'; Steps = 'wait 1000; pad:space,wait:1.5'; LogRx = "overlay: keyboard, key \S+, text '" }
        @{ Short = $true; Name = 'DELETE empties the name'; Steps = "padkey:DELETE; padovl:space,text ''"; LogRx = "overlay: keyboard, key DELETE, text ''" }
        @{ Short = $true; Name = 'SHIFT and the keys type a name'; Steps = 'padkey:SHIFT; pad:space,wait:0.4; padkey:p; pad:space,wait:0.4; padkey:a; pad:space,wait:0.4; padkey:d; pad:space,wait:0.4; padkey:7; pad:space,wait:0.6'; LogRx = "overlay: keyboard, key 7, text 'Pad7'" }
        @{ Name = 'the last row of keys, all the way round: a name''s keyboard has no ":"'; Steps = 'padkey:SHIFT; padovl:d,key SPACE; padovl:d,key DELETE; padovl:d,key CANCEL; padovl:d,key OK; padovl:d,key SHIFT'; LogRx = '(?s)key SPACE,.*key DELETE,.*key CANCEL,.*key OK,.*key SHIFT,'; NoLogRx = 'key :,' }
        @{ Short = $true; Name = 'CANCEL closes it and keeps nothing'; Steps = 'padkey:CANCEL; pad:space,wait:1.5'; LogRx = 'overlay: closed \(cancelled\)'; Focus = '2396' }
        @{ Short = $true; Name = 'a name typed and kept with OK'; Steps = "pad:space,wait:1.5; padkey:DELETE; padovl:space,text ''; padkey:k; pad:space,wait:0.4; padkey:9; pad:space,wait:0.6; padkey:OK; pad:space,wait:1.5"; LogRx = @("text 'k9'", 'overlay: closed \(accepted\)') }
        @{ Short = $true; Name = 'opened again it is the new name'; Steps = 'wait 1000; focus 2396; pad:space,wait:1.5'; LogRx = "overlay: keyboard, key \S+, text 'k9'"; After = 'padkey:CANCEL; pad:space,wait:1.5'; AfterFocus = '2396' }
    )
}

# --- a mission started, by pad (last: the game is left in the mission) ---
# The first mission: A on it plays its briefing (a movie), A on the briefing's last screen starts the mission ("picture:
# gameplay"), and START asks whether to leave it, with CANCEL first; CANCEL goes on with the mission.
@{
    Input = 'Pad'; Name = 'pad: player paths: a mission started'; New = $true
    Enter = 'goto MISSION; focus 02BC'; EnterFocus = '02BC'   # (goto MISSION from ACSIS or SYSTEM leaves that row highlighted: the missions are left of it)
    Cases = @(
        @{ Short = $true; Name = 'A on the first mission plays its briefing'; Steps = 'focus 02BC; step a'; LogRx = 'movie open: .*brf_' }
        @{ Short = $true; Name = 'A skips the briefing, and A on its last screen starts the mission'; Steps = 'step a; waitlog focus 0001; wait 2500; step a; waitlog picture: gameplay'; LogRx = 'picture: gameplay' }
        @{ Short = $true; Name = 'START asks to leave the mission (CANCEL first)'; Steps = 'wait 3000; step start=0002'; Focus = '0002' }
        @{ Short = $true; Name = 'CANCEL goes on with the mission'; Steps = 'step a; wait 1500'; LogRx = '(?s)buttons=1000.*dialog 00000000 focus 0000'; NotFocus = '0002' }
        # (a mission given up asks MISSION FAILED's question: 02FB on the left, try again, highlighted first; 02FC, back to the missions)
        @{ Short = $true; Name = 'OK abandons it: MISSION FAILED asks whether to try again'; Steps = 'step start=0002; step left=0001; pad:space; waitlog focus 02FB; wait 1000'; LogRx = 'picture: menus'; Focus = '02FB' }
        @{ Short = $true; Name = 'RETRY starts the mission again'; Steps = 'pad:space; waitlog picture: gameplay; wait 4000'; LogRx = 'picture: gameplay'; NotFocus = '02FB' }
        @{ Short = $true; Name = 'abandoned again, the other button gives up: back at the missions'; Steps = 'step start=0002; step left=0001; pad:space; waitlog focus 02FB; wait 1000; step right=02FC; pad:space; waitlog focus 02(BC|BD|C\d); wait 1000'; LogRx = 'focus 02FC[\s\S]*focus 02(BC|BD|C\d)' }
    )
    Leave = 'restart'; LeaveFocus = '02BC'
}

# --- the keyboard (Input = 'Keyboard': only with -Keyboard; the copy's own keyboard, never a real key) --------------------------------
# Modelled on Armored Core 4's keyboard groups. Three kinds: every screen of the menu map walked with the keys (made with the pad groups
# above), the port's own keyboard pages with what they change, and the places where the keys type or fly the AC. What a key gives the
# game is read from "[acfa] pad 1: ..." (acfa_log_pad); what a port page shows from "[acfa] page '<title>' shows: ..." (acfa_log_state).
function PadIs([string]$buttons, [string]$rest = 'lt=0 rt=0 l=0,0 r=0,0') { [regex]::Escape("pad 1: buttons=$buttons $rest") }
function RowIs([int]$row, [string]$value, [string]$page = 'KEYBOARD / MOUSE') { "(?m)state: page '$([regex]::Escape($page))' row $row value $([regex]::Escape($value))\s*$" }
function InOrder([string[]]$rx) { '(?s)' + ($rx -join '.*') }
$anything = 'state: |pad 1:'   # (any answer of the game to a key or a button)
@{
    Input = 'Keyboard'; Name = 'KEYBOARD: INPUT DEVICE'; New = $true
    Fresh = $true; NextFresh = $true   # (it starts on CONTROLLER, as a new player has it)
    Enter = 'goto SYSTEM; focus 2402'; EnterFocus = '2402'
    Cases = @(
        @{ Name = 'CONTROLLER: the keys do nothing in the menus'; Steps = 'wait 500; kb:s,wait:0.4,down,wait:0.4,enter,wait:0.4,backspace,wait:1'; NoLogRx = $anything; Focus = '2402' }
        @{ Name = 'KEY + CON, set with the pad and kept with OK'; Steps = "goto KEYBOARD / MOUSE; focus 2410; until right 8 state: page '[^']+' row 0 value KEY \+ CON\s*$; focus 2430; step a=2402; at SYSTEM; wait 500"; Focus = '2402'
           Toml = @{ mnk_mode = 'true'; acfa_keyboard_only = 'false' } }
        @{ Name = 'KEY + CON: S moves the highlight down'; Steps = 'kb:s,wait:0.6'; Focus = '2403' }
        @{ Name = 'KEY + CON: W moves it up'; Steps = 'kb:w,wait:0.6'; Focus = '2402' }
        @{ Name = 'KEY + CON: the Down arrow moves it down, one step'; Steps = 'kb:down,wait:0.6'; Focus = '2403' }
        @{ Name = 'KEY + CON: the Up arrow moves it up, one step'; Steps = 'kb:up,wait:0.6'; Focus = '2402' }
        @{ Name = 'KEY + CON: Enter opens the highlighted screen'; Steps = 'kb:enter,wait:1.5'; Focus = '2410' }
        @{ Name = 'KEY + CON: Backspace leaves it'; Steps = 'kb:backspace,wait:1.5'; Focus = '2402' }
        @{ Name = 'KEY + CON: R leaves a screen too (B has two keys)'; Steps = 'kb:enter,wait:1.5; kb:r,wait:1.5'; LogRx = 'focus 2410'; Focus = '2402' }
        @{ Name = 'KEY + CON: the pad works beside the keyboard'; Steps = 'step down=2403; step up=2402'; Focus = '2402' }
        @{ Name = 'KEYBOARD, set with the Left arrow and kept with Enter on OK'; Steps = "usekeys; goto KEYBOARD / MOUSE; focus 2410; until left 8 state: page '[^']+' row 0 value KEYBOARD\s*$; focus 2430; step a=2402; at SYSTEM; wait 500"; Focus = '2402'
           Toml = @{ mnk_mode = 'true'; acfa_keyboard_only = 'true' } }
        @{ Name = 'KEYBOARD: the pad is ignored'; Steps = 'pad:s,wait:0.5,s,wait:0.5,space,wait:1'; NoLogRx = $anything; Focus = '2402' }
        @{ Name = 'KEYBOARD: the keys work'; Steps = 'kb:s,wait:0.6'; Focus = '2403'; After = 'kb:w,wait:0.6'; AfterFocus = '2402' }
        @{ Name = 'back to CONTROLLER with the keys, kept with OK'; Steps = "goto KEYBOARD / MOUSE; focus 2410; until left 8 state: page '[^']+' row 0 value CONTROLLER\s*$; focus 2430; step a=2402; at SYSTEM; wait 500"; Focus = '2402'
           Toml = @{ mnk_mode = 'false'; acfa_keyboard_only = 'false' } }
        @{ Name = 'CONTROLLER again: the keys do nothing'; Steps = 'kb:s,wait:0.4,down,wait:0.4,enter,wait:1'; NoLogRx = $anything; Focus = '2402' }
        @{ Name = 'CONTROLLER again: the pad works'; Steps = 'usepad; step down=2403'; Focus = '2403' }
    )
}
@{
    Input = 'Keyboard'; Name = 'KEYBOARD: the game played from PRESS START with the keys alone'; New = $true
    Fresh = $true; NextFresh = $true
    Enter = 'keyson; usekeys; goto KEYBOARD / MOUSE'; EnterFocus = '2410'
    Cases = @(
        @{ Name = 'INPUT DEVICE to KEYBOARD, kept with OK'; Steps = "focus 2410; until left 8 state: page '[^']+' row 0 value KEYBOARD\s*$; focus 2430; step a=2402; at SYSTEM"; Toml = @{ acfa_keyboard_only = 'true' } }
        @{ Name = 'the game started again: Enter at PRESS START, then LOAD GAME, the save and its questions with the keys, to the mission menu'; Steps = 'restart keys'; Focus = '02BC' }
        @{ Name = 'the pad is still ignored after the restart'; Steps = 'wait 1000; pad:s,wait:0.5,d,wait:1'; NoLogRx = $anything; Focus = '02BC' }
        @{ Name = 'the Right arrow goes to ACSIS'; Steps = 'step right=02C6'; Focus = '02C6' }
    )
}
@{
    Input = 'Keyboard'; Name = 'KEYBOARD: the letter keys in the menus'; New = $true
    Enter = 'keyson; goto MISSION; focus 02BC'; EnterFocus = '02BC'
    Cases = @(
        @{ Name = 'mission menu: D goes right to the side buttons'; Steps = 'wait 500; kb:d,wait:0.6'; Focus = '02C6' }
        @{ Name = 'mission menu: S goes down to SYSTEM, W back up to ACSIS'; Steps = 'kb:s,wait:0.6,w,wait:0.6'; LogRx = 'focus 02C8'; Focus = '02C6' }
        @{ Name = 'mission menu: A goes left to the missions'; Steps = 'kb:a,wait:0.6'; Focus = '02BC'; After = 'kb:d,wait:0.6'; AfterFocus = '02C6' }
        @{ Name = 'mission menu: Esc is START (it opens the game''s window), Enter closes it'; Steps = 'kb:esc,wait:1; kb:enter,wait:1'; LogRx = (InOrder (PadIs '0010'), 'state: opened dialog', 'focus 0000', (PadIs '1000')); Focus = '02C6' }
        @{ Name = 'mission menu: Tab is BACK'; Steps = 'kb:tab,wait:1'; LogRx = (PadIs '0020'); Focus = '02C6' }
        @{ Name = 'Enter opens ACSIS'; Steps = 'kb:enter,wait:2.5'; Focus = '0384' }
        @{ Name = 'ASSEMBLE: Enter opens it'; Steps = 'wait 1000; kb:enter,wait:3'; LogRx = 'state: grid 0000 selected \d+,\d+' }
        @{ Name = 'ASSEMBLE: S goes down a part, W back up'; Steps = 'kb:s,wait:0.8,w,wait:0.8'; LogRx = '(?s)state: grid 0000 selected \d+,\d+.*state: grid 0000 selected \d+,\d+' }
        @{ Name = 'ASSEMBLE: D goes to the next kind of part, A back'; Steps = 'kb:d,wait:1,a,wait:1'; LogRx = '(?s)state: grid 0000 selected \d+,\d+.*state: grid 0000 selected \d+,\d+' }
        @{ Name = 'ASSEMBLE: R leaves it'; Steps = 'kb:r,wait:2.5'; Focus = '0384' }
        @{ Name = 'SHOP > SELL: E (RB) and Q (LB) each move the list, as the pad''s do, and SELL is still up'; Steps = 'at ACSIS; usekeys; goto SELL; wait 1500; kb:e,wait:1,q,wait:1'; LogRx = (InOrder (PadIs '0200'), 'grid 0000 selected', (PadIs '0100'), 'grid 0000 selected'); Focus = '0000' }
        @{ Name = 'PAINT: Backspace asks whether to apply (YES first)'; Steps = 'goto PAINT; wait 500; kb:backspace,wait:1.5'; Focus = '0006' }
        @{ Name = 'the question: D goes to NO, A back to YES'; Steps = 'kb:d,wait:0.6,a,wait:0.6'; LogRx = 'focus 0007'; Focus = '0006' }
        @{ Name = 'the question: the Right arrow goes to NO, Enter takes it and leaves PAINT'; Steps = 'kb:right,wait:0.6,enter,wait:2'; LogRx = 'focus 0007'; Focus = '0387'; After = 'at ACSIS' }
    )
}

# KEY CONFIGURATION: every group with its rows and standard keys as the page shows them. Last: the key the test gives the row.
$keyGroups = @(
    @{ N = 'MOVE'; R = @(
        ,@('LEFT STICK UP', 'W', 'g')
        ,@('LEFT STICK DOWN', 'S', 'h')
        ,@('LEFT STICK LEFT', 'A', 'j')
        ,@('LEFT STICK RIGHT', 'D', 'k')
        ,@('LEFT STICK PRESS', 'F', 'l')) }
    @{ N = 'CAMERA'; R = @(
        ,@('RIGHT STICK UP', 'UP', 'z')
        ,@('RIGHT STICK DOWN', 'DOWN', 'n')
        ,@('RIGHT STICK LEFT', 'LEFT', 'm')
        ,@('RIGHT STICK RIGHT', 'RIGHT', 'b')
        ,@('RIGHT STICK PRESS', 'V / MMB', 't')) }
    @{ N = 'BUTTONS'; R = @(
        ,@('A BUTTON', 'RMB / ENTER', 'y')
        ,@('B BUTTON', 'R / BKSP', 'u')
        ,@('X BUTTON', 'LMB', 'i')
        ,@('Y BUTTON', 'X', 'o')) }
    @{ N = 'TRIGGERS'; R = @(
        ,@('LEFT TRIGGER', 'SPACE', '1')
        ,@('RIGHT TRIGGER', 'C', '2')
        ,@('LEFT BUMPER', 'Q', '3')
        ,@('RIGHT BUMPER', 'E', '4')) }
    @{ N = 'D-PAD'; R = @(
        ,@('D-PAD UP', 'UP', '5')
        ,@('D-PAD DOWN', 'DOWN', '6')
        ,@('D-PAD LEFT', 'LEFT', '7')
        ,@('D-PAD RIGHT', 'RIGHT', '8')) }
    @{ N = 'START'; R = @(
        ,@('START', 'ESC / P', '9')
        ,@('BACK', 'TAB', '0')) }
)
function KeysShow([string]$group, [string]$row, [string]$value) { "page 'KEY CONFIGURATION' shows: KEY GROUP = $([regex]::Escape($group)); ([^\n]*; )?$([regex]::Escape($row)) = $([regex]::Escape($value));" }
function StandardKeys($g) { [regex]::Escape("page 'KEY CONFIGURATION' shows: KEY GROUP = $($g.N); $((@($g.R | ForEach-Object { "$($_[0]) = $($_[1])" })) -join '; ');") }
$toKeys = 'keyson; usekeys; goto KEYBOARD / MOUSE; focus 2415; step a=2410; wait 500'
@{
    Input = 'Keyboard'; Name = 'KEY CONFIGURATION: the groups and their keys'; New = $true
    Enter = $toKeys; EnterFocus = '2410'
    Cases = @(
        @{ Name = 'Backspace goes back to KEYBOARD / MOUSE (nothing changed: no question)'; Steps = 'kb:backspace,wait:1.5'; LogRx = "page 'KEYBOARD / MOUSE' shown again"; NoLogRx = 'focus 000[12]' }
        @{ Name = 'it opens on KEY GROUP, with MOVE and its standard keys'; Steps = 'focus 2415; kb:enter,wait:1.5'; LogRx = (StandardKeys $keyGroups[0]); Focus = '2410' }
        foreach ($i in 1..5) { @{ Name = "the Right arrow shows $($keyGroups[$i].N) with its standard keys"; Steps = 'kb:right,wait:0.7'; LogRx = (StandardKeys $keyGroups[$i]); Focus = '2410' } }
        @{ Name = 'the Right arrow on the last group goes round to the first (MOVE)'; Steps = 'kb:right,wait:0.7'; LogRx = (StandardKeys $keyGroups[0]) }
        @{ Name = 'the Left arrow on the first group goes round to the last (START)'; Steps = 'kb:left,wait:0.7'; LogRx = (StandardKeys $keyGroups[5]) }
        @{ Name = 'START has two rows: S goes down them, then to OK'; Steps = 'kb:s,wait:0.6,s,wait:0.6,s,wait:0.6'; LogRx = (InOrder 'focus 2411', 'focus 2412', 'focus 2430'); Focus = '2430' }
        @{ Name = 'D on OK goes to DEFAULT, A back'; Steps = 'kb:d,wait:0.6,a,wait:0.6'; LogRx = 'focus 2431'; Focus = '2430' }
        @{ Name = 'W on OK goes up to the last row'; Steps = 'kb:w,wait:0.6'; Focus = '2412' }
        @{ Name = 'A and D change the group too (START, D-PAD, START)'; Steps = 'kbto:w,2410; kb:a,wait:0.7,d,wait:0.7'; LogRx = (InOrder (StandardKeys $keyGroups[4]), (StandardKeys $keyGroups[5])) }
        @{ Name = 'MOVE: S goes down its five rows'; Steps = 'kb:right,wait:0.7; kb:s,wait:0.5,s,wait:0.5,s,wait:0.5,s,wait:0.5,s,wait:0.6'; Focus = '2415' }
    )
    Leave = 'kb:backspace,wait:1.5; kb:backspace,wait:1.5; at SYSTEM'; LeaveFocus = '2402'
}
@{
    Input = 'Keyboard'; Name = 'KEY CONFIGURATION: a key changed'; New = $true
    Enter = "$toKeys; kbto:s,2411"; EnterFocus = '2411'
    Cases = @(
        @{ Name = 'Enter on a row asks for a key'; Steps = 'kb:enter,wait:0.8'; LogRx = (KeysShow 'MOVE' 'LEFT STICK UP' 'PRESS A KEY'); Focus = '2411' }
        @{ Name = 'Esc cancels it: the key is as it was, and the page stays'; Steps = 'kb:esc,wait:1'; LogRx = (StandardKeys $keyGroups[0]); Focus = '2411' }
        @{ Name = 'Shift alone is no key: it goes on waiting'; Steps = 'kb:enter,wait:0.8,shift,wait:1'; LogRx = (KeysShow 'MOVE' 'LEFT STICK UP' 'PRESS A KEY'); NoLogRx = "PRESS A KEY;(?s).*page 'KEY CONFIGURATION' shows" }
        @{ Name = 'Shift and a key together are a key (SHIFT+UP)'; Steps = 'kb:shift+up,wait:1'; LogRx = (KeysShow 'MOVE' 'LEFT STICK UP' 'SHIFT+UP'); Focus = '2411' }
        @{ Name = 'a key the menu itself uses is taken as the new key (S), and does not move the highlight'; Steps = 'kb:enter,wait:0.8,s,wait:1'; LogRx = (KeysShow 'MOVE' 'LEFT STICK UP' 'S'); NoLogRx = 'focus 2412'; Focus = '2411' }
        @{ Name = 'Backspace is taken as the new key, and does not leave the page'; Steps = 'kb:enter,wait:0.8,backspace,wait:1.2'; LogRx = (KeysShow 'MOVE' 'LEFT STICK UP' 'BKSP'); NoLogRx = 'focus (000[12]|2402)'; Focus = '2411' }
        @{ Name = 'Enter is taken as the new key, and does not ask again'; Steps = 'kb:enter,wait:0.8,enter,wait:1.2'; LogRx = (KeysShow 'MOVE' 'LEFT STICK UP' 'ENTER'); NoLogRx = 'ENTER;(?s).*PRESS A KEY' }
        @{ Name = 'leaving with a changed key asks first; OK drops the change'; Steps = 'kb:backspace,wait:1.5; kbto:a,0001; kb:enter,wait:1.5'; LogRx = "page 'KEY CONFIGURATION': left without keeping changes" }
        @{ Name = 'the key is as it was when the page is opened again'; Steps = 'focus 2415; kb:enter,wait:1.5'; LogRx = (StandardKeys $keyGroups[0]); Focus = '2410' }
    )
    Leave = 'kb:backspace,wait:1.5; kb:backspace,wait:1.5; at SYSTEM'; LeaveFocus = '2402'
}
@{
    # every key row of every group gets a key of its own, then DEFAULT puts all of them back
    Input = 'Keyboard'; Name = 'KEY CONFIGURATION: every key changed, and DEFAULT'; New = $true; NextFresh = $true
    Enter = $toKeys; EnterFocus = '2410'
    Cases = @(
        foreach ($gi in 0..5) {
            $kg = $keyGroups[$gi]
            for ($n = 0; $n -lt $kg.R.Count; $n++) {
                $row = $kg.R[$n]; $id = '{0:X}' -f (0x2411 + $n); $new = $row[2].ToUpper()
                $go = if ($n -eq 0 -and $gi -gt 0) { 'kbto:w,2410; kb:right,wait:0.7; ' } else { '' }
                @{ Name = "$($kg.N): $($row[0]) = $new"; Steps = "${go}kbto:s,$id; kb:enter,wait:0.6,$($row[2]),wait:0.8"; LogRx = @((KeysShow $kg.N $row[0] 'PRESS A KEY'), (KeysShow $kg.N $row[0] $new)); Focus = $id }
            }
        }
        @{ Name = 'DEFAULT puts the standard keys back (START shown)'; Steps = 'kbto:s,2430; kb:d,wait:0.6,enter,wait:1.2'; LogRx = (StandardKeys $keyGroups[5]) }
        @{ Name = 'and every key of the other groups'; Steps = 'kbto:w,2410; ' + ((@('kb:right,wait:0.7') * 5) -join '; '); LogRx = @(0..4 | ForEach-Object { StandardKeys $keyGroups[$_] }) }
    )
}
@{
    Input = 'Keyboard'; Name = 'KEY CONFIGURATION: keys kept, and used'; New = $true
    Fresh = $true; NextFresh = $true
    Enter = $toKeys; EnterFocus = '2410'
    Cases = @(
        @{ Name = 'LEFT BUMPER changed to Z and kept with OK (written to the settings)'; Steps = 'kb:right,wait:0.7,right,wait:0.7,right,wait:0.7; kbto:s,2413; kb:enter,wait:0.8,z,wait:1; kbto:s,2430; kb:enter,wait:1.5'
           LogRx = @((KeysShow 'TRIGGERS' 'LEFT BUMPER' 'Z'), "page 'KEY CONFIGURATION': settings kept and saved"); Toml = @{ keybind_left_shoulder = '"Z"'; keybind_right_shoulder = '"E"' } }
        @{ Name = 'Z is LB now'; Steps = 'kb:z,wait:0.8'; LogRx = (PadIs '0100') }
        @{ Name = 'Q is nothing now'; Steps = 'kb:q,wait:0.8'; NoLogRx = 'pad 1:' }
        @{ Name = 'MOUSE LOOK on: the right stick''s directions show MOUSE, and ask for no key'; Steps = 'focus 2411; step right; focus 2415; kb:enter,wait:1.5,right,wait:0.7; kbto:s,2411; kb:enter,wait:1'
           LogRx = [regex]::Escape("KEY GROUP = CAMERA; RIGHT STICK UP = MOUSE; RIGHT STICK DOWN = MOUSE; RIGHT STICK LEFT = MOUSE; RIGHT STICK RIGHT = MOUSE; RIGHT STICK PRESS = V / MMB;"); NoLogRx = 'PRESS A KEY' }
        @{ Name = 'back on KEYBOARD / MOUSE, MOUSE LOOK off again and kept with OK'; Steps = 'kb:backspace,wait:1.5; focus 2411; step right; focus 2430; step a=2402; at SYSTEM'; LogRx = (RowIs 1 'OFF'); Toml = @{ acfa_mouse_look = 'false'; mnk_mode = 'true' } }
        @{ Name = 'the game is closed and started again (a planned restart)'; Steps = 'restart'; Focus = '02BC' }
        @{ Name = 'after the restart Z is still LB, and Q nothing'; Steps = 'wait 1000; kb:z,wait:0.8; kb:q,wait:0.8'; LogRx = (PadIs '0100'); NoLogRx = '(?s)buttons=0100.*buttons=0100' }
        @{ Name = 'the page shows it'; Steps = 'usekeys; goto KEYBOARD / MOUSE; focus 2415; step a=2410; wait 500; kb:right,wait:0.7,right,wait:0.7,right,wait:0.7'; LogRx = (KeysShow 'TRIGGERS' 'LEFT BUMPER' 'Z') }
        @{ Name = 'DEFAULT and OK: the standard key is kept again'; Steps = 'kbto:s,2430; kb:d,wait:0.6,enter,wait:1.2; kbto:a,2430; kb:enter,wait:1.5'; LogRx = (StandardKeys $keyGroups[3]); Toml = @{ keybind_left_shoulder = '"Q"' } }
        @{ Name = 'Q is LB again'; Steps = 'kb:q,wait:0.8'; LogRx = (PadIs '0100') }
    )
}
# Every value of every row of KEYBOARD / MOUSE, with the keys (nothing is kept: left with B and OK on its question)
$kmRows = @(
    ,@(0, '2410', 'INPUT DEVICE', @('KEY + CON', 'CONTROLLER', 'KEYBOARD'))
    ,@(1, '2411', 'MOUSE LOOK', @('OFF', 'ON'))
    ,@(2, '2412', 'MOUSE SPEED', @('12X', '16X', '24X', '32X', '45X', '60X', 'MAX', '1X', '2X', '4X', '6X', '8X'))
    ,@(3, '2413', 'VERTICAL SPEED', @('1X', '1.25X', '1.5X', '2X', '3X', '0.5X', '0.75X'))
    ,@(4, '2414', 'DEAD ZONE FIX', @('MEDIUM', 'HIGH', 'OFF', 'LOW'))
)
@{
    Input = 'Keyboard'; Name = 'KEYBOARD / MOUSE: every value with the keys'; New = $true
    Enter = 'keyson; usekeys; goto KEYBOARD / MOUSE'; EnterFocus = '2410'
    Cases = @(
        foreach ($r in $kmRows) {
            $v = @($r[3]); $round = @($v[1..($v.Count - 1)]) + $v[0]
            @{ Name = "$($r[2]): D goes through all its values and round"; Steps = "kbto:s,$($r[1]); " + ((@('kb:d,wait:0.5') * $v.Count) -join '; '); LogRx = (InOrder @($round | ForEach-Object { "row $($r[0]) value $([regex]::Escape($_))\s" })); Focus = $r[1] }
            @{ Name = "$($r[2]): A goes back one"; Steps = 'kb:a,wait:0.6'; LogRx = (RowIs $r[0] $v[-1]); Focus = $r[1]; After = 'kb:d,wait:0.6' }
        }
    )
    Leave = 'usekeys; goto SYSTEM'; LeaveFocus = '2402'
}
# Voice chat is off until the player turns it on, OK keeps the choice, and DEFAULT turns it off again
@{
    Input = 'Pad'; Name = 'VOICE CHAT on NETWORK: off at first, kept by OK, off again by DEFAULT'; New = $true
    Enter = 'goto SYSTEM; goto NETWORK; focus 2413'; EnterFocus = '2413'
    Cases = @(
        @{ Name = 'it is OFF, and the button is BACK'; Steps = 'step right; step left'; LogRx = "page 'NETWORK' shows: .*VOICE CHAT = OFF; TALK BUTTON = BACK;"; Focus = '2413' }
        @{ Name = 'PUSH TO TALK with D-PAD UP, and OK keeps both'; Steps = 'step left; focus 2414; step right; focus 2430; pad:space,wait:2; at SYSTEM'; LogRx = '\[acfa\] voice: set to PUSH TO TALK, talk with D-PAD UP'; Focus = '2403' }
        @{ Name = 'the page shows them again'; Steps = 'goto NETWORK'; LogRx = "page 'NETWORK' shows: .*VOICE CHAT = PUSH TO TALK; TALK BUTTON = D-PAD UP;"; Focus = '2410' }
        @{ Name = 'DEFAULT and OK: voice chat is OFF'; Steps = 'focus 2430; step right=2431; pad:space,wait:1; step left=2430; pad:space,wait:2; at SYSTEM'; LogRx = '\[acfa\] voice: set to OFF, talk with BACK'; Focus = '2403' }
    )
}
# The PC keyboard types: HOST ADDRESS on NETWORK, the pilot's name, the ONLINE forms (no match is made or searched)
$erase = (@('kb:backspace') * 26) -join '; '
function AddressIs([string]$text) { [regex]::Escape("HOST ADDRESS = $text;") }
@{
    Input = 'Keyboard'; Name = 'KEYBOARD: typing HOST ADDRESS on NETWORK'; New = $true
    Enter = 'keyson; usekeys; goto NETWORK; focus 2411'; EnterFocus = '2411'
    Cases = @(
        @{ Name = 'Enter starts the entry'; Steps = 'kb:enter,wait:0.8'; LogRx = (AddressIs '_') }
        @{ Name = 'letters, digits, dot and dash are typed as they are, also the keys that are pad buttons'; Steps = 'kb:a,wait:0.2,s,wait:0.2,w,wait:0.2,x,wait:0.2,period,wait:0.2,1,wait:0.2,-,wait:0.2,q,wait:0.5'; LogRx = (AddressIs 'aswx.1-q_'); Focus = '2411' }
        @{ Name = 'Backspace takes the last character away, and does not leave the page'; Steps = 'kb:backspace,wait:0.6'; LogRx = (AddressIs 'aswx.1-_'); Focus = '2411' }
        @{ Name = 'Esc leaves the entry as it was (NONE)'; Steps = 'kb:esc,wait:0.8'; LogRx = (AddressIs 'NONE'); Focus = '2411' }
        @{ Name = 'Enter keeps what is typed'; Steps = 'kb:enter,wait:0.8,1,wait:0.2,0,wait:0.2,period,wait:0.2,2,wait:0.3,enter,wait:0.8'; LogRx = (AddressIs '10.2'); NoLogRx = '10\.2;(?s).*10\.2_'; Focus = '2411' }
        @{ Name = 'leaving asks first (OK drops the change)'; Steps = 'kb:backspace,wait:1.5; kbto:a,0001; kb:enter,wait:1.5; at SYSTEM'; LogRx = "page 'NETWORK': left without keeping changes"; Focus = '2403' }
    )
}
@{
    Input = 'Keyboard'; Name = 'KEYBOARD: typing a pilot name'; New = $true
    Fresh = $true
    Enter = 'keyson; usekeys; goto OPTION; focus 2396'; EnterFocus = '2396'
    Cases = @(
        @{ Name = 'PILOT NAME ENTRY: Enter opens the on-screen keyboard'; Steps = 'kb:enter,wait:1.5'; LogRx = "overlay: keyboard, key \S+, text '" }
        @{ Name = 'Backspace empties the name'; Steps = $erase; LogRx = "overlay: keyboard, key \S+, text ''" }
        @{ Name = 'letters are typed as they are, a capital with Shift, also the keys that are pad buttons'; Steps = 'kb:type:Raven7xqe,wait:0.8'; LogRx = "overlay: keyboard, key \S+, text 'Raven7xqe'"; NoLogRx = 'overlay: closed' }
        @{ Name = 'Esc closes it and keeps nothing'; Steps = 'kb:esc,wait:1.5'; LogRx = 'overlay: closed \(cancelled\)'; Focus = '2396' }
        @{ Name = 'opened again the name is the old one'; Steps = 'kb:enter,wait:1.5'; LogRx = "overlay: keyboard, key \S+, text '"; NoLogRx = 'Raven7xqe' }
        @{ Name = 'a name typed and kept with Enter'; Steps = "$erase; kb:type:Keys1,wait:0.5; kb:enter,wait:1.5"; LogRx = @("text 'Keys1'", 'overlay: closed \(accepted\)') }
        @{ Name = 'opened again it is the new name'; Steps = 'kbto:s,2396; kb:enter,wait:1.5'; LogRx = "overlay: keyboard, key \S+, text 'Keys1'"; After = 'kb:esc,wait:1.5'; AfterFocus = '2396' }
    )
}
@{
    Input = 'Keyboard'; Name = 'KEYBOARD: the title menu and the ONLINE forms'; New = $true; NextFresh = $true
    Enter = 'keyson; usekeys; goto SYSTEM'
    Cases = @(
        @{ Name = 'QUIT TO TITLE asks'; Steps = 'focus 232E; step a=0002'; Focus = '0002' }
        @{ Name = 'OK goes to the title, Esc (START) at PRESS START brings up its menu'; Steps = 'step left=0001; kb:enter,wait:9; kb:esc,wait:3'; Focus = '01F4' }
        @{ Name = 'S goes down to MULTIPLAYER'; Steps = 'kbto:s,01F6'; Focus = '01F6' }
        @{ Name = 'MULTIPLAYER asks whether to load the game, NO goes to MULTI'; Steps = 'step a=0006; step right=0007; step a=1B58'; Focus = '1B58' }
        @{ Name = 'ONLINE, PLAYER MATCH lists QUICK / CUSTOM / CREATE MATCH'; Steps = 'step a=1B6C; step down=1B6D; step a=1B7A'; LogRx = 'online: on'; Focus = '1B7A' }
        @{ Name = 'CREATE MATCH brings up the host form'; Steps = 'step down=1B76; step down=1B77; kb:enter,wait:3.5'; LogRx = "overlay: host form, row \d col \d, server '[^']*', port \d+" }
        @{ Name = 'host form: it opens on HOST; the Up arrow goes up one row, to PORT'; Steps = 'kb:up,wait:0.8'; LogRx = 'overlay: host form, row 1 '; NoLogRx = 'overlay: host form, row 0 ' }
        @{ Name = 'host form: S goes down one row, W up one'; Steps = 'kb:s,wait:0.6,w,wait:0.6'; LogRx = (InOrder 'overlay: host form, row 2 ', 'overlay: host form, row 1 '); NoLogRx = 'overlay: host form, row 0 ' }
        @{ Name = 'host form: the pad still moves in it (up, to SERVER)'; Steps = 'pad:w,wait:0.8'; LogRx = 'overlay: host form, row 0 ' }
        @{ Name = 'host form: Enter on SERVER opens the keyboard'; Steps = 'kb:enter,wait:1.5'; LogRx = 'overlay: host form, editing SERVER on the keyboard' }
        @{ Name = 'Backspace empties the entry, a character at a time'; Steps = "kb:type:abc; $erase"; LogRx = "editing SERVER on the keyboard, key \S+, text ''"; NoLogRx = 'overlay: (host form, row|closed)' }
        @{ Name = 'letters, digits, dot and dash are typed as they are'; Steps = 'kb:type:test-1.example,wait:0.8'; LogRx = "editing SERVER on the keyboard, key \S+, text 'test-1\.example'" }
        @{ Name = 'the keys that are pad buttons are only typed (R, X, Q, E, W, A, S, D)'; Steps = 'kb:type:rxqewasd,wait:0.8'; LogRx = "text 'test-1\.examplerxqewasd'"; NoLogRx = 'overlay: (host form, row|closed)' }
        @{ Name = 'a capital with Shift'; Steps = 'kb:type:Ab,wait:0.8'; LogRx = "text 'test-1\.examplerxqewasdAb'" }
        @{ Name = 'Esc closes the keyboard and leaves the entry as it was'; Steps = 'kb:esc,wait:1.2'; LogRx = 'overlay: host form, row 0 col 0, server '; NoLogRx = "overlay: (closed|host form, row 0 col 0, server '[^']*example)" }
        @{ Name = 'Enter keeps what is typed'; Steps = "kb:enter,wait:1.2; $erase; kb:type:abc.example,wait:0.5; kb:enter,wait:1.2"; LogRx = "overlay: host form, row 0 col 0, server 'abc\.example'" }
        @{ Name = 'the keyboard and the pad type in the same entry'; Steps = 'kb:enter,wait:1.2; kb:type:q,wait:0.6; padkey:a; pad:space,wait:0.8'; LogRx = "editing SERVER on the keyboard, key a, text 'abc\.exampleqa'" }
        @{ Name = 'the pad''s B closes the on-screen keyboard and drops that'; Steps = 'pad:backspace,wait:1.2'; LogRx = "overlay: host form, row 0 col 0, server 'abc\.example'" }
        @{ Name = 'the Down arrow goes down one row, to PORT'; Steps = 'kb:down,wait:0.8'; LogRx = 'overlay: host form, row 1 '; NoLogRx = 'overlay: host form, row 2 ' }
        @{ Name = 'PORT: Enter opens the numpad; only digits are taken'; Steps = 'kb:enter,wait:1.2; ' + ((@('kb:backspace') * 5) -join '; ') + '; kb:type:5x0.04,wait:0.8'; LogRx = "editing PORT on the numpad, key \S+, text '5004'" }
        @{ Name = 'PORT: Enter keeps it'; Steps = 'kb:enter,wait:1.2'; LogRx = "overlay: host form, row 1 col 0, server 'abc\.example', port 5004" }
        @{ Name = 'Down and the Right arrow go to CANCEL, Enter closes the form'; Steps = 'kb:down,wait:0.6,right,wait:0.6,enter,wait:1.5'; LogRx = @('overlay: host form, row 2 col 1', 'overlay: closed \(cancelled\)') }
        @{ Name = 'the host form again: Esc closes it, and does not host'; Steps = 'kb:enter,wait:3; kb:esc,wait:1.5'; LogRx = @('overlay: host form, row', 'overlay: closed \(cancelled\)'); NoLogRx = 'overlay: closed \(accepted\)'; Focus = '1B77' }
        @{ Name = 'the connect form (CUSTOM MATCH): Backspace closes it, and the page stays'; Steps = 'step up=1B76; kb:enter,wait:3; kb:backspace,wait:1.5'; LogRx = @('overlay: connect form, row', 'overlay: closed \(cancelled\)'); Focus = '1B76' }
        @{ Name = 'the connect form: Esc closes it'; Steps = 'kb:enter,wait:3; kb:esc,wait:1.5'; LogRx = @('overlay: connect form, row', 'overlay: closed \(cancelled\)') }
        @{ Name = 'the connect form opened six times: the Enter that opens it never presses CONNECT too'; Steps = ((@('kb:enter,wait:1.8,esc,wait:1.2') * 6) -join '; '); LogRx = (InOrder (@('overlay: connect form, row') * 6)); NoLogRx = "(error '[^']|overlay: closed \(accepted\))"; Focus = '1B76' }
        # (2026-12-18: the game crashed here once, on a press while a menu was closing)
        @{ Name = 'out of the menus as fast as the keys go (Backspace, twelve times), and the game still runs'; Steps = ((@('kb:backspace') * 12) -join '; ') + '; wait 3000; kb:esc,wait:2'; NoLogRx = 'crash:|access violation' }
    )
}
# Every key of the standard layout in a mission, with INPUT DEVICE on KEY + CON: what each gives the game ("pad 1: ...").
$missionKeys = @(
    ,@('W', 'w', '0000', 'lt=0 rt=0 l=0,1 r=0,0', 'left stick up')
    ,@('S', 's', '0000', 'lt=0 rt=0 l=0,-1 r=0,0', 'left stick down')
    ,@('A', 'a', '0000', 'lt=0 rt=0 l=-1,0 r=0,0', 'left stick left')
    ,@('D', 'd', '0000', 'lt=0 rt=0 l=1,0 r=0,0', 'left stick right')
    ,@('F', 'f', '0040', '', 'left stick press')
    ,@('V', 'v', '0080', '', 'right stick press')
    ,@('the middle button', 'mmb', '0080', '', 'right stick press')
    ,@('the Up arrow', 'up', '0001', 'lt=0 rt=0 l=0,0 r=0,1', 'D-pad and right stick up')
    ,@('the Down arrow', 'down', '0002', 'lt=0 rt=0 l=0,0 r=0,-1', 'D-pad and right stick down')
    ,@('the Left arrow', 'left', '0004', 'lt=0 rt=0 l=0,0 r=-1,0', 'D-pad and right stick left')
    ,@('the Right arrow', 'right', '0008', 'lt=0 rt=0 l=0,0 r=1,0', 'D-pad and right stick right')
    ,@('Enter', 'enter', '1000', '', 'A')
    ,@('the right button', 'rmb', '1000', '', 'A')
    ,@('R', 'r', '2000', '', 'B')
    ,@('Backspace', 'backspace', '2000', '', 'B')
    ,@('the left button', 'lmb', '4000', '', 'X')
    ,@('X', 'x', '8000', '', 'Y')
    ,@('Space', 'space', '0000', 'lt=1 rt=0 l=0,0 r=0,0', 'the left trigger')
    ,@('C', 'c', '0000', 'lt=0 rt=1 l=0,0 r=0,0', 'the right trigger')
    ,@('Q', 'q', '0100', '', 'LB')
    ,@('E', 'e', '0200', '', 'RB')
    ,@('Tab', 'tab', '0020', '', 'BACK')
)
@{
    Input = 'Keyboard'; Name = 'KEYBOARD: the mouse turns the view in a mission (MOUSE LOOK)'; New = $true; NextFresh = $true   # (the game is left in the mission)
    Enter = "keyson; usekeys; goto KEYBOARD / MOUSE; focus 2411; until right 3 state: page '[^']+' row 1 value ON\s*$; focus 2430; step a=2402; goto MISSION; focus 02BC"; EnterFocus = '02BC'
    Cases = @(
        @{ Name = 'the first mission starts'; Steps = 'step a; waitlog movie open: .*brf_; wait 1000; step a; waitlog focus 0001; wait 2500; step a; waitlog picture: gameplay; wait 3000'; LogRx = 'picture: gameplay' }
        @{ Name = 'the mouse moved to the right is the right stick to the right, and back in the middle when it stops'; Steps = 'look 12,0'; LogRx = (InOrder (PadIs '0000' 'lt=0 rt=0 l=0,0 r=1,0'), (PadIs '0000')) }
        @{ Name = 'to the left'; Steps = 'look -12,0'; LogRx = (InOrder (PadIs '0000' 'lt=0 rt=0 l=0,0 r=-1,0'), (PadIs '0000')) }
        @{ Name = 'down'; Steps = 'look 0,12'; LogRx = (InOrder (PadIs '0000' 'lt=0 rt=0 l=0,0 r=0,-1'), (PadIs '0000')) }
        @{ Name = 'up'; Steps = 'look 0,-12'; LogRx = (InOrder (PadIs '0000' 'lt=0 rt=0 l=0,0 r=0,1'), (PadIs '0000')) }
    )
}
@{
    Input = 'Keyboard'; Name = 'KEYBOARD: every standard key in a mission'; New = $true; NextFresh = $true   # (the game is left in the mission)
    Enter = 'keyson; usekeys; goto MISSION; focus 02BC'; EnterFocus = '02BC'
    Cases = @(
        @{ Name = 'Enter on the first mission plays its briefing'; Steps = 'step a'; LogRx = 'movie open: .*brf_' }
        @{ Name = 'Enter skips the briefing, and Enter on its last screen starts the mission'; Steps = 'step a; waitlog focus 0001; wait 2500; step a; waitlog picture: gameplay'; LogRx = 'picture: gameplay' }
        # (the pauses come first: the mission goes on while the keys are tried, and can end)
        @{ Name = 'Esc asks to leave the mission (CANCEL first)'; Steps = 'wait 3000; step start=0002'; LogRx = (PadIs '0010'); Focus = '0002' }
        @{ Name = 'Enter on CANCEL goes on with the mission'; Steps = 'kb:enter,wait:1.5'; LogRx = '(?s)buttons=1000.*dialog 00000000 focus 0000'; NotFocus = '0002' }
        @{ Name = 'P asks too, Backspace goes on with the mission'; Steps = 'kb:p,wait:1.5,backspace,wait:1.5'; LogRx = (InOrder (PadIs '0010'), 'focus 0002', (PadIs '2000')); NotFocus = '0002' }
        foreach ($mk in $missionKeys) {
            $want = if ($mk[3]) { PadIs $mk[2] $mk[3] } else { PadIs $mk[2] }
            @{ Name = "$($mk[0]) is $($mk[4])"; Steps = "kb:$($mk[1]),wait:0.4"; LogRx = (InOrder $want, (PadIs '0000')) }
        }
        @{ Name = 'W and Space together: the left stick up with the left trigger'; Steps = 'kb:w+space,wait:0.8'; LogRx = (PadIs '0000' 'lt=1 rt=0 l=0,1 r=0,0') }
    )
}

# --- the mouse alone: every value of every setting, and what is done for real ------------------------------------------------
# A row's right arrow, once for each value it has: as many values, none of them twice (so it went through all of them), and the last is the one it
# began with, so a page is left as it was found and closes without a question. $Rx: the row's log line, up to the value.
function AllValues([string]$Rx, [int]$Count) {
    $seen = @(for ($i = 1; $i -le $Count; $i++) { "$Rx $(-join (1..$i | Where-Object { $_ -lt $i } | ForEach-Object { "(?!\$_\s*[\r\n])" }))(\S[^\r\n]*?)\s*[\r\n]" })
    '(?s)' + ($seen -join '.*?')
}
function Clicks([int]$X, [int]$Y, [int]$Count, [int]$Wait = 700) { (@("click $X,$Y $Wait") * $Count) -join '; ' }
function ValueCases($Rows, [int]$Right = $rightArrow) { @($Rows | ForEach-Object { @{ Name = "$($_[0]): its right arrow goes through all its $($_[3]) values and round"; Steps = (Clicks $Right $_[2] $_[3]); LogRx = (AllValues $_[1] $_[3]) } }) }
@{
    Input = 'Mouse'; Name = 'VIDEO OPTIONS: every value with clicks'; New = $true; Fresh = $true   # (without DISPLAY MODE and RESOLUTION: see "The mouse's other tests" above)
    Enter = "$toSystem; click 250,368 2500; hover 640,690 500"
    Leave = 'hover 640,690 300; right 3000; right 4000'; LeaveFocus = '02C8'
    Cases = @(ValueCases @(@('ASPECT RATIO', 'row 2 value', 211, 2), @('FIELD OF VIEW', 'row 3 value', 252, 5), @('RENDER SCALE', 'row 4 value', 293, 4), @('ANTI-ALIASING', 'row 5 value', 334, 3),
                           @('TEXTURE FILTERING', 'row 6 value', 375, 6), @('VSYNC', 'row 7 value', 416, 2), @('VARIABLE REFRESH', 'row 9 value', 498, 2), @('PERFORMANCE OVERLAY', 'row 10 value', 539, 4))) + @(
        @{ Name = 'FRAME RATE: right arrow, then left arrow (back to where it was)'; Steps = "click $rightArrow,457 900; click $leftArrow,457 900"; LogRx = (ArrowPair '2418' 'row 8 value') }
        @{ Name = 'every row is as it was: a right click closes the page without a question'; Steps = 'hover 640,690 300; right 3000'; Focus = '2401'; NoLogRx = 'focus 000[12]\s*$'; After = 'click 250,368 2500' }
    )
}
@{
    Input = 'Mouse'; Name = 'KEYBOARD / MOUSE: every value with clicks'; New = $true
    Enter = "$toSystem; click 250,415 2500; hover 640,690 500"
    Leave = 'hover 640,690 300; right 3000; right 4000'; LeaveFocus = '02C8'
    Cases = @(ValueCases @($kmRows | ForEach-Object { ,@($_[2], "row $($_[0]) value", (129 + 41 * $_[0]), $_[3].Count) }))
}
@{
    Input = 'Mouse'; Name = 'KEY CONFIGURATION with clicks'; New = $true
    Enter = "$toSystem; click 250,415 2500; click 200,334 2500"; EnterFocus = '2410'
    Leave = 'hover 640,690 300; right 3000; right 3000; right 4000'; LeaveFocus = '02C8'
    Cases = @(
        @{ Name = 'KEY GROUP: its right arrow goes through all six groups and round, each with its keys'; Steps = (Clicks $rightArrow 129 6); LogRx = (InOrder @(@($keyGroups[1..5]) + $keyGroups[0] | ForEach-Object { StandardKeys $_ })) }
        @{ Name = 'KEY GROUP: its left arrow goes back one'; Steps = "click $leftArrow,129 700"; LogRx = (StandardKeys $keyGroups[5]); After = "click $rightArrow,129 700" }
        @{ Name = 'MOVE: every key under the pointer'; Steps = 'hover 200,170 500; hover 200,211 500; hover 200,252 500; hover 200,293 500; hover 200,334 500'; LogRx = '(?s)focus 2411.*focus 2412.*focus 2413.*focus 2414.*focus 2415' }
        @{ Name = 'a click on LEFT STICK UP asks for its key'; Steps = 'click 200,170 900'; LogRx = 'LEFT STICK UP = PRESS A KEY; LEFT STICK DOWN = S;' }
        @{ Name = 'a click on another one asks for that one''s instead'; Steps = 'click 200,211 900'; LogRx = 'LEFT STICK UP = W; LEFT STICK DOWN = PRESS A KEY;' }
        @{ Name = 'a click on KEY GROUP''s arrow stops the asking, and no key has changed'; Steps = "click $rightArrow,129 700; click $leftArrow,129 700"; LogRx = (InOrder (StandardKeys $keyGroups[1]), (StandardKeys $keyGroups[0])); NoLogRx = 'keys: keybind' }
        @{ Name = 'a click on OK keeps the keys'; Steps = 'click 175,607 2500'; LogRx = "page 'KEY CONFIGURATION': settings kept and saved"; After = 'click 200,334 2500' }
    )
}
@{
    Input = 'Mouse'; Name = 'NETWORK: every value with clicks'; New = $true
    Enter = "$toSystem; click 250,462 2500; hover 640,690 500"
    Leave = 'hover 640,690 300; right 3000; right 4000'; LeaveFocus = '02C8'
    Cases = @(ValueCases @(@('FIND MATCHES', 'row 0 value', 129, 2), @('VOICE CHAT', 'row 3 value', 252, 3), @('TALK BUTTON', 'row 4 value', 293, 9)))
}
@{
    Input = 'Mouse'; Name = 'OPTION: every value with clicks'; New = $true
    Enter = "$toAcsis; click 200,462 7000"
    Leave = 'hover 640,695 300; right 5000; right 5000'; LeaveFocus = '02C6'
    Cases = @(@{ Name = 'COCKPIT opens'; Steps = 'click 200,241 6000'; Focus = '23A0' }) + (ValueCases @(@('COCKPIT COLOR', 'selector 23A0 value', 133, 22), @('RADAR TYPE', 'selector 23A1 value', 181, 2)) 791) + @(
        @{ Name = 'COCKPIT closes, and CONTROL OPTIONS opens'; Steps = 'hover 640,695 300; right 5000; click 200,295 6000'; Focus = '2333' }) + (ValueCases @(@('KEY TYPE', 'value 2333', 148, 3), @('AUTO SIGHTING', 'value 2334', 272, 2), @('AUTO BOOST', 'value 2335', 325, 2), @('AUTO PURGE', 'value 2336', 378, 2)) 791) + @(
        @{ Name = 'CONTROL OPTIONS closes, and REGULATIONS opens'; Steps = 'hover 640,695 300; right 5000; click 200,349 6000'; Focus = '23AA' }) + (ValueCases (,@('REGULATIONS', 'selector 23AA value', 148, 6)) 791) + @(
        @{ Name = 'REGULATIONS closes'; Steps = 'hover 640,695 300; right 5000'; Focus = '239A' })
}
@{
    Input = 'Mouse'; Name = 'ASSEMBLE: a part changed with clicks'; New = $true; Fresh = $true; NextFresh = $true
    Enter = "$toAcsis; click 200,133 8000; hover 640,690 500"
    Leave = 'hover 640,690 300; right 6000; right 5000'; LeaveFocus = '02C6'
    Cases = @(
        @{ Name = 'a click on the next part, and one more to take it'; Steps = 'click 140,461 1500; click 140,461 2500'; LogRx = '(?s)grid 0000 selected 0,63\s.*click on the selected part' }
        @{ Name = 'ASSEMBLE left with a right click and opened again is on the new part'; Steps = 'hover 640,690 300; right 6000; click 200,133 8000'; LogRx = '(?m)grid 0000 selected 0,63\s*$'; NoLogRx = '(?m)grid 0000 selected 0,62\s*$' }
    )
}
# ("TUNE's bar was at n": the value the game has when the bar is clicked. The test AC has no memory left, so a full bar is taken: ACQUISITION's first)
$tuneBar = 'click 305,155 1500; click 442,276 1500'
@{
    Input = 'Mouse'; Name = 'TUNE: a value kept with clicks'; New = $true; Fresh = $true; NextFresh = $true
    Enter = "$toAcsis; click 200,180 8000; hover 640,690 500"
    Leave = 'hover 640,690 300; right 6000; right 5000; right 5000'; LeaveFocus = '02C6'
    Cases = @(
        @{ Name = 'a click in the middle of the bar tunes to there, and one further right goes on from it'; Steps = "$tuneBar; click 460,276 1500"; LogRx = "(?s)TUNE's bar was at 50, asked to 25\s.*TUNE's bar was at 25, asked to 27\s" }
        @{ Name = 'a click on the row keeps it; TUNE left and opened again, the bar is where it was put'; Steps = "click 140,220 2500; hover 640,690 300; right 3000; right 3000; right 3000; right 3000; $toAcsis; click 200,180 8000; $tuneBar"; LogRx = "TUNE's bar was at 27, asked to 25\s"; After = 'click 140,220 2500' }   # (kept too: a change that is not is asked about on the way out)
    )
}
# DESIGN's LOAD for real, and AC NAME ENTRY: the AC gets another name first, so that the schematic's own is seen to come back.
@{
    Input = 'Mouse'; Name = 'AC NAME ENTRY, and a schematic loaded in DESIGN, with clicks'; New = $true; Fresh = $true; NextFresh = $true
    Enter = "$toAcsis; click 200,368 8000"
    Leave = 'hover 640,695 300; right 4000; right 4000; right 4000'; LeaveFocus = '02C8'
    Cases = @(
        # (the test save's schematic has parts that were never bought: the AC is put in its place first)
        @{ Name = 'DESIGN: OVERWRITE on the player''s schematic, and a click on OK'; Steps = 'hover 640,233 800; click 640,233 2500; click 640,274 2500; click 535,383 6000'; LogRx = '(?s)press 138E.*press 0001'; NotFocus = '0001'; After = "hover 640,695 300; right 5000; right 5000; right 5000; $toAcsis; click 200,462 7000" }
        @{ Name = 'AC NAME ENTRY: a name typed with clicks and kept'; Steps = "click 200,187 2000; $('click 730,553 250; ' * 32)click 760,491 400; click 680,317 600; click 981,553 1500"; LogRx = @("text ''", "text 'm6'", 'overlay: closed \(accepted\)'); Focus = '2397' }
        @{ Name = 'SYSTEM shows the AC''s new name'; Steps = 'hover 640,695 300; right 5000; right 5000; click 1050,177 3500'; LogRx = "state: AC 'm6'"; Focus = '2328'; After = 'hover 640,690 300; right 4000' }
        @{ Name = 'DESIGN: LOAD on the player''s schematic, and a click on OK loads it'; Steps = "$toAcsis; click 200,368 8000; hover 640,233 800; click 640,233 2500; click 640,327 2500; click 535,443 6000"; LogRx = '(?s)press 1389.*press 0001'; NotFocus = '0001' }
        @{ Name = 'SYSTEM shows the AC of the schematic'; Steps = 'hover 640,695 300; right 5000; right 5000; right 5000; click 1050,177 3500'; LogRx = "state: AC '(?!m6')[^']+'"; Focus = '2328' }
    )
}
# As the pad's "player paths" above, with clicks. (Last: LOAD GAME goes on from the save.)
@{
    Input = 'Mouse'; Name = 'player paths with clicks: save, delete, load'; New = $true; Fresh = $true; NextFresh = $true
    Enter = "$toSystem; click 250,133 4000"; EnterFocus = '23F0'
    Cases = @(
        @{ Name = 'SAVE GAME: clicks on slot 2 and OK save there (GAMEDAT0001 is written)'; Steps = 'click 640,310 2500; click 535,383 4000'; LogRx = 'click on list 23F0 row 1', 'press 0001'; Exists = 'GAMEDAT0001'; Focus = '0001' }
        @{ Name = 'SAVE GAME: a click on the notice''s OK goes back to the list'; Steps = 'click 640,383 2500'; Focus = '23F0' }
        @{ Name = 'DELETE GAME: clicks on slot 2 and OK delete it (GAMEDAT0001 is gone)'; Steps = 'hover 1240,400 300; right 4000; click 250,227 4000; click 640,310 2500; click 535,383 4000'; LogRx = 'click on list 23F0 row 1', 'press 0001'; Missing = 'GAMEDAT0001'; Focus = '0001' }
        @{ Name = 'DELETE GAME: a click on the notice''s OK goes back to the list'; Steps = 'click 640,383 2500'; Focus = '23F0' }
        @{ Name = 'LOAD GAME: clicks on slot 1 and OK load it (the save is read, then a notice)'; Steps = 'hover 1240,400 300; right 4000; click 250,180 4000; click 640,200 2500; click 535,383 5000'; LogRx = 'press 0001', 'Registered symbolic link: con:', 'help 0001 Game progress loaded'; Focus = '0001' }
        @{ Name = 'LOAD GAME: a click on the notice''s OK, and the game goes on'; Steps = 'click 640,383 4000'; NotFocus = '0001' }
    )
}
