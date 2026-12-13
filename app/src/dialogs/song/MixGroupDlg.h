// MixGroupDlg (vftable B5DF74, no RTTI): MED's DIALOG 146 "Effects"
// (modeless): the current sub-song's mix groups (list 1286; group 0 is the
// master "Global Effects"), the tracks of the current group (1291), its
// effect (1292: none, echo, cross echo, reverb, VST stack), echo rate /
// depth (1293 / 1295) or the VST plug-in chain (1535, + - E), stereo
// separation (1296) and filter (1314, reset 1313).
#pragma once

#include "dialogs/song/CtrlDescDialog.h"

namespace song {

class MixGroupDlg : public CtrlDescDialog {
public:
    MixGroupDlg();   // 0x45D740

    // 0x45E780 MixGroupDlg::fillGroupList: "%02ld: %s" per group.
    void FillGroupList();
    // 0x45EA40 MixGroupDlg::fillPluginList: the plug-ins of the current
    // group's chain ("???" for an empty slot); no slot selected.
    void FillPluginList();
    // 0x45DC50 fillSubSongNamedList: "%02ld: %s" per track (names of the
    // sub-song's tracks), then 1291 refreshed.
    void FillTrackList();
    // 0x45F620 MixGroupDlg::addPluginMenu: the FX engine's effects as a
    // menu under '+'; the chosen one appended to the chain.
    void AddPluginMenu();

private:
    std::vector<CtrlDesc> Table();   // 0xD52D80 (getControlTable 0x45F880)
    // 0x45F0F0 MixGroupDlg::updateEffectControls: the plug-in chain's
    // controls for effect type 4, else the echo controls; returns the delay.
    int UpdateEffectControls(bool* enable);
    void RemovePlugin();   // 0x45EC10
    void EditPlugin();     // 0x45EF70
};

} // namespace song
