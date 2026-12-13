#include "dialogs/song/PlaySeqDlg.h"

#include "dialogs/MessageBox.h"
#include "dialogs/song/PlaySeqCmdDlg.h"
#include "dialogs/song/SongHelpers.h"
#include "LangStrings.h"

#include <med/AppState.h>
#include <med/Host.h>
#include <med/Player.h>

#include <cstdio>

namespace song {

namespace {

constexpr int kDlg = 120, kList = 1082;

med::PlaySeqEntry* EntryAt(unsigned idx)
{
    med::PlaySeq* ps = CurPlaySeq();
    return ps && idx < ps->entries.size() ? ps->entries[idx].get() : nullptr;
}

// 0x48D4E0 PlaySeqDlg::onSelect: the up-down 1084 picks the playing sequence.
void SelectPlaySeq(int idx)
{
    med::SubSong* ss = CurSubSong();
    if (!ss)
        return;
    med::PlayPosition p(ss->position);
    p.setPlaySeq(idx);
    ss->setPosition(p);
    med::host().notify(med::MainMsg::SongChanged);
    SyncPlayer();
}

// 0x48E610 PlaySeqDlg::clampPlaySeqSpin: the up-down's position, at most
// the last playing sequence.
int ClampPlaySeqSpin(int pos)
{
    med::SubSong* ss = CurSubSong();
    if (!ss)
        return 0;
    const unsigned n = unsigned(ss->playSeqs.size());
    if (unsigned(pos) >= n)
        pos = int(n) - 1;
    return pos;
}

// 0x48F070 PlaySeqDlg::insertNewPlaySeq: a sequence with one entry {0, 0}
// at the current sequence's index.
void InsertNewPlaySeq()
{
    med::SubSong* ss = CurSubSong();
    if (!ss)
        return;
    auto ps = std::make_unique<med::PlaySeq>();
    ps->entries.push_back(std::make_unique<med::PlaySeqEntry>());
    ss->insertPlaySeq(std::move(ps), unsigned(PosField(&med::PlayPosition::playSeq)));
}

// 0x48F160 PlaySeqDlg::appendNewPlaySeq
void AppendNewPlaySeq()
{
    med::SubSong* ss = CurSubSong();
    if (!ss)
        return;
    auto ps = std::make_unique<med::PlaySeq>();
    ps->entries.push_back(std::make_unique<med::PlaySeqEntry>());
    ss->appendPlaySeq(std::move(ps));
}

// 0x48F220 PlaySeqDlg::clearPlaySeq: after a question (text 374) when the
// sequence has more than one entry: position 0, every entry but the first
// deleted, the first plays block 0.
void ClearPlaySeqNow()
{
    med::SubSong* ss = CurSubSong();
    med::PlaySeq* ps = CurPlaySeq();
    if (!ss || !ps)
        return;
    std::lock_guard<std::recursive_mutex> g(ss->position.lock);
    med::PlayPosition p(ss->position);
    p.setPlaySeqPos(0);
    ss->setPosition(p);
    while (ps->entries.size() > 1)
        ps->entries.erase(ps->entries.begin() + 1);
    if (!ps->entries.empty())
        ps->entries[0]->value = 0;
    med::host().notify(med::MainMsg::RefreshPosition);
    RefreshSeqDialogs(true);
}

void ClearPlaySeq()
{
    med::PlaySeq* ps = CurPlaySeq();
    if (!CurSubSong() || !ps)
        return;
    if (ps->entries.size() <= 1) {
        ClearPlaySeqNow();
        return;
    }
    // msgBoxStr(0x176, MB_OKCANCEL | MB_ICONQUESTION) == IDOK
    ui::MessageBox(strings::Get(374), strings::Get(284), ui::MB_OKCANCEL | ui::MB_ICONQUESTION, [](int r) {
        if (r == ui::IDOK)
            ClearPlaySeqNow();
    });
}

// 0x48ED70 PlaySeqDlg::getSelectedBlockNum
int GetSelectedBlockNum(bool* en)
{
    if (CurSong()) {
        *en = true;
        med::PlaySeqEntry* e = EntryAt(unsigned(SeqDlg::GetSelection(kDlg)));
        if (e && e->type <= 0)
            return e->value + 1;
    }
    *en = false;
    return 0;
}

// 0x48EE40 PlaySeqDlg::setSelectedBlockNum: clamped to 1..blocks (text 294
// "This is the final block in the song." when it had to be).
void SetSelectedBlockNum(int num)
{
    med::SubSong* ss = CurSubSong();
    if (!ss)
        return;
    const unsigned n = unsigned(ss->blocks.size());
    const unsigned a = unsigned(num);
    unsigned v;
    if ((n >= a ? a : n) <= 1)
        v = 1;
    else
        v = n >= a ? a : n;
    med::PlaySeqEntry* e = EntryAt(unsigned(SeqDlg::GetSelection(kDlg)));
    if (e)
        e->value = int(v) - 1;
    if (PlaySeqDlg* d = ui::OpenDialogAs<PlaySeqDlg>(kDlg))   // 0x504: the item again
        d->RefreshControl(kList);
    if (v != a)
        throw SetValInvalidRange(strings::Get(294));
}

} // namespace

// 0x48D300
PlaySeqDlg::PlaySeqDlg() : SeqDlg(kDlg, kList, 1097, 1095, 1096)
{
    SetModal(false);
    table_ = Table();
}

std::vector<CtrlDesc> PlaySeqDlg::Table()
{
    std::vector<CtrlDesc> t;
    CtrlDesc d;

    // 1083: "%ld/%ld" current sequence / sequences (0x48E590)
    d = {};
    d.id = 1083;
    d.type = CtrlString;
    d.getText = [](bool* en) -> std::string {
        med::SubSong* ss = CurSubSong();
        *en = ss != nullptr;
        if (!ss)
            return {};
        char buf[48];   // MED: 12
        std::snprintf(buf, sizeof buf, "%ld/%ld", long(PosField(&med::PlayPosition::playSeq) + 1),
                      long(ss->playSeqs.size()));
        return buf;
    };
    t.push_back(d);

    // 1084: the sequence (0x48D4A0 / onSelect 0x48D4E0 / clampPlaySeqSpin 0x48E610; init 0x48D5B0 0..0x7FFF)
    d = {};
    d.id = 1084;
    d.type = CtrlSpinAlone;
    d.get = [](bool* en) {
        *en = true;
        return CurSong() ? PosField(&med::PlayPosition::playSeq) : 0;
    };
    d.set = [](int v) { SelectPlaySeq(ClampPlaySeqSpin(v)); };
    d.init = [this] { SetRange(1084, 0, 0x7FFF); };
    t.push_back(d);

    t.push_back(CtrlDesc::Button(1085, InsertNewPlaySeq));    // 0x48F070
    t.push_back(CtrlDesc::Button(1086, AppendNewPlaySeq));    // 0x48F160
    t.push_back(CtrlDesc::Button(1087, [] {                   // 0x48D620
        if (med::SubSong* ss = CurSubSong())
            ss->deletePlaySeq(unsigned(PosField(&med::PlayPosition::playSeq)));
    }));

    // 1088: the sequence's name (0x48ECF0 / 0x48EC70), 31 characters
    d = {};
    d.id = 1088;
    d.type = CtrlString;
    d.limitText = 31;
    d.getText = [](bool* en) -> std::string {
        *en = CurSong() != nullptr;
        med::PlaySeq* ps = CurPlaySeq();
        return ps ? ps->name : std::string();
    };
    d.setText = [](const std::string& s) {
        if (med::PlaySeq* ps = CurPlaySeq())
            ps->setName(s);
        RefreshEverywhere(1106);
    };
    t.push_back(d);

    t.push_back(CtrlDesc::Button(1089, InsertEntry));         // 0x48D670
    t.push_back(CtrlDesc::Button(1091, AppendEntry));         // 0x48D730
    t.push_back(CtrlDesc::Button(1092, [] {                   // 0x48D7D0
        if (med::SubSong* ss = CurSubSong())
            ss->deletePlaySeqEntry(unsigned(PosField(&med::PlayPosition::playSeq)), unsigned(GetSelection(kDlg)));
    }));
    t.push_back(CtrlDesc::Button(1090, ClearPlaySeq));        // 0x48F220

    // 1095: position of the selection, 1-based (0x48D5D0)
    d = {};
    d.id = 1095;
    d.type = CtrlUnsigned;
    d.get = [](bool* en) {
        *en = CurSong() != nullptr;
        return *en ? GetSelection(kDlg) + 1 : 0;
    };
    t.push_back(d);

    // 1096 / 1097: block of the selected entry
    d = {};
    d.id = 1096;
    d.type = CtrlUnsigned;
    d.get = GetSelectedBlockNum;
    d.set = SetSelectedBlockNum;
    t.push_back(d);
    t.push_back(CtrlDesc::Spin(1097));

    t.push_back(CtrlDesc::Button(1094, [this] { SetTopIndex(0); }));            // 0x48D830
    t.push_back(CtrlDesc::Button(1093, [this] { SetTopIndex(count_ - 1); }));   // 0x48D850 scrollToEnd
    t.push_back(CtrlDesc::Button(1099, [] { PlaySeqCmdDlg::InsertCommand(); })); // 0x48E3F0
    t.push_back(CtrlDesc::Button(1101, [] { PlaySeqCmdDlg::AppendCommand(); })); // 0x48E480
    t.push_back(CtrlDesc::Button(1103, [] { PlaySeqCmdDlg::Run(); }));           // 0x48E350

    // 1082: the list (0x48D480 / refreshList 0x48EF60)
    d = {};
    d.id = kList;
    d.type = CtrlCustom;
    d.get = [](bool* en) {
        *en = CurSong() != nullptr;
        return 0;
    };
    d.put = [this](int) { RefreshList(); };
    t.push_back(d);
    return t;
}

// 0x48EF60 PlaySeqDlg::refreshList
void PlaySeqDlg::RefreshList()
{
    med::PlaySeq* ps = CurPlaySeq();
    if (!CurSong())
        return;
    current_ = PosField(&med::PlayPosition::playSeqPos);   // 0x501 (1, playSeqPos)
    FillList(ps ? int(ps->entries.size()) : 0);
    RefreshControl(1095);
    RefreshControl(1096);
}

// 0x48D3F0
void PlaySeqDlg::Refresh()
{
    if (CurSong())
        if (PlaySeqDlg* d = ui::OpenDialogAs<PlaySeqDlg>(kDlg))
            d->UpdateCurrentMarker();
    RefreshEverywhere(1095);
    RefreshEverywhere(1096);
    RefreshEverywhere(1345);
    RefreshEverywhere(1346);
}

// 0x48D380
void PlaySeqDlg::UpdateCommandStates()
{
    RefreshEverywhere(1345);
    RefreshEverywhere(1346);
}

// 0x48D3B0
int PlaySeqDlg::GetCurrentIndex()
{
    return PosField(&med::PlayPosition::playSeqPos);
}

// 0x48D670
void PlaySeqDlg::InsertEntry()
{
    med::SubSong* ss = CurSubSong();
    if (!ss)
        return;
    auto e = std::make_unique<med::PlaySeqEntry>();
    e->value = PosField(&med::PlayPosition::block);
    e->type = 0;
    const int pos = GetSelection(kDlg);
    ss->insertPlaySeqEntry(std::move(e), unsigned(PosField(&med::PlayPosition::playSeq)), unsigned(pos));
}

// 0x48D730
void PlaySeqDlg::AppendEntry()
{
    med::SubSong* ss = CurSubSong();
    if (!ss)
        return;
    auto e = std::make_unique<med::PlaySeqEntry>();
    e->value = PosField(&med::PlayPosition::block);
    e->type = 0;
    ss->appendPlaySeqEntry(std::move(e), unsigned(PosField(&med::PlayPosition::playSeq)));
}

// 0x48E9D0 PlaySeqDlg::onSelectEntry: position idx of the sequence, its block, line 0.
void PlaySeqDlg::OnSelect(int index)
{
    med::SubSong* ss = CurSubSong();
    if (!ss)
        return;
    med::PlayPosition p(ss->position);
    med::PlaySeqEntry* e = EntryAt(unsigned(index));
    p.set(-1, -1, index, e ? e->value : 0, 0);
    ss->setPosition(p);
    SyncPlayer();
}

// 0x48EAF0: block number + 1 of a block entry, else 0.
int PlaySeqDlg::GetItemValue(int index)
{
    med::PlaySeqEntry* e = EntryAt(unsigned(index));
    if (!e)
        return 0;
    return e->type <= 0 ? e->value + 1 : 0;
}

// 0x48EB70: a command entry's text (537 STOP, 539 "Go to position: %ld"),
// else the block's name.
std::string PlaySeqDlg::GetItemText(int value, int index)
{
    med::SubSong* ss = CurSubSong();
    if (!ss)
        return {};
    if (value == -1) {
        med::PlaySeqEntry* e = EntryAt(unsigned(index));
        if (!e)
            return {};
        if (e->type == 1)
            return strings::Get(537);
        if (e->type == 2) {
            char buf[100];
            std::snprintf(buf, sizeof buf, strings::Get(539).c_str(), long(e->value + 1));
            return buf;
        }
        return {};
    }
    if (unsigned(value) < ss->blocks.size())
        return ss->blocks[size_t(value)]->name;
    return {};
}

} // namespace song
