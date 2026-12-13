#include "tracker/LineNumberWin.h"

#include "editor/TrackerView.h"

#include <med/Config.h>

#include <cstdio>

namespace tracker {

namespace {
constexpr int SM_CXEDGE = 2;
}

// 0x4AAAC0
int LineNumberWin::PreferredWidth() const
{
    const int v1 = owner->charWidth;
    return 2 * (SM_CXEDGE + 2 * v1);
}

// 0x4AAAE0
void LineNumberWin::Create(int x, int y, int w, int h)
{
    (void)y;
    (void)h;
    width = w;
    left = x;
}

// 0x4AAB90. MED's flags g_app+1560 / +1561 are configs 2501 / 2503 (their
// onChange 0x456990 copies them there).
void LineNumberWin::DrawLine(TrackerDC& dc, int y, int line)
{
    if (med::Config::getValue(2501))
        ++line;
    const char* fmt = "%4ld";
    if (!med::Config::getValue(2503))
        fmt = "%04ld";
    char s[16];
    std::snprintf(s, sizeof s, fmt, long(line));
    dc.TextOut(0, float(y), s, 4, owner->noteColor);
}

} // namespace tracker
