// GenSlideDlg (vftable B5CB4C): MED's DIALOG 162 "Generate Slide"
// (modeless): start and end commands (pickers 1390 / 1391; the end one has
// no combo box and follows the start's command) and Generate Slide over
// the marked range (EditOps::generateCmdSlide).
#pragma once

#include "dialogs/song/CtrlDescDialog.h"

namespace song {

class GenSlideDlg : public CtrlDescDialog {
public:
    GenSlideDlg();   // 0x44DEC0

protected:
    void OnInit() override;

private:
    // 0x44DEB0 getHelpInfo: D50370 there is InsertCmdDlg's table (the two
    // getters are swapped in symbols.json); this dialog's is D50408.
    std::vector<CtrlDesc> Table();
    void OnStartCmdChanged();   // 0x44DF50
    void OnOK();                // 0x44E430
};

} // namespace song
