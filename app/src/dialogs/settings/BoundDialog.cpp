#include "dialogs/settings/BoundDialog.h"

#include "App.h"
#include "Commands.h"
#include "dialogs/MessageBox.h"
#include "ui/HostEvents.h"
#include "ui/Startup.h"

#include <med/AppState.h>
#include <med/Config.h>
#include <med/EditOps.h>
#include <med/MidiIn.h>
#include <med/MidiOut.h>
#include <med/PatchNames.h>
#include <med/ProgKeys.h>
#include <med/Errors.h>
#include <med/Host.h>

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace settings {

namespace {

std::vector<BoundDialog*> g_open;

// 0x44F6C0: the value getter of a Config-bound control.
int32_t cfgValue(int key, bool& ok)
{
    ok = true;
    return med::Config::getValue(key);
}

// 0x44F6E0: Config::set(key, v, quiet).
void cfgSet(int key, int32_t v)
{
    med::Config::set(key, v, true);
}

std::string format(const char* fmt, long v)
{
    char buf[32];
    std::snprintf(buf, sizeof buf, fmt, v);
    return buf;
}

// 0x44F2D0 setWindowTextMidiBank: up to 127 the number, else "msb/lsb".
std::string midiBankText(int32_t v)
{
    if (uint32_t(v) <= 127)
        return format("%lu", long(uint32_t(v)));
    char buf[32];
    std::snprintf(buf, sizeof buf, "%lu/%lu", static_cast<unsigned long>(uint32_t(v) >> 7),
                  static_cast<unsigned long>(uint32_t(v) & 0x7F));
    return buf;
}

// 0x44F340 getWindowTextMidiBank: "msb/lsb" -> msb * 128 + lsb, or a number.
int32_t midiBankValue(const std::string& t)
{
    const size_t slash = t.find('/');
    if (slash != std::string::npos)
        return int32_t(std::strtol(t.c_str(), nullptr, 10) * 128 + std::strtol(t.c_str() + slash + 1, nullptr, 10));
    return int32_t(std::strtol(t.c_str(), nullptr, 10));
}

} // namespace

CtrlDesc CfgCheck(int id, int setting)
{
    CtrlDesc d;
    d.id = id;
    d.type = Ctl::Check;
    d.value = cfgValue;
    d.set = cfgSet;
    d.setting = setting;
    return d;
}

CtrlDesc CfgSigned(int id, int setting)
{
    CtrlDesc d = CfgCheck(id, setting);
    d.type = Ctl::Signed;
    return d;
}

CtrlDesc CfgCombo(int id, int setting, std::function<void(ui::Dialog&, int)> init)
{
    CtrlDesc d = CfgCheck(id, setting);
    d.type = Ctl::Combo;
    d.init = std::move(init);
    return d;
}

CtrlDesc CfgRadio(int id, int setting)
{
    CtrlDesc d = CfgCheck(id, setting);
    d.type = Ctl::RadioFirst;
    return d;
}

CtrlDesc RadioMember(int id)
{
    CtrlDesc d;
    d.id = id;
    d.type = Ctl::Radio;
    return d;
}

CtrlDesc SpinOf(int id)
{
    CtrlDesc d;
    d.id = id;
    d.type = Ctl::Spin;
    return d;
}

CtrlDesc Button(int id, std::function<void()> action)
{
    CtrlDesc d;
    d.id = id;
    d.type = Ctl::Button;
    d.click = std::move(action);
    return d;
}

void EnsureAppParts()
{
    med::AppState& a = med::app();
    try {
        if (!a.midiOut)
            a.midiOut = std::make_unique<med::MidiOut>();
        if (!a.midiIn)
            a.midiIn = std::make_unique<med::MidiIn>();
    } catch (const std::exception& e) {
        med::debugTrace("MIDI devices: %s\n", e.what());
    }
    if (!a.patchNames) {
        a.patchNames = std::make_unique<med::PatchNames>();
        a.patchNames->loadDefaults();
    }
    if (!a.progKeys) {
        try {
            a.progKeys = std::make_unique<med::ProgKeys>();
        } catch (const std::exception&) {
            // no ProgKeys.cfg (or a bad one): MED started with empty keys
        }
    }
    if (!a.editOps)
        a.editOps = std::make_unique<med::EditOps>();
}

BoundDialog::BoundDialog(int resourceId, std::vector<CtrlDesc> table)
    : ui::Dialog(resourceId), table_(std::move(table))
{
    EnsureAppParts();
    g_open.push_back(this);
}

BoundDialog::~BoundDialog()
{
    g_open.erase(std::remove(g_open.begin(), g_open.end(), this), g_open.end());
}

const std::vector<BoundDialog*>& BoundDialog::Open() { return g_open; }

int BoundDialog::indexOf(int id) const
{
    for (size_t i = 0; i < table_.size(); i++)
        if (table_[i].id == id)
            return int(i);
    return -1;
}

CtrlDesc* BoundDialog::Find(int id)
{
    const int i = indexOf(id);
    return i < 0 ? nullptr : &table_[size_t(i)];
}

void BoundDialog::OnInit()
{
    initControls();
    RefreshAllCtrls();
}

// 0x451C20 MDialog::initControls
void BoundDialog::initControls()
{
    for (size_t i = 0; i < table_.size(); i++) {
        CtrlDesc& d = table_[i];
        // an up-down: the range of its buddy's option, or of its buddy's entry
        if (d.type == Ctl::Spin && i > 0) {
            const CtrlDesc& buddy = table_[i - 1];
            if (buddy.setting) {
                if (const med::ConfigEntry* e = med::Config::findById(buddy.setting))
                    SetRange(d.id, int16_t(e->min), int16_t(e->max));
            } else {
                SetRange(d.id, int16_t(buddy.min), int16_t(buddy.max));
            }
        }
        if (d.type == Ctl::TrackBar && d.min != d.max)
            SetRange(d.id, uint16_t(d.min), uint16_t(d.max));
        // the option's range, and the option's control for Config::set's refresh
        if (d.setting) {
            if (const med::ConfigEntry* e = med::Config::findById(d.setting)) {
                med::Config::setCtrlId(d.setting, d.id);
                d.max = e->max;
                d.min = e->min;
            }
        }
        if (d.init)
            d.init(*this, d.id);
    }
}

void BoundDialog::RefreshAllCtrls()
{
    for (size_t i = 0; i < table_.size(); i++)
        refreshAt(i);
}

void BoundDialog::RefreshCtrl(int id)
{
    for (size_t i = 0; i < table_.size(); i++)
        if (table_[i].id == id)
            refreshAt(i);
}

void BoundDialog::ReinitCtrl(int id)
{
    for (CtrlDesc& d : table_)
        if (d.id == id && d.init)
            d.init(*this, d.id);
}

void BoundDialog::SetSpinPos(int id, int pos)
{
    const int i = indexOf(id);
    if (i >= 0 && table_[size_t(i)].type == Ctl::Spin)
        SetPos(id, int16_t(pos));
}

// The per-control refresh (0x44EEB0, nanomite-protected in MED.exe): the
// value getter, then the control's setter, unless the getter has no value.
void BoundDialog::refreshAt(size_t i)
{
    CtrlDesc& d = table_[i];
    const int key = d.setting ? d.setting : d.id;
    if (d.type == Ctl::Button) {
        if (d.value) {
            bool ok = true;
            d.value(key, ok);
            Enable(d.id, ok);
        }
        return;
    }
    if (d.text) {
        bool ok = true;
        const std::string s = d.text(key, ok);
        if (ok)
            SetText(d.id, s);
        return;
    }
    if (!d.value)
        return;
    bool ok = true;
    const int32_t v = d.value(key, ok);
    if (ok)
        showValue(i, v);
}

void BoundDialog::showValue(size_t i, int32_t v)
{
    CtrlDesc& d = table_[i];
    // the up-down after an edit shows the same number (UDS_SETBUDDYINT)
    auto buddySpin = [&](int32_t pos) {
        if (i + 1 < table_.size() && table_[i + 1].type == Ctl::Spin)
            SetPos(table_[i + 1].id, pos);
    };
    switch (d.type) {
    case Ctl::Check: Check(d.id, v != 0); break;
    case Ctl::Signed:
    case Ctl::SignedTb:
        SetText(d.id, format("%ld", long(v)));   // 0x44F0E0
        buddySpin(v);
        break;
    case Ctl::Unsigned:
        SetText(d.id, format("%lu", long(uint32_t(v))));   // 0x44F260
        buddySpin(v);
        break;
    case Ctl::Hex: SetText(d.id, format("%02lX", long(uint32_t(v)))); break;   // 0x44F410
    case Ctl::ScrollBar:   // 0x44F150 setScrollRange: range from the entry, then the position
        SetRange(d.id, d.min, d.max);
        SetPos(d.id, v);
        break;
    case Ctl::TrackBar:
    case Ctl::SpinAlone: SetPos(d.id, v); break;
    case Ctl::RadioFirst: {   // 0x44F560 setRadioGroup
        int k = 0;
        for (size_t j = i; j < table_.size() && (j == i || table_[j].type == Ctl::Radio); j++, k++)
            Check(table_[j].id, k == v);
        break;
    }
    case Ctl::Combo:
    case Ctl::List: SetCurSel(d.id, v); break;
    case Ctl::MidiBank:
        SetText(d.id, midiBankText(v));
        buddySpin(v);
        break;
    case Ctl::Custom:
        if (d.show)
            d.show(*this, d.id, v);
        break;
    case Ctl::Text:
    case Ctl::Button:
    case Ctl::Spin:
    case Ctl::Radio: break;
    }
}

int32_t BoundDialog::readValue(size_t i, int clickedId)
{
    CtrlDesc& d = table_[i];
    switch (d.type) {
    case Ctl::Check: {
        // BM_GETCHECK after the click: the box has turned over
        const bool on = !Checked(d.id);
        Check(d.id, on);
        return on ? 1 : 0;
    }
    case Ctl::Signed:
    case Ctl::SignedTb: return int32_t(std::strtol(Text(d.id).c_str(), nullptr, 10));   // 0x44F130
    case Ctl::Unsigned: return int32_t(std::strtoul(Text(d.id).c_str(), nullptr, 10));   // 0x44F2B0
    case Ctl::Hex: return int32_t(std::strtoul(Text(d.id).c_str(), nullptr, 16));       // 0x44F460
    case Ctl::ScrollBar:
    case Ctl::TrackBar:
    case Ctl::SpinAlone: return Pos(d.id);
    case Ctl::RadioFirst: {   // 0x44F5D0 getRadioGroup: the clicked one's place in the group
        // (BS_AUTORADIOBUTTON: the click has checked it already)
        int k = 0, found = 0;
        for (size_t j = i; j < table_.size() && (j == i || table_[j].type == Ctl::Radio); j++, k++) {
            Check(table_[j].id, table_[j].id == clickedId);
            if (table_[j].id == clickedId)
                found = k;
        }
        return found;
    }
    case Ctl::Combo:
    case Ctl::List: return CurSel(d.id);
    case Ctl::MidiBank: return midiBankValue(Text(d.id));
    case Ctl::Custom: return d.read ? d.read(*this, d.id) : 0;
    case Ctl::Text:
    case Ctl::Button:
    case Ctl::Spin:
    case Ctl::Radio: break;
    }
    return 0;
}

// 0x452080 DialogManager::handleControlCommand. The edit subclass's commit
// (0x810A) is EN_KILLFOCUS here; Esc (0x810B) does not reach the dialogs.
bool BoundDialog::handleControlCommand(int id, int code)
{
    int i = indexOf(id);
    if (i < 0)
        return false;
    while (i > 0 && table_[size_t(i)].type == Ctl::Radio)
        i--;
    CtrlDesc& d = table_[size_t(i)];
    if (code >= 2 && code != ui::EN_KILLFOCUS)
        return false;
    const int key = d.setting ? d.setting : d.id;
    try {
        if (d.type == Ctl::Button) {
            if (!d.click)
                return false;
            d.click();
            return true;
        }
        if (d.type == Ctl::Text) {
            if (!d.setText)
                return false;
            d.setText(key, Text(d.id));
            return true;
        }
        const bool readable = d.type != Ctl::Custom || d.read;
        if (!readable || d.type == Ctl::Spin || d.type == Ctl::Radio)
            return false;
        int32_t v = readValue(size_t(i), id);
        // MED looks the option up by the control id here (not by +32): a
        // control whose id is also an option id is clamped to that option's
        // range (SMFLoadDlg's 1500 / 1504 edits: Smoothing, Frequency). Kept.
        if (const med::ConfigEntry* e = med::Config::findById(d.id)) {
            d.min = e->min;
            d.max = e->max;
        }
        bool inRange = true;
        if ((d.min || d.max) && d.type != Ctl::Text) {
            if (v < d.min) {
                v = d.min;
                inRange = false;
            } else if (v > d.max) {
                v = d.max;
                inRange = false;
            }
        }
        if (d.set)
            d.set(key, v);
        if (!inRange)
            RefreshControl(d.id);
    } catch (const med::OptFuncInvalidValue&) {
        // the setter refused the value: the control shows the stored one
        RefreshControl(d.id);
    }
    return true;
}

void BoundDialog::OnCommand(int id, int code)
{
    if (code == ui::BN_CLICKED && id == ui::IDOK) {
        OnOK();
        End(ui::IDOK);
        return;
    }
    if (code == ui::BN_CLICKED && id == ui::IDCANCEL) {
        OnCancel();
        End(ui::IDCANCEL);
        return;
    }
    handleControlCommand(id, code);
}

// 0x4522D0 DialogManager::handleScroll. The controls report where they
// now are (SB_THUMBPOSITION): an up-down's value goes to its buddy's
// setter, the others' to their own.
bool BoundDialog::handleScroll(int id, int pos)
{
    const int i = indexOf(id);
    if (i < 0)
        return false;
    CtrlDesc& d = table_[size_t(i)];
    try {
        if (d.type == Ctl::Spin) {
            if (i == 0)
                return false;
            CtrlDesc& buddy = table_[size_t(i) - 1];
            if (buddy.set)
                buddy.set(buddy.setting ? buddy.setting : buddy.id, int16_t(pos));
            // MED refreshed the up-down (its buddy followed by itself)
            RefreshControl(buddy.id);
            return true;
        }
        if (d.type != Ctl::ScrollBar && d.type != Ctl::TrackBar && d.type != Ctl::SpinAlone)
            return false;
        if (d.set)
            d.set(d.setting ? d.setting : d.id, int16_t(pos));
    } catch (const med::OptFuncInvalidValue&) {
    }
    RefreshControl(d.id);
    return true;
}

void BoundDialog::OnScroll(int id, int pos)
{
    handleScroll(id, pos);
}

void ReportError(const std::exception& e)
{
    if (const auto* om = dynamic_cast<const med::OM_Error*>(&e)) {
        if (om->showsMessage())
            ui::MessageBox(om->message(), med::loadStr(om->captionId()), ui::MB_OK | ui::MB_ICONEXCLAMATION);
        return;
    }
    ui::MessageBox(e.what(), med::loadStr(282), ui::MB_OK | ui::MB_ICONEXCLAMATION);
}

namespace {
uint32_t rgb(const slint::Color& c)
{
    return uint32_t(c.red()) << 16 | uint32_t(c.green()) << 8 | uint32_t(c.blue());
}
} // namespace

WinPalette Palette()
{
    const auto& w = (*TheApp().ui)->global<Win>();
    return {rgb(w.get_face()),          rgb(w.get_window()),  rgb(w.get_text()),
            rgb(w.get_disabled_text()), rgb(w.get_button()),  rgb(w.get_button_border()),
            rgb(w.get_pressed()),       rgb(w.get_highlight()), rgb(w.get_field_border()),
            rgb(w.get_frame())};
}

void MousePos(float& x, float& y)
{
    x = y = 0;
    SDL_GetMouseState(&x, &y);
}

void RefreshControl(int id)
{
    commands::RefreshControl(id);
    ui::dispatch::RefreshControl(id, false);
}

void ReinitControl(int id)
{
    commands::RefreshControl(id);
    ui::dispatch::RefreshControl(id, true);
}

// The open tables hear of refreshControl / reinitControl / setSpinPos.
MED_UI_STARTUP(20)
{
    ui::OnRefreshControl([](int id, bool reinit) {
        // a refresh may close or open dialogs: walk a copy
        const std::vector<BoundDialog*> open = BoundDialog::Open();
        for (BoundDialog* d : open) {
            if (reinit)
                d->ReinitCtrl(id);
            d->RefreshCtrl(id);
        }
    });
    ui::OnSetSpinPos([](int id, int pos) {
        for (BoundDialog* d : BoundDialog::Open())
            d->SetSpinPos(id, pos);
    });
}

} // namespace settings
