// Filter: the mapping between a mix group's cutoff frequency (Hz) and the
// 0..65536 slider value of the mix group dialog (7 octaves below 22050 Hz,
// 9362.2857 = 65536 / 7 steps per octave). The filter itself (a biquad per
// group) lives in MixGroup (med/MixGroup.h).
#pragma once

#include <cstdint>

namespace med {

class Filter {
public:
    // 0x45A340: 22050 * 2^((v - 65536) / 9362.2857) (pow, truncated to int).
    // Hex-Rays lost the pow call's result: port from the disassembly.
    static int valueToFreq(int v);
    // 0x45A390: log2(hz / 22050) * 9362.2857 + 65536, x87 fyl2x, truncated
    // (_ftol) to unsigned.
    static unsigned freqToValue(unsigned hz);
};

} // namespace med
