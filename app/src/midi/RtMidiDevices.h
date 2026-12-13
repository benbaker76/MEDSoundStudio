// libmed's MIDI devices (med/MidiDevices.h) through RtMidi: what MED did
// with WinMM's midiOut* / midiIn* calls. Device ids are WinMM's: 0..n-1 the
// system's ports in RtMidi's order (taken once, when the devices are first
// listed, as WinMM's numbering stayed until a restart), -1 the default
// device (MIDI_MAPPER: the first port).
//
// With no MIDI system (no ALSA sequencer under WSL, no CoreMIDI ...) there
// are no devices: MidiOut has only its mapper entry and opening it fails
// quietly, MidiIn has none.
#pragma once

#include <med/MidiDevices.h>

#include <string>
#include <vector>

namespace midi {

class RtMidiDevices final : public med::MidiDevices {
public:
    RtMidiDevices();

    unsigned numOutDevices() const override;
    std::string outDeviceName(int deviceId) const override;
    std::unique_ptr<med::IMidiOutPort> openOut(int deviceId) override;

    unsigned numInDevices() const override;
    std::string inDeviceName(int deviceId) const override;
    std::unique_ptr<med::IMidiInPort> openIn(int deviceId, med::MidiIn& receiver) override;

    // The ports as found (for the log and the settings dialogs).
    const std::vector<std::string>& OutNames() const { return outNames_; }
    const std::vector<std::string>& InNames() const { return inNames_; }
    // RtMidi's API name ("alsa", "winmm" ...), empty when none works.
    const std::string& ApiName() const { return api_; }

private:
    std::vector<std::string> outNames_, inNames_;
    std::string api_;
};

// The instance installed with med::setMidiDevices at start-up.
RtMidiDevices& Devices();

} // namespace midi
