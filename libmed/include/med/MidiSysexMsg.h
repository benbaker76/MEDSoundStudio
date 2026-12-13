// MidiSysexMsg (0x434270..0x434450): MED's 36-byte MIDI message dump
// {uint8_t* data +0, size +4, capacity +8, char name[20] +12, HANDLE
// busyEvent +32}. It is the same object as core.song's MidiDump
// (med/Song.h, SubSong::midiDumps): one struct, two names in the
// classification. The struct stays core.song's; its methods are declared
// here as free functions on it, until core.song takes them as MidiDump
// members (analysis/port/config-midi.md, requests).
//
// MED's busy event was a manual-reset event used as a mutex: every access
// waited for it, and prepareHeader kept it claimed while the data was
// queued to a device (until MOM_DONE). MidiDump::lock is that mutex; the
// port sends a copy of the data (MidiSysexSender), so the message is not
// held while a send is pending.
#pragma once

#include "med/Song.h"

#include <cstdint>
#include <string>
#include <vector>

namespace med {

using MidiSysexMsg = MidiDump;

// 0x434270 MidiSysexMsg::MidiSysexMsg: empty data, empty name.
//   (MidiDump's default constructor.)

// 0x4342A0: strncpy 20 (19 chars kept), then refreshes control 1465 (the
// MIDI message editor's name field) through the host.
void midiSysexSetName(MidiSysexMsg& m, const std::string& name);
// 0x4342E0: zero-fills the data, keeping its size.
void midiSysexZeroData(MidiSysexMsg& m);
// 0x434320: frees the data (size and capacity 0).
void midiSysexFreeData(MidiSysexMsg& m);
// 0x434360: data[i], 0 when i >= size.
uint8_t midiSysexByteAt(const MidiSysexMsg& m, unsigned i);
// 0x4343A0: removes `count` bytes at `pos` if size > count and
// pos + count <= size (so never the whole message).
void midiSysexErase(MidiSysexMsg& m, int pos, unsigned count);
// 0x434400 prepareHeader / 0x434450 unprepareHeader: WinMM header
// handling. The port's equivalent takes a locked copy of the bytes.
std::vector<uint8_t> midiSysexSnapshot(const MidiSysexMsg& m);

} // namespace med
