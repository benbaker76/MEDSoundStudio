// DisplaySettingsDlg (DIALOG 157 "Display settings"), its control table
// D52748 (Dlg::getControlTable_D52748 0x458310) and cmd_displaySettings.
//
// The tracker font is io.config's med::trackerFont() ("Display Options:
// Tracker Font", MED's TrackerWin::fontInfo / setFont on g_app+676); a
// change is announced with MainMsg::TrackerDisplay for the tracker view.
// MED's ChooseFont is a menu of point sizes here: the views have one
// monospaced font, its size is what can change.
#include "dialogs/settings/BoundDialog.h"

#include "Commands.h"
#include "ui/PopupMenu.h"
#include "ui/Startup.h"

#include <med/Config.h>
#include <med/Host.h>

#include <cstdio>

namespace settings {

class DisplaySettingsDlg : public BoundDialog {
public:
    // 0x457050 (registered OctaColorSelectClass: ColorSelectCtrl.cpp)
    DisplaySettingsDlg();

    // 0x4570D0 (symbols: chooseFont): ChooseFont seeded with the tracker
    // font; the new face and size to the tracker, 1376 refreshed.
    static void chooseFont();
    // 0x457220: "%s (%ld)" of the tracker font's face and size, or string
    // 395 ("Default fixed-pitch font").
    static std::string fontDescription(int, bool& ok);
};

namespace {

// TrackerWin::setFont 0x4ADDF0 (ui.tracker): the font, then the views.
void setTrackerFont(const std::string& face, int32_t size, int32_t height)
{
    med::TrackerFont& f = med::trackerFont();
    f.face = face.substr(0, 32);
    f.lineHeight = size;
    f.fontHeight = height;
    med::host().notify(med::MainMsg::TrackerDisplay);
}

// 0x4571F0 "Default": TrackerWin::setFont(0, 0, 0), 1376 refreshed.
void defaultFont()
{
    setTrackerFont("", 0, 0);
    RefreshControl(1376);
}

// 0x4576D0 / 0x4576F0: 0x501 / 0x500 to the OctaColorSelectClass control.
void showColor(ui::Dialog& d, int id, int32_t v)
{
    if (ui::CustomControl* c = d.CustomAt(id))
        c->Message(0x501, 0, intptr_t(uint32_t(v)));
}

int32_t readColor(ui::Dialog& d, int id)
{
    uint32_t v = 0;
    if (ui::CustomControl* c = d.CustomAt(id))
        c->Message(0x500, 0, reinterpret_cast<intptr_t>(&v));
    return int32_t(v);
}

CtrlDesc color(int id, int setting)
{
    CtrlDesc d = CfgCheck(id, setting);
    d.type = Ctl::Custom;
    d.show = showColor;
    d.read = readColor;
    return d;
}

std::vector<CtrlDesc> table()
{
    CtrlDesc font;
    font.id = 1376;
    font.type = Ctl::Text;
    font.text = DisplaySettingsDlg::fontDescription;
    return {
        Button(1368, DisplaySettingsDlg::chooseFont),
        Button(1375, defaultFont),
        font,
        CfgCheck(1366, med::cfg::DisplayOptionsLineNumberingStartsAt1),
        CfgCheck(1367, med::cfg::DisplayOptionsNoLeading0sInLineNumbers),
        color(1377, med::cfg::DisplayOptionsColorBackground),
        color(1378, med::cfg::DisplayOptionsColorNote),
        color(1380, med::cfg::DisplayOptionsColorInstrNum),
        color(1382, med::cfg::DisplayOptionsColorCommand),
        color(1384, med::cfg::DisplayOptionsColorLevel1),
        color(1386, med::cfg::DisplayOptionsColorLevel2),
        color(1388, med::cfg::DisplayOptionsColorSelection),
        CfgSigned(1369, med::cfg::DisplayOptionsGapInstrNumCommand), SpinOf(1372),
        CfgSigned(1370, med::cfg::DisplayOptionsGapCommandLevel), SpinOf(1374),
        CfgSigned(1371, med::cfg::DisplayOptionsGapLevelBytes), SpinOf(1373),
    };
}

} // namespace

DisplaySettingsDlg::DisplaySettingsDlg() : BoundDialog(157, table()) {}

void DisplaySettingsDlg::chooseFont()
{
    const med::TrackerFont cur = med::trackerFont();
    std::vector<ui::MenuItem> items;
    for (int size : {8, 9, 10, 11, 12, 14, 16, 18, 20, 22, 24}) {
        ui::MenuItem it;
        it.id = size;
        it.text = std::to_string(size) + " pt";
        it.checked = size == cur.lineHeight;
        items.push_back(it);
    }
    float x = 0, y = 0;
    MousePos(x, y);
    ui::PopupMenu(items, x, y, [cur](int size) {
        if (size <= 0)
            return;
        // the face MED's ChooseFont kept; LOGFONT height at 96 dpi
        setTrackerFont(cur.face.empty() ? "Courier New" : cur.face, size, -((size * 96 + 36) / 72));
        RefreshControl(1376);
    });
}

std::string DisplaySettingsDlg::fontDescription(int, bool& ok)
{
    ok = true;
    const med::TrackerFont& f = med::trackerFont();
    if (f.face.empty() || !f.lineHeight || !f.fontHeight)
        return med::loadStr(395);
    char buf[44];
    std::snprintf(buf, sizeof buf, "%s (%ld)", f.face.c_str(), long(f.lineHeight));
    return buf;
}

// 0x4494C0 cmd_displaySettings
void cmd_displaySettings()
{
    ShowModeless<DisplaySettingsDlg>(157);
}

MED_UI_STARTUP(60)
{
    commands::Register(40076, {cmd_displaySettings});
}

} // namespace settings
