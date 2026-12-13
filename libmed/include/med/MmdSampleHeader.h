// The header in front of a plain sample in an MMD (and of a hybrid synth
// sound's sample, Song::loadSynthInstrument 0x467920): MmdSampleHeader,
// 24 bytes in MED.exe. Reading it is the constructor (symbols.json calls it
// MmdSampleHeader::read); readSampleData then builds the Sample.
//
// On disk: uint32 length (bytes for 16-bit samples), int16 type
// (MmdSampleFlags / MmdInstrDataType, med/MmdFormat.h); when packed,
// uint16 packType, uint16 subType, uint16 pad, uint32 packedSize per channel.
#pragma once

#include "med/Sample.h"

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace med {

class MFile;   // io.formats (med/MFile.h)

class MmdSampleHeader {
public:
    // 0x46B820. Unsupported types add warnings (strings 247 octave types
    // 1..6, 248 > 7, 249 type < -4, 250 unknown pack type -> skip), added
    // only if not already present (PtrVector::addUnique on MED's MsgLog).
    // A type < 0 (synth, hybrid, HighLife, VSTi) stops after the type word.
    MmdSampleHeader(MFile& f, std::vector<std::string>& warnings);

    // 0x46B980: debugTrace("Sample header: %d frames, %s, %s, type=%d, ...").
    void dump() const;

    // 0x46BCD0: the sample data that follows the header: ADPCM-packed
    // channels (AdpcmCodec::decodeChannel), or raw / delta-coded 8- or
    // 16-bit big-endian data, planar. Values clamp to -32767..32767 (8-bit:
    // byte << 8, kept as & 0xFF00). nullptr when skip is set.
    std::unique_ptr<Sample> readSampleData(MFile& f) const;

    bool isInstrumentType() const { return type < 0; }

    uint32_t length = 0;                       // +0  frames (16-bit: byte length / 2)
    bool is16Bit = true;                       // +4
    bool stereo = true;                        // +5
    int16_t type = 0;                          // +6  type word as on disk
    uint16_t packType = 0;                     // +8  0 none, 1 ADPCM
    uint16_t subType = 0;                      // +10 ADPCM mode + 1 (1..3)
    std::array<uint32_t, 2> packedSize{};      // +12 / +16 packed bytes per channel
    bool skip = false;                         // +20 unsupported packing: no data read
};

} // namespace med
