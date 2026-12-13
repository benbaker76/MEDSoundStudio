#include "sampleed/SampleWin.h"

#include "App.h"
#include "LangStrings.h"
#include "editor/Slots.h"
#include "panels/Panels.h"
#include "sampleed/SampleEdWin.h"

#include <med/AppState.h>
#include <med/Config.h>
#include <med/Sample.h>
#include <med/Song.h>

#include <algorithm>
#include <cstdio>
#include <vector>

namespace sampleed {

namespace {

// The view's colours (MED: COLOR_WINDOW ground, COLOR_WINDOWTEXT pen, a red
// zero line, inverted selection / play column, dotted XOR loop markers);
// the GL views' palette is TrackerTheme's.
constexpr uint32_t kWave = 0x88C0D0;
constexpr uint32_t kZeroLine = 0xBF2020;
constexpr uint32_t kSelection = 0x34405A;
constexpr uint32_t kLoop = 0xEBCB8B;
constexpr uint32_t kPlay = 0xE5E9F0;
constexpr uint32_t kNoSampleText = 0x9AA0AC;

// sub_4E0000 / sub_4DFFC0: MSVC's __alldiv / __allmul (signed 64-bit).
inline int32_t div64(int64_t a, int64_t b) { return b ? int32_t(a / b) : 0; }

const med::Sample* shownSample(const SampleEdWin& w, int mode)
{
    // While drawing freehand the frames go to the work sample (SampleEdWin
    // +120); MED XOR-drew the strokes over the old waveform, the frame drawn
    // whole here shows the work sample instead.
    if (mode == 4 || mode == 5)
        return &const_cast<SampleEdWin&>(w).History().work();
    return w.Current();
}

} // namespace

// 0x4BF320
SampleWin::SampleWin(SampleEdWin* owner) : owner_(owner) {}

// 0x4BF380
SampleWin::~SampleWin()
{
    Destroy();
}

// 0x4C0D60: MWindow::createWindow("OctaSampleWClass", WS_CHILD | WS_HSCROLL |
// WS_VSCROLL), the client size, then setSampleHolder(null).
void SampleWin::Create()
{
    TheApp().editors.Attach(editor::slot::SampleEditor, this, panels::Name(panels::Id::SampleEditor));
    created_ = true;
    width = int32_t(Width());
    height = int32_t(Height());
    SetSampleHolder(false);
}

void SampleWin::Destroy()
{
    if (created_)
        TheApp().editors.Detach(editor::slot::SampleEditor, this);
    created_ = false;
}

// 0x4C0910
void SampleWin::Resized(float w, float h)
{
    width = int32_t(w);
    height = int32_t(h);
    DrawWaveform();
}

// 0x4BF390: WM_KEYDOWN to the parent (SampleEdWin::onKeyDown, whose
// default sends it on to the main window; the Ctrl+letter WM_CHARs are
// SampleEdWin::onChar).
bool SampleWin::KeyDown(const editor::Key& k)
{
    if (k.control && !k.alt && k.text.size() == 1) {
        const char c = k.text[0];
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'))
            return owner_->OnChar((c | 0x20) - 'a' + 1);
    }
    const int vk = editor::keys::VirtualKey(k);
    return owner_->OnKeyDown(vk, k.shift, k.control, k.alt);
}

void SampleWin::MouseEvent(const editor::Mouse& m)
{
    const int x = int(m.x), y = int(m.y);
    if (m.kind != editor::Mouse::Kind::Move && mode != 4 && mode != 5)
        owner_->Sync();
    switch (m.kind) {
    case editor::Mouse::Kind::Down:
    case editor::Mouse::Kind::DoubleClick:
        if (m.button == editor::Mouse::Button::Left) {
            pressed_ = true;
            OnLButtonDown(m.shift, x, y);
        }
        break;
    case editor::Mouse::Kind::Up:
        if (m.button == editor::Mouse::Button::Left && pressed_) {
            pressed_ = false;
            OnLButtonUp(0, x, y);
        }
        break;
    case editor::Mouse::Kind::Move:
        if (pressed_)
            OnMouseMove(x, y);
        break;
    }
}

// 0x4BF3C0: SB_HORZ in frames >> shift (scroll bars are 16-bit), page = the
// view; SB_VERT is the zoom (0..0xFFFF = view length / sample length).
void SampleWin::UpdateScrollBars()
{
    const med::Sample* cur = owner_->Current();
    const int32_t len = cur ? cur->length() : 0;
    int32_t hMax = cur ? len - 1 : 0;
    scrollShift = 0;
    if (hMax > 0xFFFF) {
        int32_t shift = 0;
        do {
            hMax >>= 1;
            ++shift;
        } while (hMax > 0xFFFF);
        scrollShift = shift;
    }
    const int32_t hPage = viewLen >> scrollShift;
    const int32_t hPos = viewStart >> scrollShift;
    // ESB_DISABLE_BOTH without a sample or with all of it in view
    const bool hEnabled = cur && viewLen != len;
    int32_t vPos = 0, vMax = 0;
    if (len) {
        vMax = 0xFFFF;
        vPos = div64(int64_t(viewLen) * 0x10000, len);
    }
    const bool vEnabled = cur != nullptr;
    owner_->SetScrollBars(hMax, std::max(1, hPage), hPos, hEnabled, vMax, vPos, vEnabled);
}

// 0x4BF550: ReleaseCapture; a freehand stroke commits (endOperation).
int SampleWin::OnLButtonUp(int keys, int x, int y)
{
    (void)keys;
    (void)x;
    (void)y;
    if (mode == 4 || mode == 5)
        owner_->EndOperation();
    mode = 0;
    return 0;
}

// 0x4BF580
int SampleWin::SampleToX(int frame) const
{
    return div64(int64_t(viewLen - 1) + int64_t(width) * int64_t(frame - viewStart), viewLen);
}

// 0x4BF5B0: ((x - 1) * viewLen + 1) / width from the view's start, clamped
// to the sample (read from the disassembly; Hex-Rays dropped the + 1).
int SampleWin::XToSample(int16_t x) const
{
    const med::Sample* cur = owner_->Current();
    if (!cur)
        return 0;
    if (x < 0)
        return viewStart;
    if (x >= width)
        return viewStart + viewLen - 1;
    int64_t v = width ? (int64_t(x - 1) * int64_t(viewLen) + 1) / width : 0;
    if (v < 0)
        v = 0;
    else if (v >= cur->length())
        v = cur->length() - 1;
    return int32_t(v) + viewStart;
}

// 0x4BF680
void SampleWin::GetRangeOrAll(int* start, int* end) const
{
    if (sel.start == sel.end) {
        *start = 0;
        *end = owner_->Current()->length() - 1;
    } else {
        *start = sel.start;
        *end = sel.end;
    }
}

// 0x4BF6F0: MED inverted the changed columns against the last highlight
// (g_sampleHiliteX / W, 0xDC9DB0 / 0xDC9DB4); the frame here draws the
// whole highlight from the selection (Paint), so this only asks for one.
void SampleWin::DrawRangeHighlight(bool full)
{
    (void)full;
    Invalidate();
}

// 0x4BF920: the markers' new frames (unless -1, -1), drawn at
// (viewLen - 1 + (frame - viewStart) * width) / viewLen, the end one a pixel
// left; a loop end of 0 hides them.
void SampleWin::DrawLoopMarkers(int start, int end)
{
    if (start != -1 && end != -1) {
        loopStart = start;
        loopEnd = end;
    }
    if (!owner_->Current())
        return;
    if (!loopEnd) {
        loopStart = 0;
        loopEnd = 0;
    }
    updateLoopX();
    Invalidate();
}

// drawLoopMarkers' positions (+60 / +64), which the flags' hit test uses.
void SampleWin::updateLoopX()
{
    if (loopEnd && viewLen) {
        const int64_t hoa = int64_t(viewLen) - 1;
        loopStartX = div64(hoa + int64_t(loopStart - viewStart) * width, viewLen);
        loopEndX = div64(hoa + int64_t(loopEnd - viewStart) * width, viewLen) - 1;
    } else {
        loopStartX = INT_MIN + 1;
        loopEndX = INT_MIN + 1;
    }
}

// 0x4BFBF0: the play column (MED inverted one pixel column, erasing the last).
void SampleWin::DrawPlayPos(int frame)
{
    if (frame < 0)
        playX = -1;
    else
        playX = div64(int64_t(viewLen) - 1 + int64_t(width) * int64_t(frame - viewStart), viewLen);
    Invalidate();
}

// 0x4BFCB0, the part that is not drawing: freehand mode works only while
// a pixel shows at most a frame; zoomed out, MED released the button
// (0x504) and said so (string 435).
void SampleWin::DrawWaveform()
{
    if (owner_->Current() && g_sedZoomRangeMode && viewLen > width && width > 0) {
        owner_->WndProc(SEW_FREEHAND_OFF, 0, 0);
        const std::string off = strings::Get(435);
        owner_->WndProc(SEW_STATUS_TEXT, 0, intptr_t(off.c_str()));
    }
    // drawWaveform ends with drawLoopMarkers(-1, -1) and the play column
    updateLoopX();
    Invalidate();
}

// 0x4BFCB0 (the drawing) / 0x4C08C0 onPaint.
void SampleWin::Paint(editor::Canvas& c)
{
    const int w = int(c.Width()), h = int(c.Height());
    if (h <= 0 || w <= 0)
        return;
    c.Fill(0, 0, float(w), float(h), TheApp().editors.Ground());
    if (owner_->Stale()) {
        // the window catches up outside the frame
        if (!syncQueued_) {
            syncQueued_ = true;
            slint::invoke_from_event_loop([] {
                if (SampleEdWin* win = SampleEdWin::GetInstance()) {
                    win->View().syncQueued_ = false;
                    win->Sync();
                }
            });
        }
        return;
    }
    const med::Sample* s = shownSample(*owner_, mode);
    if (!s || !s->data || s->length() == 0) {
        // DrawText DT_CENTER | DT_VCENTER | DT_SINGLELINE
        const std::string text = strings::Get(med::app().curSong ? 403 : 405);
        const float tw = c.CellWidth() * float(text.size());
        c.Text(text, (float(w) - tw) / 2, (float(h) - c.CellHeight()) / 2, kNoSampleText);
        return;
    }
    const med::SampleData& d = *s->data;
    const int channels = d.numChannels;
    int chH = h;
    if (channels == 2)
        chH /= 2;

    // the selection (MED: DSTINVERT after the waveform; skipped when the
    // view does not reach it)
    if (!(viewStart >= sel.end || viewStart + viewLen <= sel.start)) {
        int x0 = 0;
        if (div64(int64_t(viewLen) - 1 + int64_t(width) * (sel.start - viewStart), viewLen) >= 0)
            x0 = SampleToX(sel.start);
        int sw = width;
        if (div64(int64_t(viewLen) - 1 + int64_t(width) * (sel.end - viewStart + 1), viewLen) - x0 - 1 < sw)
            sw = SampleToX(sel.end + 1) - x0 - 1;
        if (sw >= 0) {
            if (sw == 0)
                sw = 1;
            c.Fill(float(x0), float(chH * sel.chFirst), float(sw), float(chH * (sel.chLast - sel.chFirst + 1)),
                   kSelection);
        }
    }

    const int vs = viewStart;
    const int vl = viewLen;
    const int len = d.length;
    auto frame = [&](int ch, int i) -> int {
        if (i < 0 || i >= len)
            return 0;
        return d.channel(ch)[i];
    };
    std::vector<float> pts;
    for (int ch = 0; ch < channels; ch++) {
        const int yTop = chH / 2 - 1 + ch * chH;
        // the zero line: the red brush over [yTop, yTop + 1)
        c.Fill(0, float(yTop), float(w), 1, kZeroLine);
        int mode1908 = med::Config::getValue(1908);
        if (g_sedZoomRangeMode || mode1908 == 1) {
            // pixels: `density` frames a column (Config 1909; 1 when freehand)
            const int density = g_sedZoomRangeMode ? 1 : med::Config::getValue(1909);
            int i = 0;
            for (int x = 0; x < w; x++) {
                for (int k = 0; k < density; k++, i++) {
                    const int idx = div64(int64_t(vl) * i, int64_t(w) * density);
                    const int y = yTop - chH * frame(ch, vs + idx) / 0x10000;
                    c.Fill(float(x), float(y), 1, 1, kWave);
                }
            }
        } else if (mode1908 == 2 && vl > w) {
            // peaks: each column's minimum to maximum (values negated: up is positive)
            int from = vs;
            for (int x = 0; x < w; x++) {
                int16_t mn = int16_t(-frame(ch, from));
                int16_t mx = mn;
                int to = vs + div64(int64_t(x + 1) * vl, w);
                if (to >= len - 1)
                    to = len - 1;
                for (int i = from + 1; i < to; i++) {
                    const int16_t v = int16_t(-frame(ch, i));
                    if (mn >= v)
                        mn = v;
                    if (mx < v)
                        mx = v;
                }
                c.Line(float(x), float(yTop + chH * mn / 0x10000), float(x),
                       float(chH * mx / 0x10000 + yTop + 1), kWave);
                from = to;
            }
        } else {
            // lines: MoveToEx at the first frame, a PolylineTo point where the
            // value changes
            pts.clear();
            int prev = yTop - chH * frame(ch, vs) / 0x10000;
            int last = prev;   // xa: the last point's y
            pts.push_back(0);
            pts.push_back(float(prev));
            int x = 0, y = yTop;
            for (int i = 0; i < w;) {
                const int at = div64(int64_t(i + 1) * vl, w);
                y = at < vl ? yTop - chH * frame(ch, at + vs) / 0x10000 : yTop;
                x = ++i;
                if (y != prev || last != prev) {
                    pts.push_back(float(x - 1));
                    pts.push_back(float(prev));
                    last = prev;
                    prev = y;
                }
            }
            pts.push_back(float(x));
            pts.push_back(float(y));
            c.Polyline(pts.data(), int(pts.size() / 2), kWave);
        }
    }

    // the loop markers: a dotted line from the top with a 9 x 10 flag
    if (loopEnd) {
        const int64_t hoa = int64_t(vl) - 1;
        const int sx = div64(hoa + int64_t(loopStart - vs) * w, vl);
        const int ex = div64(hoa + int64_t(loopEnd - vs) * w, vl) - 1;
        auto dotted = [&](int x) {
            for (int y = 0; y < h; y += 2)
                c.Fill(float(x), float(y), 1, 1, kLoop);
        };
        if (sx >= 0 && sx < w + 10) {
            dotted(sx);
            c.Fill(float(sx - 9), 0, 9, 10, kLoop);
        }
        if (ex >= -10 && ex <= w) {
            dotted(ex);
            c.Fill(float(ex + 1), 0, 9, 10, kLoop);
        }
    }

    // the play position
    if (playX >= 0)
        c.Fill(float(playX), 0, 1, float(h), kPlay);
}

// 0x4C02F0
int SampleWin::OnLButtonDown(bool shift, int x, int y)
{
    owner_->WndProc(SEW_STATUS_TEXT, 0, 0);
    const med::Sample* cur = owner_->Current();
    if (!cur)
        return 0;
    // SetCapture
    if (g_sedZoomRangeMode) {
        owner_->BeginOperation();
        mode = (cur->numChannels() == 2 && y > height / 2) ? 5 : 4;
        OnMouseMove(x, y);
        return 0;
    }
    if (y < 10) {
        if (loopStartX >= 0 && x >= loopStartX - 9 && x <= loopStartX + 2) {
            dragAnchor = loopStartX - x;
            mode = 2;
            return 0;
        }
        if (loopEndX >= 0 && x >= loopEndX - 2 && x < loopEndX + 10) {
            dragAnchor = loopEndX - x;
            mode = 3;
            return 0;
        }
    }
    dragAnchor = XToSample(int16_t(x));
    if (!shift) {
        sel.end = dragAnchor;
        sel.start = dragAnchor;
    } else if (dragAnchor < sel.start) {
        dragAnchor = sel.end;
        sel.start = XToSample(int16_t(x));
    } else {
        dragAnchor = sel.start;
        sel.end = XToSample(int16_t(x));
    }
    mode = 1;
    owner_->WndProc(SEW_RANGE_EDITS, 1, 1);
    if (cur->numChannels() != 2 || y <= height / 3) {
        sel.chFirst = 0;
        sel.chLast = 0;
    } else {
        sel.chLast = 1;
        sel.chFirst = y >= 2 * height / 3;
    }
    DrawWaveform();
    return 0;
}

// 0x4C04F0
int SampleWin::OnMouseMove(int x, int y)
{
    const med::Sample* cur = owner_->Current();
    if (!cur)
        return 0;
    // range drags read the pointer; loop flag drags add the grab offset (16-bit)
    const int f = mode == 1 ? XToSample(int16_t(x)) : XToSample(int16_t(x + int16_t(dragAnchor)));
    switch (mode) {
    case 1: {
        const int oldStart = sel.start, oldEnd = sel.end;
        sel.start = f >= dragAnchor ? dragAnchor : f;
        sel.end = f < dragAnchor ? dragAnchor : f;
        DrawRangeHighlight(false);
        owner_->WndProc(SEW_RANGE_EDITS, sel.start != oldStart, sel.end != oldEnd);
        break;
    }
    case 2:
        owner_->WndProc(SEW_LOOP_DRAGGED, 0, f);
        break;
    case 3:
        owner_->WndProc(SEW_LOOP_DRAGGED, 1, f + 1);
        break;
    case 4:
    case 5: {
        med::Sample& work = owner_->History().work();
        int chH = height;
        int full = height;   // v29: the channel's height
        int ch = 0;
        int yy = y;
        if (cur->numChannels() == 2) {
            chH /= 2;
            full = chH;
        }
        if (mode == 5) {
            yy = y - chH;
            ch = 1;
        }
        if (x < 0 || x >= width)
            return 0;
        if (yy < 0)
            yy = 0;
        if (yy >= chH)
            yy = chH - 1;
        if (!width || !viewLen || !full)
            return 0;
        // the frame under the pointer (whole frames at most one a pixel)
        const int frameInView = x * viewLen / width;
        const int value = -((((yy - full / 2) << 16) + 0x8000) / full);
        work.setSample(frameInView + viewStart, ch, value);
        int shown = value;
        if (!cur->is16Bit)
            shown >>= 8;
        char text[52];
        std::snprintf(text, sizeof text, strings::Get(437).c_str(), long(shown));
        owner_->WndProc(SEW_STATUS_TEXT, 0, intptr_t(text));
        Invalidate();
        break;
    }
    default:
        break;
    }
    return 0;
}

// 0x4C0830
void SampleWin::SetView(int start, int len, bool force)
{
    const med::Sample* cur = owner_->Current();
    if (!cur)
        return;
    const int total = cur->length();
    int l = len;
    if (l > total)
        l = total;
    else if (l < 1)
        l = 1;
    int s = start;
    if (s < 0)
        s = 0;
    else if (s + l > total)
        s = total - l;
    if (viewStart != s || viewLen != l || force) {
        viewStart = s;
        viewLen = l;
        owner_->WndProc(SEW_VIEW_SIZE, 0, 0);
        UpdateScrollBars();
        DrawWaveform();
    }
}

// 0x4C0930: the owner's +116 is already set (SampleEdWin's 0x500 / 0x502).
void SampleWin::SetSampleHolder(bool keepView)
{
    playX = -1;
    if (owner_->Current()) {
        if (keepView) {
            SetView(viewStart, viewLen, true);
        } else {
            sel = {};
            mode = 0;
            const int total = owner_->Current()->length();
            int l = total;
            if (l < 1)
                l = 1;
            viewStart = 0;
            viewLen = l;
            owner_->WndProc(SEW_VIEW_SIZE, 0, 0);
            UpdateScrollBars();
            DrawWaveform();
            owner_->WndProc(SEW_RANGE_EDITS, 1, 1);
        }
    } else {
        DrawWaveform();
        UpdateScrollBars();
    }
    owner_->WndProc(SEW_STATUS_TEXT, 0, 0);
}

// 0x4C0A60: SB_LINELEFT / RIGHT a 16th of the view, SB_PAGELEFT / RIGHT a
// view, SB_THUMBPOSITION / TRACK the thumb (scaled back by the shift).
int SampleWin::OnHScroll(int code, int pos)
{
    switch (code) {
    case 0: SetView(viewStart - viewLen / 16, viewLen, false); break;
    case 1: SetView(viewStart + viewLen / 16, viewLen, false); break;
    case 2: SetView(viewStart - viewLen, viewLen, false); break;
    case 3: SetView(viewLen + viewStart, viewLen, false); break;
    case 4:
    case 5: SetView(int(unsigned(pos & 0xFFFF) << scrollShift), viewLen, false); break;
    default: break;
    }
    return 0;
}

// 0x4C0B60
void SampleWin::SetZoomLength(int len)
{
    const med::Sample* cur = owner_->Current();
    if (!cur)
        return;
    int l = len;
    const int minZoom = med::Config::getValue(1910);
    const int total = cur->length();
    if (len > total)
        l = total;
    int centre;
    if (med::Config::getValue(1911))
        centre = sel.start + (sel.end - sel.start) / 2;
    else
        centre = viewStart + viewLen / 2;
    if (l < minZoom)
        l = minZoom;
    int s = centre - l / 2;
    if (l > total)
        l = total;
    else if (l < 1)
        l = 1;
    if (s < 0)
        s = 0;
    else if (s + l > total)
        s = total - l;
    if (viewStart != s || viewLen != l) {
        viewStart = s;
        viewLen = l;
        owner_->WndProc(SEW_VIEW_SIZE, 0, 0);
        UpdateScrollBars();
        DrawWaveform();
    }
}

// 0x4C0C50: the vertical bar zooms: a frame, a 16th of the sample, or the thumb.
int SampleWin::OnVScroll(int code, int pos)
{
    const med::Sample* cur = owner_->Current();
    if (!cur)
        return 0;
    switch (code) {
    case 0: SetZoomLength(viewLen - 1); break;
    case 1: SetZoomLength(viewLen + 1); break;
    case 2: SetZoomLength(viewLen - cur->length() / 16); break;
    case 3: SetZoomLength(viewLen + cur->length() / 16); break;
    case 4:
    case 5: SetZoomLength(div64(int64_t(pos & 0xFFFF) * cur->length(), 0xFFFF) + 1); break;
    default: break;
    }
    return 0;
}

} // namespace sampleed
