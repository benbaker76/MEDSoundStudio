// MED's SynthEdStretchDlg: DIALOG 145 "Stretch", opened from the synth editor's Tools
// menu over it (modal). Its edit 1284 / up-down 1285 are MED.cfg 2103,
// how many samples the range's start moves (CtrlDesc table 0x4A3970 SynthEdStretchDlg_getDescriptor); OK applies it
// (the vftable's onOK, SynthEdDlg::ApplyStretch 0x4A6390).
#pragma once

#include "dialogs/Dialog.h"

namespace synthed {

class SynthEdStretchDlg : public ui::Dialog {
public:
    SynthEdStretchDlg();
    // 0x4A6370 (MDialog dtor + delete)
    ~SynthEdStretchDlg() override = default;

protected:
    void OnInit() override;
    void OnCommand(int id, int code) override;
    void OnScroll(int id, int pos) override;

private:
    // DialogManager::refreshControl for 1284: MED.cfg 2103.
    void refresh();
};

} // namespace synthed
