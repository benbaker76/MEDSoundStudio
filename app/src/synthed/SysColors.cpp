#include "synthed/SysColors.h"

#include "App.h"

namespace synthed {

namespace {
uint32_t Rgb(const slint::Color& c)
{
    return (uint32_t(c.red()) << 16) | (uint32_t(c.green()) << 8) | uint32_t(c.blue());
}
} // namespace

uint32_t SysColor(int index)
{
    if (!TheApp().ui)
        return index == COLOR_WINDOWTEXT ? 0x000000 : 0xFFFFFF;
    const Win& w = (*TheApp().ui)->global<Win>();
    switch (index) {
    case COLOR_WINDOW: return Rgb(w.get_window());
    case COLOR_WINDOWTEXT: return Rgb(w.get_text());
    case COLOR_HIGHLIGHT: return Rgb(w.get_highlight());
    case COLOR_GRAYTEXT: return Rgb(w.get_disabled_text());
    case COLOR_BTNFACE:
    default: return Rgb(w.get_face());
    }
}

} // namespace synthed
