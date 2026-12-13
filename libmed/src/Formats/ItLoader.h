// Impulse Tracker import (0x4860C0..0x4865A0).
#pragma once

#include <cstdint>

namespace med {

class MFile;
class Sample;
class Song;

class ItLoader {
public:
    // 0x4865A0: status message 305; header, orders, instrument and sample
    // parapointers, packed patterns (channel masks, last-value memory), IT
    // effects -> MED commands, sample headers including IT 2.14 compressed
    // samples.
    static void load(Song& song, MFile& f);

    // 0x4860C0: IT 2.14 8-bit decompression: blocks of 0x8000 samples, each
    // a 16-bit length then a bitstream of 1..9-bit deltas with width-change
    // escapes; accumulated values stored << 8 into channel 0 of `dst`.
    static void decompress8(Sample& dst, MFile& f, unsigned numSamples);

    // 0x486320: IT 2.14 16-bit decompression (widths 1..17), blocks of
    // 0x4000 samples. Note MED's argument order (f first). The count is in
    // samples (ItLoader::load passes the sample length; each block is
    // min(0x8000, 2 * samples left) bytes of output).
    static void decompress16(MFile& f, Sample& dst, unsigned numSamples);
};

} // namespace med
