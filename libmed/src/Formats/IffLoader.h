// IFF instrument helpers (8SVX / AIFF / MAUD), used by
// Song::loadIffInstrument (0x466A60, declared in med/Song.h).
#pragma once

#include <cstdint>

namespace med {

class MFile;
class Sample;

class IffLoader {
public:
    // 0x466730: reads an 8SVX BODY of `length` bytes into the 16-bit
    // channel buffers of `smp` (already sized): signed 8-bit << 8, or
    // Fibonacci-delta decoded (table at 0xD53368: -34,-21,-13,-8,-5,-3,-2,
    // -1,0,1,2,3,5,8,13,21) when sCompression == 1. A stereo BODY holds the
    // left channel then the right (CHAN 6).
    static void read8SVXBody(MFile& f, Sample& smp, int32_t length, bool fibDeltaCompressed);
};

} // namespace med
