// Cutoff frequency <-> mix group dialog slider value (med/Filter.h).
#include "med/Filter.h"

#include "MixMath.h"

#include <cmath>

namespace med {

// 0x45A340 (Hex-Rays lost the pow result; from the disassembly):
// fild v; fsub 65536.0; fmul 7/65536; pow(2.0, x); fmul 22050.0; fistp
// qword with truncation.
int Filter::valueToFreq(int v)
{
    double x = (double(v) - 65536.0) * 0.0001068115234375;
    return mixmath::ftol(std::pow(2.0, x) * 22050.0);
}

// 0x45A390: fyl2x(hz / 22050, log10 2) / fyl2x(2, log10 2) is log2(hz /
// 22050), scaled to 9362.2857 per octave above 65536 - 7 octaves.
unsigned Filter::freqToValue(unsigned hz)
{
    constexpr double Log10Of2 = 0.3010299956639811952;
    double num = Log10Of2 * std::log2(double(hz) * 0.0000453514739229025);
    double den = Log10Of2 * std::log2(2.0);
    return uint32_t(mixmath::ftol(num / den * 9362.285714285714 + 65536.0));
}

} // namespace med
