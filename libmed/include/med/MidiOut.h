// MIDI output (0x4744D0..0x4770D0): MidiOut, 17960 bytes, embedded in
// g_app at +2612 (AppState::midiOut), and its sysex queue MidiSysexSender
// (+17936).
//
// MED's model, kept:
// * A "port" (0..255) is what instruments (Instrument::outputPort) and
//   the options use; the port map (MED.cfg "MIDI Remap = 0:0 1:1 ...")
//   sends each port to a device index, -1 = none.
// * Device index 0 is WinMM's MIDI mapper (device id -1), index i >= 1
//   the system device i-1; numDevs = devices + 1, at most 256.
// * Devices are opened on demand for the instruments of the song
//   (openUsedDevices) when MIDI is enabled (menu 0x9D3B, setEnabled).
//
// The devices themselves are the program's (med/MidiDevices.h). MED's
// multimedia timer goes: active sensing is ticked by the program
// (activeSensingTimerProc every 250 ms while activeSensingOn()). The sysex
// sender keeps its thread (std::thread).
#pragma once

#include "med/MidiDevices.h"

#include <array>
#include <condition_variable>
#include <deque>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace med {

class Song;
class MFile;
struct MidiDump;
struct ConfigEntry;

// The sysex queue: 32 slots of {message, device, MIDIHDR, queued,
// autoDelete} (76 bytes each in MED) and a sender thread. The player's
// sysex events (command 0x20) are added when scheduled (MidiOut::queueSysex
// from EventScheduler::queueMidiLong) and sent when due (send): send()
// hands the slot to the thread (MED: PostThreadMessage 0x500), the thread
// calls IMidiOutPort::sendLong and then onDone (MED: midiOutLongMsg, then
// MOM_DONE through MidiOut::midiOutProc).
//
// MED's slot held the MidiDump itself, prepared (MidiSysexMsg::
// prepareHeader claimed the dump's busy event until unprepareHeader); the
// port copies the dump's bytes into the slot when it is added, so the dump
// is never held.
class MidiSysexSender {
public:
    static constexpr int NumSlots = 32;

    // 0x474E70: empty slots, the sender thread started.
    MidiSysexSender();
    // (MidiOut's destructor 0x476B20: waitAll, then WM_QUIT to the thread
    // and wait for it.)
    ~MidiSysexSender();
    MidiSysexSender(const MidiSysexSender&) = delete;
    MidiSysexSender& operator=(const MidiSysexSender&) = delete;

    // 0x474ED0: takes a free slot for `msg` on `out`. Returns the 1-based
    // slot id, 0 if all 32 are taken.
    int addSlot(IMidiOutPort* out, const MidiDump& msg);
    // 0x474F40: queues the slot to the sender thread unless it is already
    // queued.
    void send(int slotId);
    // 0x474FB0 (MOM_DONE through MidiOut::midiOutProc 0x475BA0): frees the
    // slot and wakes waitAll. `slotIndex` is 0-based (MED passed the
    // MIDIHDR and searched the slots for it).
    void onDone(int slotIndex);
    // 0x475040: true while the slot is queued; otherwise releases it.
    // `slot` is 0-based here, as MED indexed it.
    bool isBusy(int slot);
    // 0x4750A0: copies `data` into a free auto-delete slot and queues it.
    // Returns true on failure (no free slot), as MED did.
    bool sendCopy(IMidiOutPort* out, const uint8_t* data, unsigned len);
    // 0x475D10 flush: releases idle slots, waits until none is queued.
    void waitAll();
    // +36 pendingCount_: Player::doTick's 0x0F F7 reads it (g_app+20584).  // added by core-player
    int32_t pendingCount() const { return pendingCount_; }

    // 0x474DB0: the sender thread's loop (MED: GetMessage loop, message
    // 0x500 -> midiOutLongMsg; on failure the slot was released at once,
    // on success MOM_DONE came later).
    void threadProc();
    bool sendNext(bool wait);

private:
    struct Slot {
        bool used = false;              // +0 non-null (MidiDump* / auto-delete buffer)
        const MidiDump* msg = nullptr;  // +0 the dump it was added for (nullptr for sendCopy)
        IMidiOutPort* out = nullptr;    // +4 HMIDIOUT
        std::vector<uint8_t> data;      // +8 MIDIHDR (64 bytes) -> the bytes sent
        bool queued = false;            // +72
        bool autoDelete = false;        // +73 (sendCopy's own buffer)
    };
    // MidiSysexMsg::unprepareHeader / free of the auto-delete buffer.
    void releaseSlot(Slot& s);

    std::recursive_mutex lock_;               // +0  CRITICAL_SECTION
    std::condition_variable_any doneEvent_;   // +24 auto-reset event (SetEvent in onDone)
    bool doneSignalled_ = false;              //     its state
    std::thread thread_;                      // +28 thread handle, +32 thread id
    std::deque<int> posted_;                  //     the thread's message queue (slot indices)
    std::condition_variable_any postedEvent_;
    bool quit_ = false;                       //     WM_QUIT
    int32_t pendingCount_ = 0;                // +36 dump slots added and not done
    std::array<Slot, NumSlots> slots_;        // +44
};

// A device list entry, 60 bytes: {int, std::string +4, std::string +32}.
// Only its destructor (0x473260) is known; the MIDI device map dialog
// (MidiDevMapDlg, ui.dialogs) is its likely user.
struct MidiDevName {
    int32_t device = 0;          // +0  (unverified)
    std::string name;            // +4  (unverified)
    std::string portName;        // +32 (unverified)
};

class MidiOut {
public:
    static constexpr int NumPorts = 256;
    static constexpr int MaxDevices = 256;

    // 0x476980: numDevs = devices + 1 (max 256); portMap identity for
    // indices < numDevs, -1 above; device 0 = default (id -1), device
    // i = id i-1; names from the devices ("Number of MIDI devices is %d",
    // "MIDI device name %s" traced). MED threw OM_Error_MIDIOut when a
    // device's caps could not be read.
    MidiOut();
    // 0x476B20: active sensing off, closeAll, sysex queue flushed.
    ~MidiOut();
    MidiOut(const MidiOut&) = delete;
    MidiOut& operator=(const MidiOut&) = delete;

    // 0x4744D0 (getPortField): the WinMM device id of device index `dev`
    // (+15364 table; -1 = default).
    int32_t deviceId(int dev) const { return deviceIds[dev]; }
    // 0x474990: name of the device `port` is mapped to, or string 652
    // ("none").
    std::string getPortDeviceName(int port) const;
    // 0x4749C0: portMap[port] = device if device < numDevs.
    void mapPort(int port, unsigned device);
    // 0x474A00 (via the "MIDI Remap" handler 0x472930): with `in`, resets
    // the map to -1 and reads " %d:%d" pairs (device < numDevs); with
    // nullptr, writes the mapped ports as "%d:%d" separated by spaces.
    void parseOrFormatPortMap(const char* in, MFile* out);
    // 0x476BD0: the first port mapped to the device named `name`; -1 if
    // the name is unknown or no port maps to it.
    int findPortByDeviceName(const std::string& name) const;

    // 0x476130: opens device `dev` unless open; true if open.
    bool openDevice(unsigned dev);
    // 0x474B40: reset + close.
    void closeDevice(unsigned dev);
    // 0x476190: the ports of the song's MIDI instruments (type Midi,
    // Instrument::outputPort) -> devices to keep; if enabled: running
    // status reset, sysex queue flushed, needed devices opened (failed =
    // true if one could not be), the others closed (MED retried a close
    // after midiOutReset on MIDIERR_STILLPLAYING); then sendGMSystemOn(false).
    void openUsedDevices(const Song& song, bool& failed);
    // 0x476D30 openUsedDevicesNoClose: running status reset; opens the
    // devices of the song's MIDI instruments (failed if a port is unmapped
    // or a device does not open); sendGMSystemOn(false). Closes nothing.
    void openUsedDevicesNoClose(const Song& song, bool& failed);
    // 0x476CA0: if the current song has a MIDI instrument: open its
    // devices, or if MIDI is disabled switch it on as
    // OctaMEDApp::setOption2612 0x4B50C0 did (setEnabled(true), timed
    // status string 297 on failure; the program checks menu 0x9D3B from
    // isEnabled()).
    void openForCurrentSong();
    // 0x476300: status string 313 while it runs; sysex queue flushed;
    // every device reset and closed; GM-on marks cleared.
    void closeAll();
    // 0x4770D0: sets enabled; on: openUsedDevicesNoClose for the current
    // song, returns its failure flag; off: closeAll, returns false.
    bool setEnabled(bool on);
    bool isEnabled() const { return enabled; }

    // 0x474B80: port -> device; nothing if unmapped or closed. With
    // running status on, a channel message (status 0x80..0xEF) whose
    // status equals the device's last one is sent as msg >> 8, otherwise
    // the status is remembered.
    void sendShort(int port, uint32_t msg);
    // 0x474BE0: to every open device, no running status.
    void sendToAll(uint32_t msg);
    // 0x474D50: CC 123 (0x7BB0 | ch) on 16 channels of every open device.
    void allNotesOffAll();
    // 0x475B60: port -> open device -> MidiSysexSender::addSlot; 0 if the
    // port is unmapped or closed.
    int queueSysex(int port, const MidiDump& msg);

    // 0x474C20 activeSensingTimerProc: sendToAll(0xFE). The program calls
    // it every 250 ms while activeSensingOn() (MED: timeSetEvent 250 ms,
    // resolution 35 ms).
    void activeSensingTimerProc();
    // 0x474C40 (cfg 2703 onChange 0x4728A0)
    void setActiveSensing(bool on);
    bool activeSensingOn() const { return activeSensingTimer; }
    // 0x474CA0: clears the running-status table and unk16644.
    void resetRunningStatus();
    // 0x474CD0 (cfg 2702 onChange 0x4728D0): resets the table when
    // switching on.
    void setRunningStatus(bool on);

    // 0x475BD0 (symbols: sendMMCPlay; the 6 bytes at g_mmcPlaySysex
    // D549B8 are F0 7E 7F 09 01 F7, the GM System On message, not MMC):
    // sends it to handles[cfg 2700] (the GM Port value used as a device
    // index, not through portMap: MED's, kept) if MIDI is enabled
    // and (force, or the current sub-song has flag 0x10 (GM) and cfg 2709
    // "Automatic GM System On" is on and it was not sent yet); on success
    // marks it sent and sleeps 100 ms (kept: the devices need the pause).
    void sendGMSystemOn(bool force);
    // 0x475C70 (symbols: sendMMCStop): GM System Off F0 7E 7F 09 02 F7
    // (g_mmcStopSysex D549C0), same conditions with "was sent"; clears
    // the mark.
    void sendGMSystemOff(bool force);

    // 0x475BA0 midiOutProc (MOM_DONE -> sysexSender.onDone): the sender
    // thread calls onDone itself after IMidiOutPort::sendLong returned.

    std::array<int32_t, NumPorts> portMap{};                    // +0     port -> device, -1 none
    uint32_t numDevs = 0;                                       // +1024  devices + 1 (mapper)
    std::array<std::unique_ptr<IMidiOutPort>, MaxDevices> handles;  // +1028 HMIDIOUT
    std::array<std::string, MaxDevices> deviceNames;            // +2052  MIDIOUTCAPSA[256] (szPname at +8)
    std::array<int32_t, MaxDevices> deviceIds{};                // +15364 -1 = default
    std::array<uint8_t, MaxDevices> runningStatus{};            // +16388 last status per device
    uint8_t unk16644 = 0;                                       // +16644 cleared with the table, never read here
    std::array<bool, MaxDevices> gmOnSent{};                    // +16645 GM System On sent, by port number
    std::array<int32_t, MaxDevices> unk16904{};                 // +16904 zeroed in the ctor, never read here
    bool enabled = false;                                       // +17928 MIDI on (menu 0x9D3B)
    bool runningStatusEnabled = false;                          // +17929
    bool activeSensingTimer = false;                            // +17932 timer id
    MidiSysexSender sysexSender;                                // +17936
};

// 0x474D20: CC 123 on 16 channels of one device.
void midiAllNotesOff(IMidiOutPort* out);

// 0x4729F0 (symbols: MidiOutManager::resetBothPorts): if MIDI in is open,
// closes and reopens it (MidiIn::setActive(false), setActive(true)) so a
// changed input / thru option takes effect.
void midiReopenInput();

// onChange / handler callbacks of the "MIDI settings" table (D53F98).
// None is a Hex-Rays function; ported from the disassembly.
// 0x472830 (GM Port 2700, Old Port 2701, Thru Port 2712): rejects a value
//   >= 256 (throws OptFuncInvalidValue; Config::set restores the old one).
void cfgMidiCheckOutPort(ConfigEntry* e);
// 0x472860 (Input Port 2710): rejects a value >= MidiIn::numDevs when
//   there are input devices.
void cfgMidiCheckInPort(ConfigEntry* e);
// 0x4728A0 (Active Sensing 2703): app().midiOut->setActiveSensing(value != 0).
void cfgMidiActiveSensing(ConfigEntry* e);
// 0x4728D0 (Running Status 2702): app().midiOut->setRunningStatus(value != 0).
void cfgMidiRunningStatus(ConfigEntry* e);
// 0x472900 (Send Sync 2706): app().player->sendMidiClock = value != 0
//   (+0x20AC8), sendMidiStartStop = value == 2 (+0x20AC9).
void cfgMidiSendSync(ConfigEntry* e);
// 0x472930 ("MIDI Remap" handler): app().midiOut->parseOrFormatPortMap.
void cfgMidiRemap(const char* value, MFile* out);

} // namespace med
