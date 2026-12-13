// MED's Synthetic Sound Editor: SynthEdDlg, DIALOG 142 with MENU 143, a
// modeless dialog (ui.synthed 0x4A31D0..0x4A7CB0). It edits the current
// instrument's SynthSound: its waveforms (1240, SynthWaveCtrl) against a
// scratch wave (1241), and its volume / waveform programs (1280,
// SynthProgCtrl).
//
// Here it is a window over the main window (app/ui/panels/synth-editor.slint:
// a WinDialog with the menu row over the generated D142Body), and this
// class is the ui::Dialog for 142 Embed-ded in it. MED's DialogManager
// drove most of its controls from a CtrlDesc table (SynthEdDlg_getDescriptor
// 0x4A7B20, unk_D58728): the table's handlers (not Hex-Rays functions, read
// off the disassembly) are the Ctrl* methods below.
//
// The editor's state was file statics in MED (g_synthEdSound, the scratch
// and undo waves ...); they stay statics in SynthEdDlg.cpp, so the scratch
// wave and the undo survive closing the editor, as in MED.
#pragma once

#include "dialogs/Dialog.h"
#include "ui/PopupMenu.h"

#include <cstdint>
#include <vector>

namespace med {
struct SynthWave;
}

namespace synthed {

class SynthWaveCtrl;
class SynthProgCtrl;

class SynthEdDlg : public ui::Dialog {
public:
    // 0x4A7620
    SynthEdDlg();
    // 0x4A76A0 (MDialog dtor + delete)
    ~SynthEdDlg() override;

    // 0x448500 cmd_openSynthEditor: the editor, showing the current instrument.
    static void Open();
    // The open editor, nullptr if none.
    static SynthEdDlg* Current();

    // 0x4A4F20: MED's 0x500..0x507 (0x500 from the instrument's song and
    // cmd_openSynthEditor, the rest from the dialog's controls).
    bool OnUserMessage(uint32_t msg, int ctrlId, intptr_t lParam);
    // MENU 143's popup `index` at (x, y), window coordinates.
    void ShowMenu(int index, float x, float y);
    // The commands of MENU 143 (0x4A7CB0's menu cases).
    void MenuCommand(int id);
    // 0x4A3700 (WM_INITMENU): which entries of MENU 143 are enabled.
    static bool MenuEnabled(int id);
    // DialogManager::refreshControl (0x451E00, loc_44EEB0) for one of the
    // CtrlDesc table's controls.
    void RefreshControl(int id);

    // The volume and stretch dialogs' OK (their vftable's onOK).
    // 0x4A62B0
    static void ApplyVolume();
    // 0x4A6390
    static void ApplyStretch();

protected:
    // 0x4A5300
    void OnInit() override;
    // 0x4A7CB0, and DialogManager::handleControlCommand (0x452080) for the
    // CtrlDesc table's buttons, check box and radio buttons.
    void OnCommand(int id, int code) override;
    // DialogManager::handleScroll (0x4522D0): the up-downs set their
    // buddy's value.
    void OnScroll(int id, int pos) override;

private:
    // 0x4A31D0 (WM_DESTROY)
    void onDestroyCleanup();
    void close(int result);

    // ---- the CtrlDesc table (DialogManager::refreshControl, loc_44EEB0) ----
    void refreshControls(const int* ids);
    void refreshAll();
    void setValue(int id, int value);

    // ---- menu commands ------------------------------------------------------
    // 0x4A7B30
    void newSynthSound();
    // 0x4A3570
    void loadSynthSound();
    // 0x4A35D0
    void saveSynthSound();
    // 0x4A6190
    void openVolumeDlg();
    // 0x4A6210
    void openStretchDlg();

    // ---- the editor's operations (statics in MED, on its globals) ------------
    static SynthWaveCtrl* waveCtrl(int id);
    static SynthProgCtrl* progCtrl();
    // 0x4A36E0
    static void rememberWaveIndex();
    // 0x4A4D30
    static bool hasCurrentWave();
    // 0x4A4D80
    static void drawWaveCtrl(int which);
    // 0x4A4E80
    static med::SynthWave* waveForCtrl(int ctrlId);
    // 0x4A4EB0
    static void saveUndoWave(int which);
    // 0x4A5670
    static void copyOrCutWaveRange(bool cut);
    // 0x4A58A0
    static void clearWaveRange();
    // 0x4A5930
    static void doubleFrequency();
    // 0x4A5A20
    static void reverseWaveRange();
    // 0x4A5AF0
    static void insertWaveSample();
    // 0x4A5B90
    static void deleteWaveSample();
    // 0x4A5D10 .. 0x4A6130
    static void genSine();
    static void genTriangle();
    static void genSquare();
    static void genSawUp();
    static void genSawDown();
    static void genNoise();
    static void clearWave();
    // 0x4A66C0
    static void deleteCurrentWave();
    // 0x4A76C0
    static void morphWaves();
    // 0x4A7970
    static void insertWave();
    // 0x4A7A90
    static void appendWave();

    // the table's button handlers that were not functions of their own
    static void copyToWave();          // 0x4A53B0 "< Copy"
    static void copyToScratch();       // 0x4A5400 "Copy >"
    static void exchangeWaves();       // 0x4A54A0 "< Exchange >"
    static void mixWaves();            // 0x4A5520 "< Mix"
    static void addWaves();            // 0x4A5590 "< Add"
    static void undoWave();            // 0x4A5600 "Undo"
    static void deleteLastWave();      // 0x4A67B0 "Del Last"
    static void selectAll();           // 0x4A32C0 "All"
    static void pasteWaveRange();      // 0x4A57E0 "Paste"
    // 0x4A5C40: the wave number's setter
    static bool setCurrentWaveIndex(int index);
};

} // namespace synthed
