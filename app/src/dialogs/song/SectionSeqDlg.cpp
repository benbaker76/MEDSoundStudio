#include "dialogs/song/SectionSeqDlg.h"

#include "dialogs/MessageBox.h"
#include "dialogs/song/SongHelpers.h"
#include "LangStrings.h"

namespace song {

namespace {

constexpr int kDlg = 122, kList = 1106;

// 0x48E760: after a question (text 374) when there is more than one
// section: SubSong::resetSections.
void ClearSections()
{
    med::SubSong* ss = CurSubSong();
    if (!ss)
        return;
    if (ss->sections.size() <= 1) {
        ss->resetSections();
        RefreshSeqDialogs(true);
        return;
    }
    ui::MessageBox(strings::Get(374), strings::Get(284), ui::MB_OKCANCEL | ui::MB_ICONQUESTION, [](int r) {
        if (r != ui::IDOK)
            return;
        if (med::SubSong* s = CurSubSong())
            s->resetSections();
        RefreshSeqDialogs(true);
    });
}

// 0x48F840 SectionSeqDlg::setSelectedPlaySeqNum: clamped to 1..playing
// sequences (text 295 "This is the last playing sequence." when it had to be).
void SetSelectedPlaySeqNum(int num)
{
    med::SubSong* ss = CurSubSong();
    if (!ss)
        return;
    const unsigned n = unsigned(ss->playSeqs.size());
    const unsigned a = unsigned(num);
    unsigned v = a;
    if ((n >= a ? a : n) <= 1)
        v = 1;
    else if (n < a)
        v = n;
    const unsigned sel = unsigned(SeqDlg::GetSelection(kDlg));
    if (sel < ss->sections.size())
        ss->sections[sel] = int32_t(v) - 1;
    if (SectionSeqDlg* d = ui::OpenDialogAs<SectionSeqDlg>(kDlg))   // 0x504
        d->RefreshControl(kList);
    if (v != a)
        throw SetValInvalidRange(strings::Get(295));
}

} // namespace

// 0x48D920
SectionSeqDlg::SectionSeqDlg() : SeqDlg(kDlg, kList, 1108, 1105, 1107)
{
    SetModal(false);
    table_ = Table();
}

std::vector<CtrlDesc> SectionSeqDlg::Table()
{
    std::vector<CtrlDesc> t;
    CtrlDesc d;
    t.push_back(CtrlDesc::Button(1098, [] {   // 0x48DB40: the current playing sequence inserted at the selection
        if (med::SubSong* ss = CurSubSong())
            ss->insertSection(PosField(&med::PlayPosition::playSeq), GetSelection(kDlg));
    }));
    t.push_back(CtrlDesc::Button(1100, [] {   // 0x48DBD0: appended
        if (med::SubSong* ss = CurSubSong())
            ss->appendSection(PosField(&med::PlayPosition::playSeq));
    }));
    t.push_back(CtrlDesc::Button(1102, [] {   // 0x48DC40
        if (med::SubSong* ss = CurSubSong())
            ss->deleteSection(unsigned(GetSelection(kDlg)));
    }));
    t.push_back(CtrlDesc::Button(1104, ClearSections));

    // 1105: position of the selection, 1-based (0x48DAF0)
    d.id = 1105;
    d.type = CtrlUnsigned;
    d.get = [](bool* en) {
        *en = CurSong() != nullptr;
        return *en ? GetSelection(kDlg) + 1 : 0;
    };
    t.push_back(d);

    // 1107 / 1108: playing sequence of the selection, 1-based (0x48F7C0)
    d = {};
    d.id = 1107;
    d.type = CtrlUnsigned;
    d.get = [](bool* en) {
        med::SubSong* ss = CurSubSong();
        *en = ss != nullptr;
        if (!ss)
            return 0;
        const unsigned sel = unsigned(GetSelection(kDlg));
        return sel < ss->sections.size() ? ss->sections[sel] + 1 : 1;
    };
    d.set = SetSelectedPlaySeqNum;
    t.push_back(d);
    t.push_back(CtrlDesc::Spin(1108));

    t.push_back(CtrlDesc::Button(1109, [this] { SetTopIndex(0); }));            // 0x48DC80
    t.push_back(CtrlDesc::Button(1110, [this] { SetTopIndex(count_ - 1); }));   // 0x48DCA0 scrollToEnd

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

// 0x48E680
void SectionSeqDlg::RefreshList()
{
    med::SubSong* ss = CurSubSong();
    if (!ss)
        return;
    current_ = PosField(&med::PlayPosition::sectionPos);
    FillList(int(ss->sections.size()));
    RefreshControl(1105);
    RefreshControl(1107);
}

// 0x48DA90
void SectionSeqDlg::Refresh()
{
    if (CurSong())
        if (SectionSeqDlg* d = ui::OpenDialogAs<SectionSeqDlg>(kDlg))
            d->UpdateCurrentMarker();
    RefreshEverywhere(1105);
    RefreshEverywhere(1107);
}

// 0x48D9A0
void SectionSeqDlg::OnSelect(int index)
{
    med::SubSong* ss = CurSubSong();
    if (!ss)
        return;
    med::PlayPosition p(ss->position);
    p.setSectionPos(index);
    ss->setPosition(p);
    SyncPlayer();
}

// 0x48F740
int SectionSeqDlg::GetItemValue(int index)
{
    med::SubSong* ss = CurSubSong();
    return ss && unsigned(index) < ss->sections.size() ? ss->sections[size_t(index)] + 1 : 1;
}

// 0x48F780: the playing sequence's name.
std::string SectionSeqDlg::GetItemText(int value, int index)
{
    (void)index;
    med::SubSong* ss = CurSubSong();
    return ss && unsigned(value) < ss->playSeqs.size() ? ss->playSeqs[size_t(value)]->name : std::string();
}

// 0x48DA50
int SectionSeqDlg::GetCurrentIndex()
{
    return PosField(&med::PlayPosition::sectionPos);
}

} // namespace song
