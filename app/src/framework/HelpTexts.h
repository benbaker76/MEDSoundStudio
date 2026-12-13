// MED's help: the balloon texts of the controls (tooltips), the help topic
// of each dialog (F1, WM_HELP) and the status-bar help of the commands.
// They were OctaMEDApp's maps (g_app+472, +504) and two static tables; the
// data is generated (tools/extract_help.py, tools/gen_dialogs.py ->
// generated/HelpData.cpp).
#pragma once

#include <string>

namespace framework {

// 0x4B72A0 OctaMEDApp::loadBalloonTexts(resId): the texts of RCDATA 700 /
// 701 into the map (the first text of an id wins). MED.exe has them in
// English only; the language DLLs have none.
void LoadBalloonTexts(int resId);
// 0x4B5BC0 OctaMEDApp::getBalloonText: nullptr if the control has none.
const char* GetBalloonText(int ctrlId);
// 0x4B7550 OctaMEDApp::loadHelpTopics.
void LoadHelpTopics();
// 0x4B5C40 OctaMEDApp::getHelpTopic: nullptr if the window has none.
const char* GetHelpTopic(int windowId);

// 0x450480 Tooltips::ensureWindow: whether tooltips are on (the
// ShowBalloonHelp setting; MED created its tooltip window here).
bool TooltipsEnabled();

// MDialog::dialogProc's WM_HELP (0x452770): "<exe dir>htm\MED.chm::/<topic>"
// through HtmlHelp. Here: htm/<topic> if that file exists beside the
// program, else htm/MED.chm, opened with the system's viewer (SDL_OpenURL);
// the status bar says so when neither is there.
void ShowHelpTopic(int dialogId);
// msgBox_helpCallback (0x4B0720): HtmlHelp(htm\MED.chm, HH_HELP_CONTEXT, id).
void ShowHelpContext(unsigned contextId);

// 0x4A9CF0 setStatusHelpForId: 0xFFFF ends the status bar's help mode;
// else the command's help text (g_ctrlHelpTable D590F0) in the status bar
// ("" when the id has none).
void SetStatusHelpForId(int id);
// The help text of a command ("" if none).
std::string StatusHelpText(int id);
// 0x4A9C70 lookupCtrlNameTable: the command's name (its second string, or
// the status text when it has none); "" if the id is not in the table.
std::string LookupCtrlName(int id);

} // namespace framework
