// SampleEdWin (ui.sampleed, 0x491BA0..0x49BEC0): MED's sample editor window
// ("OctaSampleEdWClass", window id 2), here the Sample Editor panel
// (app/ui/panels/sample-editor.slint): MENU 127 as the panel's menu row,
// the toolbar with the length / range / rate fields, SampleWin (the
// waveform, GL slot 0x100) and the four-part status bar.
//
// MED created the window on cmd_openSampleEditor (0x448450) and destroyed it
// when it was closed; the object here lives while the panel is shown, so its
// undo history goes with the panel as MED's did with the window.
//
// The DSP is libmed's (med/SampleOps.h) and the undo stacks too
// (med/SampleEditHistory.h); the methods here are MED's window side of each
// operation: beginOperation / endOperation, the status text, the redraw and
// the song side effects. The messages MED's window received (0x500..0x509,
// 0x810A / 0x810B) are WndProc; libmed's arrive through ui::OnInstrMsg.
#pragma once

#include "sampleed/SampleWin.h"

#include <med/SampleEditHistory.h>
#include <med/SampleOps.h>

#include <cstdint>
#include <string>

namespace med {
class Instrument;
class Sample;
class Song;
} // namespace med

namespace sampleed {

// SampleEdWin's private window messages.
enum : uint32_t {
    SEW_SELECT_INSTRUMENT = 0x500,  // lParam = instrument (also from cmd_openSampleEditor)
    SEW_LOOP_CHANGED = 0x501,       // wParam = loop start, lParam = loop length
    SEW_SAMPLE_REPLACED = 0x502,    // lParam = instrument (keeps the view)
    SEW_LOOP_DRAGGED = 0x503,       // wParam 1 = end, lParam = frame (SampleWin's flags)
    SEW_FREEHAND_OFF = 0x504,       // the freehand toolbar button released
    SEW_RANGE_EDITS = 0x505,        // wParam / lParam: refresh edit 106 / 107
    SEW_VIEW_SIZE = 0x506,          // status part 0: string 411 with the view length
    SEW_DEFAULT_FREQ = 0x507,       // lParam = Hz (Instrument::setDefaultFreq)
    SEW_PLAY_MARKER = 0x508,        // wParam = SampleData*, lParam = frame
    SEW_STATUS_TEXT = 0x509,        // lParam = const char* (status part 3)
    SEW_EDIT_COMMIT = 0x810A,       // MED's edit subclass: Enter / Tab / focus lost
    SEW_EDIT_CANCEL = 0x810B,       // Esc
};

// g_sedZoomRangeMode (0xDC87B4): the freehand-drawing toolbar button (40168).
extern bool g_sedZoomRangeMode;

class SampleEdWin {
public:
    // 0x497600
    SampleEdWin();
    // 0x497720 (0x4978A0 the deleting form)
    ~SampleEdWin();
    SampleEdWin(const SampleEdWin&) = delete;
    SampleEdWin& operator=(const SampleEdWin&) = delete;

    // 0x491BA0: g_sampleEdWin, null while the panel is closed.
    static SampleEdWin* GetInstance();

    // 0x494340: the window's controls (here: the panel's fields), the view.
    void Create();
    // 0x496170: MED's window procedure for its private messages.
    intptr_t WndProc(uint32_t msg, uintptr_t wParam, intptr_t lParam);
    // 0x49BEC0: WM_COMMAND (menu, toolbar and the toolbar's edits).
    bool OnCommand(int id);
    // 0x494630 (onInitMenuPopup): whether MENU 127's item / the toolbar's
    // button is enabled; MED greyed them per popup when it opened.
    bool CommandEnabled(int id) const;
    // 0x49BA50: WM_KEYDOWN (from SampleWin), true when used.
    bool OnKeyDown(int vk, bool shift, bool control, bool alt);
    // 0x49BB50: WM_CHAR (the Ctrl+letter accelerators), true when used.
    bool OnChar(int ch);

    // ---- the window ------------------------------------------------------------
    // 0x491C80
    void UpdateTitle(bool apply);
    // 0x491D50: WM_SIZE laid out the toolbar, status bar and view (Slint layout here).
    void OnSize();
    // 0x491DB0: status parts 1 and 2
    void UpdateStatusBar();
    // 0x491F70: status part 3
    void SetStatusText(const char* s);
    // 0x492220: vfunc +104(1): closes the window (MENU 127 "Exit Sample Editor")
    void Redraw();
    // 0x494BB0
    void DebugDump(const char* label) const;
    // 0x492890: the selection clamped to the sample, channels reset, 0x505
    void ClampRange();

    // ---- File menu --------------------------------------------------------------
    // 0x491FB0: (despite its name) loads an instrument file into the current slot
    void OnSaveSample();
    // 0x492020: saves the sample in a format chosen by its channels and width
    void OnSaveSampleAs();
    // 0x4921F0: "Flush Sample": deletes the instrument
    void OnClearInstrument();
    // 0x494C00: SEDNewDlg (139), modal
    void RunNewSampleDlg();
    // 0x495540: SEDRecordDlg (140)
    void RunRecordDlg();

    // ---- Edit menu --------------------------------------------------------------
    // 0x497CF0 / 0x497D20
    void Undo();
    void Redo();
    // 0x497BA0 / 0x497C30
    void DoUndo();
    void DoRedo();
    // 0x494300 / 0x494320
    bool CanUndo() const;
    bool CanRedo() const;
    // 0x498040: cutRange(sel.start, sel.end + 1, to the clipboard)
    void Cut();
    // 0x496650: the selection to g_sampleClipboard
    void CopyRangeToClipboard();
    // 0x4981A0: cutRange(sel.start, sel.end + 1) without the clipboard
    void EraseRange();
    // 0x4981D0: cutRange(sel.start, length - 1)
    void EraseToEnd();
    // 0x492240
    void SelectAll();
    // 0x498580: cropTo(sel.start, sel.end + 1) when the selection has 2+ frames
    void CropToSelection();
    // 0x494C80: SEDAdjustDCDlg (128)
    void RunAdjustDcDlg();
    // 0x4929E0: the default of the Adjust DC dialog
    int GetRangeDcOffset() const;

    // ---- Tools menu -------------------------------------------------------------
    // 0x494D00: "Play Copy Buffer": previews g_sampleClipboard
    void PlayClipboard();
    // 0x4966F0: "Discard Copy Buffer": the clipboard resized to nothing
    void ClipboardToMono();
    // 0x494DE0: SEDWorkspaceDlg (138), modal
    void RunWorkspaceDlg();
    // 0x492290: "Play Tuning Tone": previews g_sampleCopyBuffer, looped
    void PlayCopyBuffer();
    // 0x4922E0: "Copy Selection as Command 19": a 1x1 range with command 19
    void CopyRangeStartAsOffsetCmd();
    // 0x495440: "Copy Entire Sample" (toolbar)
    void CopyToClipboard();

    // ---- Effects menu (dialogs: sampleed/SEDDialogs.h) --------------------------
    void RunVolumeDlg();        // 0x494E50 (129)
    void RunPitchChangeDlg();   // 0x494ED0 (131)
    void RunMixDlg();           // 0x494F50 (134)
    void RunFilterDlg();        // 0x494FD0 (130)
    void RunEchoDlg();          // 0x495050 (136)
    void RunCreateNoiseDlg();   // 0x4950D0 (132)
    void RunCreateChordDlg();   // 0x495150 (137)
    void RunComprExpDlg();      // 0x4951D0 (169)
    void RunTimeStretchDlg();   // 0x495250 (168)
    void RunSettingsDlg();      // 0x4952D0 (133)
    // 0x492BC0: the loop length with the best autocorrelation (SampleOps::findBestPeriod)
    int FindBestPeriod();

    // ---- Loop menu --------------------------------------------------------------
    void ZoomToLoop();                       // 0x4923B0
    void PlayLoop();                         // 0x492400
    void CopyLoop();                         // 0x492450
    void PasteLoop();                        // 0x492490
    void LoopRange();                        // 0x4924C0
    void LoopView();                         // 0x492500
    void LoopAll();                          // 0x492530
    void LoopPointToPrevZero(bool end);      // 0x492560
    void LoopPointToNextZero(bool end);      // 0x492600
    void LoopStartNextZeroEndPrevZero();     // 0x4926B0 "Find Zeros (In)"
    void LoopEndNextZeroStartPrevZero();     // 0x492700 "Find Zeros (Out)"
    void SelectLoop();                       // 0x495350
    void DeleteBeforeLoop();                 // 0x4989A0
    void DeleteAfterLoop();                  // 0x4989D0

    // ---- view / play (toolbar) -------------------------------------------------
    void ZoomIn();                           // 0x492750
    void ZoomOut();                          // 0x492780
    void ShowAll();                          // 0x4927B0
    void ZoomToRange();                      // 0x4953C0
    void SelectView();                       // 0x495400
    void ToggleRangeZoom();                  // 0x4927D0 (freehand drawing)
    void PlayView();                         // 0x4928E0
    void PlayRange();                        // 0x492930
    static void StopPlay();                  // 0x4929C0

    // ---- the toolbar's fields ---------------------------------------------------
    void OnLengthEdit();                     // 0x49BCA0 (edit 105)
    void OnRangeStartEdited();               // 0x4954A0 (edit 106)
    void OnRangeEndEdited();                 // 0x4954F0 (edit 107)
    void OnNoteFreqChanged();                // 0x492980 (108)

    // ---- the undo bracket -------------------------------------------------------
    // 0x4970F0
    void BeginOperation();
    // 0x497B30 (0x497D50 SampleEdOperationGuard's destructor calls it)
    void EndOperation();
    // 0x496070: commits a sample as the instrument's (creating it from
    // Config 1935..1937 when the slot is empty), then 0x502.
    void SetOrCreateSample(const med::Sample& s);

    // ---- the window side of libmed's SampleOps (core.sampleops) ----------------
    void SilenceRange();                                   // 0x497D60
    void CropTo(int start, int end);                       // 0x497E50
    void CutRange(int start, int end, bool toClipboard);   // 0x497F00
    void PasteInsert();                                    // 0x498060
    void PasteReplace();                                   // 0x4980F0
    void ReverseRange();                                   // 0x4981F0
    void InvertRange();                                    // 0x498400
    void TrimSilence();                                    // 0x4985A0
    void SwapWithClipboard();                              // 0x4986D0
    void ToggleSign();                                     // 0x498810
    void ReplaceWithClipboard();                           // 0x498A00
    void AdjustDC(int offset);                             // 0x498AB0
    void VolumeRamp(int startPct, int endPct, bool normalize);   // 0x498C30
    void ChangeRate(int newRate, int oldRate);             // 0x498F00
    void MixClipboard(int clipVolPct, int origVolPct);     // 0x4990D0
    void FirFilter(int type, int freq1, int freq2, int gain);    // 0x4994F0
    med::TimeStretchResult TimeStretch(float percent, unsigned grainSize);  // 0x499BD0
    void AddNoise(int amount);                             // 0x49A140
    void Echo(int delayMs, int feedbackPct);               // 0x49A330
    void SetLength(int newLen, unsigned mode);             // 0x49A630
    void CreateChord(uint8_t base, uint8_t n1, uint8_t n2, uint8_t n3, bool shortest, bool normalize);  // 0x49A860
    void RecordSample(int device, int rate);               // 0x49AAF0 (SampleRecorder.h)
    void CompressExpand(int amount);                       // 0x49AF70
    void RemoveDC();                                       // 0x49BC80

    // ---- state ------------------------------------------------------------------
    // The current sample (+116): the song's sample of instrIdx, null when the
    // slot has none (or an empty one).
    med::Sample* Current() const { return cur_; }
    med::Instrument* Instr() const { return instr_; }
    int InstrIndex() const { return instrIdx_; }
    med::SampleEditHistory& History() { return history_; }
    SampleWin& View() { return view_; }
    // The panel's scroll bars (SampleWin::updateScrollBars).
    void SetScrollBars(int hMax, int hPage, int hPos, bool hEnabled, int vMax, int vPos, bool vEnabled);
    // The song as the window last saw it; a different one re-selects (0x500).
    void Sync();
    // The song or the slot's sample changed under the window (a song loaded,
    // the sample removed): +116 must not be used until Sync.
    bool Stale() const;

private:
    void setStatus(int part, const std::string& text);
    void setRangeEdits(bool start, bool end);
    void enableFields(bool length, bool range, bool rate);
    void setLengthText(int v);
    void setRateText(int hz);
    void refreshCommands();
    void selectInstrument(bool replaced, int idx);

    SampleWin view_;                     // +24
    med::Sample* cur_ = nullptr;         // +116
    med::SampleEditHistory history_;     // +120 work, +276 undo, +308 redo, +340 count, +344 depth
    int32_t instrIdx_ = 0;               // +132
    med::Instrument* instr_ = nullptr;   // +136
    std::string title_;                  // +148
    med::Song* song_ = nullptr;          // the song +116 / +136 point into
};

// sampleEd_createNewSample (0x496DE0): SEDNewDlg's OK.
void SampleEdCreateNewSample();
// The app_notifySongModified (0x434E00) MED called round every edit.
void NotifySongModified();

} // namespace sampleed
