// MIDICtrlrCmdsDlg (DIALOG 170 "MIDI Controller Commands [31 - 3F]"), its
// control table D541A8 (getDlgInfo 0x472820) and cmd_midiCtrlrCmds: the
// current sub-song's user controller commands 0x31..0x3F (SubSong+5884,
// 8 bytes each {number, type}; the one shown at SubSong+6004).
//
// The type 0..8 is a 3 x 3 grid: controller kind (Standard / RPN / NRPN,
// radio group 1413) by parameter (MSB / LSB / 14-bit, group 1417). Its
// accessors (symbols: TriState3x3 / SelState, 0x434030..0x4341F0, core.song)
// are ported here from their jump tables.
#include "dialogs/settings/BoundDialog.h"

#include "Commands.h"
#include "ui/Startup.h"

#include <med/AppState.h>
#include <med/Song.h>

namespace settings {

class MIDICtrlrCmdsDlg : public BoundDialog {
public:
    // 0x472570
    MIDICtrlrCmdsDlg();
};

namespace {

med::SubSong* subSong()
{
    med::Song* s = med::app().curSong.get();
    return s ? s->curSubSong : nullptr;
}

med::MidiCmdDef* current()
{
    med::SubSong* ss = subSong();
    if (!ss || ss->unk6004 < 0 || ss->unk6004 >= med::MaxMidiCmd3x)
        return nullptr;
    return &ss->midiCmd3x[size_t(ss->unk6004)];
}

// 0x434030 (symbols: TriState3x3::getCol): types 0,1,6 -> 0; 2,3,7 -> 1;
// 4,5,8 -> 2; others 0.
int32_t typeKind(const med::MidiCmdDef& d)
{
    switch (d.type) {
    case 2: case 3: case 7: return 1;
    case 4: case 5: case 8: return 2;
    default: return 0;
    }
}

// 0x434070 (TriState3x3::setCol): keeps the parameter, sets the kind.
void setTypeKind(med::MidiCmdDef& d, int32_t v)
{
    switch (d.type) {
    case 0: case 2: case 4: d.type = v == 2 ? 4 : v == 1 ? 2 : 0; break;   // MSB
    case 1: case 3: case 5: d.type = v == 2 ? 5 : v == 1 ? 3 : 1; break;   // LSB
    case 6: case 7: case 8: d.type = v == 2 ? 8 : v == 1 ? 7 : 6; break;   // 14-bit
    default: break;
    }
}

// 0x434110 (TriState3x3::getRow): 0,2,4 -> 0; 1,3,5 -> 1; 6,7,8 -> 2.
int32_t typeParam(const med::MidiCmdDef& d)
{
    switch (d.type) {
    case 1: case 3: case 5: return 1;
    case 6: case 7: case 8: return 2;
    default: return 0;
    }
}

// 0x434150 (TriState3x3::setRow): keeps the kind, sets the parameter.
void setTypeParam(med::MidiCmdDef& d, int32_t v)
{
    switch (d.type) {
    case 0: case 1: case 6: d.type = v == 2 ? 6 : v == 1 ? 1 : 0; break;   // Standard
    case 2: case 3: case 7: d.type = v == 2 ? 7 : v == 1 ? 3 : 2; break;   // RPN
    case 4: case 5: case 8: d.type = v == 2 ? 8 : v == 1 ? 5 : 4; break;   // NRPN
    default: break;
    }
}

// 0x4341F0 (SelState::reset): number and type 0; 1413, 1417, 1421 refreshed.
void resetDef(med::MidiCmdDef& d)
{
    d.type = 0;
    d.number = 0;
    RefreshControl(1413);
    RefreshControl(1417);
    RefreshControl(1421);
}

// 0x472640: the command shown, 1..15 (0 without a song).
int32_t commandValue(int, bool& ok)
{
    ok = true;
    med::SubSong* ss = subSong();
    return ss ? ss->unk6004 + 1 : 0;
}

// 0x4725A0: another command, its fields refreshed.
void setCommand(int, int32_t v)
{
    med::SubSong* ss = subSong();
    if (!ss)
        return;
    ss->unk6004 = v - 1;
    RefreshControl(1413);
    RefreshControl(1417);
    RefreshControl(1421);
    RefreshControl(1423);
}

// 0x472620: the command's number, 0x31 + index (MED read it without a song check).
int32_t commandNumber(int, bool& ok)
{
    ok = true;
    med::SubSong* ss = subSong();
    return ss ? ss->unk6004 + 0x31 : 0x31;
}

// 0x4726B0 / 0x472670
int32_t kindValue(int, bool& ok)
{
    ok = true;
    med::MidiCmdDef* d = current();
    return d ? typeKind(*d) : 0;
}
void setKind(int, int32_t v)
{
    if (med::MidiCmdDef* d = current())
        setTypeKind(*d, v);
}

// 0x472720 / 0x4726E0
int32_t paramValue(int, bool& ok)
{
    ok = true;
    med::MidiCmdDef* d = current();
    return d ? typeParam(*d) : 0;
}
void setParam(int, int32_t v)
{
    if (med::MidiCmdDef* d = current())
        setTypeParam(*d, v);
}

// 0x472750 "Reset"
void resetCurrent()
{
    if (med::MidiCmdDef* d = current())
        resetDef(*d);
}

// 0x472780 "Reset All": the 15 commands.
void resetAll()
{
    med::SubSong* ss = subSong();
    if (!ss)
        return;
    for (med::MidiCmdDef& d : ss->midiCmd3x)
        resetDef(d);
}

// 0x4727F0 / 0x4727C0: the controller number.
int32_t numberValue(int, bool& ok)
{
    ok = true;
    med::MidiCmdDef* d = current();
    return d ? d->number : 0;
}
void setNumber(int, int32_t v)
{
    if (med::MidiCmdDef* d = current())
        d->number = v;
}

std::vector<CtrlDesc> table()
{
    CtrlDesc cmd;
    cmd.id = 1412;
    cmd.type = Ctl::ScrollBar;
    cmd.value = commandValue;
    cmd.set = setCommand;
    cmd.min = 1;
    cmd.max = 15;
    CtrlDesc hex;
    hex.id = 1423;
    hex.type = Ctl::Hex;
    hex.value = commandNumber;
    CtrlDesc kind;
    kind.id = 1413;
    kind.type = Ctl::RadioFirst;
    kind.value = kindValue;
    kind.set = setKind;
    CtrlDesc param;
    param.id = 1417;
    param.type = Ctl::RadioFirst;
    param.value = paramValue;
    param.set = setParam;
    CtrlDesc number;
    number.id = 1421;
    number.type = Ctl::Unsigned;
    number.value = numberValue;
    number.set = setNumber;
    number.min = 0;
    number.max = 16383;
    return {
        cmd, hex,
        kind, RadioMember(1414), RadioMember(1415),
        param, RadioMember(1418), RadioMember(1419),
        Button(1416, resetCurrent),
        Button(1420, resetAll),
        number, SpinOf(1422),
    };
}

} // namespace

MIDICtrlrCmdsDlg::MIDICtrlrCmdsDlg() : BoundDialog(170, table()) {}

// 0x448B90 cmd_midiCtrlrCmds
void cmd_midiCtrlrCmds()
{
    ShowModeless<MIDICtrlrCmdsDlg>(170);
}

MED_UI_STARTUP(60)
{
    commands::Register(40203, {cmd_midiCtrlrCmds});
}

} // namespace settings
