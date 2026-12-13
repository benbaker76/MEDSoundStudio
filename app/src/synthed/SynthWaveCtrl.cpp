#include "synthed/SynthWaveCtrl.h"

#include "synthed/SynthEdDlg.h"
#include "synthed/SysColors.h"

#include <med/Config.h>
#include <med/Waveform.h>

#include <algorithm>
#include <cmath>

namespace synthed {

// 0x4A3980
SynthWaveCtrl::SynthWaveCtrl()
{
    wave_.length = 128;
    wave_.data.fill(0);
}

// WM_CREATE (in 0x4A4080): the wave is centred in the window, as high as
// the window allows (64, 128 or 256 px); no wave yet.
void SynthWaveCtrl::layout()
{
    const int w = int(Width()), h = int(Height());
    x_ = (w - 128) / 2 + 1;
    if (h >= 258)
        h_ = 256;
    else if (h >= 130)
        h_ = 128;
    else if (h >= 66)
        h_ = 64;
    y_ = (h - h_) / 2 + 1;
}

int SynthWaveCtrl::sampleY(int16_t s) const
{
    // h / 2 - h * s / 0xFFFF + top - 1 (signed division)
    return h_ / 2 - h_ * int(s) / 0xFFFF + y_ - 1;
}

void SynthWaveCtrl::notifyParent(uint32_t msg, intptr_t lParam)
{
    if (auto* dlg = dynamic_cast<SynthEdDlg*>(Owner()))
        dlg->OnUserMessage(msg, Id(), lParam);
}

// WM_PAINT: drawFrame + drawWave. The window's own background (the class
// brush, COLOR_BTNFACE) first: GL draws the whole area every frame.
void SynthWaveCtrl::Paint(editor::Canvas& c)
{
    layout();
    c.Fill(0, 0, c.Width(), c.Height(), SysColor(COLOR_BTNFACE));
    drawFrame(c);
    drawWave(c);
}

// 0x4A39F0
void SynthWaveCtrl::drawFrame(editor::Canvas& c)
{
    c.Fill(float(x_), float(y_), 128, float(h_), SysColor(COLOR_WINDOW));
    // the frame round the wave: the highlight colour on the active view
    c.Frame(float(x_ - 1), float(y_ - 1), 130, float(h_ + 2), SysColor(active_ ? COLOR_HIGHLIGHT : COLOR_BTNFACE));
    if (hasWave_) {
        const int mid = h_ / 2 + y_ - 1;
        c.Fill(float(x_), float(mid), 128, 1, SysColor(COLOR_WINDOWTEXT));
    } else if (!text_.empty()) {
        // DrawText(DT_CENTER | DT_VCENTER | DT_SINGLELINE) in the window
        const float em = 11;
        const float w = c.CellWidth(em) * float(text_.size());
        c.Text(text_, (c.Width() - w) / 2, (c.Height() - c.CellHeight(em)) / 2, SysColor(COLOR_WINDOWTEXT), em);
    }
}

void SynthWaveCtrl::drawSamples(editor::Canvas& c, uint32_t ink)
{
    const int len = wave_.length;
    for (int i = 0; i < len && i < 128; i++)
        c.Fill(float(x_ + i), float(sampleY(wave_.data[size_t(i)])), 1, 1, ink);
    // the end marker (drawn with the DC's default pen)
    if (len < 128)
        c.Fill(float(x_ + len), float(y_ + 1), 1, float(h_ - 1), ink);
}

// 0x4A3B90
void SynthWaveCtrl::drawWave(editor::Canvas& c)
{
    if (!hasWave_)
        return;
    if (wave_.length) {
        drawSamples(c, SysColor(COLOR_WINDOWTEXT));
        // the selection, inverted (BitBlt DSTINVERT) while this view is the active one
        const bool sel = active_ && end_ > start_;
        if (sel || (drawing_ && selecting_ && inverted_)) {
            const float sx = float(x_ + start_), sw = float(end_ - start_ + 1);
            c.Flush();
            c.PushClip(sx, float(y_), sw, float(h_));
            c.Fill(sx, float(y_), sw, float(h_), Inverted(SysColor(COLOR_WINDOW)));
            c.Fill(float(x_), float(h_ / 2 + y_ - 1), 128, 1, Inverted(SysColor(COLOR_WINDOWTEXT)));
            drawSamples(c, Inverted(SysColor(COLOR_WINDOWTEXT)));
            c.Flush();
            c.PopClip();
            inverted_ = true;
        } else {
            inverted_ = false;
        }
    }
    // the line being drawn (R2_NOT)
    if (lineMode_ && lineShown_)
        c.Line(float(lineX0_) + 0.5f, float(lineY0_) + 0.5f, float(lineX1_) + 0.5f, float(lineY1_) + 0.5f,
               Inverted(SysColor(COLOR_WINDOW)));
}

// 0x4A4040
void SynthWaveCtrl::redraw()
{
    Invalidate();
}

// 0x4A3CC0: the mouse at (x, y) relative to the wave while the button is
// down: a sample in pixel mode (with MED.cfg 2100 "Mix" the average with
// the old one), the rubber band in line mode, the range in selection mode.
void SynthWaveCtrl::onMouseEdit(int x, int y)
{
    if (!(lineMode_ || selecting_ || (x >= 0 && x < wave_.length)))
        return;
    int v;
    if (h_ == 128)
        v = 127 - 2 * y;
    else if (h_ == 256)
        v = 127 - y;
    else
        v = 127 - 4 * y;
    v = std::clamp(v, -128, 127);
    const int value = v * 256;   // v << 8

    if (selecting_) {
        const int anchor = lineX0_ - x_;
        int start = std::min(anchor, x), end = std::max(anchor, x);
        start_ = start;
        end_ = end;
        if (start < 0)
            start_ = 0;
        if (end >= wave_.length)
            end_ = wave_.length - 1;
        if (start_ > end_)
            end_ = start_;
        inverted_ = true;
        redraw();
        notifyParent(0x503, intptr_t(uint16_t(start_)) | (intptr_t(uint16_t(end_)) << 16));
        return;
    }
    if (lineMode_) {
        x = std::clamp(x, 0, wave_.length - 1);
        if (y < 0)
            y = 0;
        else if (y >= h_)
            y = h_ - 1;
        lineX1_ = x + x_;
        lineY1_ = y + y_;
        lineShown_ = true;
        redraw();
        return;
    }
    // pixel mode
    const int16_t old = wave_.data[size_t(x)];
    const int mixed = med::Config::getValue(2100) ? (value + old) / 2 : value;
    const int16_t s = int16_t(mixed & 0xFF00);
    wave_.data[size_t(x)] = s;
    redraw();
    notifyParent(0x501, intptr_t(uint16_t(s)) | (intptr_t(uint16_t(x)) << 16));
}

// The mouse cases of 0x4A4080 (WM_LBUTTONDOWN / WM_MOUSEMOVE / WM_LBUTTONUP).
void SynthWaveCtrl::MouseEvent(const editor::Mouse& m)
{
    using K = editor::Mouse::Kind;
    layout();
    const int mx = int(std::floor(m.x)), my = int(std::floor(m.y));
    if (m.kind == K::Move) {
        if (drawing_)
            onMouseEdit(mx - x_, my - y_);
        return;
    }
    if (m.button != editor::Mouse::Button::Left)
        return;

    if (m.kind == K::Down || m.kind == K::DoubleClick) {
        // the first click makes this the active view; the next ones edit
        if (!active_) {
            if (!wave_.length)
                return;
            active_ = true;
            redraw();
            notifyParent(0x504, 0);
            return;
        }
        if (!wave_.length || mx >= x_ + wave_.length || mx < x_)
            return;   // SetFocus(GetParent(hwnd))
        drawing_ = true;   // SetCapture
        switch (med::Config::getValue(2101)) {
        case 0:   // pixel
            selecting_ = false;
            lineMode_ = false;
            break;
        case 1:   // line
            lineMode_ = true;
            lineX1_ = lineX0_ = mx;
            lineY1_ = lineY0_ = my;
            lineShown_ = false;
            selecting_ = false;
            break;
        case 2:   // selection
            selecting_ = true;
            lineX0_ = mx;
            lineY0_ = my;
            lineMode_ = false;
            break;
        default:
            break;
        }
        if (!selecting_)
            notifyParent(0x506, 0);   // the dialog keeps an undo copy
        onMouseEdit(mx - x_, my - y_);
        return;
    }

    if (m.kind == K::Up) {
        drawing_ = false;   // ReleaseCapture
        if (lineMode_ && lineShown_) {
            // the line, left to right, into the wave
            int yStart, yEnd;
            if (lineX0_ <= lineX1_) {
                yStart = lineY0_;
                yEnd = lineY1_;
            } else {
                yEnd = lineY0_;
                std::swap(lineX0_, lineX1_);
                yStart = lineY1_;
            }
            const int y0 = yStart - y_, y1 = yEnd - y_;
            int v, shift;
            if (h_ == 128) {
                v = 127 - 2 * y0;
                shift = 9;
            } else if (h_ == 256) {
                v = 127 - y0;
                shift = 8;
            } else {
                v = 127 - 4 * y0;
                shift = 10;
            }
            if (lineX1_ != lineX0_) {
                int value = v * 256;
                const int step = (y0 - y1) * (1 << shift) / (lineX1_ - lineX0_);
                for (int x = lineX0_; x <= lineX1_; x++) {
                    const int i = x - x_;
                    if (i < 0 || i >= 128)
                        break;
                    int16_t s;
                    if (med::Config::getValue(2100))
                        s = int16_t((wave_.data[size_t(i)] + value / 2) & 0xFF00);
                    else
                        s = int16_t(value & 0xFF00);
                    value += step;
                    wave_.data[size_t(i)] = s;
                }
            }
            lineMode_ = false;
            lineShown_ = false;
            notifyParent(0x502, 0);
        }
        redraw();
    }
}

// WM_KEYDOWN went to the dialog (and from there to the main window,
// forwardKeyToMainWnd 0x4A3200): left to the window's own key handling.
bool SynthWaveCtrl::KeyDown(const editor::Key& k)
{
    (void)k;
    return false;
}

// 0x500 in 0x4A4080
void SynthWaveCtrl::SetWave(const med::SynthWave* w)
{
    int last = 0;
    if (w) {
        hasWave_ = true;
        med::copyWaveform(wave_, *w);
        last = wave_.length - 1;
        if (end_ < last)
            last = end_;
        const bool keepStart = start_ <= last;
        end_ = last;
        if (!keepStart)
            start_ = last;
    } else {
        hasWave_ = false;
        wave_.length = 0;
        end_ = 0;
        start_ = last;
    }
    redraw();
    notifyParent(0x503, intptr_t(uint16_t(start_)) | (intptr_t(uint16_t(end_)) << 16));
}

// 0x501 in 0x4A4080
void SynthWaveCtrl::GetWave(med::SynthWave* dst) const
{
    if (dst && hasWave_)
        med::copyWaveform(*dst, wave_);
}

// 0x502 in 0x4A4080
void SynthWaveCtrl::SetRange(int start, int end)
{
    if (start >= 0)
        start_ = start;
    if (end >= 0)
        end_ = std::min(end, wave_.length - 1);
    if (start_ > end_)
        start_ = end_;
    redraw();
    notifyParent(0x503, intptr_t(uint16_t(start_)) | (intptr_t(uint16_t(end_)) << 16));
}

// 0x503 / 0x504 in 0x4A4080
void SynthWaveCtrl::SetActive(bool on)
{
    active_ = on;
    redraw();
}

// 0x505 in 0x4A4080
void SynthWaveCtrl::GetRange(int* start, int* end) const
{
    if (start)
        *start = start_;
    if (end)
        *end = end_;
}

void SynthWaveCtrl::SetWindowText(const std::string& text)
{
    text_ = text;
    redraw();
}

} // namespace synthed
