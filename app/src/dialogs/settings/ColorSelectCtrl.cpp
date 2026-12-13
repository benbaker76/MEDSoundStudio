// ColorSelectCtrl: MED's "OctaColorSelectClass" (wndProc 0x457310,
// registerClass 0x457650), the colour swatches of DisplaySettingsDlg 157.
// The window held a COLORREF and an owner-drawn button filling its client
// area with it; 0x500 reads the colour (into *lParam), 0x501 sets it
// (lParam); a click opened ChooseColor (the custom colours: the current one,
// then table D523C0) and, on OK, took the colour and sent WM_COMMAND
// (BN_CLICKED) to the dialog.
//
// There is no colour dialog here: the click opens a menu of the same custom
// colours and ChooseColor's 48 basic colours.
#include "dialogs/settings/BoundDialog.h"

#include "ui/PopupMenu.h"
#include "ui/Startup.h"

#include <cstdio>

namespace settings {

class ColorSelectCtrl : public ui::CustomControl {
public:
    void Paint(editor::Canvas& c) override;
    void MouseEvent(const editor::Mouse& m) override;
    bool KeyDown(const editor::Key& k) override;
    intptr_t Message(uint32_t msg, uintptr_t wParam, intptr_t lParam) override;

    // 0x457650
    static void registerClass();

private:
    void choose();
    uint32_t color_ = 0;   // COLORREF (the window's +0)
};

namespace {

// D523C0: the custom colours (COLORREF); MED put the current colour first.
constexpr uint32_t kCustomColors[16] = {0x000000, 0x000000, 0xFFFFFF, 0x0000FF, 0x00FF00, 0xFF0000,
                                        0x00FFFF, 0xFF00FF, 0xFFFF00, 0x808080, 0x8080FF, 0x80FF80,
                                        0xFF8080, 0xFF8000, 0x0080FF, 0x80FF00};

// ChooseColor's basic colours (RGB).
constexpr uint32_t kBasicColors[48] = {
    0xFF8080, 0xFFFF80, 0x80FF80, 0x00FF80, 0x80FFFF, 0x0080FF, 0xFF80C0, 0xFF80FF,
    0xFF0000, 0xFFFF00, 0x80FF00, 0x00FF40, 0x00FFFF, 0x0080C0, 0x8080C0, 0xFF00FF,
    0x804040, 0xFF8040, 0x00FF00, 0x008080, 0x004080, 0x8080FF, 0x800040, 0xFF0080,
    0x800000, 0xFF8000, 0x008000, 0x008040, 0x0000FF, 0x0000A0, 0x800080, 0x8000FF,
    0x400000, 0x804000, 0x004000, 0x004040, 0x000080, 0x000040, 0x400040, 0x400080,
    0x000000, 0x808000, 0x808040, 0x808080, 0x408080, 0xC0C0C0, 0x400040, 0xFFFFFF,
};

std::string rgbText(uint32_t rgb)
{
    char buf[16];
    std::snprintf(buf, sizeof buf, "#%06X", unsigned(rgb & 0xFFFFFF));
    return buf;
}

} // namespace

void ColorSelectCtrl::Paint(editor::Canvas& c)
{
    // the button's frame around the colour (WM_DRAWITEM: FillRect of rcItem)
    c.Fill(0, 0, c.Width(), c.Height(), 0x808080);
    c.Fill(1, 1, c.Width() - 2, c.Height() - 2, ColorRefToRgb(color_));
    if (HasFocus())
        c.Frame(2, 2, c.Width() - 4, c.Height() - 4, (ColorRefToRgb(color_) ^ 0xFFFFFF) & 0xFFFFFF);
    if (!Enabled())
        c.Frame(0, 0, c.Width(), c.Height(), 0xC0C0C0, 2);
}

void ColorSelectCtrl::MouseEvent(const editor::Mouse& m)
{
    if (m.kind == editor::Mouse::Kind::Down && m.button == editor::Mouse::Button::Left && Enabled())
        choose();
}

bool ColorSelectCtrl::KeyDown(const editor::Key& k)
{
    if ((k.text == " " || k.text == editor::keys::Return) && Enabled()) {
        choose();
        return true;
    }
    return false;
}

// WM_COMMAND from the inner button: ChooseColor, then the colour and the
// parent's WM_COMMAND.
void ColorSelectCtrl::choose()
{
    std::vector<ui::MenuItem> items;
    const uint32_t current = ColorRefToRgb(color_);
    for (int i = 0; i < 16; i++) {
        const uint32_t rgb = i == 0 ? current : ColorRefToRgb(kCustomColors[i]);
        ui::MenuItem it;
        it.id = 0x10000 | int(rgb);
        it.text = rgbText(rgb);
        it.checked = rgb == current;
        items.push_back(it);
    }
    ui::MenuItem basic;
    basic.text = "Basic colours";
    for (uint32_t rgb : kBasicColors) {
        ui::MenuItem it;
        it.id = 0x10000 | int(rgb);
        it.text = rgbText(rgb);
        it.checked = rgb == current;
        basic.sub.push_back(it);
    }
    items.insert(items.begin(), ui::MenuItem{0, {}, true, false, true, {}});
    items.insert(items.begin(), basic);
    const gfx::Rect& a = Area();
    // the control again by its dialog and id: the dialog may be gone by then
    const int dlgId = Owner() ? Owner()->ResourceId() : 0;
    const int ctlId = Id();
    ui::PopupMenu(items, a.x, a.y + a.h, [dlgId, ctlId](int id) {
        ui::Dialog* d = ui::OpenDialog(dlgId);
        ColorSelectCtrl* self = d ? d->Custom<ColorSelectCtrl>(ctlId) : nullptr;
        if (!self || !(id & 0x10000))
            return;
        self->color_ = RgbToColorRef(uint32_t(id) & 0xFFFFFF);
        self->Invalidate();
        self->NotifyParent(0);
    });
}

intptr_t ColorSelectCtrl::Message(uint32_t msg, uintptr_t, intptr_t lParam)
{
    if (msg == 0x500) {
        *reinterpret_cast<uint32_t*>(lParam) = color_;
        return 0;
    }
    if (msg == 0x501) {
        color_ = uint32_t(lParam);
        Invalidate();
    }
    return 0;
}

void ColorSelectCtrl::registerClass()
{
    ui::RegisterCustomClass("OctaColorSelectClass", [] { return std::make_unique<ColorSelectCtrl>(); });
}

MED_UI_STARTUP(30)
{
    ColorSelectCtrl::registerClass();
}

} // namespace settings
