// The Win32 look of MED's own controls, drawn with GL (CustomControls):
// the colours of the Win global (app/ui/win.slint, VT3's Windows 10 look,
// light or dark) and the pieces MED's controls were made of (push button,
// edit field, drop-down combo box).
#pragma once

#include "editor/GlWidget.h"

#include <cstdint>
#include <string>

namespace framework {

struct WinColors {
    uint32_t face = 0xF0F0F0, window = 0xFFFFFF, text = 0x000000, disabledText = 0xA0A0A0;
    uint32_t button = 0xE1E1E1, buttonBorder = 0xADADAD, hover = 0xE5F1FB, hoverBorder = 0x0078D7;
    uint32_t pressed = 0xCCE4F7, pressedBorder = 0x005499, fieldBorder = 0x7A7A7A;
    uint32_t highlight = 0x0078D7, glyph = 0x333333, disabledBorder = 0xBCBCBC;
};
// The Win global's colours now (the theme can change at run time).
WinColors Colors();

// The dialogs' text size for Canvas::Text (Win.font-size).
constexpr float kDialogEm = 12.0f;

// A push button (BS_PUSHBUTTON), `pressed` while held, its text centred.
void DrawButton(editor::Canvas& c, float x, float y, float w, float h, const std::string& text, bool pressed,
                bool enabled, bool focused);
// An edit field's frame and ground (WS_EX_CLIENTEDGE).
void DrawField(editor::Canvas& c, float x, float y, float w, float h, bool enabled, bool focused);
// A CBS_DROPDOWNLIST combo box showing `text`.
void DrawCombo(editor::Canvas& c, float x, float y, float w, float h, const std::string& text, bool enabled,
               bool focused);
// Text in a box: DT_CENTER | DT_VCENTER | DT_SINGLELINE.
void DrawCentred(editor::Canvas& c, const std::string& text, float x, float y, float w, float h, uint32_t rgb,
                 float em = kDialogEm);
// Text left-aligned, vertically centred, `pad` px in.
void DrawLeft(editor::Canvas& c, const std::string& text, float x, float y, float w, float h, uint32_t rgb,
              float pad = 4, float em = kDialogEm);
// The number of characters (UTF-8 code points) of a string.
size_t Columns(const std::string& s);

} // namespace framework
