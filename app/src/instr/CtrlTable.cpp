#include "instr/CtrlTable.h"

#include "dialogs/Dialog.h"
#include "instr/InstrCommon.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace instr {

namespace {

// getWindowTextHex (0x44F460): hex digits up to the first other character;
// that character still shifts the value (MED multiplies first).
int ParseHex(const std::string& t)
{
    int v = 0;
    for (char c : t) {
        v *= 16;
        if (c >= '0' && c <= '9')
            v = v + c - '0';
        else if (c >= 'a' && c <= 'f')
            v = v + c - 'a' + 10;
        else if (c >= 'A' && c <= 'F')
            v = v + c - 'A' + 10;
        else
            return v;
    }
    return v;
}

// getWindowTextMidiBank (0x44F340): "msb/lsb" or a number.
int ParseMidiBank(const std::string& t)
{
    if (std::strchr(t.c_str(), '/')) {
        int msb = 0, lsb = 0;
        std::sscanf(t.c_str(), "%d/%d", &msb, &lsb);
        return lsb + (msb << 7);
    }
    int v = 0;
    std::sscanf(t.c_str(), "%d", &v);
    return v;
}

// setWindowTextMidiBank (0x44F2D0)
std::string FormatMidiBank(unsigned bank)
{
    if (bank <= 0x7F)
        return Format("%u", bank);
    return Format("%u/%u", bank >> 7, bank & 0x7F);
}

bool IsEdit(CtrlType t)
{
    return t == CtrlType::Signed || t == CtrlType::Unsigned || t == CtrlType::Hex || t == CtrlType::MidiBank;
}

} // namespace

const CtrlDesc* CtrlTable::Find(int id) const
{
    const int i = entryIndex(id);
    return i < 0 ? nullptr : &entries_[size_t(i)];
}

int CtrlTable::entryIndex(int id) const
{
    for (size_t i = 0; i < entries_.size(); i++)
        if (entries_[i].id == id)
            return int(i);
    return -1;
}

void CtrlTable::InitControls(ui::Dialog& dlg)
{
    for (size_t i = 0; i < entries_.size(); i++) {
        const CtrlDesc& d = entries_[i];
        // an up-down takes its buddy's range (the entry before it)
        if (d.type == CtrlType::Spin && i > 0)
            dlg.SetRange(d.id, entries_[i - 1].min, entries_[i - 1].max);
        if (d.type == CtrlType::ScrollBar && d.min != d.max)
            dlg.SetRange(d.id, d.min, d.max);
        if (d.init)
            d.init(dlg, d.id);
    }
}

void CtrlTable::ReinitControl(ui::Dialog& dlg, int id)
{
    for (const CtrlDesc& d : entries_)
        if (d.id == id && d.init)
            d.init(dlg, id);
}

void CtrlTable::RefreshControl(ui::Dialog& dlg, int id)
{
    for (const CtrlDesc& d : entries_)
        if (d.id == id)
            refreshEntry(dlg, d);
}

void CtrlTable::RefreshAll(ui::Dialog& dlg)
{
    for (const CtrlDesc& d : entries_)
        refreshEntry(dlg, d);
}

// loc_44EEB0 (a nanomite-protected part of DialogManager): nothing while
// the entry's setter runs or without a getter; else the value goes into the
// control and the getter's flag enables or disables it.
void CtrlTable::refreshEntry(ui::Dialog& dlg, const CtrlDesc& d)
{
    if (d.id == inSetter_)
        return;
    bool enabled = true;
    if (d.type == CtrlType::Text) {
        if (!d.getText)
            return;
        const std::string t = d.getText(enabled);
        dlg.SetText(d.id, t);
        dlg.Enable(d.id, enabled);
        return;
    }
    if (!d.get)
        return;
    const int v = d.get(enabled);
    switch (d.type) {
    case CtrlType::NoteFreq:
        if (ui::CustomControl* c = dlg.CustomAt(d.id))
            c->Message(0x502, uintptr_t(unsigned(v)), 0);
        break;
    case CtrlType::Check:
        dlg.Check(d.id, v != 0);
        break;
    case CtrlType::Signed:
        dlg.SetText(d.id, Format("%d", v));
        break;
    case CtrlType::Unsigned:
        dlg.SetText(d.id, Format("%u", unsigned(v)));
        break;
    case CtrlType::Hex:
        dlg.SetText(d.id, Format("%02lX", long(v)));
        break;
    case CtrlType::MidiBank:
        dlg.SetText(d.id, FormatMidiBank(unsigned(v)));
        break;
    case CtrlType::ScrollBar:
        dlg.SetPos(d.id, v);
        break;
    case CtrlType::Radio: {
        // setRadioGroup (0x44F560): the v-th button of the group
        const int first = entryIndex(d.id);
        for (size_t i = size_t(first), n = 0; i < entries_.size(); i++, n++) {
            if (i > size_t(first) && entries_[i].type != CtrlType::RadioNext)
                break;
            dlg.Check(entries_[i].id, int(n) == v);
            dlg.Enable(entries_[i].id, enabled);
        }
        break;
    }
    case CtrlType::Combo:
        dlg.SetCurSel(d.id, v);
        break;
    case CtrlType::Button:
    case CtrlType::Spin:
    case CtrlType::RadioNext:
    case CtrlType::Text:
        break;
    }
    if (d.spin) {
        dlg.SetPos(d.spin, v);
        dlg.Enable(d.spin, enabled);
    }
    dlg.Enable(d.id, enabled);
}

bool CtrlTable::HandleCommand(ui::Dialog& dlg, int id, int code)
{
    int i = entryIndex(id);
    if (i < 0)
        return false;
    // a radio group's other buttons: the group's first entry
    int clicked = 0;
    while (i > 0 && entries_[size_t(i)].type == CtrlType::RadioNext) {
        i--;
        clicked++;
    }
    const CtrlDesc& d = entries_[size_t(i)];
    // The edits commit on MED's 0x810A (Enter, Tab, focus lost); the rest on
    // WM_COMMAND codes 0 and 1. NoteAndFreqClass reports its own changes.
    const bool commit = code == ui::EN_KILLFOCUS;
    if (d.type != CtrlType::NoteFreq) {
        if (code != ui::BN_CLICKED && code != ui::CBN_SELCHANGE && !commit)
            return true;
        if (commit != (IsEdit(d.type) || d.type == CtrlType::Text))
            return true;
    }
    if (d.type == CtrlType::Button) {
        if (d.set)
            d.set(d.id);
        return true;
    }
    if (d.type == CtrlType::Text) {
        if (d.setText) {
            inSetter_ = d.id;
            d.setText(dlg.Text(d.id));
            inSetter_ = 0;
        }
        return true;
    }
    if (!d.set)
        return true;
    // the control reader (+20)
    int v = 0;
    switch (d.type) {
    case CtrlType::Check:
        // the port's check boxes flip their own mark before BN_CLICKED; the
        // model still has the old state
        v = dlg.Checked(d.id) ? 0 : 1;
        dlg.Check(d.id, v != 0);
        break;
    case CtrlType::Signed:
        v = std::atoi(dlg.Text(d.id).c_str());
        break;
    case CtrlType::Unsigned:
        v = int(std::strtoul(dlg.Text(d.id).c_str(), nullptr, 10));
        break;
    case CtrlType::Hex:
        v = ParseHex(dlg.Text(d.id));
        break;
    case CtrlType::MidiBank:
        v = ParseMidiBank(dlg.Text(d.id));
        break;
    case CtrlType::Radio:
        // getRadioGroup (0x44F5D0): the clicked button's place in the group
        v = clicked;
        break;
    case CtrlType::Combo:
        v = dlg.CurSel(d.id);
        break;
    case CtrlType::NoteFreq:
        if (ui::CustomControl* c = dlg.CustomAt(d.id))
            v = int(c->Message(0x503, 0, 0));
        break;
    default:
        return true;
    }
    // clamped to min / max (unless both 0): a clamped value is shown again
    bool inRange = true;
    if (d.min != 0 || d.max != 0) {
        if (v < d.min) {
            v = d.min;
            inRange = false;
        } else if (v > d.max) {
            v = d.max;
            inRange = false;
        }
    }
    inSetter_ = d.id;
    d.set(v);
    inSetter_ = 0;
    if (!inRange)
        RefreshControl(dlg, d.id);
    return true;
}

bool CtrlTable::HandleScroll(ui::Dialog& dlg, int id, int pos)
{
    const int i = entryIndex(id);
    if (i < 0)
        return false;
    const CtrlDesc& d = entries_[size_t(i)];
    if (d.type == CtrlType::Spin) {
        // SB_THUMBPOSITION on an up-down: the buddy's setter (the entry
        // before it, MED's v4 - 24) gets the position
        if (i == 0)
            return true;
        const CtrlDesc& buddy = entries_[size_t(i - 1)];
        if (buddy.set)
            buddy.set(pos);
        RefreshControl(dlg, buddy.id);
        return true;
    }
    if (d.type == CtrlType::ScrollBar) {
        if (d.set)
            d.set(pos);
        RefreshControl(dlg, d.id);
        return true;
    }
    return false;
}

} // namespace instr
