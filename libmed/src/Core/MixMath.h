// x87 conversions MED.exe's mixer code relies on, for the core.mixer sources.
//
// MSVC 2005 ran the x87 unit at 53-bit precision, so a chain of fild / fmul /
// fadd on doubles rounds like C++ `double` arithmetic (SSE2): keep each
// expression in double, in MED's operand order, and do not let the compiler
// contract a * b + c into an FMA (libmed builds without -ffp-contract=fast).
#pragma once

#include <cmath>
#include <cstdint>

namespace med::mixmath {

// _ftol (0x4DADD0): truncation toward zero through a 64-bit fistp, the
// caller keeps the low dword. Out of int64 range (and NaN) the FPU stores
// the integer indefinite 0x8000000000000000, whose low dword is 0.
inline int32_t ftol(double x)
{
    if (!(x > -9223372036854775808.0 && x < 9223372036854775808.0))
        return 0;
    return int32_t(uint32_t(uint64_t(int64_t(x))));
}

// fistp dword in the default rounding mode (nearest, ties to even). Out of
// int32 range (and NaN) the FPU stores the indefinite 0x80000000.
inline int32_t fistRound(double x)
{
    double r = std::nearbyint(x);
    if (!(r >= -2147483648.0 && r <= 2147483647.0))
        return INT32_MIN;
    return int32_t(r);
}

// 32-bit add / subtract that wrap as the x86 instructions do.
inline int32_t wadd(int32_t a, int32_t b) { return int32_t(uint32_t(a) + uint32_t(b)); }
inline int32_t wsub(int32_t a, int32_t b) { return int32_t(uint32_t(a) - uint32_t(b)); }

// x86 shifts use the low 5 bits of the count; C++ leaves >= 32 undefined.
inline int32_t sar(int32_t v, int count) { return v >> (count & 31); }

} // namespace med::mixmath
