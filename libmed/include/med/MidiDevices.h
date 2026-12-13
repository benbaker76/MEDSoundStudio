// The MIDI devices, as libmed sees them: what MED did with WinMM
// (midiOut*/midiIn*) is asked of the program, which implements these
// interfaces with RtMidi. libmed keeps MED's device-independent logic
// (MidiOut: port map, running status, MMC, active sensing, sysex queue;
// MidiIn: sink stack, thru, sysex buffers).
//
// Device ids are WinMM's: 0..n-1 for the system's devices and -1 for the
// default device (WinMM's MIDI_MAPPER; MidiOut device index 0). With no
// MidiDevices set (medcli, tests) there are no devices: MidiOut has only
// index 0 and opening it fails quietly.
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace med {

class MidiIn;

// An open output device (MED: an HMIDIOUT). Called from the UI thread and,
// for the player's events, from the render (the program's audio
// callback); the implementation serialises them.
class IMidiOutPort {
public:
    virtual ~IMidiOutPort() = default;   // midiOutClose
    // midiOutShortMsg: status | data1 << 8 | data2 << 16. With running
    // status on (MidiOut::sendShort), a message whose status repeats the
    // device's last one arrives shifted right by 8 (data bytes only): the
    // implementation keeps the last status and completes it, since RtMidi
    // takes whole messages.
    virtual void sendShort(uint32_t msg) = 0;
    // midiOutLongMsg (system exclusive, F0 .. F7), sent before returning:
    // the data may be freed after the call. False on failure.
    virtual bool sendLong(const uint8_t* data, size_t size) = 0;
    // midiOutReset: note-off for every note on every channel, then
    // controllers reset.
    virtual void reset() = 0;
};

// An open input device (MED: an HMIDIIN). The implementation delivers
// what arrives, on its own thread (as WinMM's callback did), to
// MidiIn::onShortMsg / MidiIn::onSysex of the MidiIn that opened it, from
// start() until stop() or destruction.
class IMidiInPort {
public:
    virtual ~IMidiInPort() = default;    // midiInClose
    virtual void start() = 0;            // midiInStart
    virtual void stop() = 0;             // midiInStop + midiInReset
};

class MidiDevices {
public:
    virtual ~MidiDevices() = default;

    // midiOutGetNumDevs
    virtual unsigned numOutDevices() const = 0;
    // midiOutGetDevCaps szPname (31 chars in MED's MIDIOUTCAPSA); id -1:
    // the default device's name.
    virtual std::string outDeviceName(int deviceId) const = 0;
    // midiOutOpen; nullptr on failure.
    virtual std::unique_ptr<IMidiOutPort> openOut(int deviceId) = 0;

    // midiInGetNumDevs
    virtual unsigned numInDevices() const = 0;
    // midiInGetDevCaps szPname
    virtual std::string inDeviceName(int deviceId) const = 0;
    // midiInOpen; nullptr on failure.
    virtual std::unique_ptr<IMidiInPort> openIn(int deviceId, MidiIn& receiver) = 0;
};

// nullptr = no MIDI devices (the default). Set by the program before
// AppState::midiOut / midiIn are constructed.
MidiDevices* midiDevices();
void setMidiDevices(MidiDevices* devices);

} // namespace med
