// Waveform (== SynthWave) helpers, med/Waveform.h.
#include "med/Waveform.h"

#include <cstring>

namespace med {

// 0x4630C0 Waveform::operator=: length, then `length` samples.
Waveform& copyWaveform(Waveform& dst, const Waveform& src)
{
    if (&dst != &src) {
        dst.length = src.length;
        std::memcpy(dst.data.data(), src.data.data(), size_t(2 * src.length));
    }
    return dst;
}

// 0x4A3230 std::swap<SynthWave>: tmp = b; b = a; a = tmp, each through the
// operator= above (only `length` samples move).
void swap(SynthWave& a, SynthWave& b)
{
    int32_t tmpLen = b.length;
    int16_t tmp[128];
    std::memcpy(tmp, b.data.data(), size_t(2 * tmpLen));
    if (&b != &a) {
        b.length = a.length;
        std::memcpy(b.data.data(), a.data.data(), size_t(2 * a.length));
    }
    a.length = tmpLen;
    std::memcpy(a.data.data(), tmp, size_t(2 * tmpLen));
}

// 0x4A3890. Ported from the assembly: `cur` (cx), `frac` (bp) and `base`
// (bx) are 16-bit and wrap. The "interpolation" multiplies by the whole
// 24.8 step accumulator with no >> 8: MED's formula, kept.
void synthWaveStretch(const int16_t* src, int16_t* dst, int srcLen, int dstLen)
{
    int16_t cur = src[0];          // next output sample
    int16_t base = src[0];         // sample the interpolation starts from
    uint16_t frac = 0;             // bp: step accumulator since `base`
    const int16_t* next = src + 1;
    int32_t pos = 0;               // 24.8 source position
    int32_t whole = 0;             // source samples consumed
    const int32_t step = (srcLen << 8) / dstLen;

    for (int n = dstLen; n > 0; --n) {
        pos += step;
        *dst++ = cur;
        frac = uint16_t(frac + uint32_t(step));
        int32_t ahead = pos >> 8;
        int16_t interp = int16_t(base + int16_t(uint16_t(*next - base) * frac));
        if (ahead <= whole) {
            cur = interp;
            continue;
        }
        // The step passed one or more source samples: their average.
        int32_t count = ahead - whole;
        whole += count;
        int16_t sum = interp;
        int32_t taken = 0;
        do {
            if (!taken)
                sum = 0;
            sum = int16_t(sum + *next);
            ++taken;
            ++next;
        } while (--count);
        cur = int16_t(sum / taken);
        base = cur;
        frac = 0;
    }
}

} // namespace med
