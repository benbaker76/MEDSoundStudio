// InstrParamDlg: MED's "Instrument Properties" dialog (DIALOG 114,
// cmd_instrumentParams 0x4487B0), modeless. Every control is bound to the
// current instrument through the control table at 0xD51380 (CtrlTable.h);
// the dialog follows the current instrument through the refreshes libmed
// sends (Instrument::refresh and the setters' refreshControl calls).
#pragma once

#include "dialogs/Dialog.h"
#include "instr/CtrlTable.h"

namespace instr {

class InstrParamDlg : public ui::Dialog {
public:
    // 0x4536F0: MDialog(114, parent, modeless); NoteAndFreq::registerClass
    // (the framework registers NoteAndFreqClass at start-up).
    InstrParamDlg();
    // 0x4554E0 (scalar deleting destructor): the MDialog's.

    // 0x4536E0 / 0x456760 (getControlTable): the table, 0xD51380 in MED.
    // 0x4536E0 returned 0xD50BA0 (two MIDI preset name edits, 1036 / 1038)
    // and 0x4554D0 0xD50FE8 (the following dialogs' tables): both are
    // other dialogs' vtable slots folded at those addresses.
    CtrlTable& InstrControlTable() { return table_; }

    // 0x453F40: "[do not change preset]" (string 375) and the 128 programs
    // of the current instrument's device and bank ("%ld %s").
    static void FillProgramCombo(ui::Dialog& dlg, int id);
    // 0x4540A0: the banks of the current instrument's device ("%ld %s").
    static void FillBankCombo(ui::Dialog& dlg, int id);
    // 0x4559C0: for a VSTi, the plugin's name and the output mix group
    // ("%02ld: %s") after "Plugin: " / "Out group: " on buttons 1542 /
    // 1544; true (enabled) when the instrument is a VSTi. It is the getter
    // of 1542..1544, so a refresh of any of them redoes both labels.
    static bool UpdateMixGroupLabels();
    // 0x455DB0: the current sub-song's mix groups as a popup under button
    // 1544; the chosen one becomes the VSTi's output group (+156).
    static void ShowMixGroupMenu();
    // 0x456430 (not a Hex-Rays function): "(no plugin)" and the FXEngine's
    // instruments as a popup under button 1542; the old plugin is closed
    // and deleted, the chosen one created.
    static void ShowPluginMenu();

protected:
    void OnInit() override;
    void OnCommand(int id, int code) override;
    void OnScroll(int id, int pos) override;

private:
    CtrlTable table_;
};

// 0x454700: the 256 MIDI out ports' device names.
void FillMidiDeviceCombo(ui::Dialog& dlg, int id);

} // namespace instr
