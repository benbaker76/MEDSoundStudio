#include "framework/WinLook.h"

#include "App.h"

#include <algorithm>

namespace framework {

namespace {
uint32_t Rgb(const slint::Color& c)
{
    return (uint32_t(c.red()) << 16) | (uint32_t(c.green()) << 8) | uint32_t(c.blue());
}
} // namespace

WinColors Colors()
{
    WinColors w;
    if (!TheApp().ui)
        return w;
    const auto& g = (*TheApp().ui)->global<Win>();
    w.face = Rgb(g.get_face());
    w.window = Rgb(g.get_window());
    w.text = Rgb(g.get_text());
    w.disabledText = Rgb(g.get_disabled_text());
    w.button = Rgb(g.get_button());
    w.buttonBorder = Rgb(g.get_button_border());
    w.hover = Rgb(g.get_hover());
    w.hoverBorder = Rgb(g.get_hover_border());
    w.pressed = Rgb(g.get_pressed());
    w.pressedBorder = Rgb(g.get_pressed_border());
    w.fieldBorder = Rgb(g.get_field_border());
    w.highlight = Rgb(g.get_highlight());
    w.glyph = Rgb(g.get_glyph());
    w.disabledBorder = Rgb(g.get_disabled_border());
    return w;
}

size_t Columns(const std::string& s)
{
    size_t n = 0;
    for (unsigned char ch : s)
        if ((ch & 0xC0) != 0x80)
            n++;
    return n;
}

void DrawCentred(editor::Canvas& c, const std::string& text, float x, float y, float w, float h, uint32_t rgb, float em)
{
    const float tw = c.CellWidth(em) * float(Columns(text));
    c.Text(text, x + std::max(0.0f, (w - tw) / 2), y + (h - c.CellHeight(em)) / 2, rgb, em);
}

void DrawLeft(editor::Canvas& c, const std::string& text, float x, float y, float w, float h, uint32_t rgb, float pad,
              float em)
{
    c.PushClip(x, y, w, h);
    c.Text(text, x + pad, y + (h - c.CellHeight(em)) / 2, rgb, em);
    c.PopClip();
}

void DrawButton(editor::Canvas& c, float x, float y, float w, float h, const std::string& text, bool pressed,
                bool enabled, bool focused)
{
    const WinColors k = Colors();
    const uint32_t ground = !enabled ? k.face : pressed ? k.pressed : k.button;
    const uint32_t border = !enabled ? k.disabledBorder : pressed ? k.pressedBorder : focused ? k.hoverBorder : k.buttonBorder;
    c.Fill(x, y, w, h, ground);
    c.Frame(x, y, w, h, border, focused && enabled ? 2.0f : 1.0f);
    DrawCentred(c, text, x, y, w, h, enabled ? k.text : k.disabledText);
}

void DrawField(editor::Canvas& c, float x, float y, float w, float h, bool enabled, bool focused)
{
    const WinColors k = Colors();
    c.Fill(x, y, w, h, enabled ? k.window : k.face);
    c.Frame(x, y, w, h, !enabled ? k.disabledBorder : focused ? k.hoverBorder : k.fieldBorder);
}

void DrawCombo(editor::Canvas& c, float x, float y, float w, float h, const std::string& text, bool enabled, bool focused)
{
    const WinColors k = Colors();
    c.Fill(x, y, w, h, enabled ? k.window : k.face);
    c.Frame(x, y, w, h, !enabled ? k.disabledBorder : focused ? k.hoverBorder : k.fieldBorder);
    const float aw = std::min(18.0f, w / 3);
    DrawLeft(c, text, x, y, w - aw, h, enabled ? k.text : k.disabledText);
    // the drop-down arrow: a small chevron
    const float cx = x + w - aw / 2, cy = y + h / 2;
    const uint32_t g = enabled ? k.glyph : k.disabledText;
    const float pts[] = {cx - 4, cy - 2, cx, cy + 2, cx + 4, cy - 2};
    c.Polyline(pts, 3, g, 1.2f);
}

} // namespace framework
