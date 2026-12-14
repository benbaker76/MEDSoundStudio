// What HighLife's editor (MED's "HighLife Editor" window: discoDSP
// HighLife's own GUI, HighLifeGui.cpp / HighLifeGuiPaint.cpp, built
// unchanged) needs from the program around it: its popup menus, message
// boxes and file dialogs shown, the mouse cursor set, the modifier keys read,
// and a frame drawn when its pixels change. The program sets a Host once;
// an editor is opened, driven and read through med::HighLifeInstrument
// (med/HighLife.h: openEditor, editorMouse, idleEditor, editorPixels).
//
// HighLife asked its questions modally (MessageBox, GetOpenFileName); the
// program's dialogs answer later, so the answer goes to the callback and
// libmed sends HighLife the window message that asked again, with the answer
// ready (src/HighLife/HighLifeWin32.cpp). Until then the editor takes no
// input (HighLifeInstrument::editorBusy).
#pragma once

#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace med::hlgui {

// The cursors HighLife's editor sets (LoadCursor's IDC_*).
enum class Cursor { Arrow, IBeam, SizeWE, SizeNS, SizeNWSE, SizeAll };

// One entry of a popup menu, in order.
struct MenuItem {
    std::string text;
    int id = 0;               // what chosen() gets
    bool separator = false;
    bool checked = false;
    bool columnBreak = false; // MF_MENUBREAK: starts a new column (HighLife's 128 programs)
};

// A file dialog.
struct FileRequest {
    bool save = false;
    bool multiple = false;                                  // open: several files
    std::string title;
    std::vector<std::pair<std::string, std::string>> filters;  // ("RIFF Wave Files", "*.wav") ...
    std::string defaultName;                                // save: the suggested file name
    std::string defaultExtension;                           // "wav", without the dot
};

// MessageBox's type bits HighLife uses and the answers.
inline constexpr unsigned MbOk = 0x0, MbOkCancel = 0x1, MbYesNo = 0x4, MbIconError = 0x10,
                          MbIconQuestion = 0x20, MbIconInformation = 0x40;
inline constexpr int IdOk = 1, IdCancel = 2, IdYes = 6, IdNo = 7;

struct Host {
    // An editor's pixels changed: draw a frame.
    std::function<void()> changed;
    std::function<void(Cursor)> setCursor;
    // A modifier held now: 0x10 VK_SHIFT, 0x11 VK_CONTROL, 0x12 VK_MENU (Alt).
    std::function<bool(int vk)> keyDown;
    // A popup menu at x, y in the editor's pixels (its top left). chosen(id)
    // when an item is picked; not called when the menu is dismissed.
    std::function<void(const std::vector<MenuItem>& items, int x, int y, std::function<void(int id)> chosen)> popupMenu;
    // A message box; answered(IdYes / IdNo / IdOk / IdCancel). A notice
    // (MbOk) may be answered at once.
    std::function<void(const std::string& text, const std::string& caption, unsigned type,
                       std::function<void(int answer)> answered)> messageBox;
    // A file dialog; done(paths), empty when cancelled.
    std::function<void(const FileRequest& request, std::function<void(std::vector<std::string> paths)> done)> fileDialog;
};

// Set once, before an editor opens. Without a host, menus and dialogs do
// nothing (questions answer No, file dialogs are cancelled).
void setHost(Host host);

} // namespace med::hlgui
