#include "dialogs/song/SongPropertiesDlg.h"

namespace song {

namespace {

// The getters' common start: enabled when there is a song (0x454BE0 ...).
med::SubSong* Sub(bool* en)
{
    med::SubSong* ss = CurSubSong();
    *en = CurSong() != nullptr;
    return ss;
}

// A flag bit of SubSong+5428 as a check box / radio index.
CtrlDesc FlagBit(int id, int type, int bit)
{
    CtrlDesc d;
    d.id = id;
    d.type = type;
    d.get = [bit](bool* en) {
        med::SubSong* ss = Sub(en);
        return ss ? (ss->flags >> bit) & 1 : 0;
    };
    return d;
}

} // namespace

// 0x454BB0
SongPropertiesDlg::SongPropertiesDlg() : CtrlDescDialog(117, Table())
{
    SetModal(false);
}

std::vector<CtrlDesc> SongPropertiesDlg::Table()
{
    std::vector<CtrlDesc> t;
    CtrlDesc d;

    // 1055: the sub-song's name (0x454BE0 / 0x454C30 SubSong::setName)
    d.id = 1055;
    d.type = CtrlString;
    d.getText = [](bool* en) -> std::string {
        med::SubSong* ss = Sub(en);
        return ss ? ss->name : std::string();
    };
    d.setText = [](const std::string& s) {
        if (med::SubSong* ss = CurSubSong())
            ss->setName(s);
    };
    t.push_back(d);

    // 1057 / 1058 Mono / Stereo: flag 0x04 (0x454C60 / 0x454CA0, no notification)
    d = FlagBit(1057, CtrlRadio, 2);
    d.set = [](int v) {
        if (med::SubSong* ss = CurSubSong())
            ss->flags = uint8_t(v ? ss->flags | 4 : ss->flags & 0xFB);
    };
    t.push_back(d);
    t.push_back(CtrlDesc::RadioMember(1058));

    // 1059 No slides on first tick: flag 0x02 (0x454CE0 / 0x454D20)
    d = FlagBit(1059, CtrlCheck, 1);
    d.set = [](int v) {
        if (med::SubSong* ss = CurSubSong())
            ss->flags = uint8_t(v ? ss->flags | 2 : ss->flags & 0xFD);
    };
    t.push_back(d);

    // 1315 Free panning: flag 0x08 (0x454D60 / 0x454DA0 SubSong::setFlag8)
    d = FlagBit(1315, CtrlCheck, 3);
    d.set = [](int v) {
        if (med::SubSong* ss = CurSubSong())
            ss->setFlag8(v != 0);
    };
    t.push_back(d);

    // 1317 GM/XG: flag 0x10 (0x454DD0 / 0x454E10 SubSong::setFlag10)
    d = FlagBit(1317, CtrlCheck, 4);
    d.set = [](int v) {
        if (med::SubSong* ss = CurSubSong())
            ss->setFlag10(v != 0);
    };
    t.push_back(d);

    // 1061 / 1063 Global play transpose, -12..12 (0x455390 / 0x4553D0: -128..127 stored)
    d = {};
    d.id = 1061;
    d.type = CtrlSigned;
    d.min = -12;
    d.max = 12;
    d.get = [](bool* en) {
        med::SubSong* ss = Sub(en);
        return ss ? int(ss->playTranspose) : 0;
    };
    d.set = [](int v) {
        if (med::SubSong* ss = CurSubSong()) {
            const int16_t w = int16_t(v);
            ss->playTranspose = w < -128 ? int16_t(-128) : w > 127 ? int16_t(127) : w;
        }
    };
    t.push_back(d);
    t.push_back(CtrlDesc::Spin(1063));

    // 1062 / 1065 Max. channels, 1..64 (0x455410 / 0x454E40 SubSong::setNumTracks)
    d = {};
    d.id = 1062;
    d.type = CtrlUnsigned;
    d.min = 1;
    d.max = 64;
    d.get = [](bool* en) {
        med::SubSong* ss = Sub(en);
        return ss ? ss->numTracks : 0;
    };
    d.set = [](int v) {
        if (med::SubSong* ss = CurSubSong())
            ss->setNumTracks(unsigned(int16_t(v)));
    };
    t.push_back(d);
    t.push_back(CtrlDesc::Spin(1065));

    // 1121 / 1122 "Master Volume": the song volume, 0..64 (0x455450 /
    // 0x454E70 SubSong::setSongVolume, refreshes 1122)
    d = {};
    d.id = 1121;
    d.type = CtrlScrollBar;
    d.min = 0;
    d.max = 64;
    d.get = [](bool* en) {
        med::SubSong* ss = Sub(en);
        return ss ? int(int16_t(ss->songVolume)) : 0;
    };
    d.set = [](int v) {
        if (med::SubSong* ss = CurSubSong())
            ss->setSongVolume(uint8_t(v));
        RefreshEverywhere(1122);
    };
    t.push_back(d);
    d.id = 1122;
    d.type = CtrlUnsigned;
    d.min = d.max = 0;
    d.set = nullptr;
    t.push_back(d);

    // 1124 / 1126 "Volume Adjust": the master volume, 1..800 % (0x455490 /
    // 0x454EB0 SubSong::setMasterVolume, refreshes 1126)
    d = {};
    d.id = 1124;
    d.type = CtrlScrollBar;
    d.min = 1;
    d.max = 800;
    d.get = [](bool* en) {
        med::SubSong* ss = Sub(en);
        return ss ? int(ss->masterVolume) : 0;
    };
    d.set = [](int v) {
        if (med::SubSong* ss = CurSubSong())
            ss->setMasterVolume(int16_t(v));
        RefreshEverywhere(1126);
    };
    t.push_back(d);
    d.id = 1126;
    d.type = CtrlUnsigned;
    d.min = d.max = 0;
    d.set = nullptr;
    t.push_back(d);
    return t;
}

} // namespace song
