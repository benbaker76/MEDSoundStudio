#include "dialogs/song/AnnoDlg.h"

namespace song {

// 0x4534C0
AnnoDlg::AnnoDlg() : CtrlDescDialog(115, Table())
{
    SetModal(false);
}

// 0x4534F0
void AnnoDlg::OnInit()
{
    CtrlDescDialog::OnInit();
}

std::vector<CtrlDesc> AnnoDlg::Table()
{
    std::vector<CtrlDesc> t;
    CtrlDesc d;
    // 1036: the song's name, Song+10368 (0x453600 / 0x453640 OwnedCStr::assign)
    d.id = 1036;
    d.type = CtrlString;
    d.getText = [](bool* en) -> std::string {
        med::Song* s = CurSong();
        *en = s != nullptr;
        return s ? s->name : std::string();
    };
    d.setText = [](const std::string& v) {
        if (med::Song* s = CurSong())
            s->name = v;
    };
    t.push_back(d);
    // 1038: the annotation, Song+10372 (0x453670 / 0x4536B0)
    d = {};
    d.id = 1038;
    d.type = CtrlString;
    d.getText = [](bool* en) -> std::string {
        med::Song* s = CurSong();
        *en = s != nullptr;
        return s ? s->annotation : std::string();
    };
    d.setText = [](const std::string& v) {
        if (med::Song* s = CurSong())
            s->annotation = v;
    };
    t.push_back(d);
    return t;
}

} // namespace song
