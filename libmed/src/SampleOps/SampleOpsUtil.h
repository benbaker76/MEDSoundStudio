// Small helpers shared by the core.sampleops sources (not installed).
#pragma once

#include "med/Sample.h"

#include <cmath>
#include <cstdint>

namespace med::sampleops_detail {

// MSVC's _ftol2 (0x4DADD0) on an SSE2 machine: cvttsd2si, truncation toward
// zero; NaN and out-of-range values give 0x80000000.
inline int32_t ftol(double v)
{
    if (!(v > -2147483649.0 && v < 2147483648.0))
        return INT32_MIN;
    return static_cast<int32_t>(v);
}

// 32-bit wrapping multiply (imul), as MED's int arithmetic.
inline int32_t mul32(int32_t a, int32_t b)
{
    return static_cast<int32_t>(static_cast<uint32_t>(a) * static_cast<uint32_t>(b));
}

// Sample frame read through the 12-byte handle (Sample+8 -> channel ptr).
inline int16_t frameAt(const Sample& s, int ch, int pos)
{
    return s.data->channel(ch)[pos];
}

} // namespace med::sampleops_detail
