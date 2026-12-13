#include "midi/RtMidiDevices.h"

#include <med/MidiIn.h>

#include <RtMidi.h>
#include <SDL3/SDL.h>

#include <array>
#include <atomic>
#include <bitset>
#include <memory>
#include <mutex>

namespace midi {

namespace {

constexpr const char* ClientName = "MED SoundStudio";

// RtMidi's own reports: warnings to the log (RtMidi printed them on
// stderr); errors are thrown and caught where a port is made.
void ReportError(RtMidiError::Type type, const std::string& text, void*)
{
    if (type == RtMidiError::DEBUG_WARNING)
        return;
    SDL_Log("RtMidi: %s", text.c_str());
}

// MIDIOUTCAPSA / MIDIINCAPSA szPname: 31 characters and the NUL.
std::string CapsName(std::string s)
{
    if (s.size() > 31)
        s.resize(31);
    return s;
}

// The bytes of a channel or system message from its status byte (the data
// bytes that follow it); sysex has none here (it goes through sendLong).
int DataBytes(uint8_t status)
{
    if (status < 0xF0) {
        const uint8_t kind = status & 0xF0;
        return kind == 0xC0 || kind == 0xD0 ? 1 : 2;
    }
    switch (status) {
    case 0xF1:   // MTC quarter frame
    case 0xF3:   // song select
        return 1;
    case 0xF2:   // song position
        return 2;
    default:     // tune request, real time
        return 0;
    }
}

// The port's name in RtMidi's list, found again by name when the list moved
// since it was taken (a device plugged in or out).
template <class Rt>
int FindPort(Rt& rt, int deviceId, const std::vector<std::string>& names)
{
    const unsigned n = rt.getPortCount();
    if (deviceId < 0)
        return n > 0 ? 0 : -1;   // MIDI_MAPPER: the first port
    if (size_t(deviceId) >= names.size())
        return -1;
    const std::string& want = names[size_t(deviceId)];
    if (unsigned(deviceId) < n && rt.getPortName(unsigned(deviceId)) == want)
        return deviceId;
    for (unsigned i = 0; i < n; i++)
        if (rt.getPortName(i) == want)
            return int(i);
    return -1;
}

// ---------------------------------------------------------------------------
// An HMIDIOUT.

class RtMidiOutPort final : public med::IMidiOutPort {
public:
    explicit RtMidiOutPort(std::unique_ptr<RtMidiOut> out) : out_(std::move(out)) {}
    ~RtMidiOutPort() override
    {
        std::lock_guard<std::mutex> g(lock_);
        try {
            out_->closePort();
        } catch (const RtMidiError&) {
        }
    }

    // midiOutShortMsg. A message whose low byte is a data byte is one MidiOut
    // sent under running status (status dropped, data shifted down): the
    // last status completes it.
    void sendShort(uint32_t msg) override
    {
        std::lock_guard<std::mutex> g(lock_);
        uint8_t bytes[3];
        uint32_t rest = msg;
        uint8_t status = uint8_t(rest);
        if (status & 0x80) {
            rest >>= 8;
            if (status < 0xF0)
                running_ = status;   // channel messages set it
            else if (status < 0xF8)
                running_ = 0;        // system common clears it; real time leaves it
        } else {
            if (!running_)
                return;              // data with no status: WinMM ignored it too
            status = running_;
        }
        const int n = DataBytes(status);
        bytes[0] = status;
        for (int i = 0; i < n; i++, rest >>= 8)
            bytes[1 + i] = uint8_t(rest) & 0x7F;
        Track(bytes, n);
        Send(bytes, size_t(1 + n));
    }

    // midiOutLongMsg: the whole sysex, sent before returning.
    bool sendLong(const uint8_t* data, size_t size) override
    {
        if (!data || size == 0)
            return false;
        std::lock_guard<std::mutex> g(lock_);
        running_ = 0;
        return Send(data, size);
    }

    // midiOutReset: a note-off for every note left on, then the sustain
    // pedal up and the controllers reset on every channel.
    void reset() override
    {
        std::lock_guard<std::mutex> g(lock_);
        for (int ch = 0; ch < 16; ch++) {
            for (int note = 0; note < 128; note++) {
                if (on_[size_t(ch)].test(size_t(note))) {
                    const uint8_t off[3] = {uint8_t(0x80 | ch), uint8_t(note), 0};
                    Send(off, 3);
                }
            }
            on_[size_t(ch)].reset();
            const uint8_t sustain[3] = {uint8_t(0xB0 | ch), 64, 0};
            const uint8_t resetAll[3] = {uint8_t(0xB0 | ch), 121, 0};
            Send(sustain, 3);
            Send(resetAll, 3);
        }
        running_ = 0;
    }

private:
    // The notes sounding, for reset().
    void Track(const uint8_t* m, int dataBytes)
    {
        if (dataBytes != 2)
            return;
        const uint8_t kind = m[0] & 0xF0, ch = m[0] & 0x0F;
        if (kind == 0x90 && m[2] != 0)
            on_[ch].set(m[1]);
        else if (kind == 0x80 || kind == 0x90)
            on_[ch].reset(m[1]);
        else if (kind == 0xB0 && (m[1] == 123 || m[1] == 120))
            on_[ch].reset();   // all notes / sound off
    }

    bool Send(const uint8_t* data, size_t size)
    {
        try {
            out_->sendMessage(data, size);
            return true;
        } catch (const RtMidiError& e) {
            SDL_Log("MIDI out: %s", e.what());
            return false;
        }
    }

    std::mutex lock_;   // the UI thread and the audio callback both send
    std::unique_ptr<RtMidiOut> out_;
    uint8_t running_ = 0;
    std::array<std::bitset<128>, 16> on_{};
};

// ---------------------------------------------------------------------------
// An HMIDIIN: RtMidi's thread delivers what arrives (as WinMM's callback
// thread did) between start() and stop().

class RtMidiInPort final : public med::IMidiInPort {
public:
    RtMidiInPort(std::unique_ptr<RtMidiIn> in, med::MidiIn& receiver) : in_(std::move(in)), receiver_(receiver)
    {
        // WinMM passed everything: sysex (MIM_LONGDATA), clock and active
        // sensing (MIM_DATA).
        in_->ignoreTypes(false, false, false);
        in_->setCallback(&RtMidiInPort::Received, this);
    }
    ~RtMidiInPort() override
    {
        stop();
        try {
            in_->cancelCallback();
            in_->closePort();
        } catch (const RtMidiError&) {
        }
    }

    void start() override { running_ = true; }
    void stop() override
    {
        // Waits for a delivery in progress, so none comes after.
        std::lock_guard<std::mutex> g(lock_);
        running_ = false;
    }

private:
    static void Received(double, std::vector<unsigned char>* message, void* user)
    {
        auto* self = static_cast<RtMidiInPort*>(user);
        if (!message || message->empty())
            return;
        std::lock_guard<std::mutex> g(self->lock_);
        if (!self->running_)
            return;
        const std::vector<unsigned char>& m = *message;
        if (m[0] == 0xF0) {
            self->receiver_.onSysex(m.data(), m.size());   // MIM_LONGDATA
            return;
        }
        // MIM_DATA: status | data1 << 8 | data2 << 16.
        uint32_t msg = m[0];
        if (m.size() > 1)
            msg |= uint32_t(m[1]) << 8;
        if (m.size() > 2)
            msg |= uint32_t(m[2]) << 16;
        self->receiver_.onShortMsg(msg);
    }

    std::unique_ptr<RtMidiIn> in_;
    med::MidiIn& receiver_;
    std::mutex lock_;
    bool running_ = false;
};

} // namespace

// ---------------------------------------------------------------------------

RtMidiDevices::RtMidiDevices()
{
    MidiApi::setDefaultErrorCallback(&ReportError);
    try {
        RtMidiOut out(RtMidi::UNSPECIFIED, ClientName);
        api_ = RtMidi::getApiName(out.getCurrentApi());
        for (unsigned i = 0, n = out.getPortCount(); i < n; i++)
            outNames_.push_back(out.getPortName(i));
    } catch (const RtMidiError& e) {
        SDL_Log("MIDI out: %s", e.what());
    }
    try {
        RtMidiIn in(RtMidi::UNSPECIFIED, ClientName);
        for (unsigned i = 0, n = in.getPortCount(); i < n; i++)
            inNames_.push_back(in.getPortName(i));
    } catch (const RtMidiError& e) {
        SDL_Log("MIDI in: %s", e.what());
    }
    if (api_ == "dummy")
        api_.clear();
}

unsigned RtMidiDevices::numOutDevices() const
{
    return unsigned(outNames_.size());
}

std::string RtMidiDevices::outDeviceName(int deviceId) const
{
    if (deviceId < 0) {
#if defined(_WIN32)
        return "Microsoft MIDI Mapper";
#else
        return outNames_.empty() ? std::string("MIDI Mapper") : CapsName("Mapper: " + outNames_.front());
#endif
    }
    return size_t(deviceId) < outNames_.size() ? CapsName(outNames_[size_t(deviceId)]) : std::string();
}

std::unique_ptr<med::IMidiOutPort> RtMidiDevices::openOut(int deviceId)
{
    if (outNames_.empty())
        return nullptr;   // MMSYSERR_NODRIVER / MIDIERR_NODEVICE
    try {
        auto out = std::make_unique<RtMidiOut>(RtMidi::UNSPECIFIED, ClientName);
        const int port = FindPort(*out, deviceId, outNames_);
        if (port < 0)
            return nullptr;
        out->openPort(unsigned(port), "MED SoundStudio Out");
        if (!out->isPortOpen())
            return nullptr;
        return std::make_unique<RtMidiOutPort>(std::move(out));
    } catch (const RtMidiError& e) {
        SDL_Log("MIDI out %d: %s", deviceId, e.what());
        return nullptr;
    }
}

unsigned RtMidiDevices::numInDevices() const
{
    return unsigned(inNames_.size());
}

std::string RtMidiDevices::inDeviceName(int deviceId) const
{
    return deviceId >= 0 && size_t(deviceId) < inNames_.size() ? CapsName(inNames_[size_t(deviceId)]) : std::string();
}

std::unique_ptr<med::IMidiInPort> RtMidiDevices::openIn(int deviceId, med::MidiIn& receiver)
{
    if (inNames_.empty())
        return nullptr;
    try {
        auto in = std::make_unique<RtMidiIn>(RtMidi::UNSPECIFIED, ClientName);
        const int port = FindPort(*in, deviceId, inNames_);
        if (port < 0)
            return nullptr;
        // The callback is set (in the port) before the port opens, so
        // nothing waits in RtMidi's queue.
        auto* raw = in.get();
        auto result = std::make_unique<RtMidiInPort>(std::move(in), receiver);
        raw->openPort(unsigned(port), "MED SoundStudio In");
        if (!raw->isPortOpen())
            return nullptr;
        return result;
    } catch (const RtMidiError& e) {
        SDL_Log("MIDI in %d: %s", deviceId, e.what());
        return nullptr;
    }
}

RtMidiDevices& Devices()
{
    static RtMidiDevices devices;
    return devices;
}

} // namespace midi
