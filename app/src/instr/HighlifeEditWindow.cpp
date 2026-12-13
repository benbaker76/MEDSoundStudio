#include "instr/HighlifeEditWindow.h"

#include "Commands.h"
#include "instr/InstrCommands.h"
#include "instr/InstrCommon.h"
#include "ui/HostEvents.h"
#include "ui/Startup.h"

#include <med/HighLife.h>
#include <med/Host.h>
#include <med/Song.h>

#include <string>

namespace instr {

namespace {

// g_highlifeEditWindow (0xDC09EC): the window when it is open. It never
// is here (see the header).
bool g_windowOpen = false;
// g_highlifeEditInstr (0xDC09F0): the instrument whose editor it showed.
int g_editInstr = -1;

// instrument idx's HighLife instance, when it is a HighLife instrument
med::HighLifeInstrument* HighLifeOf(int idx)
{
    med::Song* s = CurSong();
    if (!s || unsigned(idx) >= 0x3F)
        return nullptr;
    med::Instrument* in = s->instrument(unsigned(idx));
    if (!in || in->type != med::InstrumentType::HighLife)
        return nullptr;
    return in->highLife.get();
}

// the editor's close (vtable +116 -> editor +16) when it is open (CHighLife+396)
void CloseEditorOf(int idx)
{
    if (med::HighLifeInstrument* hl = HighLifeOf(idx))
        if (hl->isEditorOpen())
            hl->closeEditor();
}

} // namespace

// 0x44A0E0
void HighlifeEditWindow::ShowForCurrentInstrument(bool show)
{
    med::Song* s = CurSong();
    if (!s)
        return;
    if (g_editInstr != s->curInstrument)
        CloseEditorOf(g_editInstr);
    if (!show && !g_windowOpen)
        return;
    const int cur = s->curInstrument;
    if (unsigned(cur) < 0x3F) {
        med::Instrument* in = s->instrument(unsigned(cur));
        const std::string title = "HighLife Editor: " + in->name;
        if (in->type == med::InstrumentType::HighLife && in->highLife) {
            med::HighLifeInstrument* hl = in->highLife.get();
            if (hl->isEditorOpen())
                hl->closeEditor();
            // MWindow::createWindow("HighLifeEdWClass", title, ...) and
            // the editor's open(hwnd): there is no native window to give it
            g_windowOpen = hl->openEditor(nullptr);
            g_editInstr = cur;
            if (!g_windowOpen)
                med::host().showStatusTimed(title + " - HighLife's own editor is not available in this version");
            return;
        }
    }
    // "Not a highlife instrument." in the window's title
    if (show)
        med::host().showStatusTimed("Not a highlife instrument.");
    g_editInstr = cur;
}

// 0x447A10
void HighlifeEditWindow::OnClose()
{
    med::Song* s = CurSong();
    if (s && g_editInstr != s->curInstrument)
        CloseEditorOf(g_editInstr);
    if (s)
        CloseEditorOf(s->curInstrument);
    g_windowOpen = false;
}

// cmd_highlifeEditor (0x44A3B0, command 40310)
void CmdHighlifeEditor()
{
    HighlifeEditWindow::ShowForCurrentInstrument(true);
}

MED_UI_STARTUP(60)
{
    commands::Register(40310, {CmdHighlifeEditor});
    // OctaMEDWin's instrument selection called ShowForCurrentInstrument(false)
    // (0x44B53F); every change of the current instrument reaches the
    // instrument list's message 0x8100 here.
    ui::OnInstrMsg(med::InstrWindow::InstrumentList, [](med::InstrMsg msg, uintptr_t, intptr_t) {
        if (msg == med::InstrMsg::Refresh)
            HighlifeEditWindow::ShowForCurrentInstrument(false);
    });
}

} // namespace instr
