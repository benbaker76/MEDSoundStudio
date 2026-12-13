#include "framework/DialogManager.h"

#include "dialogs/Dialog.h"
#include "framework/CtrlHelpers.h"
#include "ui/HostEvents.h"
#include "ui/Startup.h"

#include <med/Config.h>

namespace ui {

namespace {

constexpr uint32_t WM_COMMAND = 0x111;
constexpr uint32_t EDIT_COMMIT = 0x810A, EDIT_REVERT = 0x810B;

int SettingOf(const CtrlDesc& c)
{
    return c.setting ? c.setting : c.id;
}

} // namespace

// 0x451B30
CtrlDesc* DialogManager::FindControl(int ctrlId, unsigned* iter, Dialog** dlg)
{
    const std::vector<Dialog*> open = OpenDialogs();
    while (*iter < open.size()) {
        Dialog* d = open[*iter];
        ++*iter;
        CtrlDesc* t = d->ControlTable();
        if (!t)
            continue;
        for (; t->id; ++t) {
            if (t->id == ctrlId) {
                if (dlg)
                    *dlg = d;
                return t;
            }
        }
    }
    return nullptr;
}

// 0x451BA0
Dialog* DialogManager::GetDlgItem(int ctrlId)
{
    unsigned it = 0;
    Dialog* d = nullptr;
    return FindControl(ctrlId, &it, &d) ? d : nullptr;
}

// 0x451BE0
Dialog* DialogManager::FindDialog(int dialogId)
{
    return OpenDialog(dialogId);
}

// 0x44EEB0 (nanomite-protected; from what can be read of it: the value's
// getter with the control's enabled state, the show callback, the
// enabled state applied, the entry flagged while it runs)
void DialogManager::RefreshEntry(Dialog& d, CtrlDesc& c)
{
    if ((!c.get && !c.getText) || (c.type & CtrlType::Updating))
        return;
    const bool wasEnabled = d.Enabled(c.id);
    bool enabled = wasEnabled;
    c.type |= CtrlType::Updating;
    if (c.kind() == CtrlType::Edit && c.getText) {
        const std::string t = c.getText(SettingOf(c), &enabled);
        d.SetText(c.id, t);
    } else if (c.get) {
        const int v = c.get(SettingOf(c), &enabled);
        if (c.show)
            c.show(d, c, v);
    }
    if (enabled != wasEnabled)
        d.Enable(c.id, enabled);
    c.type &= ~CtrlType::Updating;
}

// 0x451E00 (another thread's call came through MedHost's queue: MED posted 0x810C)
void DialogManager::RefreshControl(int ctrlId)
{
    unsigned it = 0;
    Dialog* d = nullptr;
    while (CtrlDesc* c = FindControl(ctrlId, &it, &d))
        RefreshEntry(*d, *c);
}

// 0x451E80
void DialogManager::ReinitControl(int ctrlId)
{
    unsigned it = 0;
    Dialog* d = nullptr;
    while (CtrlDesc* c = FindControl(ctrlId, &it, &d))
        if (c->init)
            c->init(*d, *c);
}

// 0x451EF0
void DialogManager::RefreshControlExcept(int ctrlId, const CtrlDesc* except)
{
    unsigned it = 0;
    Dialog* d = nullptr;
    while (CtrlDesc* c = FindControl(ctrlId, &it, &d))
        if (c != except)
            RefreshEntry(*d, *c);
}

// 0x451F50
void DialogManager::RefreshControls(const int* ids)
{
    for (; *ids; ++ids)
        RefreshControl(*ids);
}

// 0x452010 (only the first dialog with the id, as MED)
void DialogManager::SetSpinPos(int ctrlId, int pos)
{
    unsigned it = 0;
    Dialog* d = nullptr;
    CtrlDesc* c = FindControl(ctrlId, &it, &d);
    if (c && c->kind() == CtrlType::Spin)
        d->SetPos(ctrlId, int(uint16_t(pos)));
}

// 0x452640
void DialogManager::EnableDialogControls(int dialogId, bool enable)
{
    for (Dialog* d : OpenDialogs()) {
        if (d->ResourceId() != dialogId)
            continue;
        if (CtrlDesc* t = d->ControlTable())
            for (; t->id; ++t)
                d->Enable(t->id, enable);
        if (d->Has(IDOK))
            d->Enable(IDOK, enable);
        if (d->Has(IDCANCEL))
            d->Enable(IDCANCEL, enable);
        return;
    }
}

// 0x452080
bool DialogManager::HandleControlCommand(Dialog& d, uint32_t msg, int ctrlId, int code)
{
    CtrlDesc* c = d.ControlTable();
    if (!c)
        return false;
    while (c->id && c->id != int(uint16_t(ctrlId)))
        ++c;
    CtrlDesc* const table = d.ControlTable();
    while (c->kind() == CtrlType::Radio && c > table)   // a radio group answers for its first entry
        --c;
    if (!c->id || (c->type & CtrlType::Updating))
        return false;
    const bool isEdit = c->kind() == CtrlType::Edit;
    if (msg == WM_COMMAND) {
        if (code >= 2)
            return false;
    } else if (msg != EDIT_COMMIT) {
        if (msg == EDIT_REVERT)
            RefreshControl(c->id);
        return false;
    }
    if (!c->read && !(isEdit && c->setText)) {
        if (msg == EDIT_REVERT)
            RefreshControl(c->id);
        return false;
    }
    if (c->kind() == CtrlType::Button) {
        if (c->set)
            c->set(c->id, 0);   // MED passed the dialog's HWND
        return true;
    }
    if (isEdit) {
        // getWindowTextAlloc -> setter (text is not clamped)
        c->type |= CtrlType::Updating;
        if (c->setText)
            c->setText(SettingOf(*c), ctrl::GetWindowTextAlloc(d, c->id));
        else if (c->set)
            c->set(SettingOf(*c), c->read(d, *c));
        c->type &= ~CtrlType::Updating;
        return true;
    }
    int v = c->read(d, *c);
    bool inRange = false;
    // the range of the MED.cfg option with the *control's* id (MED looked
    // up +0, not the setting +32)
    if (const med::ConfigEntry* e = med::Config::findById(c->id)) {
        c->minimum = e->min;
        c->maximum = e->max;
    }
    if (c->minimum == 0 && c->maximum == 0) {
        inRange = true;
    } else if (v >= c->minimum) {
        if (v > c->maximum)
            v = c->maximum;
        else
            inRange = true;
    } else {
        v = c->minimum;
    }
    c->type |= CtrlType::Updating;
    if (c->set)
        c->set(SettingOf(*c), v);
    c->type &= ~CtrlType::Updating;
    if (!inRange)
        RefreshControl(c->id);   // shows the clamped value
    return true;
}

// 0x4522D0, for a position (MED's SB_THUMBPOSITION / SB_THUMBTRACK case;
// line steps come as positions here)
bool DialogManager::HandleScroll(Dialog& d, int ctrlId, int pos)
{
    CtrlDesc* t = d.ControlTable();
    if (!t)
        return false;
    for (CtrlDesc* c = t; c->id; ++c) {
        if (c->id != ctrlId)
            continue;
        const uint32_t k = c->kind();
        if (k != CtrlType::ScrollBar && k != CtrlType::Spin && k != CtrlType::TrackBar && k != CtrlType::ScrollBar2)
            return false;
        constexpr int SB_THUMBPOSITION = 4;
        if (k == CtrlType::Spin && c > t) {
            // an up-down sets its buddy's value (the entry before it)
            CtrlDesc& buddy = c[-1];
            const int s = buddy.setting ? buddy.setting : SB_THUMBPOSITION;   // sic: the scroll code, not the id
            if (buddy.set)
                buddy.set(s, int(int16_t(pos)));
        } else {
            const int s = c->setting ? c->setting : SB_THUMBPOSITION;   // sic
            if (c->set)
                c->set(s, int(int16_t(pos)));
        }
        RefreshControl(c->id);
        return true;
    }
    return false;
}

// 0x451C20 + 0x44F070
void DialogManager::InitControls(Dialog& d)
{
    CtrlDesc* t = d.ControlTable();
    if (!t)
        return;
    for (CtrlDesc* c = t; c->id; ++c) {
        // addTooltip: Dialog::Show does the tooltips
        if (c->kind() == CtrlType::Spin && c > t) {
            const CtrlDesc& buddy = c[-1];
            if (buddy.setting) {
                if (const med::ConfigEntry* e = med::Config::findById(buddy.setting))
                    d.SetRange(c->id, int(int16_t(e->min)), int(int16_t(e->max)));
            } else {
                d.SetRange(c->id, int(int16_t(buddy.minimum)), int(int16_t(buddy.maximum)));
            }
        }
        if (c->kind() == CtrlType::TrackBar && c->minimum != c->maximum)
            d.SetRange(c->id, int(int16_t(c->minimum)), int(int16_t(c->maximum)));
        if (c->kind() == CtrlType::Edit) {
            d.SetTextLimit(c->id, c->maximum);   // EM_LIMITTEXT (0: none)
            d.SetEditSubclassed(c->id, true);    // the edit subclass
        }
        if (c->setting) {
            if (med::ConfigEntry* e = med::Config::findById(c->setting)) {
                e->ctrlId = c->id;
                c->maximum = e->max;
                c->minimum = e->min;
            }
        }
        if (c->init)
            c->init(d, *c);
    }
    for (CtrlDesc* c = t; c->id; ++c)
        RefreshEntry(d, *c);
}

// libmed's refreshControl / reinitControl / setSpinPos (MedHost) reach the tables.
MED_UI_STARTUP(1)
{
    OnRefreshControl([](int id, bool reinit) {
        if (reinit)
            DialogManager::ReinitControl(id);
        else
            DialogManager::RefreshControl(id);
    });
    OnSetSpinPos([](int id, int pos) { DialogManager::SetSpinPos(id, pos); });
}

} // namespace ui
