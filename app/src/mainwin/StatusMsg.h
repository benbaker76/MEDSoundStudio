// StatusMsg (0x4B4360..0x4B4580): the status bar's text as a stack. Each
// StatusMsg shows its text while it lives (MED: an RAII object linked in
// g_statusMsgTop 0xDC8BB8); the bottom one is the application's own
// (g_app+1564, "Ready."). A timed message (statusbar_showTimed) shows for
// three seconds when only the bottom one is up. libmed's ScopedStatus /
// pushStatus / popStatus / showStatusTimed come here through MedHost.
#pragma once

#include <string>

namespace mainwin::StatusMsg {

// 0x4B4360: push and show (a timed message is cancelled).
void Push(const std::string& text);
// 0x4B4420: pop; the one below shows again (or the timed message, if the
// bottom one is now on top and a timed message is pending).
void Pop();
// 0x4B4490: the top message's text.
void SetText(const std::string& text);
// The application's own message (g_app+1568; app_winMain sets string 299).
void SetBase(const std::string& text);
// 0x4B44E0 statusbar_showTimed
void ShowTimed(const std::string& text);
// 0x4B4580: timer 1 ran out (WM_TIMER 1 in OctaMEDWin::wndProc).
void OnTimedExpire();

} // namespace mainwin::StatusMsg
