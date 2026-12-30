#include "dialogs/Dialog.h"

#include "App.h"
#include "Commands.h"
#include "editor/Slots.h"
#include "framework/DialogManager.h"
#include "framework/HelpTexts.h"
#include "generated/Dialogs.h"
#include "ui/Startup.h"

#include <algorithm>
#include <map>

namespace ui {

namespace {

constexpr uint32_t WS_VISIBLE = 0x10000000, WS_DISABLED = 0x08000000;

std::map<int, std::unique_ptr<Dialog>> g_open;   // by resource id
std::vector<Dialog*> g_order;                     // DialogManager's vector: in the order they opened

constexpr uint32_t WM_COMMAND = 0x111;
constexpr uint32_t EDIT_COMMIT = 0x810A, EDIT_REVERT = 0x810B;

const MainWindow& Ui() { return **TheApp().ui; }

} // namespace

struct DialogLayerAccess {
    static void command(Dialog& d, int id, int code)
    {
        if (d.isEdit(id)) {
            if (code == EN_KILLFOCUS) {
                // the edit subclass's 0x810A (MDialog::dialogProc ->
                // DialogManager::handleControlCommand), then WM_COMMAND EN_KILLFOCUS
                std::erase(d.dirtyEdits_, id);
                if (!d.get(id).plain_edit)
                    DialogManager::HandleControlCommand(d, EDIT_COMMIT, id, 0);
            } else if (code == EN_REVERT) {
                std::erase(d.dirtyEdits_, id);
                DialogManager::HandleControlCommand(d, EDIT_REVERT, id, 0);
            }
        } else {
            // a click elsewhere took the focus from a changed edit first
            d.commitDirtyEdits(id);
        }
        d.commitTypedSpins(id);
        if (OpenDialog(d.resId_) != &d)
            return;   // closed by the commit
        d.OnCommand(id, code);
    }
    static void scroll(Dialog& d, int id, int pos)
    {
        d.commitTypedSpins(id);
        if (OpenDialog(d.resId_) != &d)
            return;
        d.typedSpins_.erase(id);
        d.SetPos(id, pos);
        DialogManager::HandleScroll(d, id, pos);   // WM_HSCROLL / WM_VSCROLL
        d.OnScroll(id, pos);
    }
    static void text(Dialog& d, int id, const std::string& t)
    {
        DlgCtrl c = d.get(id);
        std::string v = t;
        auto lim = d.textLimit_.find(id);
        if (lim != d.textLimit_.end() && lim->second > 0) {
            // EM_LIMITTEXT, in characters
            size_t n = 0, i = 0;
            for (; i < v.size(); i++)
                if ((static_cast<unsigned char>(v[i]) & 0xC0) != 0x80 && n++ == size_t(lim->second))
                    break;
            v.resize(i);
        }
        c.text = slint::SharedString(v);
        d.put(id, c);
        if (std::find(d.dirtyEdits_.begin(), d.dirtyEdits_.end(), id) == d.dirtyEdits_.end())
            d.dirtyEdits_.push_back(id);
        d.OnText(id, v);
    }
    static void typed(Dialog& d, int id, int v) { d.typedSpins_[id] = v; }
    static void typingDropped(Dialog& d, int id) { d.typedSpins_.erase(id); }
    static void select(Dialog& d, int id, int i)
    {
        DlgCtrl c = d.get(id);
        c.index = i;
        d.put(id, c);
    }
    static void init(Dialog& d) { d.OnInit(); }
};

Dialog::Dialog(int resourceId)
    : resId_(resourceId), tmpl_(generated::FindDialog(resourceId)),
      model_(std::make_shared<slint::VectorModel<DlgCtrl>>())
{
    if (!tmpl_)
        return;
    // The controls as the template has them: text, enabled, visible.
    for (size_t i = 0; i < tmpl_->count; i++) {
        DlgCtrl c;
        c.text = slint::SharedString(tmpl_->texts[i] ? tmpl_->texts[i] : "");
        c.enabled = (tmpl_->styles[i] & WS_DISABLED) == 0;
        c.visible = (tmpl_->styles[i] & WS_VISIBLE) != 0;
        c.checked = false;
        c.value = 0;
        c.minimum = 0;
        c.maximum = 100;
        c.items = std::make_shared<slint::VectorModel<slint::SharedString>>();
        c.index = -1;
        c.marker = -2;   // lists: no marker column unless SetListMarker
        c.tip = slint::SharedString();
        c.plain_edit = false;
        model_->push_back(c);
        // MED's own window classes: their ports (or placeholders)
        if (tmpl_->kinds[i] == uint8_t(generated::DlgKind::Custom)) {
            const int id = tmpl_->controls[i];
            auto ctl = CreateCustomControl(tmpl_->classes[i] ? tmpl_->classes[i] : "");
            ctl->owner_ = this;
            ctl->id_ = id;
            ctl->enabled_ = c.enabled;
            customIndex_[id] = int(i);
            customs_[id] = std::move(ctl);
        }
    }
}

Dialog::~Dialog()
{
    detachCustoms();
}

void Dialog::attachCustoms()
{
    const std::string group = "dialog:" + std::to_string(resId_);
    TheApp().editors.ShowGroup(group);
    for (auto& [id, ctl] : customs_)
        TheApp().editors.Attach(generated::CustomSlot(resId_, customIndex_[id]), ctl.get(), group);
    for (auto& [id, ctl] : customs_)
        ctl->Created();
}

void Dialog::detachCustoms()
{
    if (customs_.empty())
        return;
    TheApp().editors.HideGroup("dialog:" + std::to_string(resId_));
    for (auto& [id, ctl] : customs_)
        TheApp().editors.Detach(generated::CustomSlot(resId_, customIndex_[id]), ctl.get());
}

void Dialog::SetModal(bool modal)
{
    modal_ = modal;
    if (g_open.count(resId_) && g_open[resId_].get() == this) {
        generated::SetDialogModal(Ui(), resId_, modal);
        applyTooltips();
    }
}

// MDialog::staticDlgProc's WM_INITDIALOG (0x452CC0): the control table,
// the tooltips, initControls, the first refresh; then the dialog's own init.
void Dialog::opened()
{
    if (CtrlDesc* t = ControlTable()) {
        // MED subclassed only the edits of its table
        for (size_t i = 0; tmpl_ && i < tmpl_->count; i++) {
            if (tmpl_->kinds[i] != uint8_t(generated::DlgKind::Edit))
                continue;
            bool inTable = false;
            for (CtrlDesc* c = t; c->id; ++c)
                inTable = inTable || c->id == tmpl_->controls[i];
            if (!inTable)
                SetEditSubclassed(tmpl_->controls[i], false);
        }
    }
    DialogManager::InitControls(*this);
    applyTooltips();
}

void Dialog::applyTooltips()
{
    // Tooltips::ensureWindow (0x450480) and MDialog::addTooltip (0x451A80):
    // modeless dialogs only. MED added the tools for its table's controls;
    // here every control MED has a balloon text for.
    RemoveAllTooltips();
    if (modal_ || !framework::TooltipsEnabled() || !tmpl_)
        return;
    for (size_t i = 0; i < tmpl_->count; i++)
        if (tmpl_->controls[i] > 0)
            AddTooltip(tmpl_->controls[i]);
}

void Dialog::AddTooltip(int id)
{
    const char* text = framework::GetBalloonText(id);
    if (modal_ || !text || !Has(id))
        return;
    DlgCtrl c = get(id);
    c.tip = slint::SharedString(text);
    put(id, c);
    tooltips_.push_back(id);
}

void Dialog::RemoveTooltip(int id)
{
    if (!Has(id))
        return;
    DlgCtrl c = get(id);
    c.tip = slint::SharedString();
    put(id, c);
}

void Dialog::RemoveAllTooltips()
{
    for (int id : tooltips_)
        RemoveTooltip(id);
    tooltips_.clear();
}

void Dialog::SetEditSubclassed(int id, bool on)
{
    if (!isEdit(id))
        return;
    DlgCtrl c = get(id);
    c.plain_edit = !on;
    put(id, c);
}

void Dialog::SetTextLimit(int id, int chars)
{
    textLimit_[id] = chars;
}

void Dialog::OnHelp()
{
    framework::ShowHelpTopic(resId_);
}

bool Dialog::isEdit(int id) const
{
    const int i = index(id);
    return i >= 0 && tmpl_->kinds[size_t(i)] == uint8_t(generated::DlgKind::Edit);
}

void Dialog::commitDirtyEdits(int except)
{
    auto dirty = std::move(dirtyEdits_);
    dirtyEdits_.clear();
    for (int id : dirty) {
        if (id == except || OpenDialog(resId_) != this)
            continue;
        if (!get(id).plain_edit)
            DialogManager::HandleControlCommand(*this, EDIT_COMMIT, id, 0);
        if (OpenDialog(resId_) == this)
            OnCommand(id, EN_KILLFOCUS);
    }
}

// The numbers typed into up-downs whose field still has the focus (a button
// here does not take it): set as if the field had been left.
void Dialog::commitTypedSpins(int except)
{
    if (OpenDialog(resId_) != this)
        return;
    const auto typed = std::move(typedSpins_);
    typedSpins_.clear();
    for (const auto& [id, v] : typed)
        if (id != except && OpenDialog(resId_) == this)
            DialogLayerAccess::scroll(*this, id, v);
}

void Dialog::Show(std::unique_ptr<Dialog> dlg)
{
    if (!dlg || !dlg->tmpl_)
        return;
    const int id = dlg->resId_;
    Dialog* d = dlg.get();
    if (auto old = g_open.find(id); old != g_open.end()) {
        // the same dialog again: the old one closes first (MED never had two)
        old->second->End(IDCANCEL);
    }
    g_open[id] = std::move(dlg);
    g_order.push_back(d);
    generated::SetDialogModel(Ui(), id, d->model_);
    generated::SetDialogTitle(Ui(), id, d->tmpl_->caption);
    generated::SetDialogModal(Ui(), id, d->modal_);
    d->attachCustoms();
    d->opened();
    DialogLayerAccess::init(*d);
    generated::SetDialogShown(Ui(), id, true);
    commands::RefreshStates();
    TheApp().dirty = true;
}

void Dialog::Embed(std::unique_ptr<Dialog> dlg)
{
    if (!dlg || !dlg->tmpl_)
        return;
    const int id = dlg->resId_;
    Dialog* d = dlg.get();
    d->embedded_ = true;
    if (auto old = g_open.find(id); old != g_open.end())
        old->second->End(IDCANCEL);
    g_open[id] = std::move(dlg);
    g_order.push_back(d);
    generated::SetDialogModel(Ui(), id, d->model_);
    d->attachCustoms();
    d->opened();
    DialogLayerAccess::init(*d);
    TheApp().dirty = true;
}

void Dialog::End(int result)
{
    const int id = resId_;
    if (!embedded_)
        generated::SetDialogShown(Ui(), id, false);
    auto it = g_open.find(id);
    if (it == g_open.end() || it->second.get() != this)
        return;
    detachCustoms();
    std::unique_ptr<Dialog> self = std::move(it->second);
    g_open.erase(it);
    std::erase(g_order, this);
    if (self->onClosed)
        self->onClosed(result);
    // the window's command shows it closed (mainwin/WindowToggles.cpp)
    commands::RefreshStates();
    // the last dialog closed: the keyboard goes back to the tracker, as
    // Windows activated the main window again
    if (g_open.empty() || std::all_of(g_open.begin(), g_open.end(), [](const auto& kv) { return kv.second->embedded_; }))
        TheApp().editors.RequestFocus(editor::slot::Tracker);
    TheApp().dirty = true;
    // `self` (this) is destroyed here, after onClosed.
}

void Dialog::SetTitle(const std::string& title)
{
    generated::SetDialogTitle(Ui(), resId_, title);
}

int Dialog::index(int id) const
{
    if (!tmpl_)
        return -1;
    for (size_t i = 0; i < tmpl_->count; i++)
        if (tmpl_->controls[i] == id)
            return int(i);
    return -1;
}

DlgCtrl Dialog::get(int id) const
{
    const int i = index(id);
    return i < 0 ? DlgCtrl{} : model_->row_data(size_t(i)).value_or(DlgCtrl{});
}

void Dialog::put(int id, const DlgCtrl& c)
{
    const int i = index(id);
    if (i >= 0)
        model_->set_row_data(size_t(i), c);
}

// MDialog::onCommand (0x4526F0): IDOK / IDCANCEL close; any other control
// goes to its control table (DialogManager::handleControlCommand).
void Dialog::OnCommand(int id, int code)
{
    if (code == BN_CLICKED && (id == IDOK || id == IDCANCEL))
        End(id);
    else
        DialogManager::HandleControlCommand(*this, WM_COMMAND, id, code);
}

void Dialog::SetText(int id, const std::string& text)
{
    DlgCtrl c = get(id);
    c.text = slint::SharedString(text);
    put(id, c);
}

std::string Dialog::Text(int id) const
{
    const DlgCtrl c = get(id);
    return std::string(c.text.data(), c.text.size());
}

void Dialog::SetInt(int id, int value)
{
    SetText(id, std::to_string(value));
}

int Dialog::Int(int id, bool* ok) const
{
    const std::string t = Text(id);
    try {
        size_t used = 0;
        const int v = std::stoi(t, &used);
        if (ok)
            *ok = used > 0;
        return v;
    } catch (...) {
        if (ok)
            *ok = false;
        return 0;
    }
}

void Dialog::Check(int id, bool checked)
{
    DlgCtrl c = get(id);
    c.checked = checked;
    put(id, c);
}

bool Dialog::Checked(int id) const { return get(id).checked; }

void Dialog::CheckRadio(int first, int last, int id)
{
    for (int i = first; i <= last; i++)
        if (Has(i))
            Check(i, i == id);
}

void Dialog::Enable(int id, bool enabled)
{
    if (CustomControl* ctl = CustomAt(id))
        ctl->SetEnabled(enabled);
    DlgCtrl c = get(id);
    c.enabled = enabled;
    put(id, c);
}

bool Dialog::Enabled(int id) const { return get(id).enabled; }

void Dialog::ShowControl(int id, bool visible)
{
    DlgCtrl c = get(id);
    c.visible = visible;
    put(id, c);
}

// added by ui-dlg-song
void Dialog::ShowControlAt(int index, bool visible)
{
    if (!tmpl_ || index < 0 || size_t(index) >= tmpl_->count)
        return;
    DlgCtrl c = model_->row_data(size_t(index)).value_or(DlgCtrl{});
    c.visible = visible;
    model_->set_row_data(size_t(index), c);
}

void Dialog::SetRange(int id, int minimum, int maximum)
{
    DlgCtrl c = get(id);
    c.minimum = minimum;
    c.maximum = maximum;
    c.value = std::clamp(c.value, std::min(minimum, maximum), std::max(minimum, maximum));
    put(id, c);
}

void Dialog::SetPos(int id, int pos)
{
    DlgCtrl c = get(id);
    c.value = pos;
    put(id, c);
}

int Dialog::Pos(int id) const { return get(id).value; }

void Dialog::SetListMarker(int id, int row)
{
    DlgCtrl c = get(id);
    if (c.marker == row)
        return;
    c.marker = row;
    put(id, c);
}

void Dialog::ResetContent(int id)
{
    DlgCtrl c = get(id);
    c.items = std::make_shared<slint::VectorModel<slint::SharedString>>();
    c.index = -1;
    put(id, c);
}

int Dialog::AddString(int id, const std::string& text)
{
    DlgCtrl c = get(id);
    std::vector<slint::SharedString> items;
    for (size_t i = 0; c.items && i < c.items->row_count(); i++)
        items.push_back(c.items->row_data(i).value_or(slint::SharedString()));
    items.emplace_back(text);
    c.items = std::make_shared<slint::VectorModel<slint::SharedString>>(items);
    put(id, c);
    return int(items.size()) - 1;
}

void Dialog::SetItems(int id, const std::vector<std::string>& items)
{
    DlgCtrl c = get(id);
    std::vector<slint::SharedString> v(items.begin(), items.end());
    c.items = std::make_shared<slint::VectorModel<slint::SharedString>>(v);
    put(id, c);
}

void Dialog::SetCurSel(int id, int index)
{
    DlgCtrl c = get(id);
    c.index = index;
    put(id, c);
}

int Dialog::CurSel(int id) const { return get(id).index; }

int Dialog::Count(int id) const
{
    const DlgCtrl c = get(id);
    return c.items ? int(c.items->row_count()) : 0;
}

void InitDialogs()
{
    const auto& ev = Ui().global<DialogEvents>();
    ev.on_command([](int dlg, int id, int code) {
        if (Dialog* d = OpenDialog(dlg))
            DialogLayerAccess::command(*d, id, code);
    });
    ev.on_scroll([](int dlg, int id, int pos) {
        if (Dialog* d = OpenDialog(dlg))
            DialogLayerAccess::scroll(*d, id, pos);
    });
    ev.on_text([](int dlg, int id, slint::SharedString t) {
        if (Dialog* d = OpenDialog(dlg))
            DialogLayerAccess::text(*d, id, std::string(t.data(), t.size()));
    });
    ev.on_typed([](int dlg, int id, int v) {
        if (Dialog* d = OpenDialog(dlg))
            DialogLayerAccess::typed(*d, id, v);
    });
    ev.on_typing_dropped([](int dlg, int id) {
        if (Dialog* d = OpenDialog(dlg))
            DialogLayerAccess::typingDropped(*d, id);
    });
    ev.on_help([](int dlg) {
        if (Dialog* d = OpenDialog(dlg))
            d->OnHelp();
    });
    ev.on_select([](int dlg, int id, int i) {
        if (Dialog* d = OpenDialog(dlg))
            DialogLayerAccess::select(*d, id, i);
    });
}

void CloseAllDialogs()
{
    auto open = std::move(g_open);
    g_open.clear();
    g_order.clear();
    open.clear();
}

std::vector<Dialog*> OpenDialogs()
{
    return g_order;
}

Dialog* OpenDialog(int resourceId)
{
    auto it = g_open.find(resourceId);
    return it == g_open.end() ? nullptr : it->second.get();
}

} // namespace ui
