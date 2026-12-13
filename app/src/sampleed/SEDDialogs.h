// The sample editor's dialogs (ui.sampleed): SEDAdjustDCDlg 128, SEDVolumeDlg
// 129, SEDFilterDlg 130, SEDPitchChgDlg 131, SEDCreateNoiseDlg 132,
// SEDSettingsDlg 133, SEDMixDlg 134, SEDEchoDlg 136, SEDCreateChordDlg 137,
// SEDWorkspaceDlg 138, SEDNewDlg 139, SEDRecordDlg 140, SEDTimeStretchDlg
// 168, SEDComprExpDlg 169.
//
// MED wrote them as MDialogs with a control table (CtrlDesc[], 40 bytes an
// entry, returned by each class's controlTable / getDescriptor): control id,
// kind, setter / getter and the Config option it edits; DialogManager
// (g_app+552) did the rest. The tables were read from MED.exe (0xD560E8
// ..0xD57970) and are SEDDlg::Bind lists here; SEDDlg is the DialogManager
// part they need. OK closed the dialog, then ran the class's onOK (vtable
// +4): the sampleEd_apply* functions, which read the options back and call
// the window's operation. All but the workspace and new-sample dialogs
// were modeless.
#pragma once

#include "dialogs/Dialog.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace sampleed {

class SEDDlg : public ui::Dialog {
public:
    // CtrlDesc's kinds (+4).
    enum Kind {
        Note = 0,         // a custom control (NoteAndFreqClass / NoteButtonClass): get / set messages
        Check = 1,        // check box: the option 0 / 1
        Edit = 2,         // edit: the option, signed (setWindowTextSigned), committed by 0x810A
        Custom = 3,       // static text from a function (getWindowTextAlloc)
        Button = 4,       // a push button running a function
        Text = 5,         // static text: a function's value, unsigned (setWindowTextUnsigned)
        Scroll = 7,       // scroll bar / track bar: the option, its Config range
        Spin = 8,         // up-down: the preceding edit's option and range
        Radio = 9,        // first radio button of a group: the option = the button's index
        RadioMember = 10, // the group's other buttons
        Combo = 11,       // combo box: the option = the selection; `fill` adds the items
        ScrollText = 14,  // static text showing the preceding scroll bar's option, signed
    };
    struct Bind {
        int id = 0;
        Kind kind = Check;
        int option = 0;                       // Config id (+32)
        std::function<void()> run;            // Button: the callback (+16)
        std::function<long()> value;          // Text: the getter
        std::function<std::string()> text;    // Custom: the text getter
        std::function<void(ui::Dialog&, int id)> fill;  // Combo: CB_ADDSTRING the items (+36)
        uint32_t setMsg = 0, getMsg = 0;      // Note: the control's messages
        int minimum = 0, maximum = 0;         // Scroll without a Config range (+24 / +28)
    };

    SEDDlg(int resourceId, std::vector<Bind> binds, void (*onOk)());
    // The classes' scalar deleting destructors, all MDialog::~MDialog + delete:
    // 0x492F30 SEDWorkspaceDlg, 0x493940 SEDNewDlg, 0x4955C0 SEDAdjustDCDlg,
    // 0x4955E0 SEDVolumeDlg, 0x495600 SEDPitchChgDlg, 0x495620 SEDMixDlg,
    // 0x495640 SEDFilterDlg, 0x495660 SEDEchoDlg, 0x495680 SEDCreateNoiseDlg,
    // 0x4956A0 SEDCreateChordDlg, 0x4956C0 SEDComprExpDlg, 0x4956F0
    // SEDTimeStretchDlg, 0x495710 SEDSettingsDlg, 0x495730 SEDRecordDlg.
    ~SEDDlg() override;

    // DialogManager::refreshControl for every bound control (or one id).
    void Refresh(int id = 0);

protected:
    void OnInit() override;
    void OnCommand(int id, int code) override;
    void OnScroll(int id, int pos) override;
    void OnText(int id, const std::string& text) override;

private:
    const Bind* find(int id) const;
    int optionOf(size_t index) const;       // a Spin's / ScrollText's option: the preceding entry's
    void rangeOf(size_t index, int* lo, int* hi) const;
    void setOption(int option, int value);
    void commitEdit(int id);
    void refreshAt(size_t index);

    std::vector<Bind> binds_;
    void (*onOk_)();
    std::set<int> typed_;   // edits typed into since their last commit
    int refreshSub_ = -1;
};

// The vtable +4 (onOK) functions (ui.sampleed, 0x49B430..0x49B900) and
// SEDCreateChordDlg::updateChordNotes (0x4932E0, the chord options' onChange).
void SampleEdApplyAdjustDC();         // 0x49B430
void SampleEdApplyNewLength();        // 0x49B460
void SampleEdApplyVolume();           // 0x49B570
void SampleEdApplyChangeRate();       // 0x49B6D0
void SampleEdApplyMix();              // 0x49B710
void SampleEdApplyFilter();           // 0x49B740
void SampleEdApplyEcho();             // 0x49B790
void SampleEdApplyNoise();            // 0x49B7C0
void SampleEdApplyCompressExpand();   // 0x49B7F0
void SampleEdApplyChord();            // 0x49B820
void SampleEdApplyTimeStretch();      // 0x49B890
void SampleEdApplyRecord();           // 0x49B900
void UpdateChordNotes();              // 0x4932E0
// SEDWorkspaceDlg::setWorkspaceSize (0x492E30): options 1921..1923 for a size in frames.
void SetWorkspaceSize(int samples);
// SEDRecordDlg::getRecordRate (0x493A10)
int GetRecordRate();

// The dialogs as MED's SampleEdWin::run*Dlg created them.
std::unique_ptr<SEDDlg> MakeAdjustDCDlg();       // 128
std::unique_ptr<SEDDlg> MakeVolumeDlg();         // 129
std::unique_ptr<SEDDlg> MakeFilterDlg();         // 130
std::unique_ptr<SEDDlg> MakePitchChgDlg();       // 131
std::unique_ptr<SEDDlg> MakeCreateNoiseDlg();    // 132
std::unique_ptr<SEDDlg> MakeSettingsDlg();       // 133
std::unique_ptr<SEDDlg> MakeMixDlg();            // 134
std::unique_ptr<SEDDlg> MakeEchoDlg();           // 136
std::unique_ptr<SEDDlg> MakeCreateChordDlg();    // 137
std::unique_ptr<SEDDlg> MakeWorkspaceDlg();      // 138 (0x492EA0)
std::unique_ptr<SEDDlg> MakeNewDlg();            // 139
std::unique_ptr<SEDDlg> MakeRecordDlg();         // 140
std::unique_ptr<SEDDlg> MakeTimeStretchDlg();    // 168
std::unique_ptr<SEDDlg> MakeComprExpDlg();       // 169

} // namespace sampleed
