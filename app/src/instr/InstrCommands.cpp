// cmd_instrumentParams (app, 0x4487B0). cmd_instrumentList (0x448930),
// cmd_instrumentPool (0x4486B0) and cmd_highlifeEditor (0x44A3B0) are
// beside their windows (InstrListWin.cpp, IPoolWin.cpp,
// HighlifeEditWindow.cpp).

#include "Commands.h"
#include "instr/InstrCommands.h"
#include "instr/InstrParamDlg.h"
#include "ui/Startup.h"

#include <memory>

namespace instr {

// 0x4487B0 (commands 40080 and 40105): InstrParamDlg, modeless; an open one
// stays (MDialog::show brought it to the top).
void CmdInstrumentParams()
{
    if (ui::OpenDialog(114))
        return;
    ui::Dialog::Show(std::make_unique<InstrParamDlg>());
}

MED_UI_STARTUP(60)
{
    commands::Register(40080, {CmdInstrumentParams});
    commands::Register(40105, {CmdInstrumentParams});
}

} // namespace instr
