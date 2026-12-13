// LineNumberWin (vftable 0xB609F4, 'OctaTrackerLineNumClass'): the line
// numbers left of the tracker, embedded in TrackerWin at +24.
#pragma once

#include "tracker/TrackDispWin.h"

namespace tracker {

class LineNumberWin : public TrackDispWin {
public:
    using TrackDispWin::TrackDispWin;

    // 0x4AAAC0: 2 * (SM_CXEDGE + 2 * charWidth).
    int PreferredWidth() const override;
    // 0x4AAAE0: the window at rc (width kept at +32); MED set its colours
    // and class brush from the TrackerWin and sent itself WM_SIZE.
    void Create(int x, int y, int w, int h);
    // 0x4AAB90: "%04ld" (or "%4ld" with No Leading 0s, config 2503) of
    // line (+ 1 with Line Numbering Starts at 1, config 2501) at (0, y).
    void DrawLine(TrackerDC& dc, int y, int line) override;
};

} // namespace tracker
