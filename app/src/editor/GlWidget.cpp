#include "editor/GlWidget.h"

#include "App.h"
#include "gfx/Gl.h"

#include <algorithm>
#include <cmath>

namespace editor {

namespace {
float g_textEm = 16.0f;
} // namespace

std::string keys::Function(int n)
{
    // U+F704 + n - 1, as UTF-8 (EF 9C 84 ..)
    const unsigned cp = 0xF704u + unsigned(n - 1);
    std::string s;
    s += char(0xE0 | (cp >> 12));
    s += char(0x80 | ((cp >> 6) & 0x3F));
    s += char(0x80 | (cp & 0x3F));
    return s;
}

int keys::VirtualKey(const Key& k)
{
    const std::string& t = k.text;
    if (t.empty())
        return 0;
    if (t == Backspace) return 0x08;
    if (t == Tab) return 0x09;
    if (t == Return) return 0x0D;
    if (t == Escape) return 0x1B;
    if (t == Delete) return 0x2E;
    if (t == Up) return 0x26;
    if (t == Down) return 0x28;
    if (t == Left) return 0x25;
    if (t == Right) return 0x27;
    if (t == Insert) return 0x2D;
    if (t == Home) return 0x24;
    if (t == End) return 0x23;
    if (t == PageUp) return 0x21;
    if (t == PageDown) return 0x22;
    if (t == " ") return 0x20;
    for (int n = 1; n <= 12; n++)
        if (t == Function(n))
            return 0x70 + n - 1;   // VK_F1..
    if (t.size() == 1) {
        const char c = t[0];
        if (c >= 'a' && c <= 'z') return c - 'a' + 'A';
        if (c >= 'A' && c <= 'Z') return c;
        if (c >= '0' && c <= '9') return c;
        switch (c) {   // the US layout's OEM keys
        case ';': case ':': return 0xBA;
        case '=': case '+': return 0xBB;
        case ',': case '<': return 0xBC;
        case '-': case '_': return 0xBD;
        case '.': case '>': return 0xBE;
        case '/': case '?': return 0xBF;
        case '`': case '~': return 0xC0;
        case '[': case '{': return 0xDB;
        case '\\': case '|': return 0xDC;
        case ']': case '}': return 0xDD;
        case '\'': case '"': return 0xDE;
        case '!': return '1';
        case '@': return '2';
        case '#': return '3';
        case '$': return '4';
        case '%': return '5';
        case '^': return '6';
        case '&': return '7';
        case '*': return '8';
        case '(': return '9';
        case ')': return '0';
        default: break;
        }
    }
    return 0;
}

// ---- Canvas -------------------------------------------------------------------

Canvas::Canvas(gfx::MsdfText& text, const gfx::Rect& areaLogical, float scale)
    : text_(text), area_(areaLogical), scale_(scale)
{
    clip_[0] = {0, 0, area_.w, area_.h};
    applyClip();
}

void Canvas::SetTextSize(float em) { g_textEm = em > 4 ? em : 16.0f; }
float Canvas::TextSize() { return g_textEm; }

void Canvas::Fill(float x, float y, float w, float h, uint32_t rgb)
{
    if (w <= 0 || h <= 0)
        return;
    text_.FillRect({(area_.x + x) * scale_, (area_.y + y) * scale_, w * scale_, h * scale_}, gfx::Color::Rgb(rgb));
}

void Canvas::Frame(float x, float y, float w, float h, uint32_t rgb, float width)
{
    Fill(x, y, w, width, rgb);
    Fill(x, y + h - width, w, width, rgb);
    Fill(x, y + width, width, h - 2 * width, rgb);
    Fill(x + w - width, y + width, width, h - 2 * width, rgb);
}

void Canvas::Line(float x0, float y0, float x1, float y1, uint32_t rgb, float width)
{
    // Axis-aligned lines as GDI draws them: the pixels from the first point
    // up to, not including, the last.
    if (y0 == y1) {
        Fill(std::min(x0, x1), y0, std::fabs(x1 - x0), width, rgb);
        return;
    }
    if (x0 == x1) {
        Fill(x0, std::min(y0, y1), width, std::fabs(y1 - y0), rgb);
        return;
    }
    const float ax = (area_.x + x0 + 0.5f) * scale_, ay = (area_.y + y0 + 0.5f) * scale_;
    const float bx = (area_.x + x1 + 0.5f) * scale_, by = (area_.y + y1 + 0.5f) * scale_;
    const float dx = bx - ax, dy = by - ay;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len <= 0)
        return;
    const float hw = width * scale_ / 2;
    const float nx = -dy / len * hw, ny = dx / len * hw;
    const float q[8] = {ax + nx, ay + ny, bx + nx, by + ny, bx - nx, by - ny, ax - nx, ay - ny};
    text_.FillQuad(q, gfx::Color::Rgb(rgb));
}

void Canvas::Polyline(const float* xy, int n, uint32_t rgb, float width)
{
    for (int i = 0; i + 1 < n; i++)
        Line(xy[2 * i], xy[2 * i + 1], xy[2 * i + 2], xy[2 * i + 3], rgb, width);
}

float Canvas::CellWidth(float em) const
{
    return (em > 0 ? em : g_textEm) * text_.FaceAdvance();
}

float Canvas::CellHeight(float em) const
{
    return (em > 0 ? em : g_textEm) * 1.125f;
}

void Canvas::Text(const std::string& s, float x, float y, uint32_t rgb, float em)
{
    const float e = em > 0 ? em : g_textEm;
    text_.SetNaturalSize(e * scale_);
    text_.Text(s.c_str(), (area_.x + x) * scale_, (area_.y + y) * scale_, CellWidth(e) * scale_,
               CellHeight(e) * scale_, gfx::Color::Rgb(rgb));
}

void Canvas::Flush()
{
    text_.End();
    int fbW = 0, fbH = 0;
    SDL_GetWindowSizeInPixels(TheApp().window, &fbW, &fbH);
    text_.Begin(fbW, fbH);
}

void Canvas::applyClip()
{
    const gfx::Rect& c = clip_[depth_];
    int fbW = 0, fbH = 0;
    SDL_GetWindowSizeInPixels(TheApp().window, &fbW, &fbH);
    const int x = int(std::floor((area_.x + c.x) * scale_));
    const int y = int(std::floor((area_.y + c.y) * scale_));
    const int w = std::max(0, int(std::ceil((area_.x + c.x + c.w) * scale_)) - x);
    const int h = std::max(0, int(std::ceil((area_.y + c.y + c.h) * scale_)) - y);
    glEnable(GL_SCISSOR_TEST);
    glScissor(x, fbH - (y + h), w, h);   // GL's y runs up
}

void Canvas::PushClip(float x, float y, float w, float h)
{
    if (depth_ + 1 >= int(std::size(clip_)))
        return;
    Flush();
    const gfx::Rect& p = clip_[depth_];
    const float x0 = std::max(p.x, x), y0 = std::max(p.y, y);
    const float x1 = std::min(p.x + p.w, x + w), y1 = std::min(p.y + p.h, y + h);
    clip_[++depth_] = {x0, y0, std::max(0.0f, x1 - x0), std::max(0.0f, y1 - y0)};
    applyClip();
}

void Canvas::PopClip()
{
    if (depth_ == 0)
        return;
    Flush();
    --depth_;
    applyClip();
}

// ---- GlWidget -----------------------------------------------------------------

GlWidget::~GlWidget()
{
    if (slot_)
        TheApp().editors.Detach(slot_, this);
}

void GlWidget::Invalidate()
{
    TheApp().dirty = true;
}

} // namespace editor
