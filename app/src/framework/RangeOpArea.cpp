#include "framework/RangeOpArea.h"

#include "dialogs/Dialog.h"
#include "framework/FireRangeOpArea.h"
#include "framework/WinLook.h"
#include "generated/Dialogs.h"
#include "ui/PopupMenu.h"
#include "ui/Startup.h"

#include <med/AppState.h>
#include <med/Host.h>

#include <algorithm>

namespace framework {

RangeOpArea::RangeOpArea() : RangeOpArea(531, 535) {}

RangeOpArea::RangeOpArea(int firstText, int selectionText) : firstText_(firstText), selectionText_(selectionText) {}

bool RangeOpArea::hasSecond() const
{
    // GetWindowLong(GWL_STYLE) & 1: one box only
    const ui::Dialog* d = Owner();
    if (!d)
        return true;
    const generated::DialogTemplate* t = generated::FindDialog(d->ResourceId());
    if (!t)
        return true;
    for (size_t i = 0; i < t->count; i++)
        if (t->controls[i] == Id())
            return (t->styles[i] & 1) == 0;
    return true;
}

// WM_CREATE (0x443C00 / 0x4440A0)
void RangeOpArea::Created()
{
    combo_[0] = {};
    combo_[1] = {};
    for (int i = 0; i < 4; i++)
        combo_[0].items.push_back(med::loadStr(firstText_ + i));
    if (hasSecond()) {
        combo_[1].items = {med::loadStr(529), med::loadStr(530)};
        combo_[0].cur = 0;   // CB_SETCURSEL 0 on both (only when there are two)
        combo_[1].cur = 0;
    }
    sel_ = 0;
    disabled_ = false;
    if (med::app().edit.rangeMarked)   // g_app+1360
        SetSelectionMode(true);
}

// 0x500
void RangeOpArea::SetSelectionMode(bool on)
{
    Combo& c = combo_[0];
    if (disabled_) {
        if (!on) {
            if (c.items.size() > 4)
                c.items.erase(c.items.begin() + 4);   // CB_DELETESTRING 4
            c.cur = sel_;
            disabled_ = false;   // EnableWindow(combo, TRUE)
        }
    } else if (on) {
        c.items.push_back(med::loadStr(selectionText_));
        c.cur = 4;
        disabled_ = true;    // EnableWindow(combo, FALSE)
    }
    Invalidate();
}

// 0x501
void RangeOpArea::Set(uint32_t value)
{
    if (hasSecond())
        combo_[1].cur = int(value >> 31);
    sel_ = int(value & 0xFF);
    if (!disabled_)
        combo_[0].cur = sel_;
    Invalidate();
}

// 0x502
uint32_t RangeOpArea::Get() const
{
    uint32_t v = uint32_t(combo_[0].cur);
    if (hasSecond() && combo_[1].cur)
        v |= 0x80000000u;
    return v;
}

intptr_t RangeOpArea::Message(uint32_t msg, uintptr_t wParam, intptr_t lParam)
{
    (void)wParam;
    switch (msg) {
    case SetSelectionModeMsg:
        SetSelectionMode(lParam != 0);
        return 0;
    case SetMsg:
        Set(uint32_t(lParam));
        return 0;
    case GetMsg:
        if (lParam)
            *reinterpret_cast<uint32_t*>(lParam) = Get();
        return 0;
    default:
        return 0;
    }
}

void RangeOpArea::pick(int combo, int index)
{
    Combo& c = combo_[combo];
    if (index < 0 || index >= int(c.items.size()))
        return;
    c.cur = index;
    // WM_COMMAND CBN_SELCHANGE from the first box: +8 = CB_GETCURSEL
    if (combo == 0)
        sel_ = c.cur;
    Invalidate();
}

void RangeOpArea::drop(int combo)
{
    const Combo& c = combo_[combo];
    std::vector<ui::MenuItem> items;
    for (size_t i = 0; i < c.items.size(); i++) {
        ui::MenuItem m;
        m.id = int(i) + 1;
        m.text = c.items[i];
        m.checked = int(i) == c.cur;
        items.push_back(m);
    }
    const float h = hasSecond() ? Height() / 2 : Height();
    std::weak_ptr<bool> alive = alive_;
    ui::PopupMenu(items, Area().x, Area().y + h * float(combo + 1), [this, alive, combo](int id) {
        if (!alive.expired() && id > 0)
            pick(combo, id - 1);
    });
}

void RangeOpArea::MouseEvent(const editor::Mouse& m)
{
    if (m.kind != editor::Mouse::Kind::Down || m.button != editor::Mouse::Button::Left)
        return;
    const int combo = hasSecond() && m.y >= Height() / 2 ? 1 : 0;
    if (combo == 0 && (disabled_ || !Enabled()))
        return;   // EnableWindow(combo, FALSE)
    if (combo == 1 && !Enabled())
        return;
    focus_ = combo;
    drop(combo);
}

bool RangeOpArea::KeyDown(const editor::Key& k)
{
    const int vk = editor::keys::VirtualKey(k);
    if (vk != 0x26 && vk != 0x28)   // Up / Down step the focused box
        return false;
    if (!Enabled() || (focus_ == 0 && disabled_))
        return false;
    pick(focus_, combo_[focus_].cur + (vk == 0x28 ? 1 : -1));
    return true;
}

void RangeOpArea::Paint(editor::Canvas& c)
{
    const WinColors k = Colors();
    c.Fill(0, 0, c.Width(), c.Height(), k.face);   // hbrBackground COLOR_BTNFACE + 1
    const bool two = hasSecond();
    const float h = two ? c.Height() / 2 : c.Height();
    const float boxH = std::min(h, 22.0f);
    for (int i = 0; i < (two ? 2 : 1); i++) {
        const Combo& b = combo_[i];
        const std::string text = b.cur >= 0 && b.cur < int(b.items.size()) ? b.items[size_t(b.cur)] : "";
        const bool enabled = Enabled() && !(i == 0 && disabled_);
        DrawCombo(c, 0, h * float(i), c.Width(), boxH, text, enabled, HasFocus() && focus_ == i);
    }
}

// 0x444020 RangeOpArea_registerClass, 0x4444C0 FireRangeOpArea_registerClass
MED_UI_STARTUP(10)
{
    ui::RegisterCustomClass("RangeOpArea", [] { return std::make_unique<RangeOpArea>(); });
    ui::RegisterCustomClass("FireRangeOpArea", [] { return std::make_unique<FireRangeOpArea>(); });
}

} // namespace framework
