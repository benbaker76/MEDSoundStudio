#include "tracker/TrackerDC.h"

#include "App.h"

#include <algorithm>
#include <cmath>

namespace tracker {

namespace {

uint32_t Rgb(const slint::Color& c)
{
    return (uint32_t(c.red()) << 16) | (uint32_t(c.green()) << 8) | c.blue();
}

} // namespace

uint32_t GetSysColor(SysColor c)
{
    if (!TheApp().ui) {
        switch (c) {
        case SysColor::BtnFace: return 0xF0F0F0;
        case SysColor::BtnShadow: return 0xA0A0A0;
        case SysColor::BtnHighlight: return 0xFFFFFF;
        case SysColor::Light3D: return 0xE3E3E3;
        case SysColor::BtnText: return 0x000000;
        case SysColor::Window: return 0xFFFFFF;
        case SysColor::WindowText: return 0x000000;
        }
        return 0;
    }
    const auto& w = (*TheApp().ui)->global<Win>();
    switch (c) {
    case SysColor::BtnFace: return Rgb(w.get_face());
    case SysColor::BtnShadow: return Rgb(w.get_frame());
    case SysColor::BtnHighlight: return Rgb(w.get_etch_light());
    case SysColor::Light3D: return Rgb(w.get_line());
    case SysColor::BtnText: return Rgb(w.get_text());
    case SysColor::Window: return Rgb(w.get_window());
    case SysColor::WindowText: return Rgb(w.get_text());
    }
    return 0;
}

uint32_t FromColorRef(uint32_t c)
{
    return ((c & 0xFF) << 16) | (c & 0xFF00) | ((c >> 16) & 0xFF);
}

uint32_t LerpColor(uint32_t a, uint32_t b, float t)
{
    uint32_t out = 0;
    for (int shift = 0; shift <= 16; shift += 8) {
        const int ca = int((a >> shift) & 0xFF), cb = int((b >> shift) & 0xFF);
        const int v = int(t * double(cb - ca) + double(ca));
        out |= uint32_t(std::clamp(v, 0, 255)) << shift;
    }
    return out;
}

TrackerDC::TrackerDC(editor::Canvas& c, float x, float y, float w, float h, float cw, float lh, float em)
    : c_(c), x_(x), y_(y), w_(w), h_(h), cw_(cw), lh_(lh), em_(em)
{
    c_.PushClip(x_, y_, w_, h_);
}

TrackerDC::~TrackerDC()
{
    c_.PopClip();
}

void TrackerDC::Fill(float x, float y, float w, float h, uint32_t rgb)
{
    c_.Fill(x_ + x, y_ + y, w, h, rgb);
}

void TrackerDC::Line(float x0, float y0, float x1, float y1, uint32_t rgb, float width)
{
    c_.Line(x_ + x0, y_ + y0, x_ + x1, y_ + y1, rgb, width);
}

void TrackerDC::TextOut(float x, float y, const char* s, int n, uint32_t rgb)
{
    gfx::MsdfText& text = c_.Raw();
    const float sc = c_.Scale();
    const gfx::Rect pa = c_.PixelArea();
    std::string plain(s, size_t(std::max(0, n)));
    const float pcw = cw_ * sc, plh = lh_ * sc;
    const float px = pa.x + (x_ + x) * sc, py = pa.y + (y_ + y) * sc;
    for (size_t i = 0; i < plain.size(); i++) {
        if (uint8_t(plain[i]) == 0xB7) {
            plain[i] = ' ';
            const float d = std::max(2.0f, std::round(pcw * 0.18f));
            text.FillRect({px + float(i) * pcw + (pcw - d) / 2, py + (plh - d) / 2, d, d}, gfx::Color::Rgb(rgb));
        } else if (uint8_t(plain[i]) < 0x20 || uint8_t(plain[i]) > 0x7E) {
            plain[i] = '?';
        }
    }
    text.SetNaturalSize(em_ * sc);
    text.Text(plain.c_str(), px, py, pcw, plh, gfx::Color::Rgb(rgb));
}

void TrackerDC::TextOutEm(float x, float y, const std::string& s, uint32_t rgb, float em)
{
    c_.Text(s, x_ + x, y_ + y, rgb, em);
}

} // namespace tracker
