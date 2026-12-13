// SampleWin (ui.sampleed, 0x4BF320..0x4C0D60): the sample editor's waveform
// view, MED's "OctaSampleWClass" child window of SampleEdWin, here a GL
// widget in slot editor::slot::SampleEditor (0x100). Its horizontal scroll
// bar scrolls the view and its vertical one is the zoom (Slint scroll bars
// in sample-editor.slint, driven through SampleEdWin).
//
// MED drew with GDI and updated the range highlight, the loop markers and
// the play position incrementally with XOR / DSTINVERT blits; here every
// frame is drawn whole, so those methods only keep their state (the same
// pixel positions) and ask for a frame.
#pragma once

#include "editor/GlWidget.h"

#include <med/SampleOps.h>

#include <climits>
#include <cstdint>

namespace sampleed {

class SampleEdWin;

class SampleWin : public editor::GlWidget {
public:
    // 0x4BF320
    explicit SampleWin(SampleEdWin* owner);
    // 0x4BF380 (0x4BF6C0 the deleting form)
    ~SampleWin() override;

    // 0x4C0D60: the window in its slot, no sample yet.
    void Create();
    void Destroy();

    // ---- GlWidget (MWindow's message handlers) ---------------------------------
    // 0x4C08C0 onPaint -> drawWaveform's drawing
    void Paint(editor::Canvas& c) override;
    // 0x4BF390: WM_KEYDOWN goes to the parent (SampleEdWin::onKeyDown / onChar)
    bool KeyDown(const editor::Key& k) override;
    void MouseEvent(const editor::Mouse& m) override;
    // 0x4C0910
    void Resized(float w, float h) override;

    // ---- MED's methods -----------------------------------------------------------
    // 0x4BF3C0: the scroll bars' ranges and positions (to SampleEdUi)
    void UpdateScrollBars();
    // 0x4BF550
    int OnLButtonUp(int keys, int x, int y);
    // 0x4C02F0
    int OnLButtonDown(bool shift, int x, int y);
    // 0x4C04F0
    int OnMouseMove(int x, int y);
    // 0x4BF580: pixel x of a frame (rounded up)
    int SampleToX(int frame) const;
    // 0x4BF5B0: frame under pixel x, clamped to the sample
    int XToSample(int16_t x) const;
    // 0x4BF680: the selection, or the whole sample when it is empty
    void GetRangeOrAll(int* start, int* end) const;
    // 0x4BF6F0: the selection's highlight (MED: DSTINVERT, incremental)
    void DrawRangeHighlight(bool full);
    // 0x4BF920: the loop markers at loopStart / loopEnd (-1, -1: keep the stored ones)
    void DrawLoopMarkers(int loopStart, int loopEnd);
    // 0x4BFBF0: the play position (-1: none)
    void DrawPlayPos(int frame);
    // 0x4BFCB0: the whole view (the freehand check, then a frame)
    void DrawWaveform();
    // 0x4C0830: view start / length clamped to the sample; 0x506, scroll bars, redraw
    void SetView(int start, int len, bool force);
    // 0x4C0930: the owner's current sample changed; the range and view reset unless keepView
    void SetSampleHolder(bool keepView);
    // 0x4C0A60: WM_HSCROLL (SB_ code, thumb position)
    int OnHScroll(int code, int pos);
    // 0x4C0B60: zoom to len frames round the range's or the view's centre
    void SetZoomLength(int len);
    // 0x4C0C50: WM_VSCROLL
    int OnVScroll(int code, int pos);

    // The view and the selection (SampleWin +28.. ; SampleEdWin +52.. / +100..).
    int32_t viewLen = 0;          // +28
    int32_t viewStart = 0;        // +32
    int32_t scrollShift = 0;      // +36 h-scroll positions are frames >> this (16-bit scroll bars)
    int32_t width = 0;            // +40 client size
    int32_t height = 0;           // +44
    int32_t dragAnchor = 0;       // +48 the range anchor / the loop flag grab offset
    int32_t loopStart = 0;        // +52
    int32_t loopEnd = 0;          // +56
    int32_t loopStartX = INT_MIN + 1;   // +60 drawn marker positions
    int32_t loopEndX = INT_MIN + 1;     // +64
    int32_t playX = -1;           // +68
    int32_t mode = 0;             // +72 drag: 1 range, 2 / 3 loop start / end, 4 / 5 freehand left / right
    med::SampleSelection sel;     // +76..+88 (SampleEdWin +100..+112)
    bool syncQueued_ = false;

private:
    void updateLoopX();

    SampleEdWin* owner_;          // +24
    bool created_ = false;
    bool pressed_ = false;        // SetCapture
};

} // namespace sampleed
