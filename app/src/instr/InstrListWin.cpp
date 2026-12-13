#include "instr/InstrListWin.h"

#include "App.h"
#include "Commands.h"
#include "instr/InstrCommands.h"
#include "instr/InstrCommon.h"
#include "panels/Panels.h"
#include "ui/HostEvents.h"
#include "ui/Startup.h"

#include <med/Host.h>
#include <med/Sample.h>
#include <med/Song.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

namespace instr {

namespace {

InstrListWin* g_window = nullptr;   // g_app+24004
std::unique_ptr<InstrListWin> g_owned;
// the rows as the list view holds them
std::vector<std::vector<std::string>> g_rows(63, std::vector<std::string>(9));
// the song the rows were filled from (the port's: MED's song replacement
// went through the window's own messages)
const med::Song* g_shownSong = nullptr;

const InstrListUi& Ui() { return (*TheApp().ui)->global<InstrListUi>(); }

} // namespace

InstrListWin* InstrListWin::Instance()
{
    return g_window;
}

// 0x468AA0
InstrListWin::InstrListWin() = default;

// 0x4691C0
InstrListWin::~InstrListWin()
{
    if (g_window == this)
        g_window = nullptr;
}

// 0x4697D0
void InstrListWin::Create()
{
    g_window = this;
    Ui().set_title(slint::SharedString(med::loadStr(637)));
    // the titles (" # ", Name, Mem Use, Loop Start, Loop Length, Loop,
    // Transpose, Finetune, Volume); each column its title's width + 16, the
    // name column what is left of the 560 px window
    const int titleIds[9] = {639, 504, 638, 505, 506, 507, 508, 509, 510};
    std::vector<WinColumn> cols;
    float others = 0;
    for (int i = 0; i < 9; i++) {
        WinColumn c;
        const std::string t = med::loadStr(titleIds[i]);
        c.title = slint::SharedString(t);
        c.width = 7.0f * float(t.size()) + 16.0f;
        if (i != 1)
            others += c.width;
        cols.push_back(c);
    }
    cols[1].width = std::max(120.0f, 560.0f - 4 - others - 17);
    Ui().set_columns(std::make_shared<slint::VectorModel<WinColumn>>(cols));
    Ui().set_list_width(others + cols[1].width);
    for (unsigned k = 0; k < 63; k++)
        UpdateRow(k);
    pushRows();
    if (med::Song* s = CurSong())
        select(s->curInstrument);
    g_shownSong = CurSong();
}

// 0x468B00
void InstrListWin::OnSize(float w, float h)
{
    (void)w;
    (void)h;
}

// 0x468B40
void InstrListWin::OnNotify(int row)
{
    if (row == -1)
        return;
    if (med::Song* s = CurSong())
        s->setCurrentInstrument(row);
}

// 0x469210
void InstrListWin::UpdateRow(unsigned instrIdx)
{
    med::Song* song = CurSong();
    if (!song || instrIdx >= 63)
        return;
    const med::Instrument* in = song->instrument(instrIdx);
    const med::Sample* smp = in ? in->sample() : nullptr;
    const med::SampleData* d = smp ? smp->data.get() : nullptr;
    std::vector<std::string>& row = g_rows[instrIdx];
    for (unsigned i = 0; i < 9; i++) {
        std::string text;
        switch (i) {
        case 0:
            text = Format("%02lX", long(instrIdx + 1));
            break;
        case 1:
            text = in ? in->name : std::string();
            break;
        case 2:
            if (d)
                text = Format("%ld", long(d->length * ((smp->is16Bit != 0) + 1) * ((d->numChannels == 2) + 1)));
            break;
        case 3:
            if (d && d->loop)
                text = Format("%ld", long(d->loopStart));
            break;
        case 4:
            if (d && d->loop)
                text = Format("%ld", long(d->loopEnd - d->loopStart));
            break;
        case 5:
            if (d && d->loop)
                text = med::loadStr(d->pingPong ? 512 : 511);
            break;
        case 6:
            text = Format("%d", in ? int(in->transpose) : 0);
            break;
        case 7:
            text = Format("%d", in ? int(in->fineTune) : 0);
            break;
        case 8:
            text = Format("%d", in ? int(in->volume) : 0);
            break;
        }
        row[i] = text;   // LVM_SETITEMTEXT
    }
}

// 0x469430: WM_SETREDRAW off, the rows, on
void InstrListWin::UpdateAllRows()
{
    for (unsigned i = 0; i < 63; i++)
        UpdateRow(i);
    pushRows();
    g_shownSong = CurSong();
}

// 0x469B10
int InstrListWin::WndProc(unsigned msg, int instr)
{
    switch (msg) {
    case 0x8100:
        // LVM_SETITEMSTATE (selected, focused), LVM_ENSUREVISIBLE
        if (CurSong() != g_shownSong)
            UpdateAllRows();
        select(instr);
        return 0;
    case 0x8101:
        UpdateRow(unsigned(instr));
        pushRows();
        return 0;
    case 0x8102:
        UpdateAllRows();
        return 0;
    default:
        return 0;
    }
}

void InstrListWin::pushRows()
{
    std::vector<WinListRow> rows;
    for (const auto& r : g_rows) {
        WinListRow row;
        row.cells = std::make_shared<slint::VectorModel<slint::SharedString>>(
            std::vector<slint::SharedString>(r.begin(), r.end()));
        row.checked = false;
        rows.push_back(row);
    }
    Ui().set_rows(std::make_shared<slint::VectorModel<WinListRow>>(rows));
    TheApp().dirty = true;
}

void InstrListWin::select(int row)
{
    Ui().set_current(row);
    TheApp().dirty = true;
}

// cmd_instrumentList (0x448930, command 40045): the window, or the open one
// (MWindow::createWindow brings it to the front).
void CmdInstrumentList()
{
    panels::Show(panels::Id::InstrumentList, true);
}

MED_UI_STARTUP(60)
{
    commands::Register(40045, {CmdInstrumentList, nullptr, [] { return panels::Shown(panels::Id::InstrumentList); }});
    panels::OnShown(panels::Id::InstrumentList, [](bool shown) {
        if (shown) {
            g_owned = std::make_unique<InstrListWin>();
            g_owned->Create();
        } else {
            g_owned.reset();
        }
    });
    Ui().on_clicked([](int row) {
        if (InstrListWin* w = InstrListWin::Instance())
            w->OnNotify(row);
    });
    // Song+10384: the messages libmed sends the list
    ui::OnInstrMsg(med::InstrWindow::InstrumentList, [](med::InstrMsg msg, uintptr_t, intptr_t lParam) {
        if (InstrListWin* w = InstrListWin::Instance())
            w->WndProc(unsigned(msg), int(lParam));
    });
    // a new song, or all instruments changed: every row (the port's; MED's
    // song loader sent 0x8102)
    auto all = [](uintptr_t, intptr_t) {
        if (InstrListWin* w = InstrListWin::Instance())
            w->UpdateAllRows();
    };
    ui::OnMainMsg(med::MainMsg::SongChanged, all);
    ui::OnMainMsg(med::MainMsg::InstrumentsChanged, all);
    ui::OnMainMsg(med::MainMsg::InstrumentChanged, [](uintptr_t wParam, intptr_t) {
        if (InstrListWin* w = InstrListWin::Instance())
            w->WndProc(0x8101, int(wParam));
    });
}

} // namespace instr
