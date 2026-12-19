// Armored Core For Answer - the port's additions to the game's menu scripts.
//
// For Answer's menus are run by Lua scripts, kept as source text in
// bind\scene.bnd. A copy of that archive with our additions is made in the
// cache folder and read in place of the game's (acfa_menu_patch.cpp builds it,
// acfa_app.h swaps it in). This file holds the additions and the one way a
// script can talk to the port.
//
// Talking to the port. Scripts get text from the game with
//   Sys_GetString( category, id )      (the game's own: 0 = dialog, 1 = menu)
// which ends in the native sub_823E14E8(result, this, category, id): it looks
// the text up (sub_823F5D40), copies it (UTF-16) into a fixed 0x400-byte
// buffer and returns {vtable, pointer to that buffer}. That function is
// hooked: for category kAcfaScriptCategory the id is a request to the port and
// the text returned is the port's answer. Requests 0 to 9999 belong to VIDEO
// OPTIONS (acfa_video_menu.h).
//
// What comes back is the game's wide-string object, which a script can hand
// to Scr_SetDlgItemText but cannot compare with a Lua string. For yes / no
// answers there is a second call: Sys_IsMenuDebug() ends in the native
// sub_823E1280, which only ever returns 0; hooked, it returns 1 once after a
// request whose answer was yes (AcfaVid_Flag in the script).
//
// VIDEO OPTIONS. The System menu's script (SystemSetting\MenuSysSelectScene.lua)
// gets a handler for the VIDEO OPTIONS button, which opens the dialog
// "@VideoOptionDlg" (added to the layout by acfa_menu_patch.cpp) on top of the
// System menu, and handlers for what happens in it. What the script API calls
// mean was read from the game's own scripts (CtrlOptSelectScene.lua and
// GameSettingScene.lua do the same things for their rows):
//   Scr_RegisterMessageHandler( 33769, button id, dialog, fn )   a button pressed
//   Scr_RegisterMessageHandler( 0, 0, cmd, cmd, fn )             a command; 32900 = back,
//                                                               40312 / 40313 = left / right
//                                                               under key table 1234
//   Scr_RegisterMessageHandler( 0, 256, id, id, 2, fn )          the highlight arrived
//   Scr_RegisterMessageHandler( 32782, tag, 1, 1, fn )           a prompt answered with its
//                                                               first button
//   Scr_CreateDialog / Scr_PushDialog( dialog, key table ) / Scr_ShowDialog,
//   Scr_PopDialog / Scr_HideDialog, Scr_SetFocus, Scr_IsFocus, Scr_SetDlgItemText

#include "acfa_scripts.h"

#include <cstdint>
#include <cstring>
#include <string>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>

#include "acfa_hooks.h"
#include "acfa_keep_registers.h"
#include "acfa_mouse_menu.h"
#include "acfa_port_menu.h"

namespace {

constexpr uint32_t kStringBufferPointer = 0x82C96ED8;  // -> the 0x400-byte buffer the answer is copied to
constexpr uint32_t kStringBufferSize = 0x400;

uint32_t Load32(const uint8_t* base, uint32_t addr) {
  const uint8_t* p = base + addr;
  return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}

// The lines added to the System menu's script. $OK$ and the like are filled in
// below, so the numbers are written once (in the headers).
constexpr char kVideoScript[] = R"lua(

-- ---------------------------------------------------------------------------
-- Armored Core For Answer on Windows: the port's settings screens (VIDEO
-- OPTIONS, KEYBOARD / MOUSE, KEY CONFIGURATION), added by the port.
-- One dialog shows a "page" at a time; the port says what is on it.
-- ---------------------------------------------------------------------------
local AcfaVid_Dialog = nil;
local AcfaVid_Open   = false;
local AcfaVid_Rows   = $ROWS$;

function AcfaVid_Ask( Request )
	return Sys_GetString( $CATEGORY$, Request );
end
-- For a yes / no request: true if the answer was yes.
function AcfaVid_Flag( Request )
	Sys_GetString( $CATEGORY$, Request );
	return (Sys_IsMenuDebug() == 1);
end

function   VideoOptDlg__ImportRuntimeClasses( Self)
	Self:Scr_ImportRuntimeClass( "ScriptControledScene")
	Self:Scr_ImportRuntimeClass( "GlobalScriptInterface")
	Self:Scr_ImportRuntimeClass( "SceneScriptMessageMap")
	Self:Scr_ImportRuntimeClass( "ScriptControlDialog")
	Self:Scr_ImportRuntimeClass( "CMenuDlgObj")
	Self:Scr_ImportRuntimeClass( "CMenuShape")
	Self:Scr_ImportRuntimeClass( "ScriptMenuMsg")
end
function   VideoOptDlg__CreateMessageMap( Self)
end
-- Called every frame while the dialog is up: a key being chosen on KEY
-- CONFIGURATION arrives by itself.
function VideoOptDlg__Update( Self, dt )
	if AcfaVid_Open then
		if AcfaVid_Flag( 10000 ) then
			AcfaVid_ShowAll();
		end
	end
end

-- The row the highlight is on, or 999 for OK / DEFAULT.
function AcfaVid_FocusRow()
	for i = 0, AcfaVid_Rows - 1 do
		if AcfaVid_Dialog:Scr_IsFocus( string.format( "@VidBtn%d", i ) ) == 1 then
			return i;
		end
	end
	return 999;
end

function AcfaVid_ShowHelp()
	AcfaVid_Dialog:Scr_SetDlgItemText( "@VidHelp", AcfaVid_Ask( 3000 + AcfaVid_FocusRow() ) );
end

function AcfaVid_ShowValues()
	for i = 0, AcfaVid_Rows - 1 do
		AcfaVid_Dialog:Scr_SetDlgItemText( string.format( "@VidVal%d", i ), AcfaVid_Ask( 2000 + i ) );
	end
	AcfaVid_ShowHelp();
end

-- Everything on the page: its title, which rows it has, their names and values.
function AcfaVid_ShowAll()
	AcfaVid_Dialog:Scr_SetDlgItemText( "@VidTitle", AcfaVid_Ask( 8000 ) );
	local Lost = false;
	for i = 0, AcfaVid_Rows - 1 do
		local Button = string.format( "@VidBtn%d", i );
		local Used   = AcfaVid_Flag( 7000 + i );
		if (not Used) and AcfaVid_Dialog:Scr_IsFocus( Button ) == 1 then
			Lost = true;
		end
		AcfaVid_Dialog:Scr_SetDlgItemVisible( Button, Used );
		AcfaVid_Dialog:Scr_SetDlgFocusEnable( Button, Used );
		AcfaVid_Dialog:Scr_SetDlgItemVisible( string.format( "@VidTx%d", i ), Used );
		AcfaVid_Dialog:Scr_SetDlgItemVisible( string.format( "@VidVal%d", i ), Used );
		AcfaVid_Dialog:Scr_SetDlgItemText( string.format( "@VidTx%d", i ), AcfaVid_Ask( 1000 + i ) );
	end
	if Lost then
		AcfaVid_Dialog:Scr_SetFocus( "@VidBtn0" );
	end
	AcfaVid_ShowValues();
end

function AcfaVid_Close( Self )
	AcfaVid_Open = false;
	Self:Scr_PopDialog( "@VideoOptionDlg" );
	Self:Scr_HideDialog( "@VideoOptionDlg" );
	Self:Scr_ShowDialog( m_SelectDialog );
end

function AcfaVid_OpenPage( Self, Page )
	AcfaVid_Ask( Page );
	if AcfaVid_Dialog == nil then
		AcfaVid_Dialog = Self:Scr_CreateDialog( "@VideoOptionDlg", "VideoOptDlg" );
	end
	-- (the System menu underneath would show through)
	Self:Scr_HideDialog( "@MenuSystem_$(Platform)" );
	Self:Scr_PushDialog( "@VideoOptionDlg", 1234 );
	Self:Scr_ShowDialog( AcfaVid_Dialog );
	AcfaVid_Open = true;
	AcfaVid_ShowAll();
	AcfaVid_Dialog:Scr_SetFocus( "@VidBtn0" );
	AcfaVid_ShowHelp();
end
function MenuSysSelectScene__OnBtnDlg_Video( Self )
	AcfaVid_OpenPage( Self, $PAGE_VIDEO$ );
end
function MenuSysSelectScene__OnBtnDlg_Desktop( Self )
	AcfaVid_Ask( $ASK_QUIT$ );
end
function MenuSysSelectScene__OnBtnDlg_Input( Self )
	AcfaVid_OpenPage( Self, $PAGE_INPUT$ );
end
function MenuSysSelectScene__OnBtnDlg_Net( Self )
	AcfaVid_OpenPage( Self, $PAGE_NETWORK$ );
end
-- The help line under the System menu: the game fills it from its own texts
-- for its own buttons and leaves it alone for ours, so ours say theirs here
-- as the highlight arrives.
function MenuSysSelectScene__OnSys_Focus( Self )
	if m_SelectDialog == nil then
		return;
	end
	local Text = nil;
	if m_SelectDialog:Scr_IsFocus( "@SysBtnVideo" ) == 1 then
		Text = "Change the display mode, the resolution and the other picture settings.";
	elseif m_SelectDialog:Scr_IsFocus( "@SysBtnInput" ) == 1 then
		Text = "Set up the keyboard and the mouse, and choose the keys.";
	elseif m_SelectDialog:Scr_IsFocus( "@SysBtnNet" ) == 1 then
		Text = "Choose where SYSTEM LINK looks for matches.";
	elseif m_SelectDialog:Scr_IsFocus( "@SysBtnDesktop" ) == 1 then
		Text = "Close the game and return to the desktop.";
	end
	if Text ~= nil then
		m_SelectDialog:Scr_SetDlgItemText( "@SysTxHelp", Text );
	end
end

function AcfaVid_Step( Self, Request )
	if not AcfaVid_Open then
		return;
	end
	local Row = AcfaVid_FocusRow();
	if Row < 999 then
		AcfaVid_Ask( Request + Row );
		AcfaVid_ShowAll();
	elseif AcfaVid_Dialog:Scr_IsFocus( "@VidBtnDefault" ) == 1 then
		AcfaVid_Dialog:Scr_SetFocus( "@VidBtnOK" );
		AcfaVid_ShowHelp();
	else
		AcfaVid_Dialog:Scr_SetFocus( "@VidBtnDefault" );
		AcfaVid_ShowHelp();
	end
end
function MenuSysSelectScene__OnVid_Left( Self )
	AcfaVid_Step( Self, 4000 );
end
function MenuSysSelectScene__OnVid_Right( Self )
	AcfaVid_Step( Self, 5000 );
end

function MenuSysSelectScene__OnVid_Focus( Self )
	if AcfaVid_Open then
		AcfaVid_ShowHelp();
	end
end

-- A on a row: some rows open another page, some start something (a key).
function MenuSysSelectScene__OnVid_Press( Self )
	if not AcfaVid_Open then
		return;
	end
	local Row = AcfaVid_FocusRow();
	if Row < 999 then
		if AcfaVid_Flag( 9000 + Row ) then
			AcfaVid_ShowAll();
			AcfaVid_Dialog:Scr_SetFocus( "@VidBtn0" );
			AcfaVid_ShowHelp();
		else
			AcfaVid_ShowAll();
		end
	end
end

-- After OK or after leaving: back to the page this one was opened from, or
-- out to the System menu.
function AcfaVid_Leave( Self )
	if AcfaVid_Flag( $LEAVE$ ) then
		AcfaVid_ShowAll();
		AcfaVid_Dialog:Scr_SetFocus( "@VidBtn0" );
		AcfaVid_ShowHelp();
	else
		AcfaVid_Close( Self );
	end
end

function MenuSysSelectScene__OnVid_OK( Self )
	local Restart = AcfaVid_Flag( $OK$ );
	AcfaVid_Leave( Self );
	if Restart then
		AcfaVid_Ask( $ASK_RESTART$ );
	end
end

function MenuSysSelectScene__OnVid_Default( Self )
	AcfaVid_Ask( $DEFAULT$ );
	AcfaVid_ShowAll();
end

-- Back: on one of our pages it leaves the page (asking first if anything was
-- changed); otherwise it is the System menu's own.
function MenuSysSelectScene__OnMenuSys_Exit( Self )
	if AcfaVid_Open then
		if AcfaVid_Flag( $CHANGED$ ) then
			AcfaVid_Ask( $ASK_LEAVE$ );
		else
			AcfaVid_Ask( $REVERT$ );
			AcfaVid_Leave( Self );
		end
		return;
	end
	MenuSysSelectScene__AcfaSysExit( Self );
end

function MenuSysSelectScene__OnVid_LeaveYes( Self )
	if AcfaVid_Open then
		AcfaVid_Ask( $REVERT$ );
		AcfaVid_Leave( Self );
	end
end
)lua";

constexpr char kVideoMessageMap[] = R"lua(
	Self:Scr_RegisterMessageHandler( 33769 ,   $VIDEO_BUTTON$  ,   "@MenuSystem_$(Platform)" , "OnBtnDlg_Video")
	Self:Scr_RegisterMessageHandler( 33769 ,   $INPUT_BUTTON$  ,   "@MenuSystem_$(Platform)" , "OnBtnDlg_Input")
	Self:Scr_RegisterMessageHandler( 33769 ,   $NETWORK_BUTTON$  ,   "@MenuSystem_$(Platform)" , "OnBtnDlg_Net")
	Self:Scr_RegisterMessageHandler( 0 ,   256  ,   $DESKTOP_BUTTON$  ,   $NETWORK_BUTTON$  , 2 , "OnSys_Focus")
	Self:Scr_RegisterMessageHandler( 33769 ,   $DESKTOP_BUTTON$  ,   "@MenuSystem_$(Platform)" , "OnBtnDlg_Desktop")
	Self:Scr_RegisterMessageHandler( 33769 ,   $OK_BUTTON$  ,   "@VideoOptionDlg" , "OnVid_OK")
	Self:Scr_RegisterMessageHandler( 33769 ,   $DEFAULT_BUTTON$  ,   "@VideoOptionDlg" , "OnVid_Default")
$ROW_HANDLERS$	Self:Scr_RegisterMessageHandler( 0 , 0,   40312  ,   40312  , "OnVid_Left")
	Self:Scr_RegisterMessageHandler( 0 , 0,   40313  ,   40313  , "OnVid_Right")
	Self:Scr_RegisterMessageHandler( 0 ,   256  ,   $FIRST_ROW$  ,   $DEFAULT_BUTTON$  , 2 , "OnVid_Focus")
	Self:Scr_RegisterMessageHandler( 32782 ,   $LEAVE_TAG$  ,   1  ,   1  , "OnVid_LeaveYes")
)lua";

void Replace(std::string& text, const std::string& what, const std::string& with) {
  for (size_t pos = text.find(what); pos != std::string::npos; pos = text.find(what, pos + with.size())) {
    text.replace(pos, what.size(), with);
  }
}

std::string Filled(std::string text) {
  auto action = [](uint32_t a) { return std::to_string(kAcfaMenuOpAction * 1000 + a); };
  std::string row_handlers;
  for (int i = 0; i < kAcfaMenuRowCount; ++i) {
    row_handlers += "\tSelf:Scr_RegisterMessageHandler( 33769 ,   " + std::to_string(kAcfaMenuRowButtonBase + uint32_t(i)) +
                    "  ,   \"@VideoOptionDlg\" , \"OnVid_Press\")\n";
  }
  Replace(text, "$ROW_HANDLERS$", row_handlers);
  Replace(text, "$ROWS$", std::to_string(kAcfaMenuRowCount));
  Replace(text, "$CATEGORY$", std::to_string(kAcfaScriptCategory));
  Replace(text, "$PAGE_VIDEO$", std::to_string(kAcfaMenuOpOpen * 1000 + kAcfaPageVideo));
  Replace(text, "$PAGE_INPUT$", std::to_string(kAcfaMenuOpOpen * 1000 + kAcfaPageInput));
  Replace(text, "$OK$", action(kAcfaMenuActionOk));
  Replace(text, "$DEFAULT$", action(kAcfaMenuActionDefault));
  Replace(text, "$REVERT$", action(kAcfaMenuActionRevert));
  Replace(text, "$CHANGED$", action(kAcfaMenuActionChanged));
  Replace(text, "$LEAVE$", action(kAcfaMenuActionLeave));
  Replace(text, "$ASK_LEAVE$", std::to_string(kAcfaScriptAskLeaveVideo));
  Replace(text, "$ASK_RESTART$", std::to_string(kAcfaScriptAskRestart));
  Replace(text, "$ASK_QUIT$", std::to_string(kAcfaScriptAskQuit));
  Replace(text, "$DESKTOP_BUTTON$", std::to_string(kAcfaQuitToDesktopButtonId));
  Replace(text, "$VIDEO_BUTTON$", std::to_string(kAcfaVideoOptionsButtonId));
  Replace(text, "$INPUT_BUTTON$", std::to_string(kAcfaInputOptionsButtonId));
  Replace(text, "$NETWORK_BUTTON$", std::to_string(kAcfaNetworkButtonId));
  Replace(text, "$PAGE_NETWORK$", std::to_string(kAcfaMenuOpOpen * 1000 + kAcfaPageNetwork));
  Replace(text, "$OK_BUTTON$", std::to_string(kAcfaMenuOkButtonId));
  Replace(text, "$DEFAULT_BUTTON$", std::to_string(kAcfaMenuDefaultButtonId));
  Replace(text, "$FIRST_ROW$", std::to_string(kAcfaMenuRowButtonBase));
  Replace(text, "$LEAVE_TAG$", std::to_string(kAcfaAbandonPromptTag));
  return text;
}

}  // namespace

bool AcfaPatchSystemMenuScript(std::string& script, bool handlers, bool functions) {
  // The System menu's "back" handler becomes ours (which calls the game's).
  const std::string exit_fn = "function MenuSysSelectScene__OnMenuSys_Exit( Self )";
  const size_t exit_at = script.find(exit_fn);
  // Our message handlers go in after the game's last one.
  const std::string last_handler = "\"OnMsgBx_OK_Exit\")";
  const size_t map_at = script.rfind(last_handler);
  if (exit_at == std::string::npos || map_at == std::string::npos ||
      script.find(exit_fn, exit_at + 1) != std::string::npos) {
    return false;
  }
  // (the later position first, so the earlier one stays valid)
  const std::string map = handlers ? Filled(kVideoMessageMap) : std::string();
  const std::string renamed = functions ? "function MenuSysSelectScene__AcfaSysExit( Self )" : exit_fn;
  if (exit_at > map_at) {
    script.replace(exit_at, exit_fn.size(), renamed);
    script.insert(map_at + last_handler.size(), map);
  } else {
    script.insert(map_at + last_handler.size(), map);
    script.replace(exit_at, exit_fn.size(), renamed);
  }
  if (functions) script += Filled(kVideoScript);
  return true;
}

namespace {
// ASSEMBLE and SHOP (Assemble\AssembleScene.lua, Assemble\ShopScene.lua): the
// selected slot and part are the script's (its AcsisAdministrator object);
// the two grids on the screen only show them. For the mouse the script asks
// the port, once a frame from the update of a dialog that is always up there,
// whether the pointer picked something, and steps its own selection there
// with the functions its pad handlers use.
constexpr char kAssembleScript[] = R"lua(
AcfaAsm_Scene = nil;
function AcfaAsm_Flag( Request )
	Sys_GetString( $CATEGORY$, Request );
	return (Sys_IsMenuDebug() == 1);
end
function AcfaAsm_Poll()
	local Self = AcfaAsm_Scene;
	if( Self == nil or m_AcsisAdmin == nil ) then
		return;
	end
	if( AcfaAsm_Flag( $ASM_ANY$ ) == false ) then
		return;
	end
	if( m_bSortView ~= 0 or m_bSystemCmd ~= 0 ) then
		return;
	end
	-- TUNE (operation 1, in ASSEMBLE's script only): the row along the top is
	-- the tuning groups, the column the four things a group tunes. A group is
	-- chosen first (its own mode); picking in the column goes into the group,
	-- as A does, and then moves the highlight there.
	if( m_AcsisAdmin:GetSelectOperation() == 1 ) then
		if( AssembleScene___SetSelectCategory == nil ) then
			return;
		end
		local t = 0;
		while( t < 10 and AcfaAsm_Flag( $ASM_NEXT_PLACE$ ) ) do
			AssembleScene___SetSelectCategory( 1 );
			t = t + 1;
		end
		while( t < 10 and AcfaAsm_Flag( $ASM_PREV_PLACE$ ) ) do
			AssembleScene___SetSelectCategory( -1 );
			t = t + 1;
		end
		if( t > 0 ) then
			AssembleScene___UpdateTuneSpecView();
		end
		local down = 0;
		while( down < 6 and AcfaAsm_Flag( $ASM_NEXT_PART$ ) ) do
			down = down + 1;
		end
		local up = 0;
		while( up < 6 and AcfaAsm_Flag( $ASM_PREV_PART$ ) ) do
			up = up + 1;
		end
		-- The bar: where the pointer put it. It is moved as far as the pad's
		-- steps would move it (the tuner stops at the memory that is left).
		local cur = m_AcsisAcTuner:GetCurTuneNum();
		local want = cur;
		while( want < $TUNE_MOST$ and AcfaAsm_Flag( $TUNE_UP$ + want ) ) do
			want = want + 1;
		end
		while( want > 0 and AcfaAsm_Flag( $TUNE_DOWN$ + want ) ) do
			want = want - 1;
		end
		AcfaAsm_Flag( $TUNE_TAKEN$ );
		if( want ~= cur ) then
			if( AcfaAsm_Tuning ~= true ) then
				AssembleScene__OnBtnAccel_SelectCategory( Self );
			end
			AssembleScene___ModifyTuneParam( want - cur );
			return;
		end
		local press = AcfaAsm_Flag( $ASM_PRESS$ );
		if( press and AcfaAsm_Tuning == true and down == 0 and up == 0 ) then
			-- (a click on the row being tuned is A there: keep the tuning)
			AssembleScene__OnBtnAccel_TuneApply( Self );
			return;
		end
		if( ( down > 0 or up > 0 or press ) and AcfaAsm_Tuning ~= true ) then
			AssembleScene__OnBtnAccel_SelectCategory( Self );
		end
		for i = 1, down do
			AssembleScene___SetSelectPlace( 1 );
		end
		for i = 1, up do
			AssembleScene___SetSelectPlace( -1 );
		end
		return;
	end
	local n = 0;
	while( n < 40 and AcfaAsm_Flag( $ASM_NEXT_PLACE$ ) ) do
		AssembleAndShopSub___ChangeEquipPlace( Self, 1 );
		n = n + 1;
	end
	while( n < 40 and AcfaAsm_Flag( $ASM_PREV_PLACE$ ) ) do
		AssembleAndShopSub___ChangeEquipPlace( Self, -1 );
		n = n + 1;
	end
	local moved = false;
	while( n < 400 and AcfaAsm_Flag( $ASM_NEXT_PART$ ) ) do
		m_AcsisAdmin:SelectNextParts();
		moved = true;
		n = n + 1;
	end
	while( n < 400 and AcfaAsm_Flag( $ASM_PREV_PART$ ) ) do
		m_AcsisAdmin:SelectPrevParts();
		moved = true;
		n = n + 1;
	end
	if( moved ) then
		AssembleAndShopSub___UpdateListCtrlAndPartsParamView();
	end
	if( AcfaAsm_Flag( $ASM_PRESS$ ) ) then
		AssembleAndShopSub__OnBtnAccel_PartsAction( Self );
	end
end
-- TUNE's two modes (choosing a group, tuning inside one), remembered for
-- AcfaAsm_Poll: the two functions that switch between them are wrapped.
AcfaAsm_Tuning = false;
if( AssembleScene__OnBtnAccel_SelectCategory ~= nil ) then
	local AcfaAsm_GameSelect = AssembleScene__OnBtnAccel_SelectCategory;
	function AssembleScene__OnBtnAccel_SelectCategory( Self )
		AcfaAsm_Tuning = true;
		AcfaAsm_GameSelect( Self );
	end
	local AcfaAsm_GameExit = AssembleScene__OnDlgBtn_TuneExit;
	function AssembleScene__OnDlgBtn_TuneExit( Self )
		AcfaAsm_Tuning = false;
		AcfaAsm_GameExit( Self );
	end
	-- (The dialogs whose updates ask for the pointer's picks are not up in
	-- TUNE; its own frame gets an update that does.)
	function TuneSelectDialog__Update( Self, dt )
		AcfaAsm_Poll();
	end
end
-- For the test log: the view after Y, and where the selected part is in the
-- list before and after a sort. The game's own functions do the work.
if( AssembleAndShopSub__SetViewMode ~= nil and AssembleAndShopSub__OnBtnAccel_Sort ~= nil ) then
	local AcfaAsm_GameView = AssembleAndShopSub__SetViewMode;
	function AssembleAndShopSub__SetViewMode( Self, ViewMode )
		AcfaAsm_GameView( Self, ViewMode );
		AcfaAsm_Flag( $ASM_VIEW$ + ViewMode );
	end
	local AcfaAsm_GameSort = AssembleAndShopSub__OnBtnAccel_Sort;
	function AssembleAndShopSub__OnBtnAccel_Sort( Self )
		AcfaAsm_Flag( $ASM_SORT_FROM$ + math.min( 399, m_AcsisAdmin:GetCurSelPartsIndex() ) );
		AcfaAsm_GameSort( Self );
		AcfaAsm_Flag( $ASM_SORT_TO$ + math.min( 399, m_AcsisAdmin:GetCurSelPartsIndex() ) );
	end
end
)lua";
}  // namespace

bool AcfaPatchAssembleScript(std::string& script) {
  const std::string init = "function AssembleAndShopSub__Scr_InitMember( Self )";
  const std::string updates[] = {"function PartsParamNormalDialog__Update( Self, dt)",
                                 "function StabilizerNormalDialog__Update( Self, dt)"};
  if (script.find(init) == std::string::npos || script.find("local m_AcsisAdmin") == std::string::npos ||
      script.find("function AssembleAndShopSub___ChangeEquipPlace( Self, Add )") == std::string::npos ||
      script.find("function AssembleAndShopSub___UpdateListCtrlAndPartsParamView()") == std::string::npos ||
      script.find("function AssembleAndShopSub__OnBtnAccel_PartsAction( Self )") == std::string::npos) {
    return false;
  }
  for (const auto& u : updates) {
    const size_t at = script.find(u);
    if (at == std::string::npos) return false;
    script.insert(at + u.size(), "\n\tAcfaAsm_Poll();");
  }
  script.insert(script.find(init) + init.size(), "\n\tAcfaAsm_Scene = Self;");
  std::string text = kAssembleScript;
  Replace(text, "$CATEGORY$", std::to_string(kAcfaScriptCategory));
  Replace(text, "$ASM_ANY$", std::to_string(kAcfaScriptAsmAny));
  Replace(text, "$ASM_NEXT_PART$", std::to_string(kAcfaScriptAsmNextPart));
  Replace(text, "$ASM_PREV_PART$", std::to_string(kAcfaScriptAsmPrevPart));
  Replace(text, "$ASM_NEXT_PLACE$", std::to_string(kAcfaScriptAsmNextPlace));
  Replace(text, "$ASM_PREV_PLACE$", std::to_string(kAcfaScriptAsmPrevPlace));
  Replace(text, "$ASM_PRESS$", std::to_string(kAcfaScriptAsmPress));
  Replace(text, "$TUNE_UP$", std::to_string(kAcfaScriptTuneUp));
  Replace(text, "$TUNE_DOWN$", std::to_string(kAcfaScriptTuneDown));
  Replace(text, "$TUNE_TAKEN$", std::to_string(kAcfaScriptTuneTaken));
  Replace(text, "$TUNE_MOST$", std::to_string(kAcfaTuneMost));
  Replace(text, "$ASM_VIEW$", std::to_string(kAcfaScriptAsmView));
  Replace(text, "$ASM_SORT_FROM$", std::to_string(kAcfaScriptAsmSortFrom));
  Replace(text, "$ASM_SORT_TO$", std::to_string(kAcfaScriptAsmSortTo));
  script += text;
  return true;
}

namespace {
// COLORING (Paint\ColoringScene.lua): the strip of the AC's parts along the
// top shows the script's own selection (LB / RB step it: OnCmd_PervPlace and
// OnCmd_NextPlace). The pointer's pick in the strip is asked for as ASSEMBLE's
// slots are, from the update of the dialog the strip is on, and stepped with
// what those two handlers call.
constexpr char kColoringScript[] = R"lua(
AcfaCol_Scene = nil;
function AcfaCol_Flag( Request )
	Sys_GetString( $CATEGORY$, Request );
	return (Sys_IsMenuDebug() == 1);
end
function ColoringDialog__Update( Self, dt )
	local Scene = AcfaCol_Scene;
	if( Scene == nil or m_ColoringColorDialog == nil ) then
		return;
	end
	if( AcfaCol_Flag( $ASM_ANY$ ) == false ) then
		return;
	end
	local n = 0;
	while( n < 45 and AcfaCol_Flag( $ASM_NEXT_PLACE$ ) ) do
		ControlColorUtil__ColoringNextPlace();
		n = n + 1;
	end
	while( n < 45 and AcfaCol_Flag( $ASM_PREV_PLACE$ ) ) do
		ControlColorUtil__ColoringPervPlace();
		n = n + 1;
	end
	if( AcfaCol_Flag( $COL_SKIP$ ) ) then
		ControlColorUtil__SelectNextPartsCategory();
		n = n + 1;
	end
	if( n > 0 ) then
		ColoringDialog___UpdateView( m_ColoringColorDialog );
		ColoringScene___ChangeAccelID( Scene );
	end
end
)lua";
}  // namespace

bool AcfaPatchColoringScript(std::string& script) {
  const std::string init = "function ColoringScene__Initialize( Self)";
  if (script.find(init) == std::string::npos || script.find("local m_ColoringColorDialog") == std::string::npos ||
      script.find("function ColoringDialog__Update") != std::string::npos ||
      script.find("function ControlColorUtil__ColoringNextPlace()") == std::string::npos ||
      script.find("function ControlColorUtil__ColoringPervPlace()") == std::string::npos ||
      script.find("function ColoringDialog___UpdateView( Self )") == std::string::npos ||
      script.find("function ColoringScene___ChangeAccelID( Self )") == std::string::npos) {
    return false;
  }
  script.insert(script.find(init) + init.size(), "\n\tAcfaCol_Scene = Self;");
  std::string text = kColoringScript;
  Replace(text, "$CATEGORY$", std::to_string(kAcfaScriptCategory));
  Replace(text, "$ASM_ANY$", std::to_string(kAcfaScriptAsmAny));
  Replace(text, "$ASM_NEXT_PLACE$", std::to_string(kAcfaScriptAsmNextPlace));
  Replace(text, "$ASM_PREV_PLACE$", std::to_string(kAcfaScriptAsmPrevPlace));
  Replace(text, "$COL_SKIP$", std::to_string(kAcfaScriptColSkip));
  script += text;
  return true;
}

namespace {
// EDIT COLOR (Paint\EditColor\EditColorScene.lua): with a colour set chosen,
// which of its six colours is selected is the script's (left / right:
// OnEditPlace_Prev / OnEditPlace_Next; A: OnColorSetSelect, which opens the
// bars). The pointer's pick is asked for from the update of the dialog the
// sets are on: the colour's number comes as that many yes answers, and the
// selection is stepped to it with what the two handlers call.
constexpr char kEditColorScript[] = R"lua(
AcfaEc_Scene = nil;
function AcfaEc_Flag( Request )
	Sys_GetString( $CATEGORY$, Request );
	return (Sys_IsMenuDebug() == 1);
end
function EditColorSelectDialog__Update( Self, dt )
	local Scene = AcfaEc_Scene;
	if( Scene == nil ) then
		return;
	end
	if( AcfaEc_Flag( $EC_ANY$ ) == false ) then
		return;
	end
	local Target = 0;
	while( Target < 6 and AcfaEc_Flag( $EC_PLACE$ ) ) do
		Target = Target + 1;
	end
	local n = 0;
	while( n < 8 and ControlColorUtil__GetCurSelParts() ~= Target ) do
		if( ControlColorUtil__GetCurSelParts() < Target ) then
			UserColorSetControlDialog__EditPlace_Next( Scene );
		else
			UserColorSetControlDialog__EditPlace_Prev( Scene );
		end
		n = n + 1;
	end
	AcfaEc_Flag( $EC_AT$ + ControlColorUtil__GetCurSelParts() );
	if( AcfaEc_Flag( $EC_PRESS$ ) and ControlColorUtil__GetCurSelParts() == Target ) then
		EditColorScene__OnColorSetSelect( Scene );
	end
end
)lua";
}  // namespace

bool AcfaPatchEditColorScript(std::string& script) {
  const std::string init = "function EditColorScene__Initialize( Self)";
  if (script.find(init) == std::string::npos || script.find("function EditColorSelectDialog__Update") != std::string::npos ||
      script.find("function EditColorSelectDialog__Initialize( Self)") == std::string::npos ||
      script.find("function ControlColorUtil__GetCurSelParts()") == std::string::npos ||
      script.find("function UserColorSetControlDialog__EditPlace_Next( Self )") == std::string::npos ||
      script.find("function UserColorSetControlDialog__EditPlace_Prev( Self )") == std::string::npos ||
      script.find("function EditColorScene__OnColorSetSelect( Self )") == std::string::npos) {
    return false;
  }
  script.insert(script.find(init) + init.size(), "\n\tAcfaEc_Scene = Self;");
  std::string text = kEditColorScript;
  Replace(text, "$CATEGORY$", std::to_string(kAcfaScriptCategory));
  Replace(text, "$EC_ANY$", std::to_string(kAcfaScriptEcAny));
  Replace(text, "$EC_PLACE$", std::to_string(kAcfaScriptEcPlace));
  Replace(text, "$EC_PRESS$", std::to_string(kAcfaScriptEcPress));
  Replace(text, "$EC_AT$", std::to_string(kAcfaScriptEcAt));
  script += text;
  return true;
}

namespace {
// 1 after a request whose answer was yes, until it is read.
uint32_t g_flag = 0;
}  // namespace

REX_EXTERN(__imp__sub_823E14E8);

// Scr_GetStringT(result, this, category, id): see the top of the file.
REX_HOOK_RAW(sub_823E14E8) {
  if (ctx.r5.u32 != kAcfaScriptCategory) {
    __imp__sub_823E14E8(ctx, base);
    return;
  }
  const uint32_t request = ctx.r6.u32;
  std::string answer;
  if (request == kAcfaScriptAskLeaveVideo || request == kAcfaScriptAskRestart || request == kAcfaScriptAskQuit) {
    const AcfaKeepRegisters keep(ctx);
    if (request == kAcfaScriptAskLeaveVideo) {
      AcfaAskAbandonChanges(ctx, base);
    } else if (request == kAcfaScriptAskRestart) {
      AcfaAskRestart(ctx, base);
    } else {
      AcfaAskQuitToDesktop(ctx, base);
    }
  } else if ((request >= kAcfaScriptAsmAny && request <= kAcfaScriptTuneTaken) || (request >= kAcfaScriptTuneUp && request <= kAcfaScriptTuneDown + kAcfaTuneMost) || (request >= kAcfaScriptEcAny && request < kAcfaScriptEcAt + 8) ||
             (request >= kAcfaScriptAsmView && request < kAcfaScriptAsmSortTo + 400)) {
    g_flag = AcfaMouseMenuScriptRequest(request) ? 1 : 0;
  } else {
    bool flag = false;
    answer = AcfaPortMenuRequest(request, &flag);
    g_flag = flag ? 1 : 0;
  }
  // Let the game build its result from one of its own texts (menu text 2240,
  // "ENTER PILOT NAME", which its scripts ask for too), then put the answer in
  // the buffer the result points at.
  ctx.r5.u64 = 1;
  ctx.r6.u64 = 2240;
  __imp__sub_823E14E8(ctx, base);
  const uint32_t buffer = Load32(base, kStringBufferPointer);
  if (buffer >= 0x10000) {
    const size_t max_chars = kStringBufferSize / 2 - 1;
    if (answer.size() > max_chars) answer.resize(max_chars);
    uint8_t* p = base + buffer;
    for (char c : answer) {  // UTF-16BE
      *p++ = 0;
      *p++ = uint8_t(c);
    }
    *p++ = 0;
    *p = 0;
  }
}

// Scr_IsMenuDebug(): 0 in the game; see the top of the file.
REX_HOOK_RAW(sub_823E1280) {
  ctx.r3.u64 = g_flag;
  g_flag = 0;
}
