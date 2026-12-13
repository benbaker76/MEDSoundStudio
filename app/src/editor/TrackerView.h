// The tracker: the port of MED's TrackerWin (ui.tracker, vftable 0xB60A7C,
// embedded in OctaMEDWin at +60, i.e. g_app+676) in GL slot 1.
//
// MED's TrackerWin was a window with scroll bars holding child windows:
// LineNumberWin (+24, left of it in the main window), and per track of the
// current block a TrackDataWin (+60[64]) under a TrackHdrWin (+316[64]).
// Here they are parts of this one GlWidget (app/src/tracker/), laid out as
// MED placed them: line numbers, then the tracks scrolled horizontally,
// their headers above, the edit line fixed in the middle (cursorY) with
// the block scrolling past it; scroll bars right and below.
//
// The edit cursor and selection live in med::app().edit (where libmed's
// edit operations read them: TrackerWin+576 current track, +684..+712
// selection, OctaMEDWin+852 command page); the edit line is the current
// sub-song's PlayPosition, which follows what is heard while playing.
#pragma once

#include "editor/GlWidget.h"
#include "tracker/LineNumberWin.h"
#include "tracker/TrackDataWin.h"
#include "tracker/TrackHdrWin.h"

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace med {
class Block;
}

namespace slint {
struct Timer;
}

namespace editor {

// The views' ground (EditorHost::Ground: the GL clear colour and the
// compositor's key colour are taken from it). The tracker itself draws in
// MED.cfg's display colours (configs 2204..2210).
struct TrackerTheme {
    uint32_t ground = 0x101114;
};

class TrackerView : public GlWidget {
public:
    // 0x4ACC50
    TrackerView();
    // 0x4AC090 (scalar deleting dtor 0x4ACD50)
    ~TrackerView() override;

    // ---- the GlWidget (MED's window procedures) -------------------------
    void Paint(Canvas& c) override;
    bool KeyDown(const Key& k) override;
    bool KeyUp(const Key& k) override;
    void MouseEvent(const Mouse& m) override;
    bool Wheel(float dx, float dy, const Mouse& at) override;
    void Focus(bool gained) override;
    void Resized(float w, float h) override;
    const TrackerTheme& Theme() const { return theme_; }

    // ---- TrackerWin --------------------------------------------------------
    int CursorY() const { return cursorY; }                          // 0x4A9E40
    int CurrentLine() const { return curLine; }                      // 0x4A9E50
    void SetSelectMode(int mode);                                    // 0x4A9E60
    int CharWidth() const { return charWidth; }                      // 0x4A9E70
    int LineHeight() const { return lineHeight; }                    // 0x4A9E80
    const std::string& FontInfo(int* a, int* b) const;               // 0x4A9E90
    void SetHScroll(int pos);                                        // 0x4A9EC0
    // SB_ codes (0 line up/left, 1 line down/right, 2 page up, 3 page
    // down, 4 / 5 thumb at `pos`).
    int OnHScroll(unsigned code, int pos);                           // 0x4A9F90
    int OnVScroll(unsigned code, int pos);                           // 0x4AA000
    void DrawEditLineBar(tracker::TrackerDC& dc, int top, int bottom, int yOfs);  // 0x4AA120
    int OnSetFocus();                                                // 0x4AA210
    void EnsureTrackVisible(int idx);                                // 0x4AA270
    int FirstVisibleTrack() const;                                   // 0x4AA2D0
    int LastVisibleTrack() const;                                    // 0x4AA310
    void SetCurrentTrack(int idx);                                   // 0x4AA350
    int ForwardToCurrentTrack(uint8_t note, int key, int instr, int volume);  // 0x4AA3B0
    int OnLButtonUp();                                               // 0x4AA3F0
    void InvalidateCells(int t0, int l0, int t1, int l1);            // 0x4AA430
    med::Block* GetSelection(int* t0, int* l0, int* t1, int* l1);    // 0x4AA510
    void NotifySelectionChanged();                                   // 0x4AA5A0
    // Edge flags: 1 above, 2 below, 4 left, 8 right of the track area.
    uint8_t HitTest(int x, int y, int* track, int* line, uint8_t* column);  // 0x4AA610
    int OnCommand(int id);                                           // 0x4AB0A0
    void BeginChordEntry();                                          // 0x4AB810
    bool ChordAdvanceTrack(bool done);                               // 0x4AB850
    int OnPaint(tracker::TrackerDC& dc);                             // 0x4AC120
    void SetCurrentLine(int line);                                   // 0x4AC1A0
    // true when used (MED returned 0 after handling, else forwarded).
    bool OnKeyDown(int vk);                                          // 0x4AC2A0
    bool IsPointInSelection(int x, int y);                           // 0x4AC490
    void SetSelection(int t0, int l0, int t1, int l1);               // 0x4AC520
    void ExtendSelection(int track, int line);                       // 0x4AC670
    void UpdateDragSelection();                                      // 0x4AC6F0
    void ClearSelection();                                           // 0x4AC7A0
    void SetTrackOn(int track, bool on);                             // 0x4AC810
    void SetAllTracksOn(bool on);                                    // 0x4AC880
    void SoloTrack(int track);                                       // 0x4AC920
    int OnSize(int width, int height);                               // 0x4ACD70
    void SetNumTrackWindows(int numTracks);                          // 0x4ACED0
    void BeginMouseSelect(int x, int y, bool wholeColumn);           // 0x4AD190
    void MoveCursorToPoint(int x, int y);                            // 0x4AD270
    int OnTimer();                                                   // 0x4AD320
    int OnMouseMove(int x, int y);                                   // 0x4AD400
    void ToggleSelectTrack();                                        // 0x4AD560
    void ToggleSelectAll();                                          // 0x4AD5D0
    void Relayout();                                                 // 0x4AD830
    void CreateOrApplySettings(bool create);                         // 0x4AD8C0
    void Create();                                                   // 0x4ADD40
    void ReapplySettings();                                          // 0x4ADD60
    void SetCmdPage(int page);                                       // 0x4ADDB0
    void SetFont(const std::string& face, int lineHeight, int fontHeight);  // 0x4ADDF0
    void SyncToSubSong(bool force);                                  // 0x4ADEA0
    void AdvanceAfterNoteEntry(int line, int track, uint8_t instr);  // 0x4AE3B0
    void FinishChordEntry();                                         // 0x4AE550
    void SetInstrOnChordTracks(int line, uint8_t instr);             // 0x4AE6F0
    void RefreshTrackHeader(int track);                              // 0x4B3400

    // OctaMEDWin's WM_KEYDOWN (0x471D70, not in symbols.json): its
    // onKeyDown (0x470C00, ui-main's) first, then the key as a note:
    // keyToNote, the cell (edit mode), the preview, chord entry. Only the
    // tracker's keys of 0x470C00 are here (see the .cpp).
    bool MainKeyDown(const Key& k, int vk);
    // OctaMEDWin::onKeyUp (0x46F870): chord entry ends on key release (1703).
    bool MainKeyUp();

    // The child window that has the focus (SetFocus): a TrackDataWin's index.
    void FocusTrackWin(int idx);
    bool TrackWinFocused(const tracker::TrackDataWin* w) const;

    // ---- data (TrackerWin offsets) ---------------------------------------
    tracker::LineNumberWin lineNumWin;                               // +24
    std::vector<std::unique_ptr<tracker::TrackDataWin>> trackWins;   // +60 [64]
    std::vector<std::unique_ptr<tracker::TrackHdrWin>> hdrWins;      // +316 [64]
    int numTrackWins = 0;                                            // +572
    // +576 current track: med::app().edit.track
    int chordStartTrack = 0;                                         // +580
    bool chordMode = false;                                          // +584
    bool chordEntered = false;                                       // +585
    std::array<uint8_t, 64> chordTracks{};                           // +586
    int clientWidth = 0;                                             // +652
    int clientHeight = 0;                                            // +656
    int totalWidth = 0;                                              // +660 sum of the track windows' widths
    int visibleLines = 0;                                            // +664
    int hScroll = 0;                                                 // +668
    int cursorY = 0;                                                 // +672 edit line's y in the track windows
    int headerHeight = 0;                                            // +676
    int curLine = 0;                                                 // +680 line shown at the edit line
    // +684..+712 selection: med::app().edit (rangeMarked, rangeTrack0 ...)
    bool dragging = false;                                           // +685
    bool dragWholeColumn = false;                                    // +686
    std::unique_ptr<slint::Timer> scrollTimer;                       // +716 autoscroll timer (id 1, 100 ms)
    uint8_t dragEdges = 0;                                           // +720
    int16_t mouseX = 0, mouseY = 0;                                  // +722 / +724
    std::string fontFace;                                            // +726
    int charWidth = 8;                                               // +760
    int lineHeight = 16;                                             // +764
    int fontHeight = 0;                                              // +768 LOGFONT lfHeight
    int fontLineHeight = 0;                                          // +772
    float fontEm = 16;                                               // the font (+776) as a size
    med::Block* curBlock = nullptr;                                  // +780
    int curBlockIndex = -1;                                          // +784
    int editLine = 0;                                                // +788 sub-song position line
    // +792 command page: med::app().edit.cmdPage
    std::array<uint8_t, 3> gaps{};                                   // +796 configs 2201..2203
    uint32_t noteColor = 0;                                          // +800 (0xRRGGBB, config 2205)
    uint32_t cmdColor = 0;                                           // +804 2207
    uint32_t instrColor = 0;                                         // +808 2206
    uint32_t level1Color = 0;                                        // +812 2208
    uint32_t level2Color = 0;                                        // +816 2209
    uint32_t bgColor = 0xFFFFFF;                                     // +820 2204 (+836 its brush)
    uint32_t selColor = 0x808080;                                    // +824 2210 (+832 its brush)
    bool monoColor = false;                                          // +828 every text colour the same

    // The GL layout: line numbers left of TrackerWin, its scroll bars.
    int lineNumWidth = 0;
    static constexpr int ScrollBarSize = 16;

private:
    void Layout();
    void PaintScrollBars(Canvas& c);
    void PaintBeatLines(Canvas& c, float dispH);
    void PaintBars(Canvas& c, float dispH);
    bool ScrollBarMouse(const Mouse& m);
    TrackerTheme theme_;
    int focusedWin_ = -1;
    bool created_ = false;
    int areaW_ = 0, areaH_ = 0;
    // scroll bar dragging: 0 none, 1 vertical thumb, 2 horizontal thumb
    int sbDrag_ = 0;
    float sbGrab_ = 0;
    int lastPosBlock_ = -1, lastPosLine_ = -1;
};

} // namespace editor
