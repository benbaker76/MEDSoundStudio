// Dlg119 (DIALOG 119 "Keyboard settings"; no RTTI name, vftable B5D95C),
// its control table D51EA8 (getControlTable folded into 0x456AC0) and
// cmd_dialog119.
#include "dialogs/settings/BoundDialog.h"

#include "Commands.h"
#include "ui/Startup.h"

#include <med/Config.h>

namespace settings {

class Dlg119 : public BoundDialog {
public:
    // 0x456A30
    Dlg119();
};

namespace {

// 0x456A80: the spacing (option 1708).
int32_t spacing(int, bool& ok)
{
    ok = true;
    return med::Config::getValue(med::cfg::KeyboardSpacingValue);
}

// 0x456A90: Config::set(1708, v) (not quiet), then the number beside the
// track bar.
void setSpacing(int, int32_t v)
{
    med::Config::set(med::cfg::KeyboardSpacingValue, v, false);
    RefreshControl(1077);
}

// 0x456A60: TBM_SETRANGE 1..16.
void spacingRange(ui::Dialog& d, int id)
{
    d.SetRange(id, 1, 16);
}

std::vector<CtrlDesc> table()
{
    CtrlDesc slider;
    slider.id = 1076;
    slider.type = Ctl::TrackBar;
    slider.value = spacing;
    slider.set = setSpacing;
    slider.min = 1;
    slider.max = 16;
    slider.init = spacingRange;
    CtrlDesc number;
    number.id = 1077;
    number.type = Ctl::Unsigned;
    number.value = spacing;
    return {
        CfgCheck(1072, med::cfg::KeyboardAdvanceDownNotes),
        CfgCheck(1073, med::cfg::KeyboardAdvanceDownCmds),
        CfgCheck(1074, med::cfg::KeyboardAdvanceRightCmds),
        CfgCheck(1075, med::cfg::KeyboardAdvanceWithSound),
        slider,
        number,
        CfgCheck(1078, med::cfg::KeyboardClearSkippedNotesSpacing),
        CfgCheck(1079, med::cfg::KeyboardAutoRoundSpacing),
        CfgCheck(1080, med::cfg::KeyboardPolyphonicPlay),
        CfgCheck(1081, med::cfg::KeyboardF610JumpToHighlightedLines),
    };
}

} // namespace

Dlg119::Dlg119() : BoundDialog(119, table()) {}

// 0x449540 cmd_dialog119
void cmd_dialog119()
{
    ShowModeless<Dlg119>(119);
}

MED_UI_STARTUP(60)
{
    commands::Register(40075, {cmd_dialog119});
}

} // namespace settings
