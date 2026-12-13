#include "dialogs/song/TempoDlg.h"

namespace song {

namespace {

med::SubSong* Sub(bool* en)
{
    *en = CurSong() != nullptr;
    return CurSubSong();
}

} // namespace

// 0x456AD0
TempoDlg::TempoDlg() : CtrlDescDialog(141, Table())
{
    SetModal(false);
}

std::vector<CtrlDesc> TempoDlg::Table()
{
    std::vector<CtrlDesc> t;
    CtrlDesc d;

    // 1235 / 1236 BPM / SPD: index 1 when bpmMode is 0 (0x456B00 / 0x456B40 setBpmMode(v == 0))
    d.id = 1235;
    d.type = CtrlRadio;
    d.get = [](bool* en) {
        med::SubSong* ss = Sub(en);
        return ss && ss->tempo.bpmMode == 0 ? 1 : 0;
    };
    d.set = [](int v) {
        if (med::SubSong* ss = CurSubSong())
            ss->setBpmMode(v == 0 ? 1 : 0);
    };
    t.push_back(d);
    t.push_back(CtrlDesc::RadioMember(1236));

    // 1237 / 1341 / 1342: tempo 11..240 (0x4581C0 / 0x456B70 SubSong::setTempo)
    auto tempoGet = [](bool* en) {
        med::SubSong* ss = Sub(en);
        return ss ? int(ss->tempo.tempo) : 0;
    };
    auto tempoSet = [](int v) {
        if (med::SubSong* ss = CurSubSong())
            ss->setTempo(uint16_t(v));
    };
    d = {};
    d.id = 1237;
    d.type = CtrlTrackBar;
    d.min = 11;
    d.max = 240;
    d.get = tempoGet;
    d.set = tempoSet;
    t.push_back(d);
    d.id = 1341;
    d.type = CtrlSignedTb;
    t.push_back(d);
    t.push_back(CtrlDesc::Spin(1342));

    // 1343 / 1344: ticks per line 1..32 (0x458200 / 0x456BA0 SubSong::setTicksPerLine)
    d = {};
    d.id = 1343;
    d.type = CtrlUnsigned;
    d.min = 1;
    d.max = 32;
    d.get = [](bool* en) {
        med::SubSong* ss = Sub(en);
        return ss ? int(ss->tempo.ticksPerLine) : 0;
    };
    d.set = [](int v) {
        if (med::SubSong* ss = CurSubSong())
            ss->setTicksPerLine(uint16_t(v));
    };
    t.push_back(d);
    t.push_back(CtrlDesc::Spin(1344));

    // 1239 / 1347 / 1349: lines per beat 1..32 (0x458240 / 0x456BD0 SubSong::setLinesPerBeat)
    d = {};
    d.id = 1239;
    d.type = CtrlTrackBar;
    d.min = 1;
    d.max = 32;
    d.get = [](bool* en) {
        med::SubSong* ss = Sub(en);
        return ss ? int(ss->tempo.linesPerBeat) : 0;
    };
    d.set = [](int v) {
        if (med::SubSong* ss = CurSubSong())
            ss->setLinesPerBeat(uint8_t(v));
    };
    t.push_back(d);
    d.id = 1347;
    d.type = CtrlSignedTb;
    t.push_back(d);
    t.push_back(CtrlDesc::Spin(1349));
    return t;
}

} // namespace song
