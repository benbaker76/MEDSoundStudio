// MED's SynthEdVolDlg: DIALOG 144 "Change Volume", opened from the synth editor's Tools
// menu over it (modal). Its edit 1282 / up-down 1283 are MED.cfg 2102,
// the selected range's volume in percent (CtrlDesc table 0x4A3850 SynthEdVolDlg_getDescriptor); OK applies it
// (the vftable's onOK, SynthEdDlg::ApplyVolume 0x4A62B0).
#pragma once

#include "dialogs/Dialog.h"

namespace synthed {

class SynthEdVolDlg : public ui::Dialog {
public:
    SynthEdVolDlg();
    // 0x4A6290 (MDialog dtor + delete)
    ~SynthEdVolDlg() override = default;

protected:
    void OnInit() override;
    void OnCommand(int id, int code) override;
    void OnScroll(int id, int pos) override;

private:
    // DialogManager::refreshControl for 1282: MED.cfg 2102.
    void refresh();
};

} // namespace synthed
