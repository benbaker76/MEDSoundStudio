// HighlifeEditWindow: the window MED opened for a HighLife instrument's own
// editor (class HighLifeEdWClass, 776 x 424, "HighLife Editor: <name>";
// cmd_highlifeEditor 0x44A3B0, menu 40310). MED gave HighLife's Win32
// editor (CHighLifeEditor, the instrument's vtable +116) the window to draw
// in. That editor is not built in this port (med::HighLifeInstrument::
// openEditor returns false: docs/PLAN.md, HighLife), so no window can be
// shown: the command says so in the status bar, with the title MED's
// window would have had.
#pragma once

namespace instr {

class HighlifeEditWindow {
public:
    // 0x44A0E0: closes the editor of the instrument edited before (when it
    // is not the current one); with `show`, or while the window is open,
    // titles the window after the current instrument and opens its editor,
    // or titles it "Not a highlife instrument.".
    static void ShowForCurrentInstrument(bool show);
    // 0x447A10 (WM_CLOSE): closes the editors of the instrument edited
    // before and of the current one, forgets the window.
    static void OnClose();
    // 0x449A00 (scalar deleting destructor): MWindow's; there is no window.
};

} // namespace instr
