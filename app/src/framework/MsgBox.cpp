#include "framework/MsgBox.h"

#include "dialogs/MessageBox.h"

#include <med/Host.h>

namespace framework {

// 0x4B0740 (the help button, MB_HELP, has no place in ui::MessageBox:
// helpId is kept for msgBox_helpCallback's context, framework::ShowHelpContext)
void MsgBox(const std::string& text, unsigned style, unsigned helpId, std::function<void(int)> done)
{
    (void)helpId;
    ui::MessageBox(text, med::loadStr(284), style, std::move(done));
}

// 0x4B07B0
void MsgBoxStr(int strId, unsigned style, unsigned helpId, std::function<void(int)> done)
{
    MsgBox(med::loadStr(strId), style, helpId, std::move(done));
}

} // namespace framework
