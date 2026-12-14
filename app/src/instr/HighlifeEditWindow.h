// HighlifeEditWindow: the window MED opened for a HighLife instrument's own
// editor (class HighLifeEdWClass, "HighLife Editor: <name>";
// cmd_highlifeEditor 0x44A3B0, menu 40310). MED gave HighLife's Win32
// editor (CHighLifeEditor, the instrument's vtable +116) the window to draw
// in; here libmed runs that editor on its own windows.h and gives its pixels
// (med::HighLifeInstrument::editorPixels), which a GL view in the window
// layer (app/ui/panels/highlife.slint) shows. The editor's menus, message
// boxes and file dialogs are the program's (med::hlgui::Host, set here).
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
    static bool IsOpen();
};

} // namespace instr
