// OctaMEDWin (g_app+616, class "OctaMainWin"): MED's main window. Its
// menu, toolbar and status bar are main.slint's; the tracker in its client
// area is ui-tracker's. What is here: the WM_COMMAND switch (onCommand
// 0x44B760, as command handlers), the private messages 0x8100..0x8114
// (onUserMessage 0x4B7960), the title, the toolbar's own controls
// (instrument combo box 0x9CAA with its number / info labels, the octave
// combo box 0x9CA8, the play time 0x74), the status bar's parts, the
// keyboard commands (0x470C00, reached by the keys the tracker does not
// use), MIDI note input, dropped files and the application's activation.
#pragma once

#include "editor/GlWidget.h"

#include <med/Host.h>

#include <cstdint>
#include <string>

namespace med {
class SubSong;
}

namespace mainwin::OctaMEDWin {

// 0x4B9640: binds the window's controls (after the Slint window exists).
void Create();

// 0x4B7960: MED's private messages to the main window (MainMsg ids).
void OnUserMessage(med::MainMsg msg, uintptr_t wParam, intptr_t lParam);
// SendMessage(mainWnd, msg): OnUserMessage, then whoever else ported a
// handler for it (ui::OnMainMsg subscribers: the tracker ...).
void SendMain(med::MainMsg msg, uintptr_t wParam = 0, intptr_t lParam = 0);

// 0x4B6310: "<sub-song name> - MED Soundstudio V<version>" (string 2), or
// string 4 when there is no song (name null).
void UpdateTitle(const char* songName);
// 0x4B76B0
void UpdateStatusBar();
// 0x4B3F00: one status bar part, the longest format (strings 314..341) that fits.
void SetStatusPart(long a, long b, const char* name, bool force, int part);
// The toolbar's instrument number / info labels and the combo box's
// selection (0x8104 / 0x8105's common part).
void UpdateInstrumentLabels();
// The instrument combo box's 63 entries (0x8105 for each).
void UpdateInstrumentList();
// 0x4B3EE0: the octave combo box.
void SetComboSel(int index);

// The play clock (OctaMEDWin+928..+940).
void UpdatePlayTime();           // 0x4B42D0
void StartPlayTimer();           // 0x4B4C50
void StopPlayTimer();            // 0x4B42B0
void SetPlayTime(long minutes, long seconds);

// 0x470C00 (OctaMEDWin::onKeyDown's command part, 0x4710A1..0x4712ED its
// cases): vk is the Win32 key code; true when the key was used.
bool HandleKey(int vk, bool shift, bool ctrl, bool alt);
// A key the focused view did not use (WM_KEYDOWN bubbling to the main window).
bool KeyDown(const editor::Key& k);
// 0x46F870
bool KeyUp(const editor::Key& k);
// 0x4B07E0 app_handleWindowHotkey: Alt+digit (WM_MENUCHAR).
bool HandleWindowHotkey(int key);
// 0x4705B0: a MIDI message from the input device (0x8113).
void OnMidiInput(uint32_t msg);
// 0x4B3500
void SetCursorPos(int a, int b);
// 0x46F380
void UpdateCmdPageDisplay();
// 0x4B3E10: the main menu's 5th popup (Song) at a window position.
void OnContextMenu(float x, float y);
// 0x4B4210: the window's close box: File/Exit.
void OnClose();
// WM_ACTIVATEAPP in wndProc 0x4B5130.
void OnActivateApp(bool active);
// WM_DROPFILES in wndProc 0x4B5130.
void OnDropFile(const std::string& path);
// SetFocus(mainWnd) (onSetFocus 0x4B4270 passed it to the tracker).
void FocusMain();

// 0x440300 SubSong::updatePositionDisplay: the sequence dialogs' lists
// follow the position (only what changed, unless force).
void UpdatePositionDisplay(med::SubSong& ss, bool force);
// 0x457950 pumpMessagesAndRefresh: the sub-song position from the player,
// then a display refresh (MED also drained the dialog's messages).
void PumpMessagesAndRefresh();

} // namespace mainwin::OctaMEDWin
