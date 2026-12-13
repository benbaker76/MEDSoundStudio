#include "dialogs/song/PlaySeqCmdDlg.h"

#include "dialogs/song/PlaySeqDlg.h"
#include "LangStrings.h"

namespace song {

namespace {

constexpr int kSeqDlg = 120, kSeqList = 1082;

// 0xD54EE4: combo index of an entry type; 0xD54EF0: entry type of a combo
// index (0 none, 1 "Go to position" = type 2, 2 "Stop playing" = type 1).
constexpr int kIndexOfType[3] = {0, 2, 1};
constexpr int kTypeOfIndex[3] = {0, 2, 1};

med::PlaySeqEntry* SelectedEntry()
{
    med::PlaySeq* ps = CurPlaySeq();
    const unsigned sel = unsigned(SeqDlg::GetSelection(kSeqDlg));
    return ps && sel < ps->entries.size() ? ps->entries[sel].get() : nullptr;
}

void RefreshSeqList()
{
    if (PlaySeqDlg* d = ui::OpenDialogAs<PlaySeqDlg>(kSeqDlg))
        d->RefreshControl(kSeqList);
}

} // namespace

PlaySeqCmdDlg::PlaySeqCmdDlg() : CtrlDescDialog(154, {})
{
    SetModal(false);
    table_ = Table();
}

std::vector<CtrlDesc> PlaySeqCmdDlg::Table()
{
    std::vector<CtrlDesc> t;
    CtrlDesc d;

    // 1345: the command (0x48F420 / 0x48F710 / 0x48F4C0; init 0x48D8C0)
    d.id = 1345;
    d.type = CtrlCombo;   // its writer also sets the range (0x48F710)
    d.get = [](bool* en) {
        *en = true;
        if (!CurSong())
            return 0;
        med::PlaySeqEntry* e = SelectedEntry();
        return e && e->type > 0 && e->type <= 2 ? kIndexOfType[e->type] : 0;
    };
    d.put = [this](int v) {
        UpdatePlaySeqSpinRange(v);
        SetCurSel(1345, v);
    };
    d.set = [](int v) {   // 0x48F4C0
        if (!CurSong() || v < 0 || v > 2)
            return;
        med::PlaySeqEntry* e = SelectedEntry();
        if (e && e->type != kTypeOfIndex[v]) {
            e->type = kTypeOfIndex[v];
            e->value = 0;
            UpdatePlaySeqSpinRange(v);
            RefreshSeqList();
            RefreshEverywhere(1346);
        }
    };
    d.init = [this] {
        ResetContent(1345);
        AddString(1345, strings::Get(536));
        AddString(1345, strings::Get(538));
        AddString(1345, strings::Get(537));
    };
    t.push_back(d);

    // 1346: the position of a POSJUMP, 1-based (0x48F5A0 / 0x48F660)
    d = {};
    d.id = 1346;
    d.type = CtrlSigned;
    d.get = [](bool* en) {
        *en = false;
        if (!CurSong())
            return 0;
        med::PlaySeqEntry* e = SelectedEntry();
        if (e && e->type == 2) {   // {0, 0, 1}[type]
            *en = true;
            return e->value + 1;
        }
        return 0;
    };
    d.set = [](int v) {
        med::PlaySeqEntry* e = SelectedEntry();
        if (e && e->type > 0) {
            e->value = v - 1;
            RefreshSeqList();
        }
    };
    t.push_back(d);
    t.push_back(CtrlDesc::Spin(1348));
    return t;
}

// 0x48E350
void PlaySeqCmdDlg::Run()
{
    if (!ui::OpenDialog(kSeqDlg))
        return;
    ui::Dialog::Show(std::make_unique<PlaySeqCmdDlg>());
}

// 0x48E3F0
void PlaySeqCmdDlg::InsertCommand()
{
    PlaySeqDlg* seq = ui::OpenDialogAs<PlaySeqDlg>(kSeqDlg);
    const int sel = SeqDlg::GetSelection(kSeqDlg);
    PlaySeqDlg::InsertEntry();
    // MED's SendMessage chain had refreshed the list by now
    if (seq) {
        seq->RefreshControl(kSeqList);
        seq->SetCurSel(kSeqList, sel);
    }
    Run();
}

// 0x48E480
void PlaySeqCmdDlg::AppendCommand()
{
    PlaySeqDlg::AppendEntry();
    if (PlaySeqDlg* seq = ui::OpenDialogAs<PlaySeqDlg>(kSeqDlg)) {
        seq->RefreshControl(kSeqList);
        seq->SetCurSel(kSeqList, seq->Count(kSeqList) - 1);
    }
    Run();
}

// 0x48F3B0
void PlaySeqCmdDlg::UpdatePlaySeqSpinRange(int sel)
{
    int lo = 0, hi = 0;
    if (sel == 1) {
        lo = 1;
        med::PlaySeq* ps = CurSong() ? CurPlaySeq() : nullptr;
        hi = ps ? int(ps->entries.size()) : 1;
    } else if (sel != 0 && sel != 2) {
        lo = hi = sel;
    }
    PlaySeqCmdDlg* d = ui::OpenDialogAs<PlaySeqCmdDlg>(154);
    if (!d)
        return;
    const int i = d->find(1346);
    if (i >= 0) {
        d->table_[size_t(i)].min = lo;
        d->table_[size_t(i)].max = hi;
    }
    d->SetRange(1348, lo, hi);
}

} // namespace song
