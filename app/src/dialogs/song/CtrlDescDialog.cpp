#include "dialogs/song/CtrlDescDialog.h"

#include "dialogs/MessageBox.h"
#include "LangStrings.h"

#include <med/AppState.h>
#include <med/Config.h>
#include <med/Errors.h>

#include <algorithm>
#include <cstdint>
#include <set>

namespace song {

namespace {

std::set<CtrlDescDialog*>& OpenDialogs()
{
    static std::set<CtrlDescDialog*> s;
    return s;
}

bool IsNumeric(int type)
{
    return type == CtrlSigned || type == CtrlUnsigned || type == CtrlSignedTb;
}

} // namespace

med::Song* CurSong()
{
    return med::app().curSong.get();
}

med::SubSong* CurSubSong()
{
    med::Song* s = CurSong();
    return s ? s->curSubSong : nullptr;
}

med::PlaySeq* CurPlaySeq()
{
    med::SubSong* ss = CurSubSong();
    if (!ss)
        return nullptr;
    int ps;
    {
        std::lock_guard<std::recursive_mutex> g(ss->position.lock);
        ps = ss->position.playSeq;
    }
    return unsigned(ps) < ss->playSeqs.size() ? ss->playSeqs[size_t(ps)].get() : nullptr;
}

// 0x44F6C0 / 0x44F6E0: the getter / setter pair of an entry bound to a
// MED.cfg option: Config::getValue(setting), Config::set(setting, v, quiet).
CtrlDesc CtrlDesc::Config(int id, int type, int setting)
{
    CtrlDesc d;
    d.id = id;
    d.type = type;
    d.setting = setting;
    d.get = [setting](bool* en) {
        *en = true;
        return med::Config::getValue(setting);
    };
    d.set = [setting](int v) { med::Config::set(setting, v, true); };
    return d;
}

CtrlDesc CtrlDesc::Button(int id, std::function<void()> click, std::function<int(bool*)> get)
{
    CtrlDesc d;
    d.id = id;
    d.type = CtrlButton;
    d.click = std::move(click);
    d.get = std::move(get);
    return d;
}

CtrlDesc CtrlDesc::Spin(int id)
{
    CtrlDesc d;
    d.id = id;
    d.type = CtrlSpin;
    return d;
}

CtrlDesc CtrlDesc::RadioMember(int id)
{
    CtrlDesc d;
    d.id = id;
    d.type = CtrlRadioMember;
    return d;
}

CtrlDescDialog::CtrlDescDialog(int resourceId, std::vector<CtrlDesc> table)
    : ui::Dialog(resourceId), table_(std::move(table))
{
    OpenDialogs().insert(this);
}

CtrlDescDialog::~CtrlDescDialog()
{
    OpenDialogs().erase(this);
}

int CtrlDescDialog::find(int id) const
{
    for (size_t i = 0; i < table_.size(); i++)
        if (table_[i].id == id)
            return int(i);
    return -1;
}

// 0x451C20 MDialog::initControls
void CtrlDescDialog::InitControls()
{
    for (size_t i = 0; i < table_.size(); i++) {
        CtrlDesc& d = table_[i];
        if (d.setting) {
            // the option's range replaces the entry's (Config::findById(+32))
            if (const med::ConfigEntry* e = med::Config::findById(d.setting)) {
                d.min = e->min;
                d.max = e->max;
            }
        }
        if (d.type == CtrlSpin && i > 0) {
            // UDM_SETRANGE from the buddy's option, else the buddy's min / max
            const CtrlDesc& b = table_[i - 1];
            int lo = b.min, hi = b.max;
            if (b.setting)
                if (const med::ConfigEntry* e = med::Config::findById(b.setting)) {
                    lo = e->min;
                    hi = e->max;
                }
            SetRange(d.id, lo, hi);
        }
        if ((d.type == CtrlTrackBar || d.type == CtrlScrollBar) && d.min != d.max)
            SetRange(d.id, d.min, d.max);   // TBM_SETRANGE
        if (d.init)
            d.init();
    }
    initializing_ = true;
    RefreshAll();
    initializing_ = false;
}

void CtrlDescDialog::RefreshAll()
{
    for (const CtrlDesc& d : table_)
        if (d.type != CtrlSpin && d.type != CtrlRadioMember)
            RefreshControl(d.id);
}

// loc_44EEB0: getter -> control, enabled state.
void CtrlDescDialog::RefreshControl(int id)
{
    const int i = find(id);
    if (i < 0)
        return;
    CtrlDesc& d = table_[size_t(i)];
    if (d.initOnly && !initializing_)
        return;
    if (d.type == CtrlSpin) {   // the buddy shows the value
        if (i > 0)
            RefreshControl(table_[size_t(i) - 1].id);
        return;
    }
    if (d.type == CtrlRadioMember) {
        for (int j = i; j >= 0; j--)
            if (table_[size_t(j)].type == CtrlRadio) {
                RefreshControl(table_[size_t(j)].id);
                break;
            }
        return;
    }
    bool enabled = true;
    int v = 0;
    std::string text;
    if (d.type == CtrlString) {
        if (d.getText)
            text = d.getText(&enabled);
    } else if (d.get) {
        v = d.get(&enabled);
    }
    if (d.put && d.type != CtrlRadio) {
        d.put(v);   // the entry's own writer (+12)
    } else switch (d.type) {
    case CtrlCheck: Check(id, v != 0); break;
    case CtrlSigned:
    case CtrlSignedTb: SetText(id, std::to_string(v)); break;
    case CtrlUnsigned: SetText(id, std::to_string(uint32_t(v))); break;
    case CtrlString: SetText(id, text); break;
    case CtrlScrollBar:
    case CtrlTrackBar:
    case CtrlSpinAlone: SetPos(id, v); break;
    case CtrlCombo:
    case CtrlList: SetCurSel(id, v); break;
    case CtrlRadio: {
        // the group: this button and the RadioMembers after it
        int k = 0;
        for (size_t j = size_t(i); j < table_.size(); j++) {
            if (j > size_t(i) && table_[j].type != CtrlRadioMember)
                break;
            Check(table_[j].id, k == v);
            Enable(table_[j].id, enabled);
            k++;
        }
        break;
    }
    default:
        break;
    }
    if (d.type != CtrlRadio)
        Enable(id, enabled);
    // an up-down after an edit follows it (the buddy)
    if (size_t(i) + 1 < table_.size() && table_[size_t(i) + 1].type == CtrlSpin) {
        SetPos(table_[size_t(i) + 1].id, v);
        Enable(table_[size_t(i) + 1].id, enabled);
    }
}

void CtrlDescDialog::ReinitControl(int id)
{
    const int i = find(id);
    if (i < 0)
        return;
    if (table_[size_t(i)].init)
        table_[size_t(i)].init();
    RefreshControl(id);
}

void CtrlDescDialog::RefreshEverywhere(int id, bool reinit)
{
    // a refresh can close or open dialogs: work on a copy
    const std::set<CtrlDescDialog*> open = OpenDialogs();
    for (CtrlDescDialog* d : open)
        if (OpenDialogs().count(d) && d->Binds(id)) {
            if (reinit)
                d->ReinitControl(id);
            else
                d->RefreshControl(id);
        }
}

void CtrlDescDialog::RefreshAllOpen()
{
    const std::set<CtrlDescDialog*> open = OpenDialogs();
    for (CtrlDescDialog* d : open)
        if (OpenDialogs().count(d))
            d->RefreshAll();
}

void CtrlDescDialog::Guarded(const std::function<void()>& fn)
{
    try {
        fn();
    } catch (const SetValInvalidRange& e) {
        ui::MessageBox(e.what(), strings::Get(282), ui::MB_OK | ui::MB_ICONEXCLAMATION);
    } catch (const med::OM_Error& e) {
        if (e.showsMessage())
            ui::MessageBox(e.message(), strings::Get(e.captionId()), ui::MB_OK | ui::MB_ICONERROR);
    }
}

// The clamp and setter of handleControlCommand / handleScroll.
void CtrlDescDialog::store(CtrlDesc& d, int v)
{
    if ((d.min || d.max) && d.type != CtrlString)
        v = std::clamp(v, std::min(d.min, d.max), std::max(d.min, d.max));
    const int id = d.id;
    Guarded([&] {
        if (d.set)
            d.set(v);
    });
    // MED refreshed the control (refreshControl(id)) and whatever the
    // setter refreshed; here every open bound dialog is re-read, as the
    // setters' refreshControl calls arrive queued.
    (void)id;
    AfterChange();
}

void CtrlDescDialog::AfterChange()
{
    RefreshAllOpen();
    if (afterChange_)
        afterChange_();
}

// 0x452080 DialogManager::handleControlCommand
void CtrlDescDialog::OnCommand(int id, int code)
{
    int i = find(id);
    if (i < 0) {
        ui::Dialog::OnCommand(id, code);
        return;
    }
    // radio groups resolve to their first button
    const int clicked = i;
    while (i > 0 && table_[size_t(i)].type == CtrlRadioMember)
        i--;
    CtrlDesc& d = table_[size_t(i)];
    switch (d.type) {
    case CtrlCustom:
        if (code < 2 && d.onNotify)
            Guarded(d.onNotify);
        return;
    case CtrlButton:
        if (code == ui::BN_CLICKED && d.click) {
            Guarded(d.click);
            AfterChange();
        }
        return;
    case CtrlCheck:
        if (code == ui::BN_CLICKED) {
            // the check box toggled itself (BS_AUTOCHECKBOX)
            const bool v = !Checked(id);
            Check(id, v);
            store(d, v ? 1 : 0);
        }
        return;
    case CtrlRadio:
        if (code == ui::BN_CLICKED)
            store(d, clicked - i);
        return;
    case CtrlCombo:
    case CtrlList:
        if (code == ui::CBN_SELCHANGE)
            store(d, CurSel(id));
        return;
    case CtrlString:
        if (code == ui::EN_KILLFOCUS) {
            const std::string t = Text(id);
            Guarded([&] {
                if (d.setText)
                    d.setText(d.limitText > 0 && int(t.size()) > d.limitText ? t.substr(0, size_t(d.limitText)) : t);
            });
            AfterChange();
        }
        return;
    default:
        if (IsNumeric(d.type) && code == ui::EN_KILLFOCUS) {
            bool ok = false;
            int v = Int(id, &ok);
            if (d.type == CtrlUnsigned && v < 0)
                v = 0;
            store(d, v);
        }
        return;
    }
}

// 0x4522D0 DialogManager::handleScroll
void CtrlDescDialog::OnScroll(int id, int pos)
{
    const int i = find(id);
    if (i < 0)
        return;
    CtrlDesc& d = table_[size_t(i)];
    if (d.type == CtrlSpin) {
        // an up-down sets its buddy through the buddy's setter
        if (i > 0)
            store(table_[size_t(i) - 1], pos);
        return;
    }
    if (d.type == CtrlScrollBar || d.type == CtrlTrackBar || d.type == CtrlSpinAlone)
        store(d, pos);
}

} // namespace song
