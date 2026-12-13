// ProgKeysDlg (DIALOG 163 "Programmable Keys"), its control table D53E28
// (symbols: OctaMEDApp::getClassInfo 0x470BF0, at ProgKeysDlg's vftable
// +44) and cmd_progKeys: the 12 Shift+F keys (med::ProgKeys,
// app().progKeys), each a note and command written through a field mask or
// a range pasted at the cursor.
//
// The key's cell and mask are edited in control 1394, a
// TrackerCellAndMaskClass (ui.framework's port); its messages are MED's:
// 0x500 set (wParam -> note word, lParam -> command dword), 0x501 get
// (the same pointers), 0x502 set mask (lParam), 0x503 get mask (lParam ->
// mask), 0x504 set "is a range" (lParam). The pointers point at uintptr_t.
#include "dialogs/settings/BoundDialog.h"

#include "Commands.h"
#include "FileDialogs.h"
#include "ui/Startup.h"

#include <med/AppState.h>
#include <med/EditOps.h>
#include <med/Host.h>
#include <med/ProgKeys.h>

#include <cstdio>

namespace settings {

class ProgKeysDlg : public BoundDialog {
public:
    // 0x46F8B0 (MED registered TrackerCellAndMaskClass here)
    ProgKeysDlg();

    // 0x46FFB0: "Shift+F1" .. "Shift+F12" (strings 397 + 398).
    static void fillKeyCombo(ui::Dialog& d, int id);
    // 0x470060: the current key's note, command, mask and range flag into
    // the cell control.
    static void loadControls(ui::Dialog& d, int id, int32_t);
    // 0x4700F0: the cell control's note, command and mask into the current
    // key; its range dropped.
    static int32_t storeControls(ui::Dialog& d, int id);
};

namespace {

med::ProgKeys& keys()
{
    return *med::app().progKeys;
}

// OctaMEDApp::getField23992: the current key.
int32_t currentKey(int, bool& ok)
{
    ok = true;
    return keys().curKey;
}

// 0x46FF80: the key picked, the cell control refreshed.
void setCurrentKey(int, int32_t v)
{
    keys().curKey = v;
    RefreshControl(1394);
}

// 0x470050: the cell control's value (it reads the key itself).
int32_t cellValue(int, bool& ok)
{
    ok = true;
    return 0;
}

// 0x470AB0 "Pick Note": the note and command at the tracker cursor.
void pickNote()
{
    if (!med::app().curSong)
        return;
    med::progKeysGrabFromCursor(keys().curKey);
    RefreshControl(1394);
}

// 0x470260 "Pick Selection": the marked range becomes the key's range.
void pickSelection()
{
    std::unique_ptr<med::Block> r = med::app().editOps->extractRange();
    if (!r)
        return;
    keys().setRangeCurrent(std::move(r));
    RefreshControl(1394);
}

// 0x4702D0 "Pick Clipboard": a copy of the range buffer.
void pickClipboard()
{
    std::unique_ptr<med::Block> r = med::app().editOps->cloneBuffer();
    if (!r)
        return;
    keys().setRangeCurrent(std::move(r));
    RefreshControl(1394);
}

// 0x470340 "Load Keys...": FileReq (string 632, filter 17 "cfg"), then
// ProgKeys::load.
void loadKeys()
{
    files::Open({{med::loadStr(632), "cfg"}, {"All files", "*"}}, [](const std::string& path) {
        try {
            keys().load(path);
        } catch (const std::exception& e) {
            ReportError(e);
        }
        RefreshControl(1394);
    });
}

// 0x4703B0 "Save Keys...": default name "ProgKeys", string 633, ProgKeys::save.
void saveKeys()
{
    files::Save({{med::loadStr(633), "cfg"}}, "ProgKeys.cfg", [](const std::string& path) {
        try {
            keys().save(path);
        } catch (const std::exception& e) {
            ReportError(e);
        }
    });
}

std::vector<CtrlDesc> table()
{
    CtrlDesc key;
    key.id = 1393;
    key.type = Ctl::Combo;
    key.value = currentKey;
    key.set = setCurrentKey;
    key.init = ProgKeysDlg::fillKeyCombo;
    CtrlDesc cell;
    cell.id = 1394;
    cell.type = Ctl::Custom;
    cell.value = cellValue;
    cell.show = ProgKeysDlg::loadControls;
    cell.read = ProgKeysDlg::storeControls;
    return {
        key,
        cell,
        Button(1395, med::progKeysClearCurrent),
        Button(1396, pickNote),
        Button(1397, pickSelection),
        Button(1398, pickClipboard),
        Button(1399, loadKeys),
        Button(1400, saveKeys),
    };
}

} // namespace

ProgKeysDlg::ProgKeysDlg() : BoundDialog(163, table()) {}

void ProgKeysDlg::fillKeyCombo(ui::Dialog& d, int id)
{
    const std::string fmt = med::loadStr(397) + med::loadStr(398);
    std::vector<std::string> items;
    for (int i = 1; i <= 12; i++) {
        char buf[30];
        std::snprintf(buf, sizeof buf, fmt.c_str(), long(i));
        items.emplace_back(buf);
    }
    d.SetItems(id, items);
}

void ProgKeysDlg::loadControls(ui::Dialog& d, int id, int32_t)
{
    ui::CustomControl* c = d.CustomAt(id);
    if (!c)
        return;
    const med::ProgKeys& k = keys();
    uintptr_t note = k.getNoteCurrent();
    uintptr_t cmd = k.getCmdCurrent();
    c->Message(0x500, reinterpret_cast<uintptr_t>(&note), reinterpret_cast<intptr_t>(&cmd));
    c->Message(0x502, 0, intptr_t(uint16_t(k.getMaskCurrent())));
    c->Message(0x504, 0, k.isRangeCurrent() ? 1 : 0);
}

int32_t ProgKeysDlg::storeControls(ui::Dialog& d, int id)
{
    ui::CustomControl* c = d.CustomAt(id);
    if (!c)
        return 0;
    uintptr_t note = 0;
    uintptr_t cmd = 0;
    uintptr_t mask = 0;
    c->Message(0x501, reinterpret_cast<uintptr_t>(&note), reinterpret_cast<intptr_t>(&cmd));
    c->Message(0x503, 0, reinterpret_cast<intptr_t>(&mask));
    med::ProgKeys& k = keys();
    k.setNoteCurrent(uint16_t(note));
    k.setCmdCurrent(uint32_t(cmd));
    k.setMaskCurrent(int16_t(mask));
    k.clearRangeCurrent();
    return 0;
}

// 0x4495C0 cmd_progKeys
void cmd_progKeys()
{
    ShowModeless<ProgKeysDlg>(163);
}

MED_UI_STARTUP(60)
{
    commands::Register(40244, {cmd_progKeys});
}

} // namespace settings
