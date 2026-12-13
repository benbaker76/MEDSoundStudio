// OtherOptsDlg (DIALOG 198 "Other Settings"), its control table D52C78
// (getControlTable_45A2F0, 0x45A2F0) and cmd_otherOptions: MED's named settings
// (med/ConfigSetting.h, the registry's "Settings" key) as a list, the
// selected one's value in an edit (1521) and its description (1519).
#include "dialogs/settings/BoundDialog.h"

#include "Commands.h"
#include "ui/Startup.h"

#include <med/ConfigSetting.h>
#include <med/Host.h>

namespace settings {

class OtherOptsDlg : public BoundDialog {
public:
    // 0x457010
    OtherOptsDlg();

    // 0x458D10: the item's value (1521) and description (1519); a bad item
    // is traced and ignored.
    static void showSettingInfo(int, int32_t item);
    // 0x458DF0: the selected setting (list 1518) back to its default, its
    // value shown again.
    static void resetSelectedSetting();
    // 0x459800: the text in 1521 parsed into the selected setting
    // (ConfigSetting::fromString 0x4C1C50).
    static void applySettingText();
    // 0x45A1D0: the settings' names into the list, the first one's value
    // and description shown.
    static void fillSettingsList(ui::Dialog& d, int id);
};

namespace {

OtherOptsDlg* openDlg()
{
    return ui::OpenDialogAs<OtherOptsDlg>(198);
}

// The selected setting, nullptr (traced as MED did) if there is none.
med::ConfigSetting* settingAt(int item)
{
    const auto& all = med::ConfigRegistry::instance().settings();
    if (item < 0 || unsigned(item) >= all.size()) {
        med::debugTrace("Invalid item number %d, ignoring...\n", item);
        return nullptr;
    }
    med::ConfigSetting* s = all[size_t(item)];
    if (!s)
        med::debugTrace("No setting for item %d, ignoring...\n", item);
    return s;
}

// 0x457040: the list's value (the first line).
int32_t listValue(int, bool& ok)
{
    ok = true;
    return 0;
}

std::vector<CtrlDesc> table()
{
    CtrlDesc list;
    list.id = 1518;
    list.type = Ctl::List;
    list.value = listValue;
    list.set = OtherOptsDlg::showSettingInfo;
    list.init = OtherOptsDlg::fillSettingsList;
    return {
        Button(1522, OtherOptsDlg::applySettingText),
        Button(1523, OtherOptsDlg::resetSelectedSetting),
        list,
    };
}

} // namespace

OtherOptsDlg::OtherOptsDlg() : BoundDialog(198, table()) {}

void OtherOptsDlg::showSettingInfo(int, int32_t item)
{
    OtherOptsDlg* d = openDlg();
    if (item < 0) {
        med::debugTrace("Invalid item number %d, ignoring...\n", item);
        return;
    }
    med::ConfigSetting* s = settingAt(item);
    if (!s || !d)
        return;
    d->SetText(1521, s->toString());
    d->SetText(1519, s->description);
}

void OtherOptsDlg::resetSelectedSetting()
{
    OtherOptsDlg* d = openDlg();
    if (!d)
        return;
    med::ConfigSetting* s = settingAt(d->CurSel(1518));
    if (!s)
        return;
    s->resetToDefault();
    d->SetText(1521, s->toString());
}

void OtherOptsDlg::applySettingText()
{
    OtherOptsDlg* d = openDlg();
    if (!d)
        return;
    med::ConfigSetting* s = settingAt(d->CurSel(1518));
    if (!s)
        return;
    // GetDlgItemText into 255 chars
    s->fromString(d->Text(1521).substr(0, 254));
}

void OtherOptsDlg::fillSettingsList(ui::Dialog& d, int id)
{
    const auto& all = med::ConfigRegistry::instance().settings();
    std::vector<std::string> names;
    for (const med::ConfigSetting* s : all)
        names.push_back(s ? s->name : std::string());
    d.SetItems(id, names);
    if (!all.empty() && all.front()) {
        // ConfigSetting::toString_45A0F0 (settingToString)
        d.SetText(1521, med::settingToString(*all.front()));
        d.SetText(1519, all.front()->description);
    }
}

// 0x4496C0 cmd_otherOptions
void cmd_otherOptions()
{
    ShowModeless<OtherOptsDlg>(198);
}

MED_UI_STARTUP(60)
{
    commands::Register(40291, {cmd_otherOptions});
}

} // namespace settings
