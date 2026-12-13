// Small binary helpers of the file formats, used across modules.
#pragma once

#include <cstdint>
#include <vector>

namespace med {

class MFile;

// 0x4666B0: `count` big-endian longs (MFile::readBE32), e.g. the synth
// waveform offset table of a SynthInstr (io.mmd, Song::loadSynthInstrument).
std::vector<uint32_t> readU32Table(MFile& f, unsigned count);

// 0x483E70: resizes v to `count` and fills it with little-endian longs
// (MFile::readLE32): S3M / IT parapointer tables.
std::vector<uint32_t>& readUInt32Vector(std::vector<uint32_t>& v, MFile& r, unsigned count);

// 0x490C40: an integer sample rate as an AIFF 80-bit IEEE extended, MED's
// way: exponent 16398, the value shifted left until bit 15 is set (one
// decrement per shift), then only the 16-bit mantissa high word is written
// (out[0..1] exponent BE, out[2..3] mantissa BE). Bytes 4..9 are left as
// they were: the caller zeroes them. Only correct for rates < 65536 (MED's
// rates always are); value 0 loops forever in MED.
void writeIeeeExtended(int value, uint8_t* out);

} // namespace med
