#include "dialogs/song/CommandSelectCtrl.h"

#include "dialogs/song/CmdTableParams.h"
#include "ui/PopupMenu.h"
#include "ui/Startup.h"

#include <med/CmdTable.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace song {

namespace {

// The dialog look (win.slint's light theme).
constexpr uint32_t kFace = 0xF0F0F0, kField = 0xFFFFFF, kBorder = 0x7A7A7A, kText = 0x000000,
                   kDisabled = 0x8D8D8D, kFocus = 0x0078D7, kButton = 0xE1E1E1;
constexpr float kEm = 12.0f;
constexpr float kSpinW = 14.0f;

} // namespace

void CommandSelectCtrl::RegisterClass()
{
    ui::RegisterCustomClass("OctaCommandSelectClass", [] { return std::make_unique<CommandSelectCtrl>(); });
}

MED_UI_STARTUP(20)
{
    CommandSelectCtrl::RegisterClass();
}

// WM_CREATE: the combo box filled with the entries, then selectCommand(0, 0, 0).
void CommandSelectCtrl::Created()
{
    SelectCommand(0, 0, 0);
}

// 0x44C790
void CommandSelectCtrl::SelectCommand(int index, int valA, int valB)
{
    if (index < 0 || index >= med::CmdTableCount)
        index = 0;
    index_ = index;
    const med::CmdDesc& e = med::g_cmdTable[size_t(index)];
    fields_[0].label = e.arg1LabelId ? med::cmdArgLabel(index, 0) : std::string();
    fields_[1].label = e.arg2LabelId ? med::cmdArgLabel(index, 1) : std::string();
    fields_[0].enabled = e.arg1LabelId != 0;
    fields_[1].enabled = e.arg2LabelId != 0;
    // UDM_SETRANGE (16-bit max | min << 16), UDM_SETPOS (16 bits)
    fields_[0].min = int16_t(e.arg1Min);
    fields_[0].max = int16_t(e.arg1Max);
    fields_[1].min = int16_t(e.arg2Min);
    fields_[1].max = int16_t(e.arg2Max);
    fields_[0].value = int16_t(valA);
    fields_[1].value = int16_t(valB);
    fields_[0].typed.clear();
    fields_[1].typed.clear();
    Invalidate();
}

int CommandSelectCtrl::Packed() const
{
    return CmdTable_encodeParams(fields_[0].value, uint8_t(fields_[1].value), index_);
}

void CommandSelectCtrl::SetPacked(int packed, bool notify)
{
    const int idx = med::cmdTableFind(uint32_t(packed));
    int a = 0, b = 0;
    CmdTable_decodeParams(idx, packed, &a, &b);
    SelectCommand(idx, a, uint16_t(b));
    if (notify)
        NotifyParent(0);
}

intptr_t CommandSelectCtrl::Message(uint32_t msg, uintptr_t wParam, intptr_t lParam)
{
    (void)wParam;
    switch (msg) {
    case 0x500:
        commitTyped();
        *reinterpret_cast<int*>(lParam) = Packed();
        return 0;
    case 0x501:
        SetPacked(int(lParam));
        return 0;
    case 0x502:
        *reinterpret_cast<int*>(lParam) = index_;
        return 0;
    case 0x503:
        SelectCommand(int(lParam), 0, 0);
        return 0;
    default:
        return 0;
    }
}

float CommandSelectCtrl::lineHeight() const
{
    // MED: 5 * HIWORD(GetDialogBaseUnits()) / 4
    return std::min(20.0f, Height() / 3.0f);
}

// The edits: x at 70 % of the width, rows at h - 2.5 / h - 1.5 lines.
void CommandSelectCtrl::fieldRect(int f, float& x, float& y, float& w, float& h) const
{
    const float lh = lineHeight();
    x = 7 * Width() / 10;
    w = Width() - x;
    h = lh;
    y = f == 0 ? Height() - 5 * lh / 2 : Height() - 3 * lh / 2;
}

void CommandSelectCtrl::Paint(editor::Canvas& c)
{
    const bool on = Enabled();
    c.Fill(0, 0, c.Width(), c.Height(), kFace);
    const float lh = lineHeight();
    const float th = c.CellHeight(kEm);
    if (hasCombo_) {
        c.Fill(0, 0, c.Width(), lh + 2, kField);
        c.Frame(0, 0, c.Width(), lh + 2, kBorder);
        const std::string name = med::cmdName(index_);
        c.PushClip(2, 0, c.Width() - kSpinW - 4, lh + 2);
        c.Text(name, 4, (lh + 2 - th) / 2, on ? kText : kDisabled, kEm);
        c.PopClip();
        const float ax = c.Width() - kSpinW / 2 - 2, ay = (lh + 2) / 2;
        const float tri[6] = {ax - 4, ay - 2, ax + 4, ay - 2, ax, ay + 3};
        c.Polyline(tri, 3, on ? kText : kDisabled, 1.5f);
        c.Line(tri[4], tri[5], tri[0], tri[1], on ? kText : kDisabled, 1.5f);
    }
    for (int f = 0; f < 2; f++) {
        const Field& fd = fields_[f];
        float x, y, w, h;
        fieldRect(f, x, y, w, h);
        const bool fon = on && fd.enabled;
        // the static, right-aligned (SS_RIGHT | SS_CENTERIMAGE)
        const float lw = c.CellWidth(kEm) * float(fd.label.size());
        c.Text(fd.label, std::max(0.0f, x - 4 - lw), y + (h - th) / 2, on ? kText : kDisabled, kEm);
        c.Fill(x, y, w, h, fon ? kField : kFace);
        c.Frame(x, y, w, h, focus_ == f && fon ? kFocus : kBorder);
        const std::string text = focus_ == f && !fd.typed.empty() ? fd.typed : std::to_string(fd.value);
        c.Text(text, x + 3, y + (h - th) / 2, fon ? kText : kDisabled, kEm);
        // the up-down
        const float sx = x + w - kSpinW;
        c.Fill(sx, y + 1, kSpinW - 1, h - 2, kButton);
        c.Line(sx, y + h / 2, x + w - 1, y + h / 2, kBorder);
        const float cx = sx + kSpinW / 2;
        const uint32_t ac = fon ? kText : kDisabled;
        c.Line(cx - 3, y + h / 4 + 2, cx, y + h / 4 - 1, ac);
        c.Line(cx, y + h / 4 - 1, cx + 3, y + h / 4 + 2, ac);
        c.Line(cx - 3, y + 3 * h / 4 - 2, cx, y + 3 * h / 4 + 1, ac);
        c.Line(cx, y + 3 * h / 4 + 1, cx + 3, y + 3 * h / 4 - 2, ac);
    }
}

void CommandSelectCtrl::changed()
{
    Invalidate();
    NotifyParent(0);
}

void CommandSelectCtrl::step(int f, int delta)
{
    Field& fd = fields_[f];
    if (!fd.enabled)
        return;
    commitTyped();
    const int v = std::clamp(fd.value + delta, std::min(fd.min, fd.max), std::max(fd.min, fd.max));
    if (v != fd.value) {
        fd.value = v;
        changed();
    }
}

void CommandSelectCtrl::commitTyped()
{
    for (Field& fd : fields_) {
        if (fd.typed.empty() || fd.typed == "-")
            continue;
        fd.value = int16_t(std::atoi(fd.typed.c_str()));   // GetDlgItemInt (signed)
        fd.typed.clear();
    }
}

void CommandSelectCtrl::MouseEvent(const editor::Mouse& m)
{
    if (!Enabled() || m.kind != editor::Mouse::Kind::Down || m.button != editor::Mouse::Button::Left)
        return;
    const float lh = lineHeight();
    if (hasCombo_ && m.y < lh + 2) {
        // the combo box's list: one entry per g_cmdTable entry (CB_ADDSTRING of +0)
        std::vector<ui::MenuItem> items;
        for (int i = 0; i < med::CmdTableCount; i++) {
            ui::MenuItem it;
            it.id = i + 1;
            it.text = med::cmdName(i);
            it.checked = i == index_;
            items.push_back(std::move(it));
        }
        ui::PopupMenu(items, Area().x, Area().y + lh + 2, [this](int id) {
            if (id < 1)
                return;
            SelectCommand(id - 1, 0, 0);   // CBN_SELCHANGE
            NotifyParent(1);
        });
        return;
    }
    for (int f = 0; f < 2; f++) {
        float x, y, w, h;
        fieldRect(f, x, y, w, h);
        if (m.x < x || m.x >= x + w || m.y < y || m.y >= y + h || !fields_[f].enabled)
            continue;
        if (m.x >= x + w - kSpinW) {
            step(f, m.y < y + h / 2 ? 1 : -1);
        } else {
            commitTyped();
            focus_ = f;
            Invalidate();
        }
        return;
    }
}

bool CommandSelectCtrl::Wheel(float dx, float dy, const editor::Mouse& at)
{
    (void)dx;
    if (!Enabled())
        return false;
    for (int f = 0; f < 2; f++) {
        float x, y, w, h;
        fieldRect(f, x, y, w, h);
        if (at.y >= y && at.y < y + h && at.x >= x) {
            step(f, dy > 0 ? -1 : 1);
            return true;
        }
    }
    return false;
}

bool CommandSelectCtrl::KeyDown(const editor::Key& k)
{
    if (focus_ < 0 || !Enabled() || !fields_[focus_].enabled)
        return false;
    Field& fd = fields_[focus_];
    if (k.text == editor::keys::Up) {
        step(focus_, 1);
        return true;
    }
    if (k.text == editor::keys::Down) {
        step(focus_, -1);
        return true;
    }
    if (k.text == editor::keys::Tab) {
        commitTyped();
        focus_ = focus_ == 0 && fields_[1].enabled ? 1 : 0;
        Invalidate();
        return true;
    }
    if (k.text == editor::keys::Backspace) {
        if (fd.typed.empty())
            fd.typed = std::to_string(fd.value);
        fd.typed.pop_back();
    } else if (k.text.size() == 1 && (std::isdigit(uint8_t(k.text[0])) || (k.text[0] == '-' && fd.typed.empty()))) {
        if (fd.typed.size() < 6)
            fd.typed += k.text;
    } else {
        return false;
    }
    // EN_CHANGE as typed
    if (!fd.typed.empty() && fd.typed != "-")
        fd.value = int16_t(std::atoi(fd.typed.c_str()));
    changed();
    return true;
}

void CommandSelectCtrl::Focus(bool gained)
{
    if (!gained) {
        commitTyped();
        focus_ = -1;
    } else if (focus_ < 0) {
        focus_ = fields_[0].enabled ? 0 : fields_[1].enabled ? 1 : -1;
    }
    Invalidate();
}

} // namespace song
