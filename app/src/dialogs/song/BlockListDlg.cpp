#include "dialogs/song/BlockListDlg.h"

#include "dialogs/song/SongHelpers.h"

namespace song {

namespace {

constexpr int kDlg = 123, kList = 1119;

med::Block* SelectedBlock()
{
    med::SubSong* ss = CurSubSong();
    const unsigned sel = unsigned(SeqDlg::GetSelection(kDlg));
    return ss && sel < ss->blocks.size() ? ss->blocks[sel].get() : nullptr;
}

// 0x48FA60 / 0x48FB70: a block the size of the current one (64 lines, the
// sub-song's tracks and one page when there is none).
std::unique_ptr<med::Block> NewBlockLikeCurrent(med::SubSong* ss)
{
    int tracks = ss->numTracks, lines, pages;
    const unsigned cur = unsigned(PosField(&med::PlayPosition::block));
    if (cur >= ss->blocks.size()) {
        pages = 1;
        lines = 64;
    } else {
        const med::Block* b = ss->blocks[cur].get();
        tracks = b->numTracks;
        lines = b->numLines;
        pages = b->numCmdPages;
    }
    return std::make_unique<med::Block>(lines, tracks, pages);
}

// 0x48DFD0 BlockListDlg::insertIntoPlaySeq: the selected block at the
// current playing sequence position.
void InsertIntoPlaySeq()
{
    med::SubSong* ss = CurSubSong();
    if (!ss)
        return;
    auto e = std::make_unique<med::PlaySeqEntry>();
    e->value = SeqDlg::GetSelection(kDlg);
    e->type = 0;
    const int pos = PosField(&med::PlayPosition::playSeqPos);
    ss->insertPlaySeqEntry(std::move(e), unsigned(PosField(&med::PlayPosition::playSeq)), unsigned(pos));
}

// 0x48DF10 BlockListDlg::appendToPlaySeq
void AppendToPlaySeq()
{
    med::SubSong* ss = CurSubSong();
    if (!ss)
        return;
    auto e = std::make_unique<med::PlaySeqEntry>();
    e->value = SeqDlg::GetSelection(kDlg);
    e->type = 0;
    ss->appendPlaySeqEntry(std::move(e), unsigned(PosField(&med::PlayPosition::playSeq)));
}

} // namespace

// 0x48DCE0
BlockListDlg::BlockListDlg() : SeqDlg(kDlg, kList, 0, 1118, 1120)
{
    SetModal(false);
    table_ = Table();
}

std::vector<CtrlDesc> BlockListDlg::Table()
{
    std::vector<CtrlDesc> t;
    CtrlDesc d;
    t.push_back(CtrlDesc::Button(1113, [] {   // 0x48FA60 insertNewBlock
        med::SubSong* ss = CurSubSong();
        if (!ss)
            return;
        auto b = NewBlockLikeCurrent(ss);
        ss->insertBlock(std::move(b), unsigned(GetSelection(kDlg)));
    }));
    t.push_back(CtrlDesc::Button(1114, [] {   // 0x48FB70 appendNewBlock
        med::SubSong* ss = CurSubSong();
        if (!ss)
            return;
        ss->appendBlock(NewBlockLikeCurrent(ss));
    }));
    t.push_back(CtrlDesc::Button(1115, [] {   // 0x48E0C0
        if (med::SubSong* ss = CurSubSong())
            ss->deleteBlock(unsigned(GetSelection(kDlg)));
    }));

    // 1118: number of the selection, 1-based (0x48DEC0)
    d.id = 1118;
    d.type = CtrlUnsigned;
    d.get = [](bool* en) {
        *en = CurSong() != nullptr;
        return *en ? GetSelection(kDlg) + 1 : 0;
    };
    t.push_back(d);

    // 1120: the selected block's name (0x48F980 / 0x48F9F0)
    d = {};
    d.id = 1120;
    d.type = CtrlString;
    d.getText = [](bool* en) -> std::string {
        *en = CurSong() != nullptr;
        med::Block* b = *en ? SelectedBlock() : nullptr;
        return b ? b->name : std::string();
    };
    d.setText = [](const std::string& s) {
        if (med::Block* b = SelectedBlock())
            b->setName(s);
    };
    t.push_back(d);

    t.push_back(CtrlDesc::Button(1112, InsertIntoPlaySeq));
    t.push_back(CtrlDesc::Button(1111, AppendToPlaySeq));
    t.push_back(CtrlDesc::Button(1116, [this] { SetTopIndex(0); }));            // 0x48E100
    t.push_back(CtrlDesc::Button(1117, [this] { SetTopIndex(count_ - 1); }));   // 0x48E120 scrollToEnd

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

// 0x48E7D0
void BlockListDlg::RefreshList()
{
    med::SubSong* ss = CurSubSong();
    if (!ss)
        return;
    current_ = PosField(&med::PlayPosition::block);
    FillList(int(ss->blocks.size()));
    RefreshControl(1118);
    RefreshControl(1120);
}

// 0x48DE60
void BlockListDlg::Refresh()
{
    if (CurSong())
        if (BlockListDlg* d = ui::OpenDialogAs<BlockListDlg>(kDlg))
            d->UpdateCurrentMarker();
    RefreshEverywhere(1118);
    RefreshEverywhere(1120);
}

// 0x48DD60: the block at the top (line 0).
void BlockListDlg::OnSelect(int index)
{
    med::SubSong* ss = CurSubSong();
    if (!ss)
        return;
    med::PlayPosition p(ss->position);
    p.setBlockAtTop(index);
    ss->setPosition(p);
    SyncPlayer();
}

// 0x48DE10
int BlockListDlg::GetItemValue(int index)
{
    (void)index;
    return 0;
}

// 0x48F940: the block's name.
std::string BlockListDlg::GetItemText(int value, int index)
{
    (void)value;
    med::SubSong* ss = CurSubSong();
    return ss && unsigned(index) < ss->blocks.size() ? ss->blocks[size_t(index)]->name : std::string();
}

// 0x48DE20
int BlockListDlg::GetCurrentIndex()
{
    return PosField(&med::PlayPosition::block);
}

} // namespace song
