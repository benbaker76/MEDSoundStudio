#include "instr/InstrParamDlg.h"

#include "App.h"
#include "instr/InstrCommon.h"
#include "ui/HostEvents.h"
#include "ui/PopupMenu.h"
#include "ui/Startup.h"

#include <med/AppState.h>
#include <med/FXEngine.h>
#include <med/FXPlugin.h>
#include <med/Host.h>
#include <med/MidiOut.h>
#include <med/MixGroup.h>
#include <med/PatchNames.h>
#include <med/Sample.h>
#include <med/Song.h>

#include <cstring>
#include <mutex>

namespace instr {

namespace {

constexpr int kDialogId = 114;

using med::InstrumentType;

bool IsType(const med::Instrument* in, InstrumentType t)
{
    return in && in->type == t;
}

// The song's sample for the current instrument (Song+10104[curInstr]).
med::Sample* CurSampleSlot()
{
    med::Song* s = CurSong();
    return s ? s->sample(s->curInstrument) : nullptr;
}

// Instrument::sample (0x434920) of the current instrument: none for MIDI.
med::Sample* CurInstrSample()
{
    med::Instrument* in = CurInstrument();
    return in ? in->sample() : nullptr;
}

// The place of a control of dialog 114 in the window, for the popups MED
// opened under a button (ClientToScreen of the button's bottom left). The
// dialog layer centres the dialog; these are the controls' positions in
// the generated dialog (dialogs.slint, D114Body).
void PopupUnder(float ctrlX, float ctrlBottom, const std::vector<ui::MenuItem>& items,
                std::function<void(int)> picked)
{
    const auto& win = (*TheApp().ui)->window();
    const float scale = win.scale_factor() > 0 ? win.scale_factor() : 1.0f;
    const float w = float(win.size().width) / scale, h = float(win.size().height) / scale;
    constexpr float kClientW = 522, kClientH = 518, kCaption = 26;
    const float x = (w - kClientW) / 2 + ctrlX;
    const float y = (h - kClientH - kCaption) / 2 + kCaption + ctrlBottom;
    ui::PopupMenu(items, x, y, std::move(picked));
}

std::vector<CtrlDesc> BuildTable()
{
    std::vector<CtrlDesc> t;
    auto add = [&t](CtrlDesc d) { t.push_back(std::move(d)); };

    // 1001 name: 0x453760 / 0x4537A0
    {
        CtrlDesc d{1001, CtrlType::Text};
        d.getText = [](bool& en) -> std::string {
            en = CurSong() != nullptr;
            med::Instrument* in = CurInstrument();
            return in ? in->name : std::string();
        };
        d.setText = [](const std::string& name) {
            if (med::Instrument* in = CurInstrument())
                in->setName(name);
        };
        add(std::move(d));
    }
    // 1009 instrument number (hex, 1..63): 0x4537D0 / 0x453850
    {
        CtrlDesc d{1009, CtrlType::Hex};
        d.get = [](bool&) {
            med::Song* s = CurSong();
            return s ? s->curInstrument + 1 : 0;
        };
        d.set = [](int v) {
            if (med::Song* s = CurSong())
                s->setCurrentInstrument(v - 1);
        };
        d.min = 1;
        d.max = 63;
        add(std::move(d));
    }
    // 1008 instrument scroll bar (0..62): 0x4537F0 / 0x453830
    {
        CtrlDesc d{1008, CtrlType::ScrollBar};
        d.get = [](bool&) {
            med::Song* s = CurSong();
            return s ? s->curInstrument : 0;
        };
        d.set = [](int v) {
            if (med::Song* s = CurSong())
                s->setCurrentInstrument(v);
        };
        d.min = 0;
        d.max = 62;
        add(std::move(d));
    }
    // 1010 "Last Used": 0x453810
    {
        CtrlDesc d{1010, CtrlType::Button};
        d.set = [](int) {
            if (med::Song* s = CurSong())
                s->selectLastUsedInstrument();
        };
        add(std::move(d));
    }
    // 1005 length (frames): 0x453870
    {
        CtrlDesc d{1005, CtrlType::Unsigned};
        d.get = [](bool&) {
            med::Sample* smp = CurSampleSlot();
            return smp && smp->data ? smp->data->length : 0;
        };
        add(std::move(d));
    }
    // 1003 .. 1541 the type: 0x4538B0 / 0x453910. The buttons are Sample,
    // Synthetic, MIDI, HighLife, VSTi; the types Sample 0, MIDI 1, Synth 2,
    // HighLife 3, Vst 4.
    {
        CtrlDesc d{1003, CtrlType::Radio};
        d.get = [](bool& en) {
            med::Instrument* in = CurInstrument();
            if (!in) {
                en = false;
                return 0;
            }
            en = true;
            switch (in->type) {
            case InstrumentType::Vst: return 4;
            case InstrumentType::HighLife: return 3;
            case InstrumentType::Midi: return 2;
            case InstrumentType::Synth: return 1;
            default: return 0;
            }
        };
        d.set = [](int v) {
            med::Instrument* in = CurInstrument();
            if (!in)
                return;
            static const InstrumentType kTypes[] = {InstrumentType::Sample, InstrumentType::Synth,
                                                    InstrumentType::Midi, InstrumentType::HighLife,
                                                    InstrumentType::Vst};
            if (unsigned(v) <= 4) {
                std::lock_guard<std::recursive_mutex> lock(med::app().songLock);   // port: the player renders it
                in->setType(kTypes[v]);
            }
            // MDialog::subclassEditControls of dialog 114 (0x44F070): Win32 only
            NotifySongModified();
        };
        add(std::move(d));
        add(CtrlDesc{1006, CtrlType::RadioNext});
        add(CtrlDesc{1007, CtrlType::RadioNext});
        add(CtrlDesc{1534, CtrlType::RadioNext});
        add(CtrlDesc{1541, CtrlType::RadioNext});
    }
    // 1542 "Plugin:", 1543 "Edit...", 1544 "Out group:": getter 0x4559C0
    {
        auto labels = [](bool& en) {
            en = InstrParamDlg::UpdateMixGroupLabels();
            return 0;
        };
        CtrlDesc plugin{1542, CtrlType::Button};
        plugin.get = labels;
        plugin.set = [](int) { InstrParamDlg::ShowPluginMenu(); };
        add(std::move(plugin));
        // 0x454860: opens or closes the VSTi's editor
        CtrlDesc edit{1543, CtrlType::Button};
        edit.get = labels;
        edit.set = [](int) {
            med::Instrument* in = CurInstrument();
            if (!in || in->type != InstrumentType::Vst || !in->vstPlugin)
                return;
            in->vstPlugin->showEditor(!in->vstPlugin->isEditorOpen());
            NotifySongModified();
        };
        add(std::move(edit));
        CtrlDesc group{1544, CtrlType::Button};
        group.get = labels;
        group.set = [](int) { InstrParamDlg::ShowMixGroupMenu(); };
        add(std::move(group));
    }
    // 1218 default frequency (NoteAndFreqClass): 0x4539A0 / 0x4539F0
    {
        CtrlDesc d{1218, CtrlType::NoteFreq};
        d.get = [](bool& en) {
            en = CurSong() != nullptr;
            med::Instrument* in = CurInstrument();
            return in ? in->getDefaultFreq() : 0;
        };
        d.set = [](int v) {
            if (med::Instrument* in = CurInstrument())
                in->setDefaultFreq(v);
            NotifySongModified();
        };
        add(std::move(d));
    }
    // 1019 volume (0..127) and its up-down 1021: 0x455140 / 0x453A30
    {
        CtrlDesc d{1019, CtrlType::Unsigned};
        d.get = [](bool& en) {
            en = CurSong() != nullptr;
            med::Instrument* in = CurInstrument();
            return in ? in->volume : 0;
        };
        d.set = [](int v) {
            if (med::Instrument* in = CurInstrument())
                in->setVolume(unsigned(v));
            NotifySongModified();
        };
        d.min = 0;
        d.max = 127;
        d.spin = 1021;
        add(std::move(d));
        add(CtrlDesc{1021, CtrlType::Spin});
    }
    // 1020 the volume in hex: 0x455140
    {
        CtrlDesc d{1020, CtrlType::Hex};
        d.get = [](bool& en) {
            en = CurSong() != nullptr;
            med::Instrument* in = CurInstrument();
            return in ? in->volume : 0;
        };
        add(std::move(d));
    }
    // 1022 transpose (-128..127), up-down 1023: 0x455180 / 0x453A70
    {
        CtrlDesc d{1022, CtrlType::Signed};
        d.get = [](bool& en) {
            en = CurSong() != nullptr;
            med::Instrument* in = CurInstrument();
            return in ? int(in->transpose) : 0;
        };
        d.set = [](int v) {
            if (med::Instrument* in = CurInstrument())
                in->setTranspose(int16_t(v));
            NotifySongModified();
        };
        d.min = -128;
        d.max = 127;
        d.spin = 1023;
        add(std::move(d));
        add(CtrlDesc{1023, CtrlType::Spin});
    }
    // 1026 hold / 1028 decay (0..127), up-downs 1027 / 1029: 0x4551D0 /
    // 0x455220, 0x455260 / 0x4552B0. The setters clamp the low word to
    // 0x80 (unsigned 16-bit compare).
    {
        CtrlDesc d{1026, CtrlType::Unsigned};
        d.get = [](bool& en) {
            en = CurSong() != nullptr;
            med::Instrument* in = CurInstrument();
            return in ? int(in->hold) : 0;
        };
        d.set = [](int v) {
            if (med::Instrument* in = CurInstrument()) {
                const uint16_t w = uint16_t(v);
                in->hold = w > 0x80 ? 0x80 : w;
            }
            NotifySongModified();
        };
        d.min = 0;
        d.max = 127;
        d.spin = 1027;
        add(std::move(d));
        add(CtrlDesc{1027, CtrlType::Spin});
    }
    {
        CtrlDesc d{1028, CtrlType::Unsigned};
        d.get = [](bool& en) {
            en = CurSong() != nullptr;
            med::Instrument* in = CurInstrument();
            return in ? int(in->decay) : 0;
        };
        d.set = [](int v) {
            if (med::Instrument* in = CurInstrument()) {
                const uint16_t w = uint16_t(v);
                in->decay = w > 0x80 ? 0x80 : w;
            }
            NotifySongModified();
        };
        d.min = 0;
        d.max = 127;
        d.spin = 1029;
        add(std::move(d));
        add(CtrlDesc{1029, CtrlType::Spin});
    }
    // 1017 "Disabled" (flag 4): 0x453AB0 / 0x453B00
    {
        CtrlDesc d{1017, CtrlType::Check};
        d.get = [](bool& en) {
            en = CurSong() != nullptr;
            med::Instrument* in = CurInstrument();
            return in ? int((in->flags >> 2) & 1) : 0;
        };
        d.set = [](int v) {
            if (med::Instrument* in = CurInstrument()) {
                if (v)
                    in->flags |= med::InstrFlagDisabled;
                else
                    in->flags &= ~uint32_t(med::InstrFlagDisabled);
            }
            NotifySongModified();
        };
        add(std::move(d));
    }
    // 1011 "Stereo": 0x453B50 / 0x4555C0
    {
        CtrlDesc d{1011, CtrlType::Check};
        d.get = [](bool& en) {
            med::Sample* smp = CurSampleSlot();
            en = smp != nullptr;
            return smp && smp->data && smp->data->numChannels == 2 ? 1 : 0;
        };
        d.set = [](int v) {
            med::Sample* smp = CurSampleSlot();
            if (smp && smp->data) {
                const int ch = (v != 0) + 1;
                if (ch != smp->data->numChannels) {
                    {
                        std::lock_guard<std::recursive_mutex> lock(med::app().songLock);   // port
                        smp->detach().setNumChannels(ch);
                    }
                    CurSong()->refreshCurrentInstrument();
                }
            }
            NotifySongModified();
        };
        add(std::move(d));
    }
    // 1012 "16-Bit": 0x453BB0 / 0x453C10
    {
        CtrlDesc d{1012, CtrlType::Check};
        d.get = [](bool& en) {
            med::Sample* smp = CurSampleSlot();
            en = smp != nullptr;
            return smp && smp->is16Bit ? 1 : 0;
        };
        d.set = [](int v) {
            med::Sample* smp = CurSampleSlot();
            if (!smp)
                return;
            smp->is16Bit = v != 0;
            CurSong()->refreshCurrentInstrument();
            NotifySongModified();
        };
        add(std::move(d));
    }
    // 1015 "Loop On": 0x453C60 (enabled with a loop length > 0) / 0x455630
    {
        CtrlDesc d{1015, CtrlType::Check};
        d.get = [](bool& en) {
            med::Instrument* in = CurInstrument();
            med::Sample* smp = in && in->type != InstrumentType::Midi ? in->sample() : nullptr;
            en = smp && smp->data && smp->data->loopEnd - smp->data->loopStart > 0;
            smp = CurInstrSample();
            return smp && smp->data ? int(smp->data->loop) : 0;
        };
        d.set = [](int v) {
            if (med::Sample* smp = CurInstrSample()) {
                std::lock_guard<std::recursive_mutex> lock(med::app().songLock);   // port
                smp->detach().setLoopOn(v != 0);
            }
        };
        add(std::move(d));
    }
    // 1016 "Ping-Pong Loop": 0x453D40 / 0x4556A0
    {
        CtrlDesc d{1016, CtrlType::Check};
        d.get = [](bool& en) {
            med::Instrument* in = CurInstrument();
            med::Sample* smp = in && in->type != InstrumentType::Midi ? in->sample() : nullptr;
            en = smp != nullptr;
            return smp && smp->data ? int(smp->data->pingPong) : 0;
        };
        d.set = [](int v) {
            med::Instrument* in = CurInstrument();
            if (in && in->type != InstrumentType::Midi) {
                if (med::Sample* smp = in->sample()) {
                    std::lock_guard<std::recursive_mutex> lock(med::app().songLock);   // port
                    smp->detach().setPingPong(v != 0);
                }
            }
            NotifySongModified();
        };
        add(std::move(d));
    }
    // 1013 loop start / 1014 loop length: 0x453DA0 / 0x453E00, 0x453E50 /
    // 0x453EB0. MED's setters throw a cancel after the change (the
    // Song::setSampleLoop* calls refresh the controls themselves).
    {
        CtrlDesc d{1013, CtrlType::Unsigned};
        d.get = [](bool& en) {
            med::Instrument* in = CurInstrument();
            med::Sample* smp = in && in->type != InstrumentType::Midi ? in->sample() : nullptr;
            en = smp != nullptr;
            return smp && smp->data ? smp->data->loopStart : 0;
        };
        d.set = [](int v) {
            med::Song* s = CurSong();
            if (!s)
                return;
            s->setSampleLoopStart(unsigned(s->curInstrument), v, true);
            NotifySongModified();
        };
        add(std::move(d));
    }
    {
        CtrlDesc d{1014, CtrlType::Unsigned};
        d.get = [](bool& en) {
            med::Instrument* in = CurInstrument();
            med::Sample* smp = in && in->type != InstrumentType::Midi ? in->sample() : nullptr;
            en = smp != nullptr;
            return smp && smp->data ? smp->data->loopEnd - smp->data->loopStart : 0;
        };
        d.set = [](int v) {
            med::Song* s = CurSong();
            if (!s)
                return;
            s->setSampleLoopLength(unsigned(s->curInstrument), v);
            NotifySongModified();
        };
        add(std::move(d));
    }
    // 1024 finetune (-8..7), up-down 1025: 0x4552F0 / 0x453F00
    {
        CtrlDesc d{1024, CtrlType::Signed};
        d.get = [](bool& en) {
            med::Instrument* in = CurInstrument();
            en = in && in->type != InstrumentType::Midi;
            return in ? int(in->fineTune) : 0;
        };
        d.set = [](int v) {
            if (med::Instrument* in = CurInstrument())
                in->setFineTune(int16_t(v));
            NotifySongModified();
        };
        d.min = -8;
        d.max = 7;
        d.spin = 1025;
        add(std::move(d));
        add(CtrlDesc{1025, CtrlType::Spin});
    }
    // 1030 transmit channel (0..16), up-down 1031: 0x4541A0 / 0x4542A0
    {
        CtrlDesc d{1030, CtrlType::Unsigned};
        d.get = [](bool& en) {
            med::Instrument* in = CurInstrument();
            en = IsType(in, InstrumentType::Midi) || IsType(in, InstrumentType::Vst);
            return en ? in->midiChannel : 0;
        };
        d.set = [](int v) {
            med::Instrument* in = CurInstrument();
            if (!in)
                return;
            in->setMidiChannel(v);
            in->autoNameFromPatch();
            NotifySongModified();
        };
        d.min = 0;
        d.max = 16;
        d.spin = 1031;
        add(std::move(d));
        add(CtrlDesc{1031, CtrlType::Spin});
    }
    // 1032 input channel (0..16), up-down 1033: 0x454210 / 0x4542E0
    {
        CtrlDesc d{1032, CtrlType::Unsigned};
        d.get = [](bool& en) {
            med::Instrument* in = CurInstrument();
            en = in != nullptr;
            return in ? in->midiInChannel : 0;
        };
        d.set = [](int v) {
            if (med::Instrument* in = CurInstrument()) {
                in->midiInChannel = v;
                NotifySongModified();
            }
        };
        d.min = 0;
        d.max = 16;
        d.spin = 1033;
        add(std::move(d));
        add(CtrlDesc{1033, CtrlType::Spin});
    }
    // 1018 "Don't Send Note Off" (flag 0x10): 0x454320 / 0x454390
    {
        CtrlDesc d{1018, CtrlType::Check};
        d.get = [](bool& en) {
            med::Instrument* in = CurInstrument();
            en = IsType(in, InstrumentType::Midi);
            return in ? int((in->flags >> 4) & 1) : 0;
        };
        d.set = [](int v) {
            if (med::Instrument* in = CurInstrument()) {
                if (v)
                    in->flags |= med::InstrFlagNoMidiNoteOff;
                else
                    in->flags &= ~uint32_t(med::InstrFlagNoMidiNoteOff);
            }
            NotifySongModified();
        };
        add(std::move(d));
    }
    // 1034 output port: 0x454660 / 0x4546C0, filled by 0x454700
    {
        CtrlDesc d{1034, CtrlType::Combo};
        d.get = [](bool& en) {
            med::Instrument* in = CurInstrument();
            en = IsType(in, InstrumentType::Midi);
            return en ? in->outputPort : 0;
        };
        d.set = [](int v) {
            med::Instrument* in = CurInstrument();
            if (!in)
                return;
            in->setOutputPort(unsigned(v));
            in->autoNameFromPatch();
            NotifySongModified();
        };
        d.init = FillMidiDeviceCombo;
        add(std::move(d));
    }
    // 1135 device (the PatchNames devices, one row per channel): 0x454740 /
    // 0x4547C0, filled by 0x454840 (PatchNames::fillCombo)
    {
        CtrlDesc d{1135, CtrlType::Combo};
        d.get = [](bool& en) {
            med::Instrument* in = CurInstrument();
            en = IsType(in, InstrumentType::Midi);
            if (!en || !med::app().patchNames)
                return 0;
            return med::app().patchNames->flatIndexOf(in->outputPort, uint8_t(in->midiChannel));
        };
        d.set = [](int v) {
            if (v < 0 || !med::app().patchNames)
                return;
            int port = 0, channel = 0;
            med::app().patchNames->flatIndexToPortChannel(unsigned(v), &port, &channel);
            med::Instrument* in = CurInstrument();
            if (!in)
                return;
            in->setMidiChannel(channel);
            in->setOutputPort(unsigned(port));
            NotifySongModified();
        };
        d.init = [](ui::Dialog& dlg, int id) {
            if (med::app().patchNames)
                dlg.SetItems(id, med::app().patchNames->comboEntries());
        };
        add(std::move(d));
    }
    // 1042 bank (0..16384), up-down 1044: 0x4543E0 / 0x454440
    {
        CtrlDesc d{1042, CtrlType::MidiBank};
        d.get = [](bool& en) {
            med::Instrument* in = CurInstrument();
            en = IsType(in, InstrumentType::Midi);
            return en ? in->midiBank : 0;
        };
        d.set = [](int v) {
            med::Instrument* in = CurInstrument();
            if (!in)
                return;
            in->setMidiBank(v);
            in->autoNameFromPatch();
            med::host().refreshControl(0x412);
            med::host().setSpinPos(0x414, v);
            NotifySongModified();
        };
        d.min = 0;
        d.max = 16384;
        d.spin = 1044;
        add(std::move(d));
        add(CtrlDesc{1044, CtrlType::Spin});
    }
    // 1046 bank combo: 0x4544B0 (the bank's row, -1 when bank 0 or not
    // found) / 0x454560, filled by 0x4540A0
    {
        CtrlDesc d{1046, CtrlType::Combo};
        d.get = [](bool& en) {
            med::Instrument* in = CurInstrument();
            en = IsType(in, InstrumentType::Midi);
            if (!en)
                return 0;
            if (in->midiBank == 0 || !med::app().patchNames)
                return -1;
            med::PatchDevice* dev = med::app().patchNames->findDevice(in->outputPort, uint8_t(in->midiChannel));
            if (!dev)
                return -1;
            for (int i = 0; i < dev->numBanks(); i++)
                if (dev->getBankNumber(i) == in->midiBank)
                    return i;
            return -1;
        };
        d.set = [](int v) {
            med::Instrument* in = CurInstrument();
            if (!in || !med::app().patchNames)
                return;
            med::PatchDevice* dev = med::app().patchNames->findDevice(in->outputPort, uint8_t(in->midiChannel));
            if (!dev)
                return;   // MED dereferences it
            in->setMidiBank(dev->getBankNumber(v));
            NotifySongModified();
        };
        d.init = InstrParamDlg::FillBankCombo;
        add(std::move(d));
    }
    // 1035 preset (0..128), up-down 1037, and its combo 1039: 0x4545C0 /
    // 0x454620, the combo filled by 0x453F40
    {
        auto get = [](bool& en) {
            med::Instrument* in = CurInstrument();
            en = IsType(in, InstrumentType::Midi);
            return en ? in->midiProgram : 0;
        };
        auto set = [](int v) {
            med::Instrument* in = CurInstrument();
            if (!in)
                return;
            in->setMidiPreset(v);
            in->autoNameFromPatch();
            NotifySongModified();
        };
        CtrlDesc d{1035, CtrlType::Unsigned};
        d.get = get;
        d.set = set;
        d.min = 0;
        d.max = 128;
        d.spin = 1037;
        add(std::move(d));
        add(CtrlDesc{1037, CtrlType::Spin});
        CtrlDesc c{1039, CtrlType::Combo};
        c.get = get;
        c.set = set;
        c.init = InstrParamDlg::FillProgramCombo;
        add(std::move(c));
    }
    return t;
}

} // namespace

// 0x4536F0
InstrParamDlg::InstrParamDlg() : ui::Dialog(kDialogId), table_(BuildTable())
{
    SetModal(false);
}

void InstrParamDlg::OnInit()
{
    table_.InitControls(*this);
    table_.RefreshAll(*this);
}

void InstrParamDlg::OnCommand(int id, int code)
{
    if (table_.HandleCommand(*this, id, code))
        return;
    ui::Dialog::OnCommand(id, code);
}

void InstrParamDlg::OnScroll(int id, int pos)
{
    table_.HandleScroll(*this, id, pos);
}

// 0x453F40
void InstrParamDlg::FillProgramCombo(ui::Dialog& dlg, int id)
{
    med::Song* s = CurSong();
    med::Instrument* in = CurInstrument();
    if (!s || !in)
        return;
    std::vector<std::string> items;
    items.push_back(med::loadStr(375));
    const med::AppState& a = med::app();
    const std::string dev = a.midiOut ? a.midiOut->getPortDeviceName(in->outputPort) : med::loadStr(652);
    for (int p = 0; p < 128; p++) {
        const std::string name =
            a.patchNames ? a.patchNames->getPatchNameForDevice(dev, uint8_t(in->midiChannel), unsigned(in->midiBank), p)
                         : std::string();
        items.push_back(Format("%ld %s", long(p + 1), name.c_str()));
    }
    dlg.SetItems(id, items);
    dlg.SetCurSel(id, in->midiProgram);
}

// 0x4540A0
void InstrParamDlg::FillBankCombo(ui::Dialog& dlg, int id)
{
    med::Instrument* in = CurInstrument();
    if (!in)
        return;
    std::vector<std::string> items;
    if (med::app().patchNames) {
        if (med::PatchDevice* dev = med::app().patchNames->findDevice(in->outputPort, uint8_t(in->midiChannel))) {
            for (int i = 0; i < dev->numBanks(); i++)
                items.push_back(Format("%ld %s", long(dev->getBankNumber(i)), dev->getBankName(unsigned(i)).c_str()));
        }
    }
    dlg.SetItems(id, items);
}

// 0x454700
void FillMidiDeviceCombo(ui::Dialog& dlg, int id)
{
    std::vector<std::string> items;
    for (int i = 0; i < 0x100; i++)
        items.push_back(med::app().midiOut ? med::app().midiOut->getPortDeviceName(i) : med::loadStr(652));
    dlg.SetItems(id, items);
}

// 0x4559C0 (Hex-Rays lost the stack here; from the disassembly): the
// buttons keep their text up to the first ':' and a blank ("Plugin: ").
bool InstrParamDlg::UpdateMixGroupLabels()
{
    med::Song* s = CurSong();
    med::Instrument* in = CurInstrument();
    const bool isVst = s && in && in->type == InstrumentType::Vst;
    std::string plugin = med::loadStr(365);
    std::string group = med::loadStr(365);
    if (isVst) {
        if (in->vstPlugin)
            plugin = in->vstPlugin->name();
        int idx = in->vstProgram;
        if (idx < 0)
            idx = 0;
        med::MixGroupList* groups = s->curSubSong ? s->curSubSong->mixGroups.get() : nullptr;
        const int count = groups ? groups->count() : 0;
        if (idx >= count) {
            idx = 0;
            in->vstProgram = 0;
        }
        const med::MixGroup* g = groups ? groups->group(unsigned(idx)) : nullptr;
        group = Format("%02ld: %s", long(idx + 1), g ? g->name.c_str() : "");
    }
    if (ui::Dialog* dlg = ui::OpenDialog(kDialogId)) {
        auto relabel = [dlg](int id, const std::string& name) {
            std::string text = dlg->Text(id);
            const size_t colon = text.find(':');
            if (colon != std::string::npos && colon + 2 <= text.size())
                text.resize(colon + 2);
            dlg->SetText(id, text + name);
        };
        relabel(1542, plugin);
        relabel(1544, group);
    }
    return isVst;
}

// 0x455DB0
void InstrParamDlg::ShowMixGroupMenu()
{
    med::Song* s = CurSong();
    med::Instrument* in = CurInstrument();
    if (!s || !in)
        return;
    const int current = in->type == InstrumentType::Vst ? in->vstProgram : -1;
    std::vector<ui::MenuItem> items;
    if (med::MixGroupList* groups = s->curSubSong ? s->curSubSong->mixGroups.get() : nullptr) {
        for (int i = 0; i < groups->count(); i++) {
            ui::MenuItem m;
            m.id = i + 1;
            const med::MixGroup* g = groups->group(unsigned(i));
            m.text = Format("%02ld: %s", long(i + 1), g ? g->name.c_str() : "");
            m.checked = i == current;
            items.push_back(std::move(m));
        }
    }
    // under button 1544 (x 276, bottom 459 in D114Body)
    PopupUnder(276, 459, items, [](int picked) {
        med::Instrument* in = CurInstrument();
        if (picked > 0 && in && in->type == InstrumentType::Vst) {
            in->vstProgram = picked - 1;
            UpdateMixGroupLabels();
        }
    });
    NotifySongModified();
}

// 0x456430
void InstrParamDlg::ShowPluginMenu()
{
    med::Instrument* in = CurInstrument();
    if (!in || in->type != InstrumentType::Vst)
        return;
    constexpr int kNoPlugin = 0x8001;
    std::vector<std::string> names;
    if (med::FXEngine* fx = med::fxengine_ref()) {
        names = fx->instrumentNames();
        med::fxengine_unref();
    }
    std::vector<ui::MenuItem> items;
    ui::MenuItem none;
    none.id = kNoPlugin;
    none.text = "(no plugin)";
    items.push_back(none);
    ui::MenuItem sep;
    sep.separator = true;
    items.push_back(sep);
    for (size_t i = 0; i < names.size(); i++) {
        ui::MenuItem m;
        m.id = int(i) + 1;
        m.text = names[i];
        items.push_back(std::move(m));
    }
    // under button 1542 (x 23, bottom 459 in D114Body)
    PopupUnder(23, 459, items, [names](int picked) {
        const int choice = picked - 1;
        med::Instrument* in = CurInstrument();
        if (choice == -1 || !in)
            return;
        med::FXEngine* fx = med::fxengine_ref();
        {
            std::lock_guard<std::recursive_mutex> lock(med::app().songLock);   // port: the player renders it
            med::FXPlugin* old = in->vstPlugin;
            in->vstPlugin = nullptr;
            in->vstRateBlockValid = false;
            in->vstResumed = false;
            in->vstBlockSize = 0;
            in->vstSampleRate = 0;
            in->pluginState.clear();
            if (old) {
                old->suspend();
                delete old;
            }
            if (choice != 0x8000 && fx && size_t(choice) < names.size())
                in->vstPlugin = fx->createPlugin(names[size_t(choice)]);
        }
        UpdateMixGroupLabels();
        NotifySongModified();
        if (fx)
            med::fxengine_unref();
    });
}

// The DialogManager's refreshControl / reinitControl / setSpinPos for this
// dialog: libmed sends them for the instrument controls (Instrument::refresh
// and the setters).
MED_UI_STARTUP(60)
{
    ui::OnRefreshControl([](int id, bool reinit) {
        auto* d = ui::OpenDialogAs<InstrParamDlg>(kDialogId);
        if (!d)
            return;
        if (reinit)
            d->InstrControlTable().ReinitControl(*d, id);
        else
            d->InstrControlTable().RefreshControl(*d, id);
    });
    ui::OnSetSpinPos([](int id, int pos) {
        auto* d = ui::OpenDialogAs<InstrParamDlg>(kDialogId);
        if (d && d->Has(id))
            d->SetPos(id, pos);
    });
}

} // namespace instr
