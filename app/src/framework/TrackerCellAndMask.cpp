#include "framework/TrackerCellAndMask.h"

#include "framework/Keyboard.h"
#include "framework/WinLook.h"
#include "ui/Startup.h"

#include <med/Host.h>

#include <cstdio>
#include <cstring>

namespace framework {

void TrackerCellAndMask::SetCell(const Cell& cell)
{
    cell_ = cell;
    Invalidate();
}

void TrackerCellAndMask::SetMask(uint16_t mask)
{
    mask_ = mask;
    Invalidate();
}

void TrackerCellAndMask::SetDisabled(bool on)
{
    disabled_ = on;
    Invalidate();
}

// 0x4446D0: the private messages
intptr_t TrackerCellAndMask::Message(uint32_t msg, uintptr_t wParam, intptr_t lParam)
{
    switch (msg) {
    case SetCellMsg:
        if (wParam) {
            uint16_t w;
            std::memcpy(&w, reinterpret_cast<const void*>(wParam), 2);
            cell_[0] = uint8_t(w);
            cell_[1] = uint8_t(w >> 8);
        }
        if (lParam)
            std::memcpy(&cell_[2], reinterpret_cast<const void*>(lParam), 4);
        Invalidate();
        return 0;
    case GetCellMsg:
        if (wParam) {
            const uint16_t w = uint16_t(cell_[0] | (cell_[1] << 8));
            std::memcpy(reinterpret_cast<void*>(wParam), &w, 2);
        }
        if (lParam)
            std::memcpy(reinterpret_cast<void*>(lParam), &cell_[2], 4);
        return 0;
    case SetMaskMsg:
        SetMask(uint16_t(lParam));
        return 0;
    case GetMaskMsg:
        if (lParam)
            *reinterpret_cast<uint16_t*>(lParam) = mask_;
        return 0;
    case DisableMsg:
        SetDisabled(lParam != 0);
        return 0;
    default:
        return 0;
    }
}

// The left of the text: WM_CREATE's (width - 12 * char width) / 2 (+24).
float TrackerCellAndMask::textX(const editor::Canvas* c) const
{
    const float cw = c ? c->CellWidth(kDialogEm) : cellW_;
    return (Width() - 12 * cw) / 2;
}

// 0x444580 TrackerCellAndMask_paint (and WM_PAINT's DrawEdge)
void TrackerCellAndMask::Paint(editor::Canvas& c)
{
    cellW_ = c.CellWidth(kDialogEm);
    const WinColors k = Colors();
    c.Fill(0, 0, c.Width(), c.Height(), Enabled() ? k.window : k.face);
    // DrawEdge: EDGE_SUNKEN while held, else EDGE_ETCHED
    c.Frame(0, 0, c.Width(), c.Height(), pressed_ ? k.pressedBorder : k.fieldBorder, pressed_ ? 2.0f : 1.0f);
    const uint32_t ink = Enabled() ? k.text : k.disabledText;
    if (disabled_) {
        DrawCentred(c, med::loadStr(535), 0, 0, c.Width(), c.Height(), ink);
        return;
    }
    char text[24];
    const unsigned args = unsigned(cell_[4] + (cell_[3] << 8)) & 0xFFFF;
    std::string note = (mask_ & NoteMask) ? "xxx" : NoteName(cell_[0]);
    std::snprintf(text, sizeof text, " %2X%02X%04X", cell_[1], cell_[2], args);
    std::string digits = text;   // " IICCAAAA"
    for (int i = 0; i < 8; i++)
        if (mask_ & (0x80 >> i))
            digits[size_t(i) + 1] = 'x';
    const float x = textX(&c), y = (c.Height() - c.CellHeight(kDialogEm)) / 2;
    DrawNoteText(c, note, x, y, ink, kDialogEm);
    c.Text(digits, x + 3 * cellW_, y, ink, kDialogEm);
}

// WM_KEYDOWN (0x4446D0)
bool TrackerCellAndMask::KeyDown(const editor::Key& k)
{
    if (!pressed_)
        return false;
    if (mouseX_ < 0 || mouseY_ < 0 || mouseX_ >= Width() || mouseY_ >= Height())
        return false;   // PtInRect
    const int col = int((mouseX_ - textX(nullptr)) / cellW_);
    if (mouseX_ < textX(nullptr) || col > 11 || col == 3)
        return false;
    const int vk = editor::keys::VirtualKey(k);
    if (col >= 4) {
        if ((vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'F')) {
            const uint8_t d = uint8_t(vk < 'A' ? vk - '0' : vk - 'A' + 10);
            const int byte = 1 + (col - 4) / 2;   // +1 instrument .. +4
            const bool high = (col - 4) % 2 == 0;
            if (col == 4 && d > 3) {
                // the instrument's first digit only 0..3: nothing changes
            } else if (high) {
                cell_[size_t(byte)] = uint8_t((d << 4) | (cell_[size_t(byte)] & 0x0F));
            } else {
                cell_[size_t(byte)] = uint8_t(d | (cell_[size_t(byte)] & 0xF0));
            }
            if (!(col == 4 && d > 3))
                mask_ = uint16_t(mask_ & ~(0x80 >> (col - 4)));
        } else if (vk == 0x0D) {
            mask_ = uint16_t(mask_ | (0x80 >> (col - 4)));
        }
    } else {
        if (vk == 0x0D) {
            mask_ |= NoteMask;
        } else if (vk == 0x2E) {   // VK_DELETE
            mask_ = uint16_t(mask_ & ~NoteMask);
            cell_[0] = 0;
        } else if (const uint8_t n = KeyToNote(editor::keys::ScanCode(k), k.shift)) {
            mask_ = uint16_t(mask_ & ~NoteMask);
            cell_[0] = n;
        }
    }
    NotifyParent(0);
    Invalidate();
    return true;
}

void TrackerCellAndMask::MouseEvent(const editor::Mouse& m)
{
    mouseX_ = m.x;
    mouseY_ = m.y;
    if (m.button != editor::Mouse::Button::Left)
        return;
    if (m.kind == editor::Mouse::Kind::Down || m.kind == editor::Mouse::Kind::DoubleClick) {
        pressed_ = true;   // SetFocus, SetCapture
        Invalidate();
    } else if (m.kind == editor::Mouse::Kind::Up) {
        pressed_ = false;  // ReleaseCapture
        Invalidate();
    }
}

void TrackerCellAndMask::Focus(bool gained)
{
    if (!gained && pressed_) {
        pressed_ = false;
        Invalidate();
    }
}

// 0x444CA0 TrackerCellAndMask_registerClass
MED_UI_STARTUP(10)
{
    ui::RegisterCustomClass("TrackerCellAndMaskClass", [] { return std::make_unique<TrackerCellAndMask>(); });
}

} // namespace framework
