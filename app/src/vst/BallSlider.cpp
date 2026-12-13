#include "vst/BallSlider.h"

#include <algorithm>
#include <cmath>

namespace vst {

namespace {

// QColor's channels.
struct Rgb {
    double r, g, b;
};
Rgb Split(uint32_t rgb)
{
    return {double((rgb >> 16) & 0xFF), double((rgb >> 8) & 0xFF), double(rgb & 0xFF)};
}
uint32_t Join(const Rgb& c)
{
    auto ch = [](double v) { return uint32_t(std::clamp(int(std::lround(v)), 0, 255)); };
    return ch(c.r) << 16 | ch(c.g) << 8 | ch(c.b);
}
// QColor::fromRgbF(redF * k, greenF * k, blueF * k): the track's shades.
uint32_t Scaled(uint32_t rgb, double k)
{
    Rgb c = Split(rgb);
    return Join({c.r * k, c.g * k, c.b * k});
}
Rgb Mix(const Rgb& a, const Rgb& b, double t)
{
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t};
}
// A colour with alpha `a` (0..1) painted over `under`.
Rgb Over(const Rgb& under, const Rgb& c, double a)
{
    return Mix(under, c, std::clamp(a, 0.0, 1.0));
}

// MSVC's _ftol (sub_4DADD0): truncation.
int Ftol(double v)
{
    return int(v);
}

} // namespace

// 0x4C6000
BallSlider::BallSlider(Control control, uint32_t rgb) : control_(std::move(control)), color_(rgb) {}

void BallSlider::SetGeometry(float x, float y, float w, float h)
{
    x_ = x;
    y_ = y;
    w_ = int(w);
    h_ = int(h);
}

bool BallSlider::Contains(float x, float y) const
{
    return x >= x_ && y >= y_ && x < x_ + float(w_) && y < y_ + float(h_);
}

// 0x4C8560: left (no Alt) starts a drag from the press position; right, or
// Alt + left, sets the default value (when there is one).
void BallSlider::MousePressEvent(const editor::Mouse& m)
{
    const bool left = m.button == editor::Mouse::Button::Left;
    const bool right = m.button == editor::Mouse::Button::Right;
    if (left && !m.alt) {
        float v = 0.0f;
        Emit(v, false);
        if (cachedWhileDragging && dragging_)
            value_ = v;
        lastX_ = int(m.x - x_);
        lastY_ = int(m.y - y_);
        dragging_ = true;
        if (update)
            update();
        return;
    }
    if (!right && !left)
        return;
    if (defaultValue >= 0.0f) {
        float v = defaultValue;
        Emit(v, true);
        if (update)
            update();
    }
}

// 0x4C82B0: the distance moved along the long side over (long - short)
// side changes the value (Shift: 3.6 times finer), clamped to 0..1; at a
// limit the anchor keeps the part of the move not used, so the ball only
// moves again once the pointer comes back.
void BallSlider::MouseMoveEvent(const editor::Mouse& m, bool leftHeld)
{
    if (W() == H())
        return;
    if (!leftHeld)
        return;
    const int ex = int(m.x - x_), ey = int(m.y - y_);
    const int dx = lastX_ - ex;
    const int dy = lastY_ - ey;
    float v = 0.0f, c = 0.0f;
    if (W() >= H()) {
        const int range = W() - H();
        float delta = float(double(dx) / double(range));
        if (cachedWhileDragging && dragging_)
            v = value_;
        else
            Emit(v, false);
        if (v == -1.0f)
            return;
        if (m.shift)
            delta = float(double(delta) / 3.5999999046325684);
        const float nv = v - delta;
        if (nv > 1.0f || nv < 0.0f) {
            c = nv > 1.0f ? 1.0f : 0.0f;
            const float used = v - c;
            lastX_ = Ftol(double(lastX_) - double(range) * double(used) + 0.5);
            lastY_ = ey;
        } else {
            c = nv;
            lastX_ = ex;
            lastY_ = ey;
        }
    } else {
        const int range = H() - W();
        float delta = float(double(dy) / double(range));
        if (cachedWhileDragging && dragging_)
            v = value_;
        else
            Emit(v, false);
        if (v == -1.0f)
            return;
        if (m.shift)
            delta = float(double(delta) / 3.5999999046325684);
        const float nv = v + delta;
        if (nv > 1.0f || nv < 0.0f) {
            c = nv > 1.0f ? 1.0f : 0.0f;
            const float used = c - v;
            lastX_ = ex;
            lastY_ = Ftol(double(lastY_) - double(range) * double(used) + 0.5);
        } else {
            c = nv;
            lastX_ = ex;
            lastY_ = ey;
        }
    }
    if (c != v) {
        if (cachedWhileDragging && dragging_)
            value_ = c;
        Emit(c, true);
        if (update)
            update();
    }
}

// 0x4C6330
void BallSlider::MouseReleaseEvent(const editor::Mouse& m)
{
    if (m.button == editor::Mouse::Button::Left) {
        dragging_ = false;
        if (update)
            update();
    }
}

// 0x4C6300: back to the default value, if any.
void BallSlider::MouseDoubleClickEvent()
{
    if (defaultValue >= 0.0f) {
        float v = defaultValue;
        Emit(v, true);
        if (update)
            update();
    }
}

// 0x4C6350
void BallSlider::CheckUpdate()
{
    float v = 0.0f;
    Emit(v, false);
    if (value_ != v) {
        value_ = v;
        if (update)
            update();
    }
}

// 0x4CAF60. MED filled an ellipse with a vertical gradient from black
// (alpha 255, or 128 with flags & 1) at the top to the colour at the
// bottom (already at 0.6 with flags & 4: the ball being dragged), with
// flags & 2 a darkening towards the right edge, then a white highlight
// (alpha 255 -> 100 at 0.45 -> 0) in the top half, inset by w / 8. Drawn
// here row by row; the background under the ball is the view's ground.
void BallSlider::DrawGlossyBar(editor::Canvas& c, double x, double y, double w, double h, uint32_t rgb, unsigned flags)
{
    const bool translucent = (flags & 1) != 0;
    const bool shade = (flags & 2) != 0;
    const bool early = (flags & 4) != 0;
    const Rgb base = Split(rgb);
    const Rgb black{0, 0, 0}, white{255, 255, 255};
    const Rgb groundRgb = Split(BallSlider::ground);
    const int rows = std::max(1, int(std::lround(h)));
    const double cx = x + w / 2, ry = h / 2, rx = w / 2;
    for (int r = 0; r < rows; r++) {
        const double yy = y + r + 0.5;
        const double t = (yy - y) / h;   // 0 at the top, 1 at the bottom
        const double k = (yy - (y + ry)) / ry;
        if (k <= -1.0 || k >= 1.0)
            continue;
        const double half = rx * std::sqrt(1.0 - k * k);
        // the base gradient
        const double end = early ? 0.6 : 1.0;
        const double alphaTop = translucent ? 128.0 / 255.0 : 1.0;
        const double f = std::min(1.0, t / end);
        // between the stops colour and alpha both interpolate
        const double a = alphaTop + (1.0 - alphaTop) * f;
        Rgb col = Over(groundRgb, Mix(black, base, f), a);
        if (shade)
            col = Mix(col, black, 0.25);
        c.Fill(float(cx - half), float(y + r), float(2 * half), 1, Join(col));
        // the highlight: an ellipse (x + w/8, y + 1, 3w/4, h/2), white
        // alpha 1 -> 100/255 at 0.45 -> 0 over its height
        const double hy0 = y + 1, hh = h * 0.5, hrx = (w - 0.25 * w) / 2, hcx = 0.125 * w + x + hrx;
        if (yy >= hy0 && yy < hy0 + hh) {
            const double ht = (yy - hy0) / hh;
            const double hk = (yy - (hy0 + hh / 2)) / (hh / 2);
            if (hk > -1.0 && hk < 1.0) {
                const double hhalf = hrx * std::sqrt(1.0 - hk * hk);
                const double ha = ht < 0.45 ? 1.0 + (100.0 / 255.0 - 1.0) * (ht / 0.45)
                                            : (100.0 / 255.0) * (1.0 - (ht - 0.45) / 0.55);
                c.Fill(float(hcx - hhalf), float(y + r), float(2 * hhalf), 1, Join(Over(col, white, ha)));
            }
        }
    }
}

// 0x4CB430: the track (colour x 0.8, pen 2.5), a centre line (x 0.6), the
// default value's mark (x 0.4) and the ball, along the long side.
void BallSlider::PaintEvent(editor::Canvas& c)
{
    float v = 0.0f;
    if (cachedWhileDragging && dragging_)
        v = value_;
    else
        Emit(v, false);
    const float w = float(W()), h = float(H());
    const unsigned flags = dragging_ ? 4 : 0;
    if (W() >= H()) {
        const float ball = float(double(W() - H()) * double(v));
        const float mid = y_ + h * 0.5f;
        c.Line(x_ + h * 0.5f, mid, x_ + w - h * 0.5f, mid, Scaled(color_, 0.8), 2.5f);
        c.Line(x_ + w * 0.5f, y_ + 1.0f, x_ + w * 0.5f, y_ + h - 1.0f, Scaled(color_, 0.6), 2.5f);
        if (defaultValue >= 0.0f) {
            const float dx = float(double(W() - H()) * double(defaultValue) + 0.5 * h);
            c.Line(x_ + dx, y_ + 0.5f, x_ + dx, y_ + h - 0.5f, Scaled(color_, 0.4), 2.5f);
        }
        DrawGlossyBar(c, double(x_ + ball), double(y_), double(h), double(h), color_, flags);
    } else {
        const float ball = float((1.0 - double(v)) * double(H() - W()));
        const float mid = x_ + w * 0.5f;
        c.Line(mid, y_ + w * 0.5f, mid, y_ + h - w * 0.5f, Scaled(color_, 0.8), 2.5f);
        c.Line(x_ + 1.0f, y_ + h * 0.5f, x_ + w - 1.0f, y_ + h * 0.5f, Scaled(color_, 0.6), 2.5f);
        if (defaultValue >= 0.0f) {
            const float dy = float((1.0 - double(defaultValue)) * double(H() - W()) + 0.5 * w);
            c.Line(x_ + 0.5f, y_ + dy, x_ + w - 0.5f, y_ + dy, Scaled(color_, 0.4), 2.5f);
        }
        DrawGlossyBar(c, double(x_), double(y_ + ball), double(w), double(w), color_, flags);
    }
    value_ = v;
}

} // namespace vst
