#include "framework/EditSubclass.h"

#include "framework/WinLook.h"

namespace framework {

// 0x44EC70
bool EditSubclass::KeyDown(const editor::Key& k)
{
    const int vk = editor::keys::VirtualKey(k);
    if (vk == 0x0D || vk == 0x09 || vk == 0x1B) {   // Enter, Tab, Esc
        // Enter: SetFocus(notify target); Tab: the next tab item; the kill
        // focus that follows sends nothing
        suppress_ = true;
        if (vk == 0x09)
            focused_ = false;
        suppress_ = false;
        if (notify_)
            notify_(vk == 0x1B ? Revert : Commit);
        return vk != 0x09;
    }
    if (k.control || k.alt)
        return false;
    if (vk == 0x08) {   // Backspace
        while (!text_.empty() && (static_cast<unsigned char>(text_.back()) & 0xC0) == 0x80)
            text_.pop_back();
        if (!text_.empty())
            text_.pop_back();
        return true;
    }
    if (k.text.empty() || static_cast<unsigned char>(k.text[0]) < 0x20 || k.text == editor::keys::Delete ||
        (static_cast<unsigned char>(k.text[0]) == 0xEF && k.text.size() == 3))   // Slint's special keys
        return false;
    if (number_ && (k.text.size() != 1 || k.text[0] < '0' || k.text[0] > '9'))
        return true;   // ES_NUMBER: beeps
    if (limit_ && Columns(text_) >= limit_)
        return true;
    text_ += k.text;
    return true;
}

void EditSubclass::FocusLost()
{
    if (!focused_)
        return;
    focused_ = false;
    if (!suppress_ && notify_)
        notify_(Commit);   // WM_KILLFOCUS -> 0x810A
}

void EditSubclass::Paint(editor::Canvas& c, float x, float y, float w, float h, bool enabled)
{
    DrawField(c, x, y, w, h, enabled, focused_);
    const WinColors k = Colors();
    DrawLeft(c, text_, x, y, w, h, enabled ? k.text : k.disabledText, 3);
    if (focused_ && enabled) {
        const float cx = x + 3 + c.CellWidth(kDialogEm) * float(Columns(text_));
        const float ch = c.CellHeight(kDialogEm);
        if (cx < x + w - 1)
            c.Fill(cx, y + (h - ch) / 2, 1, ch, k.text);
    }
}

} // namespace framework
