// MIDI input (0x4744A0..0x474960): MidiIn, 780 bytes, embedded in g_app at
// +23020 (AppState::midiIn), and the sinks it hands messages to.
//
// What arrives goes to the sink on top of a 9-deep stack: the main
// window's (note entry: OctaMEDWin::MidiSink, posts MainMsg::MidiNoteInput
// for note on/off) or, while it is open, the MIDI message editor's capture
// (HexEdit_Int::MidiSink). Sinks are the program's; they are called on the
// input device's thread, as WinMM's callback was, and hand the message to
// their UI thread themselves.
#pragma once

#include "med/MidiDevices.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace med {

// vftable B60C8C.
class MidiInputSink {
public:
    // 0x4B2560
    MidiInputSink() = default;
    // vtbl+8: 0x4B2590 / 0x4B4BA0 scalar deleting destructors -> 0x4B2570.
    virtual ~MidiInputSink() = default;
    // vtbl+0: pure (_purecall 0x4DAAE1). A short message,
    // status | data1 << 8 | data2 << 16 (MIM_DATA dwParam1).
    virtual void onShortMsg(uint32_t msg) = 0;
    // vtbl+4: 0x4B2580 (base: does nothing). A system-exclusive buffer
    // (MIM_LONGDATA: MED passed the MIDIHDR; its lpData /
    // dwBytesRecorded here). Valid during the call only.
    virtual void onSysex(const uint8_t* data, size_t size);
};

// OctaMEDWin::MidiSink (0x4B3C90; destructor 0x4B4BA0): note on / note
// off messages go to the main window as MainMsg::MidiNoteInput (lParam =
// the message), through the host. Pushed by the program at startup.
class MainWindowMidiSink : public MidiInputSink {
public:
    // 0x4B3C90
    void onShortMsg(uint32_t msg) override;
};

// HexEdit_Int::MidiSink, the MIDI message editor's capture sink: MED
// posted 0x502 (short message) / 0x503 (the MIDIHDR) to the editor's
// window. The port calls the editor's functions instead (on the input
// thread: they must hand the data to their UI thread; the sysex bytes are
// valid during the call only).
class MessageEditorMidiSink : public MidiInputSink {
public:
    // 0x4A8190
    void onShortMsg(uint32_t msg) override;
    // 0x4A81B0
    void onSysex(const uint8_t* data, size_t size) override;

    std::function<void(uint32_t)> shortMsg;
    std::function<void(const uint8_t*, size_t)> sysex;
};

class MidiIn {
public:
    static constexpr int MaxDevices = 16;
    static constexpr int MaxSinks = 9;
    static constexpr size_t SysexBufferSize = 100000;

    // 0x4744E0: names of up to 16 input devices. MED threw
    // OM_Error_MIDIIn when a device's caps could not be read.
    MidiIn();
    // (no destructor in MED; closeDevice 0x4747F0 was its helper)
    ~MidiIn();
    MidiIn(const MidiIn&) = delete;
    MidiIn& operator=(const MidiIn&) = delete;

    // 0x4744A0
    MidiInputSink* currentSink() const { return currentSink_; }
    // 0x474570: ignored when 9 are stacked.
    void pushSink(MidiInputSink* s);
    // 0x4745A0: the previous sink becomes current (nullptr when empty).
    void popSink();

    // 0x474840: opens device cfg 2710 (OM_Error_MIDIIn if it fails; code 2,
    // MMSYSERR_BADDEVICEID, when there is no such device); if
    // thru is on (cfg 2711) opens the device port cfg 2712 maps to
    // (MidiOut::portMap / deviceIds) as the thru output (MED:
    // midiConnect; the port forwards in onShortMsg); prepares the sysex
    // buffers; starts.
    void open();
    // 0x474730: stop, reset, buffers released, closed; thru output closed.
    void close();
    // 0x4747F0: identical copy of close (MED's destructor helper).
    void closeDevice() { close(); }
    // 0x474900: open() / close() as needed.
    void setActive(bool on);
    bool isOpen() const { return static_cast<bool>(in_); }

    // 0x4745D0: two 100000-byte sysex buffers (MIDIHDR + midiInAddBuffer).
    // OM_Error_MIDIIn on failure.
    void prepareBuffers();
    // 0x474680: hands a used buffer back to the device (midiInAddBuffer).
    // Nothing to do in the port: the input port delivers copies.
    void requeueBuffer(int index);
    // 0x4746C0
    void unprepareBuffers();

    // 0x474780 midiInProc, split by message. Called by the IMidiInPort on
    // its thread. MIM_DATA: thru (MED's midiConnect; the port forwards to
    // the thru output), then currentSink->onShortMsg.
    void onShortMsg(uint32_t msg);
    // MIM_LONGDATA: thru, then currentSink->onSysex.
    void onSysex(const uint8_t* data, size_t size);
    // MIM_MOREDATA: ++moreDataCount (only while a sink is current, as
    // MED's callback tested the sink first).
    void onMoreData();

    // 0x474960 (getField28, conf low): this+28, inside the caps array
    // (device 0's driver version). Kept for the caller to be identified.
    int32_t getField28() const { return unk28; }

    unsigned numDevices() const { return numDevs; }
    const std::string& deviceName(int dev) const { return deviceNames[dev]; }

    int32_t moreDataCount = 0;                             // +0   MIM_MOREDATA count
    std::array<std::vector<uint8_t>, 2> sysexBuffers;      // +4   MIDIHDR*[2]
    uint32_t numDevs = 0;                                  // +12  <= 16
    std::unique_ptr<IMidiInPort> in_;                      // +16  HMIDIIN
    std::unique_ptr<IMidiOutPort> thruOut;                 // +20  HMIDIOUT (thru)
    std::array<std::string, MaxDevices> deviceNames;       // +24  MIDIINCAPSA[16], 44 bytes each
    int32_t unk28 = 0;                                     // +28  (see getField28)
    int32_t sinkCount = 0;                                 // +728
    MidiInputSink* currentSink_ = nullptr;                 // +732
    std::array<MidiInputSink*, MaxSinks> sinkStack{};      // +736
    bool unk776 = false;                                   // +776 cleared in the ctor
};

} // namespace med
