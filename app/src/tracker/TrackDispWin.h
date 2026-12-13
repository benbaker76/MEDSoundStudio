// TrackDispWin (vftable 0xB6064C): the base of TrackerWin's line-oriented
// child windows, LineNumberWin (embedded in TrackerWin at +24) and one
// TrackDataWin per track. Its paint draws the lines round TrackerWin's
// edit line (fixed at cursorY) through the derived class's drawLine.
//
// MED's children were real windows that TrackerWin scrolled with
// ScrollWindowEx; here they are parts of the tracker's GL widget, each
// knowing its x in TrackerWin's client area (MWindow::getX) and width
// (+32), painted into its own clipped TrackerDC.
#pragma once

#include "tracker/TrackerDC.h"

#include <cstdint>

namespace editor {
class TrackerView;
}

namespace tracker {

class TrackDispWin {
public:
    explicit TrackDispWin(editor::TrackerView* owner) : owner(owner) {}
    // 0x4AA7D0 / 0x4ABFD0 / 0x4AC050 (the same body under three addresses)
    virtual ~TrackDispWin();

    // 0x4AA7E0 paint (BeginPaint over the whole window), from 0x4AA990 onPaint.
    void Paint(TrackerDC& dc);
    // 0x4AA9A0 onRefresh: invalidate; when focused, the caret again.
    void OnRefresh();
    // 0x4AA9D0 scrollLines: ScrollWindowEx above and below the edit line,
    // which is redrawn. The whole view is drawn each frame: it invalidates.
    void ScrollLines(int dy);
    // 0x4AA240: WM_KEYUP to the parent (the TrackerWin, then the main window).
    bool OnKeyUp();

    // vftable +108: one line `line` with its top at y.
    virtual void DrawLine(TrackerDC& dc, int y, int line) = 0;
    // vftable +112: after the lines (rcPaint's top and bottom).
    virtual void DrawExtra(TrackerDC& dc, int top, int bottom) { (void)dc; (void)top; (void)bottom; }
    // vftable +116: the caret.
    virtual void UpdateCaret() {}
    // vftable +124
    virtual int PreferredWidth() const = 0;
    // vftable +128 (TrackDataWin's enterNoteOrDigit; 0 elsewhere).
    virtual int EnterNoteOrDigit(uint8_t note, int key, int instr, int volume)
    {
        (void)note; (void)key; (void)instr; (void)volume;
        return 0;
    }

    // MWindow::getX: x in TrackerWin's client area (scrolled).
    int GetX() const;

    int track = 0;                       // +24 (TrackDataWin)
    editor::TrackerView* owner;          // +28 the TrackerWin
    int width = 0;                       // +32
    int left = 0;                        // created at (MWindow::createWindow's x, unscrolled)
};

} // namespace tracker
