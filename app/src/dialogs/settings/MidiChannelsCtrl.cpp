// MED's "MIDIChannelsClass" (midiChannelsWndProc 0x471FA0, registered by
// registerMidiChannelsClass 0x4721E0): 16 push-like check boxes "01".."16"
// side by side (WM_CREATE split the client width in sixteenths); a click
// toggles one and sends WM_COMMAND (BN_CLICKED) to the dialog with the
// control's id. 0x500 sets the 16-bit channel mask (lParam, bit 0 =
// channel 1), 0x501 reads it into *lParam.
#include "dialogs/settings/BoundDialog.h"

#include "ui/Startup.h"

#include <cstdio>

namespace settings {

class MidiChannelsCtrl : public ui::CustomControl {
public:
    void Paint(editor::Canvas& c) override;
    void MouseEvent(const editor::Mouse& m) override;
    bool KeyDown(const editor::Key& k) override;
    intptr_t Message(uint32_t msg, uintptr_t wParam, intptr_t lParam) override;

    // 0x4721E0
    static void registerClass();

private:
    // The j-th button's left edge (MED: (left + j * width) >> 4).
    float edge(int j) const { return float(int(Width()) * j >> 4); }
    void toggle(int j);
    uint16_t mask_ = 0;   // BM_GETCHECK of the 16 buttons
    int focus_ = 0;
};

void MidiChannelsCtrl::Paint(editor::Canvas& c)
{
    const WinPalette p = Palette();
    const float em = 11;
    for (int j = 0; j < 16; j++) {
        const float x0 = edge(j), x1 = edge(j + 1);
        const bool on = (mask_ >> j) & 1;
        c.Fill(x0, 0, x1 - x0, c.Height(), on ? p.pressed : p.button);
        c.Frame(x0, 0, x1 - x0, c.Height(), on ? p.highlight : p.buttonBorder);
        if (HasFocus() && j == focus_)
            c.Frame(x0 + 2, 2, x1 - x0 - 4, c.Height() - 4, p.highlight);
        char label[4];
        std::snprintf(label, sizeof label, "%02d", j + 1);
        const float w = c.CellWidth(em) * 2;
        c.Text(label, x0 + (x1 - x0 - w) / 2, (c.Height() - c.CellHeight(em)) / 2,
               Enabled() ? p.text : p.disabledText, em);
    }
}

// The button's BN_CLICKED: WM_COMMAND to the dialog (0x471FA0, WM_COMMAND
// with HIWORD 0).
void MidiChannelsCtrl::toggle(int j)
{
    mask_ ^= uint16_t(1u << j);
    focus_ = j;
    Invalidate();
    NotifyParent(0);
}

void MidiChannelsCtrl::MouseEvent(const editor::Mouse& m)
{
    if (m.kind != editor::Mouse::Kind::Down || m.button != editor::Mouse::Button::Left || !Enabled())
        return;
    for (int j = 0; j < 16; j++)
        if (m.x >= edge(j) && m.x < edge(j + 1)) {
            toggle(j);
            return;
        }
}

bool MidiChannelsCtrl::KeyDown(const editor::Key& k)
{
    if (!Enabled())
        return false;
    if (k.text == editor::keys::Left && focus_ > 0) {
        focus_--;
        Invalidate();
        return true;
    }
    if (k.text == editor::keys::Right && focus_ < 15) {
        focus_++;
        Invalidate();
        return true;
    }
    if (k.text == " ") {
        toggle(focus_);
        return true;
    }
    return false;
}

intptr_t MidiChannelsCtrl::Message(uint32_t msg, uintptr_t, intptr_t lParam)
{
    if (msg == 0x500) {   // BM_SETCHECK on each from the mask
        mask_ = uint16_t(lParam);
        Invalidate();
    } else if (msg == 0x501) {
        *reinterpret_cast<uint32_t*>(lParam) = mask_;
    }
    return 0;
}

void MidiChannelsCtrl::registerClass()
{
    ui::RegisterCustomClass("MIDIChannelsClass", [] { return std::make_unique<MidiChannelsCtrl>(); });
}

MED_UI_STARTUP(30)
{
    MidiChannelsCtrl::registerClass();
}

} // namespace settings
