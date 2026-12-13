// MIDI output (0x4744D0..0x4770D0) and the "MIDI settings" option
// callbacks (0x472830..0x472930).
#include "med/MidiOut.h"

#include "med/AppState.h"
#include "med/Config.h"
#include "med/Host.h"
#include "med/MFile.h"
#include "med/MidiIn.h"
#include "med/Player.h"
#include "med/Song.h"

#include <chrono>
#include <cstdio>
#include <thread>

namespace med {

namespace {

// g_mmcPlaySysex D549B8 / g_mmcStopSysex D549C0: GM System On / Off.
constexpr uint8_t GmSystemOn[6] = {0xF0, 0x7E, 0x7F, 0x09, 0x01, 0xF7};
constexpr uint8_t GmSystemOff[6] = {0xF0, 0x7E, 0x7F, 0x09, 0x02, 0xF7};

// MIDIOUTCAPSA::szPname is 32 bytes.
std::string capsName(std::string s)
{
    if (s.size() > 31)
        s.resize(31);
    return s;
}

// Song+10356 -> SubSong+5428 bit 4 (GM).
bool currentSubSongIsGM()
{
    Song* song = app().curSong.get();
    return song && song->curSubSong && (song->curSubSong->flags & 0x10) != 0;
}

} // namespace

// 0x476980
MidiOut::MidiOut()
{
    MidiDevices* devs = midiDevices();
    unsigned n = devs ? devs->numOutDevices() : 0;
    numDevs = n + 1 <= unsigned(MaxDevices) ? n + 1 : unsigned(MaxDevices);
    for (unsigned i = 0; i < unsigned(NumPorts); ++i) {
        portMap[i] = i >= numDevs ? -1 : int32_t(i);
        deviceIds[i] = 0;
        runningStatus[i] = 0;
        unk16904[i] = 0;
        handles[i].reset();
        gmOnSent[i] = false;
    }
    // Device index 0: the MIDI mapper (WinMM id -1).
    deviceNames[0] = devs ? capsName(devs->outDeviceName(-1)) : std::string();
    deviceIds[0] = -1;
    debugTrace("Number of MIDI devices is %d\n", int(numDevs));
    for (unsigned id = 0; id + 1 < numDevs; ++id) {
        deviceIds[id + 1] = int32_t(id);
        deviceNames[id + 1] = capsName(devs->outDeviceName(int(id)));
        debugTrace("MIDI device name %s\n", deviceNames[id + 1].c_str());
    }
}

// 0x476B20
MidiOut::~MidiOut()
{
    activeSensingTimer = false;
    closeAll();
    sysexSender.waitAll();
    // ~MidiSysexSender stops the sender thread (MED: WM_QUIT + wait).
}

// 0x474990
std::string MidiOut::getPortDeviceName(int port) const
{
    int32_t dev = portMap[size_t(port)];
    if (dev >= 0)
        return deviceNames[size_t(dev)];
    return loadStr(652);
}

// 0x4749C0
void MidiOut::mapPort(int port, unsigned device)
{
    if (device < numDevs)
        portMap[size_t(port)] = int32_t(device);
}

// 0x474A00
void MidiOut::parseOrFormatPortMap(const char* in, MFile* out)
{
    if (in) {
        portMap.fill(-1);
        const char* p = in;
        while (*p) {
            while (*p == ' ')
                ++p;
            if (!*p)
                break;
            int port = 0, dev = 0;
            // MED stored portMap[port] unchecked; the port ignores ports
            // outside 0..255.
            if (std::sscanf(p, "%d:%d", &port, &dev) == 2 && unsigned(dev) < numDevs && port >= 0 &&
                port < NumPorts)
                portMap[size_t(port)] = dev;
            if (*p != ' ') {
                while (*p) {
                    if (*++p == ' ')
                        break;
                }
                if (!*p)
                    return;
            }
        }
    } else {
        bool any = false;
        for (int i = 0; i < NumPorts; ++i) {
            int32_t dev = portMap[size_t(i)];
            if (dev < 0)
                continue;
            char buf[50];
            std::snprintf(buf, sizeof buf, any ? " %d:%d" : "%d:%d", i, int(dev));
            any = true;
            out->writeString(buf);
        }
    }
}

// 0x476BD0
int MidiOut::findPortByDeviceName(const std::string& name) const
{
    unsigned dev = 0;
    if (numDevs == 0)
        return -1;
    while (deviceNames[dev] != name) {
        if (++dev >= numDevs)
            return -1;
    }
    for (int port = 0; port < NumPorts; ++port) {
        if (portMap[size_t(port)] == int32_t(dev))
            return port;
    }
    return -1;
}

// 0x476130
bool MidiOut::openDevice(unsigned dev)
{
    if (dev >= numDevs)
        return false;
    if (!handles[dev]) {
        if (MidiDevices* devs = midiDevices())
            handles[dev] = devs->openOut(deviceIds[dev]);
    }
    return handles[dev] != nullptr;
}

// 0x474B40: midiOutReset, then midiOutClose.
void MidiOut::closeDevice(unsigned dev)
{
    if (dev < numDevs && handles[dev]) {
        handles[dev]->reset();
        handles[dev].reset();
    }
}

// 0x476190
void MidiOut::openUsedDevices(const Song& song, bool& failed)
{
    std::array<bool, MaxDevices> used{};
    for (int i = 0; i < MaxInstruments; ++i) {
        const Instrument& in = song.instruments[size_t(i)];
        if (in.type != InstrumentType::Midi)
            continue;
        if (in.outputPort < 0 || in.outputPort >= NumPorts)
            continue;  // MED indexed portMap unchecked
        int32_t dev = portMap[size_t(in.outputPort)];
        if (dev >= 0)
            used[size_t(dev)] = true;
    }
    failed = false;
    if (!enabled)
        return;
    runningStatus.fill(0);
    unk16644 = 0;
    sysexSender.waitAll();
    MidiDevices* devs = midiDevices();
    for (unsigned dev = 0; dev < unsigned(MaxDevices); ++dev) {
        if (used[dev]) {
            if (dev >= numDevs) {
                failed = true;
                continue;
            }
            if (!handles[dev]) {
                if (devs)
                    handles[dev] = devs->openOut(deviceIds[dev]);
                if (!handles[dev])
                    failed = true;
            }
        } else if (handles[dev]) {
            // MED retried midiOutClose after midiOutReset when it returned
            // MIDIERR_STILLPLAYING; the port's close cannot fail.
            handles[dev].reset();
        }
    }
    sendGMSystemOn(false);
}

// 0x476D30
void MidiOut::openUsedDevicesNoClose(const Song& song, bool& failed)
{
    failed = false;
    runningStatus.fill(0);
    unk16644 = 0;
    for (int i = 0; i < MaxInstruments; ++i) {
        const Instrument& in = song.instruments[size_t(i)];
        if (in.type != InstrumentType::Midi)
            continue;
        int32_t dev = (in.outputPort >= 0 && in.outputPort < NumPorts) ? portMap[size_t(in.outputPort)] : -1;
        if (dev < 0 || !openDevice(unsigned(dev)))
            failed = true;
    }
    sendGMSystemOn(false);
}

// 0x476CA0
void MidiOut::openForCurrentSong()
{
    Song* song = app().curSong.get();
    if (!song)
        return;
    bool hasMidi = false;
    for (int i = 0; i < MaxInstruments; ++i) {
        if (song->instruments[size_t(i)].type == InstrumentType::Midi) {
            hasMidi = true;
            break;
        }
    }
    if (!hasMidi)
        return;
    bool failed = false;
    if (!enabled) {
        // OctaMEDApp::setOption2612 0x4B50C0: menu 0x9D3B checked (the
        // program's, from isEnabled()), MIDI on, string 297 on failure.
        if (setEnabled(true))
            host().showStatusTimed(loadStr(297));
    } else {
        openUsedDevices(*song, failed);
    }
}

// 0x476300
void MidiOut::closeAll()
{
    ScopedStatus status(loadStr(313));
    sysexSender.waitAll();
    for (unsigned dev = 0; dev < unsigned(MaxDevices); ++dev) {
        if (dev < numDevs && handles[dev]) {
            handles[dev]->reset();
            handles[dev].reset();
        }
        gmOnSent[dev] = false;
    }
}

// 0x4770D0
bool MidiOut::setEnabled(bool on)
{
    bool failed = false;
    enabled = on;
    Song* song = app().curSong.get();
    if (on && song) {
        openUsedDevicesNoClose(*song, failed);
        return failed;
    }
    closeAll();
    return false;
}

// 0x474B80
void MidiOut::sendShort(int port, uint32_t msg)
{
    if (port < 0 || port >= NumPorts)
        return;
    uint32_t dev = uint32_t(portMap[size_t(port)]);
    if (dev >= 0x100 || !handles[dev])
        return;
    uint32_t out = msg;
    // Running status: channel messages 0x80..0xEF (a signed status byte
    // below -16).
    if (runningStatusEnabled && int8_t(msg) < -16) {
        if (uint8_t(msg) == runningStatus[dev])
            out = msg >> 8;
        else
            runningStatus[dev] = uint8_t(msg);
    }
    handles[dev]->sendShort(out);
}

// 0x474BE0
void MidiOut::sendToAll(uint32_t msg)
{
    for (auto& h : handles) {
        if (h)
            h->sendShort(msg);
    }
}

// 0x474D20
void midiAllNotesOff(IMidiOutPort* out)
{
    if (!out)
        return;
    for (uint32_t ch = 0; ch < 16; ++ch)
        out->sendShort(ch | 0x7BB0);
}

// 0x474D50
void MidiOut::allNotesOffAll()
{
    for (auto& h : handles) {
        if (h) {
            for (uint32_t ch = 0; ch < 16; ++ch)
                h->sendShort(ch | 0x7BB0);
        }
    }
}

// 0x475B60
int MidiOut::queueSysex(int port, const MidiDump& msg)
{
    if (port < 0 || port >= NumPorts)
        return 0;
    uint32_t dev = uint32_t(portMap[size_t(port)]);
    if (dev < 0x100 && handles[dev])
        return sysexSender.addSlot(handles[dev].get(), msg);
    return 0;
}

// 0x474C20 (MED: the timeSetEvent callback)
void MidiOut::activeSensingTimerProc()
{
    sendToAll(0xFE);
}

// 0x474C40: MED started a 250 ms periodic multimedia timer; the program
// ticks activeSensingTimerProc while activeSensingOn().
void MidiOut::setActiveSensing(bool on)
{
    activeSensingTimer = on;
}

// 0x474CA0
void MidiOut::resetRunningStatus()
{
    runningStatus.fill(0);
    unk16644 = 0;
}

// 0x474CD0
void MidiOut::setRunningStatus(bool on)
{
    if (on) {
        if (!runningStatusEnabled) {
            runningStatus.fill(0);
            unk16644 = 0;
            runningStatusEnabled = true;
        }
    } else if (runningStatusEnabled) {
        runningStatusEnabled = false;
    }
}

// 0x475BD0 (symbols: sendMMCPlay). The GM port value indexes handles[] and
// gmOnSent[] directly (not through portMap), as MED did.
void MidiOut::sendGMSystemOn(bool force)
{
    int32_t p = Config::getValue(cfg::MIDISettingsGMPort);
    if (p < 0 || p >= MaxDevices)
        return;
    if (!enabled)
        return;
    if (!force && !(currentSubSongIsGM() && Config::getValue(cfg::MIDISettingsAutomaticGMSystemOn) &&
                    !gmOnSent[size_t(p)]))
        return;
    IMidiOutPort* h = handles[size_t(p)].get();
    if (h && !sysexSender.sendCopy(h, GmSystemOn, 6)) {
        gmOnSent[size_t(p)] = true;
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
}

// 0x475C70 (symbols: sendMMCStop)
void MidiOut::sendGMSystemOff(bool force)
{
    int32_t p = Config::getValue(cfg::MIDISettingsGMPort);
    if (p < 0 || p >= MaxDevices)
        return;
    if (!enabled)
        return;
    if (!force && !(currentSubSongIsGM() && Config::getValue(cfg::MIDISettingsAutomaticGMSystemOn) &&
                    gmOnSent[size_t(p)]))
        return;
    IMidiOutPort* h = handles[size_t(p)].get();
    if (h && !sysexSender.sendCopy(h, GmSystemOff, 6)) {
        gmOnSent[size_t(p)] = false;
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
}

// 0x4729F0 (symbols: MidiOutManager::resetBothPorts): MIDI in re-opened
// when it is open.
void midiReopenInput()
{
    MidiIn* in = app().midiIn.get();
    if (in && in->isOpen()) {
        in->setActive(false);
        in->setActive(true);
    }
}

// ---------------------------------------------------------------------------
// "MIDI settings" option callbacks (not Hex-Rays functions; from the
// disassembly). MED tested g_app; the port tests the objects it uses.

// 0x472830
void cfgMidiCheckOutPort(ConfigEntry* e)
{
    if (e->value >= 256)
        throw OptFuncInvalidValue{};
}

// 0x472860: only when there are input devices.
void cfgMidiCheckInPort(ConfigEntry* e)
{
    MidiIn* in = app().midiIn.get();
    if (!in)
        return;
    int32_t n = int32_t(in->numDevs);
    if (e->value >= n && n != 0)
        throw OptFuncInvalidValue{};
}

// 0x4728A0
void cfgMidiActiveSensing(ConfigEntry* e)
{
    if (MidiOut* out = app().midiOut.get())
        out->setActiveSensing(e->value != 0);
}

// 0x4728D0
void cfgMidiRunningStatus(ConfigEntry* e)
{
    if (MidiOut* out = app().midiOut.get())
        out->setRunningStatus(e->value != 0);
}

// 0x472900: 0 off, 1 clock, 2 clock + start / stop.
void cfgMidiSendSync(ConfigEntry* e)
{
    if (Player* p = app().player.get()) {
        p->sendMidiClock = e->value != 0;
        p->sendMidiStartStop = e->value == 2;
    }
}

// 0x472930. Without a MidiOut (MED always had one; medcli may not) the
// text is kept as it was read and written back unchanged, so MED.cfg
// survives a load / save.
void cfgMidiRemap(const char* value, MFile* out)
{
    static std::string unapplied;
    if (MidiOut* m = app().midiOut.get()) {
        m->parseOrFormatPortMap(value, out);
    } else if (value) {
        unapplied = value;
    } else {
        out->writeString(unapplied);
    }
}

} // namespace med
