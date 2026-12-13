#include "tracker/TrackDispWin.h"

#include "editor/TrackerView.h"

#include <med/Song.h>

namespace tracker {

// 0x4AA7D0 / 0x4ABFD0 / 0x4AC050; scalar deleting dtors 0x4AC060,
// 0x4AC7E0, 0x4ACC20.
TrackDispWin::~TrackDispWin() = default;

int TrackDispWin::GetX() const
{
    return left - owner->hScroll;
}

// 0x4AA7E0. rcPaint is the whole window (the view is drawn every frame).
void TrackDispWin::Paint(TrackerDC& dc)
{
    editor::TrackerView* v3 = owner;
    if (!v3->curBlock)
        return;
    const int top = 0, bottom = int(dc.Height());
    int v4 = v3->cursorY;
    const int v5 = v3->lineHeight;
    int v6 = v3->curLine;
    const int v16 = v4;
    v3->DrawEditLineBar(dc, top, bottom, 0);
    const int v17 = v4 + v5;
    if (v4 + v5 > top) {
        int v7 = v4 - v5;
        do {
            if (v7 <= bottom) {
                if (v6 < 0) {
                    int rb = v5 + v4;
                    if (v5 + v4 >= v16 - 1)
                        rb = v16 - 1;
                    dc.Fill(0, float(top), dc.Width(), float(rb - top), owner->bgColor);
                    break;
                }
                DrawLine(dc, v4, v6);
            }
            v4 -= v5;
            v7 -= v5;
            --v6;
        } while (v4 + v5 > top);
    }
    int v8 = v17;
    int v10 = owner->curLine + 1;
    if (v17 < bottom) {
        int v14 = v17 + v5;
        for (;;) {
            if (v14 >= top) {
                if (v10 < owner->curBlock->numLines) {
                    DrawLine(dc, v8, v10);
                } else {
                    const int rt = v8 < v17 + 1 ? v17 + 1 : v8;
                    dc.Fill(0, float(rt), dc.Width(), float(bottom - rt), owner->bgColor);
                    break;
                }
            }
            v14 += v5;
            v8 += v5;
            ++v10;
            if (v8 >= bottom)
                break;
        }
    }
    DrawExtra(dc, top, bottom);
}

// 0x4AA240
bool TrackDispWin::OnKeyUp()
{
    return owner->MainKeyUp();
}

// 0x4AA9A0
void TrackDispWin::OnRefresh()
{
    owner->Invalidate();
    if (auto* self = dynamic_cast<TrackDataWin*>(this); self && owner->TrackWinFocused(self))
        UpdateCaret();
}

// 0x4AA9D0
void TrackDispWin::ScrollLines(int dy)
{
    (void)dy;
    owner->Invalidate();
}

} // namespace tracker
