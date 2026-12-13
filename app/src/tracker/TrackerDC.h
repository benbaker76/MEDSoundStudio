// What MED's tracker windows drew with: an HDC with the tracker font
// selected, in one child window's client coordinates. Here a view on the
// tracker's Canvas, offset to the child's place and clipped to it, with
// TextOutA in fixed cells (MED's font is monospaced) and the Windows
// system colours the windows filled with (COLOR_BTNFACE ...).
#pragma once

#include "editor/GlWidget.h"

#include <cstdint>
#include <string>

namespace tracker {

// GetSysColor / FillRect((HBRUSH)(index + 1)): the theme's equivalents.
enum class SysColor { BtnFace, BtnShadow, BtnHighlight, Light3D, BtnText, Window, WindowText };
uint32_t GetSysColor(SysColor c);

// COLORREF (0x00BBGGRR, MED.cfg's colours) -> 0xRRGGBB.
uint32_t FromColorRef(uint32_t colorref);
// c_drawbox::lerpColor (0x404C10): a + t * (b - a) per channel, truncated.
uint32_t LerpColor(uint32_t a, uint32_t b, float t);

class TrackerDC {
public:
    // A child window at (x, y) of the canvas, w x h; cw / lh / em: the
    // selected font's cell and size.
    TrackerDC(editor::Canvas& c, float x, float y, float w, float h, float cw, float lh, float em);
    ~TrackerDC();
    TrackerDC(const TrackerDC&) = delete;
    TrackerDC& operator=(const TrackerDC&) = delete;

    float Width() const { return w_; }
    float Height() const { return h_; }

    // FillRect, in the window's coordinates.
    void Fill(float x, float y, float w, float h, uint32_t rgb);
    void Line(float x0, float y0, float x1, float y1, uint32_t rgb, float width = 1);
    // TextOutA(x, y, s, n): n characters of s from cell x, y in the text
    // colour; Latin-1 0xB7 (MED's empty-field dots) as a centred dot.
    void TextOut(float x, float y, const char* s, int n, uint32_t rgb);
    // The same at another size (the header's small font).
    void TextOutEm(float x, float y, const std::string& s, uint32_t rgb, float em);
    float CharWidth() const { return cw_; }
    float LineHeight() const { return lh_; }

private:
    editor::Canvas& c_;
    float x_, y_, w_, h_;
    float cw_, lh_, em_;
};

} // namespace tracker
