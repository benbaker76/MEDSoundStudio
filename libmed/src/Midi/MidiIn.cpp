// MIDI input (0x4744A0..0x474960) and its sinks (0x4A8190, 0x4B2560..,
// 0x4B3C90).
#include "med/MidiIn.h"

#include "med/AppState.h"
#include "med/Config.h"
#include "med/Errors.h"
#include "med/Host.h"
#include "med/MidiOut.h"
#include "med/MidiSync.h"

namespace med {

namespace {
// MMSYSERR_BADDEVICEID: what midiInOpen returned for a missing device.
constexpr int BadDeviceId = 2;
} // namespace

// 0x4B2580: the base sink ignores system exclusive data.
void MidiInputSink::onSysex(const uint8_t* /*data*/, size_t /*size*/)
{
}

// 0x4B3C90
void MainWindowMidiSink::onShortMsg(uint32_t msg)
{
    uint32_t status = msg & 0xF0;
    if (status == 0x80 || status == 0x90)
        host().notify(MainMsg::MidiNoteInput, 0, intptr_t(msg));
}

// 0x4A8190 (PostMessage 0x502)
void MessageEditorMidiSink::onShortMsg(uint32_t msg)
{
    if (shortMsg)
        shortMsg(msg);
}

// 0x4A81B0 (PostMessage 0x503 with the MIDIHDR)
void MessageEditorMidiSink::onSysex(const uint8_t* data, size_t size)
{
    if (sysex)
        sysex(data, size);
}

// 0x4744E0
MidiIn::MidiIn()
{
    MidiDevices* devs = midiDevices();
    unsigned n = devs ? devs->numInDevices() : 0;
    numDevs = n <= unsigned(MaxDevices) ? n : unsigned(MaxDevices);
    for (unsigned i = 0; i < numDevs; ++i) {
        std::string name = devs->inDeviceName(int(i));
        if (name.size() > 31)
            name.resize(31);  // MIDIINCAPSA::szPname[32]
        deviceNames[i] = name;
    }
}

// MED had no destructor (OctaMEDApp's popped the sinks; 0x4747F0 was the
// close helper).
MidiIn::~MidiIn()
{
    close();
}

// 0x474570
void MidiIn::pushSink(MidiInputSink* s)
{
    if (sinkCount < MaxSinks) {
        sinkStack[size_t(sinkCount)] = s;
        ++sinkCount;
        currentSink_ = s;
    }
}

// 0x4745A0
void MidiIn::popSink()
{
    if (sinkCount) {
        --sinkCount;
        currentSink_ = sinkCount == 0 ? nullptr : sinkStack[size_t(sinkCount - 1)];
    }
}

// 0x4745D0
void MidiIn::prepareBuffers()
{
    for (auto& b : sysexBuffers) {
        if (b.empty())
            b.resize(SysexBufferSize);
    }
}

// 0x474680
void MidiIn::requeueBuffer(int /*index*/)
{
}

// 0x4746C0
void MidiIn::unprepareBuffers()
{
    for (auto& b : sysexBuffers)
        std::vector<uint8_t>().swap(b);
}

// 0x474730 (and its copy 0x4747F0): midiInStop, midiInReset, buffers,
// midiInClose, then the thru output.
void MidiIn::close()
{
    if (!in_)
        return;
    in_->stop();
    unprepareBuffers();
    in_.reset();
    thruOut.reset();
}

// 0x474840
void MidiIn::open()
{
    MidiDevices* devs = midiDevices();
    int dev = Config::getValue(cfg::MIDISettingsInputPort);
    if (devs)
        in_ = devs->openIn(dev, *this);
    if (!in_)
        throw OM_Error_MIDIIn(BadDeviceId);
    if (Config::getValue(cfg::MIDISettingsThru)) {
        MidiOut* out = app().midiOut.get();
        int port = Config::getValue(cfg::MIDISettingsThruPort);
        if (out && devs && port >= 0 && port < MidiOut::NumPorts) {
            int32_t d = out->portMap[size_t(port)];
            if (d >= 0)
                thruOut = devs->openOut(out->deviceIds[size_t(d)]);  // midiOutOpen + midiConnect
        }
    }
    prepareBuffers();
    in_->start();
}

// 0x474900
void MidiIn::setActive(bool on)
{
    if (in_) {
        if (!on)
            close();
    } else if (on) {
        open();
    }
}

// 0x474780 MIM_DATA
void MidiIn::onShortMsg(uint32_t msg)
{
    if (thruOut)
        thruOut->sendShort(msg);
    // the port's: clock, start / continue / stop, song position
    const uint8_t status = uint8_t(msg);
    if (status == 0xF2 || (status >= 0xF8 && status <= 0xFC))
        midiSync().onMessage(msg, MidiSync::nowSeconds());
    if (MidiInputSink* s = currentSink_)
        s->onShortMsg(msg);
}

// 0x474780 MIM_LONGDATA
void MidiIn::onSysex(const uint8_t* data, size_t size)
{
    if (thruOut)
        thruOut->sendLong(data, size);
    if (MidiInputSink* s = currentSink_)
        s->onSysex(data, size);
}

// 0x474780 MIM_MOREDATA
void MidiIn::onMoreData()
{
    if (currentSink_)
        ++moreDataCount;
}

} // namespace med
