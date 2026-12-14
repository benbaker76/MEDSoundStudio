// libmed's side of the windows.h stand-in HighLife is built against
// (compat/win32/windows.h; implemented in HighLifeWin32.cpp): sending a
// window message to HighLife's editor, reading its pixels, and the answers
// to the questions it asks while handling one.
//
// Questions: HighLife's MessageBox / file dialogs block until answered. Here
// the program's dialogs answer later, so a question no answer is ready for
// asks the host (med/HighLifeGui.h) and ends the message (NeedAnswer,
// caught by Send). When the answer comes, Send delivers the same message
// again with that answer (and the earlier ones) ready: HighLife's handlers
// ask before they change anything, so running one again is the same as
// having waited. Until then the window takes no input (Busy).
#pragma once

#include "windows.h"
#include "med/HighLifeGui.h"

#include <cstdint>
#include <string>
#include <vector>

namespace med::hlwin {

// A window message, the mouse at x, y (window pixels; GetCursorPos's answer
// while it is handled). Input messages are dropped while a question waits.
void Send(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, int mouseX, int mouseY);
// A question waits for its answer (no input until then).
bool Busy();
// Gives up waiting (a dialog that will never answer): the message that
// asked is dropped, as if cancelled.
void CancelQuestion();

// A file dialog's answer for HighLife (CDDSPGuiFileDialog): the paths, empty
// when cancelled. Inside a message: the answer if ready, else the host is
// asked and the message ends. Outside one: cancelled.
std::vector<std::string> AskFiles(const hlgui::FileRequest& request);

// The window's pixels, 0x00RRGGBB rows from the top; Version changes with
// every change of them. Paint first draws what InvalidateRect asked for
// (WM_PAINT).
void Paint(HWND hwnd);
const uint32_t* Pixels(HWND hwnd, int& width, int& height);
uint64_t Version(HWND hwnd);

// The host set by med::hlgui::setHost.
const hlgui::Host& TheHost();

} // namespace med::hlwin
