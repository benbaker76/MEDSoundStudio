// PowerPacker 2.0 ("PP20") decrunching (0x462380..0x4623E0). No direct
// caller survives in the decompilation (the MFile constructor that probably
// used it is hidden by Armadillo nanomites); SongLoader rejects PP20 song
// files with message 234, so it may only serve instrument / sample loads.
#pragma once

#include <cstdint>

namespace med {

class PowerPacker {
public:
    // 0x4623E0: decrunches the whole packed file `src` (`srcLen` bytes:
    // 'PP20', the 4 efficiency bytes at src[4..7], the bitstream, and the
    // 4-byte trailer: 24-bit unpacked length + skip bit count at
    // src[srcLen - 1]) backwards into destStart[0 .. destLen). Literal runs
    // and back-references with offsets of efficiency[n] bits. (symbols.json
    // names the last argument `dest`; the disassembly adds it to destStart:
    // it is the unpacked length.) No bounds checks, as MED.
    static void decrunch(const uint8_t* src, uint8_t* destStart, unsigned srcLen, unsigned destLen);

private:
    // 0x462380: `n` bits, read LSB first from bytes taken backwards
    // (*src decremented when `bitsLeft` reaches 0); result built MSB first.
    static unsigned readBits(int n, uint32_t* buf, int32_t* bitsLeft, const uint8_t** src);
};

} // namespace med
