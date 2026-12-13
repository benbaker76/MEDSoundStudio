// msgBox (0x4B0740) / msgBoxStr (0x4B07B0): MessageBoxIndirect with MED's
// caption (string 284) over the main window and a help callback
// (msgBox_helpCallback 0x4B0720: HtmlHelp with the box's context id). As
// ui::MessageBox (dialogs/MessageBox.h), the answer comes to `done`.
#pragma once

#include <functional>
#include <string>

namespace framework {

void MsgBox(const std::string& text, unsigned style, unsigned helpId = 0, std::function<void(int result)> done = {});
void MsgBoxStr(int strId, unsigned style, unsigned helpId = 0, std::function<void(int result)> done = {});

} // namespace framework
