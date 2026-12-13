#include "synthed/SynthEdVolDlg.h"

#include "synthed/SynthEdDlg.h"

#include <med/Config.h>

namespace synthed {

SynthEdVolDlg::SynthEdVolDlg() : ui::Dialog(144)
{
}

void SynthEdVolDlg::refresh()
{
    const int v = med::Config::getValue(2102);
    SetInt(1282, v);
    SetPos(1283, v);
}

// MDialog::initControls: the up-down's range is MED.cfg 2102's.
void SynthEdVolDlg::OnInit()
{
    if (const med::ConfigEntry* e = med::Config::findById(2102))
        SetRange(1283, e->min, e->max);
    refresh();
}

// DialogManager::handleScroll: the up-down sets the option (0x44F6E0,
// Config::set quiet).
void SynthEdVolDlg::OnScroll(int id, int pos)
{
    if (id != 1283)
        return;
    med::Config::set(2102, pos, true);
    refresh();
}

// MDialog::onCommand (0x4526F0): IDOK closes and calls onOK.
void SynthEdVolDlg::OnCommand(int id, int code)
{
    if (id == ui::IDOK && code == ui::BN_CLICKED) {
        SynthEdDlg::ApplyVolume();
        End(ui::IDOK);
        return;
    }
    ui::Dialog::OnCommand(id, code);
}

} // namespace synthed
