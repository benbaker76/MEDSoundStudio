// The mixer's int32 output -> device sample formats (med/MixConvert.h).
#include "med/MixConvert.h"

namespace med {

// 0x430A00
void mix32ToInt16(const int32_t* src, int16_t* dst, int count, int clip)
{
    if (clip) {
        while (count--) {
            int32_t v = *src++;
            if (v > 0x7FFF)
                v = 0x7FFF;
            else if (v < -32768)
                v = -32768;
            *dst++ = int16_t(v);
        }
    } else {
        // Clipping off: the low word, so loud mixes wrap round.
        while (count--)
            *dst++ = int16_t(uint16_t(uint32_t(*src++)));
    }
}

// 0x430AE0
void mix32ToUInt8(const int32_t* src, uint8_t* dst, int count, int clipMode)
{
    // Both loops are do-while in MED: count 0 would run 2^32 times; callers
    // never pass it.
    if (count <= 0)
        return;
    if (clipMode == 0) {
        do {
            *dst++ = uint8_t((uint32_t(*src++) >> 8) ^ 0x80);
        } while (--count);
    } else if (clipMode == 1) {
        do {
            int32_t v = *src++;
            if (v > 0x7FFF)
                *dst++ = 0xFF;
            else if (v < -32768)
                *dst++ = 0x00;
            else
                *dst++ = uint8_t((uint32_t(v) >> 8) ^ 0x80);
        } while (--count);
    }
    // Any other clipMode writes nothing (MED's behaviour).
}

// AudioDevice::asioRender (0x432570), the conversion part: x * (1/32768) as
// float, clamped to [-1, 1]; mono sources are written to both channels.
void mix32ToFloat(const int32_t* src, float* dst, int frames, bool stereoSrc)
{
    constexpr double Scale = 1.0 / 32768.0;   // 0.000030517578 (float constant, exact)
    if (stereoSrc) {
        for (int i = 0; i < frames; ++i) {
            dst[0] = float(double(src[0]) * Scale);
            dst[1] = float(double(src[1]) * Scale);
            if (dst[0] > 1.0f)
                dst[0] = 1.0f;
            else if (dst[0] < -1.0f)
                dst[0] = -1.0f;
            if (dst[1] > 1.0f)
                dst[1] = 1.0f;
            else if (dst[1] < -1.0f)
                dst[1] = -1.0f;
            dst += 2;
            src += 2;
        }
    } else {
        for (int i = 0; i < frames; ++i) {
            double v = double(*src) * Scale;
            if (v > 1.0)
                dst[0] = 1.0f;
            else if (v < -1.0)
                dst[0] = -1.0f;
            else
                dst[0] = float(v);
            dst[1] = dst[0];
            dst += 2;
            ++src;
        }
    }
}

} // namespace med
