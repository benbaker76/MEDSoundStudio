#include "dialogs/song/SongListDlg.h"

#include "dialogs/song/SongHelpers.h"

namespace song {

namespace {

constexpr int kDlg = 151, kList = 1333;

med::SubSong* SelectedSubSong()
{
    med::Song* s = CurSong();
    const unsigned sel = unsigned(SeqDlg::GetSelection(kDlg));
    return s && sel < s->subSongs.size() ? s->subSongs[sel].get() : nullptr;
}

} // namespace

// 0x48E160
SongListDlg::SongListDlg() : SeqDlg(kDlg, kList, 0, 1331, 1332)
{
    SetModal(false);
    table_ = Table();
}

std::vector<CtrlDesc> SongListDlg::Table()
{
    std::vector<CtrlDesc> t;
    CtrlDesc d;
    t.push_back(CtrlDesc::Button(1328, [] {   // 0x48E290
        if (med::Song* s = CurSong())
            s->insertSubSong(unsigned(GetSelection(kDlg)), false);
    }));
    t.push_back(CtrlDesc::Button(1329, [] {   // 0x48E2D0
        if (med::Song* s = CurSong())
            s->appendSubSong(false);
    }));
    t.push_back(CtrlDesc::Button(1330, [] {   // 0x48E970: never the last one
        med::Song* s = CurSong();
        if (!s || s->subSongs.size() <= 1)
            return;
        s->deleteSubSongByIndex(unsigned(GetSelection(kDlg)));
        s->removeUnusedInstruments(true);
    }));

    // 1331: number of the selection, 1-based (0x48E240)
    d.id = 1331;
    d.type = CtrlUnsigned;
    d.get = [](bool* en) {
        *en = CurSong() != nullptr;
        return *en ? GetSelection(kDlg) + 1 : 0;
    };
    t.push_back(d);

    // 1332: the selected sub-song's name (0x48FCC0 / 0x48FD30)
    d = {};
    d.id = 1332;
    d.type = CtrlString;
    d.getText = [](bool* en) -> std::string {
        *en = CurSong() != nullptr;
        med::SubSong* ss = *en ? SelectedSubSong() : nullptr;
        return ss ? ss->name : std::string();
    };
    d.setText = [](const std::string& n) {
        if (med::SubSong* ss = SelectedSubSong())
            ss->setName(n);
    };
    t.push_back(d);

    // 1333: the list (0x48D480 / 0x48E8B0)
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

// 0x48E8B0
void SongListDlg::RefreshList()
{
    med::Song* s = CurSong();
    if (!s)
        return;
    current_ = s->curSubSongIndex;
    FillList(int(s->subSongs.size()));
    RefreshControl(1331);
    RefreshControl(1332);
}

// 0x48E1F0
void SongListDlg::OnSelect(int index)
{
    if (med::Song* s = CurSong())
        s->setCurrentSubSong(index);
}

// 0x48E210
int SongListDlg::GetItemValue(int index)
{
    (void)index;
    return 0;
}

// 0x48FC80: the sub-song's name.
std::string SongListDlg::GetItemText(int value, int index)
{
    (void)value;
    med::Song* s = CurSong();
    return s && unsigned(index) < s->subSongs.size() ? s->subSongs[size_t(index)]->name : std::string();
}

// 0x48E220
int SongListDlg::GetCurrentIndex()
{
    med::Song* s = CurSong();
    return s ? s->curSubSongIndex : 0;
}

} // namespace song
