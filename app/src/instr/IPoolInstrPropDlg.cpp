#include "instr/IPoolInstrPropDlg.h"

#include "instr/IPoolWin.h"

#include <med/InstrPool.h>

namespace instr {

namespace {

constexpr int kDialogId = 148;

// g_ipoolHelpFields (0xD53488)
constexpr int kHelpFields[] = {1316, 1318, 1319, 1323, 1324, 1320, 1321, 1322};

// WindowList::findById(4) and the window's +44: the selected entry.
med::IPoolEntry* Entry()
{
    IPoolWin* w = IPoolWin::Instance();
    return w ? w->SelectedEntry() : nullptr;
}

// SendMessage(pool window, 0x8104, entry, columns)
void EntryChanged(unsigned columns)
{
    IPoolWin* w = IPoolWin::Instance();
    if (w && w->SelectedEntry())
        w->OnUserMessage(0x8104, reinterpret_cast<uintptr_t>(w->SelectedEntry()), intptr_t(columns));
}

std::vector<CtrlDesc> BuildTable()
{
    std::vector<CtrlDesc> t;
    // 1316 the name (at most 80): 0x469770 / 0x468690 (message 0x8105)
    {
        CtrlDesc d{1316, CtrlType::Text};
        d.getText = [](bool& en) -> std::string {
            med::IPoolEntry* e = Entry();
            en = e != nullptr;
            return e ? e->name : std::string();
        };
        d.setText = [](const std::string& name) {
            IPoolWin* w = IPoolWin::Instance();
            if (w && w->SelectedEntry()) {
                const std::string text = name.substr(0, 80);
                w->OnUserMessage(0x8105, reinterpret_cast<uintptr_t>(w->SelectedEntry()),
                                 reinterpret_cast<intptr_t>(text.c_str()));
            }
        };
        d.max = 80;
        t.push_back(std::move(d));
    }
    // 1318 loop start: 0x4686D0 / 0x468710 (columns 1)
    {
        CtrlDesc d{1318, CtrlType::Unsigned};
        d.get = [](bool& en) {
            med::IPoolEntry* e = Entry();
            en = e != nullptr;
            return e ? e->loopStart : 0;
        };
        d.set = [](int v) {
            if (med::IPoolEntry* e = Entry()) {
                e->loopStart = v;
                EntryChanged(1);
            }
        };
        t.push_back(std::move(d));
    }
    // 1319 loop length: 0x468750 / 0x468790 (columns 2)
    {
        CtrlDesc d{1319, CtrlType::Unsigned};
        d.get = [](bool& en) {
            med::IPoolEntry* e = Entry();
            en = e != nullptr;
            return e ? e->loopLength : 0;
        };
        d.set = [](int v) {
            if (med::IPoolEntry* e = Entry()) {
                e->loopLength = v;
                EntryChanged(2);
            }
        };
        t.push_back(std::move(d));
    }
    // 1323 "Loop On" / 1324 "Ping-Pong": 0x468950 / 0x468990, 0x4689E0 /
    // 0x468A20 (columns 0x20)
    for (int bit = 0; bit < 2; bit++) {
        CtrlDesc d{bit ? 1324 : 1323, CtrlType::Check};
        d.get = [bit](bool& en) {
            med::IPoolEntry* e = Entry();
            en = e != nullptr;
            return e ? (e->flags >> bit) & 1 : 0;
        };
        d.set = [bit](int v) {
            if (med::IPoolEntry* e = Entry()) {
                if (v)
                    e->flags |= uint8_t(1 << bit);
                else
                    e->flags &= uint8_t(~(1 << bit));
                EntryChanged(0x20);
            }
        };
        t.push_back(std::move(d));
    }
    // 1320 volume (0..127), up-down 1325: 0x4687D0 / 0x468810 (columns 0x10)
    {
        CtrlDesc d{1320, CtrlType::Unsigned};
        d.get = [](bool& en) {
            med::IPoolEntry* e = Entry();
            en = e != nullptr;
            return e ? int(e->volume) : 0;
        };
        d.set = [](int v) {
            if (med::IPoolEntry* e = Entry()) {
                e->volume = uint8_t(v);
                EntryChanged(0x10);
            }
        };
        d.min = 0;
        d.max = 127;
        d.spin = 1325;
        t.push_back(std::move(d));
        t.push_back(CtrlDesc{1325, CtrlType::Spin});
    }
    // 1321 transpose (-128..127), up-down 1326: 0x468850 / 0x468890 (columns 4)
    {
        CtrlDesc d{1321, CtrlType::Signed};
        d.get = [](bool& en) {
            med::IPoolEntry* e = Entry();
            en = e != nullptr;
            return e ? int(e->transpose) : 0;
        };
        d.set = [](int v) {
            if (med::IPoolEntry* e = Entry()) {
                e->transpose = int8_t(v);
                EntryChanged(4);
            }
        };
        d.min = -128;
        d.max = 127;
        d.spin = 1326;
        t.push_back(std::move(d));
        t.push_back(CtrlDesc{1326, CtrlType::Spin});
    }
    // 1322 finetune (-8..7), up-down 1327: 0x4688D0 / 0x468910 (columns 8)
    {
        CtrlDesc d{1322, CtrlType::Signed};
        d.get = [](bool& en) {
            med::IPoolEntry* e = Entry();
            en = e != nullptr;
            return e ? int(e->fineTune) : 0;
        };
        d.set = [](int v) {
            if (med::IPoolEntry* e = Entry()) {
                e->fineTune = int8_t(v);
                EntryChanged(8);
            }
        };
        d.min = -8;
        d.max = 7;
        d.spin = 1327;
        t.push_back(std::move(d));
        t.push_back(CtrlDesc{1327, CtrlType::Spin});
    }
    return t;
}

} // namespace

// 0x468A70
IPoolInstrPropDlg::IPoolInstrPropDlg() : ui::Dialog(kDialogId), table_(BuildTable())
{
    SetModal(false);
}

void IPoolInstrPropDlg::OnInit()
{
    table_.InitControls(*this);
    table_.RefreshAll(*this);
}

void IPoolInstrPropDlg::OnCommand(int id, int code)
{
    if (table_.HandleCommand(*this, id, code))
        return;
    ui::Dialog::OnCommand(id, code);
}

void IPoolInstrPropDlg::OnScroll(int id, int pos)
{
    table_.HandleScroll(*this, id, pos);
}

void IPoolInstrPropDlg::RefreshFields()
{
    auto* d = ui::OpenDialogAs<IPoolInstrPropDlg>(kDialogId);
    if (!d)
        return;
    for (int id : kHelpFields)
        d->InstrControlTable().RefreshControl(*d, id);
}

} // namespace instr
