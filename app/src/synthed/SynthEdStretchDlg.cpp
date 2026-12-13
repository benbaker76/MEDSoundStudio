#include "synthed/SynthEdStretchDlg.h"

#include "synthed/SynthEdDlg.h"

#include <med/Config.h>

namespace synthed {

SynthEdStretchDlg::SynthEdStretchDlg() : ui::Dialog(145)
{
}

void SynthEdStretchDlg::refresh()
{
    const int v = med::Config::getValue(2103);
    SetInt(1284, v);
    SetPos(1285, v);
}

// MDialog::initControls: the up-down's range is MED.cfg 2103's.
void SynthEdStretchDlg::OnInit()
{
    if (const med::ConfigEntry* e = med::Config::findById(2103))
        SetRange(1285, e->min, e->max);
    refresh();
}

// DialogManager::handleScroll: the up-down sets the option (0x44F6E0,
// Config::set quiet).
void SynthEdStretchDlg::OnScroll(int id, int pos)
{
    if (id != 1285)
        return;
    med::Config::set(2103, pos, true);
    refresh();
}

// MDialog::onCommand (0x4526F0): IDOK closes and calls onOK.
void SynthEdStretchDlg::OnCommand(int id, int code)
{
    if (id == ui::IDOK && code == ui::BN_CLICKED) {
        SynthEdDlg::ApplyStretch();
        End(ui::IDOK);
        return;
    }
    ui::Dialog::OnCommand(id, code);
}

} // namespace synthed
