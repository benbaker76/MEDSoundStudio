// MessageBoxA in the window (app/ui/msgbox.slint). MED's call was modal and
// returned the button; here the event loop goes on and `done` gets it, so
// what MED did after MessageBox returned goes in the callback:
//
//     if (MessageBoxA(hwnd, text, caption, MB_YESNO) == IDYES) save();
//  ->
//     ui::MessageBox(text, caption, ui::MB_YESNO, [](int r) { if (r == ui::IDYES) save(); });
//
// One box at a time; a second one waits until the first is answered.
#pragma once

#include <functional>
#include <string>

namespace ui {

// MessageBoxA's flags (the ones MED used) and results.
constexpr unsigned MB_OK = 0x0, MB_OKCANCEL = 0x1, MB_ABORTRETRYIGNORE = 0x2, MB_YESNOCANCEL = 0x3, MB_YESNO = 0x4,
                   MB_RETRYCANCEL = 0x5;
constexpr unsigned MB_ICONHAND = 0x10, MB_ICONERROR = 0x10, MB_ICONQUESTION = 0x20, MB_ICONEXCLAMATION = 0x30,
                   MB_ICONWARNING = 0x30, MB_ICONASTERISK = 0x40, MB_ICONINFORMATION = 0x40;
constexpr unsigned MB_DEFBUTTON2 = 0x100, MB_DEFBUTTON3 = 0x200;
constexpr int IDABORT = 3, IDRETRY = 4, IDIGNORE = 5, IDYES = 6, IDNO = 7;
// (IDOK 1 and IDCANCEL 2 are in dialogs/Dialog.h.)

void MessageBox(const std::string& text, const std::string& caption, unsigned flags = MB_OK,
                std::function<void(int result)> done = {});
bool MessageBoxShown();

} // namespace ui
