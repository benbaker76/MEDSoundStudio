#include "Formats/PowerPacker.h"

namespace med {

// 0x462380
unsigned PowerPacker::readBits(int n, uint32_t* buf, int32_t* bitsLeft, const uint8_t** src)
{
    unsigned result = 0;
    for (; n; --n) {
        if (!*bitsLeft) {
            *bitsLeft = 8;
            *buf = *--*src;
        }
        const unsigned bit = *buf & 1;
        *buf >>= 1;
        --*bitsLeft;
        result = bit | (result << 1);
    }
    return result;
}

// 0x4623E0. MED inlined the 1- to 8-bit reads; they are readBits calls
// here (same bit order and refill rule).
void PowerPacker::decrunch(const uint8_t* src, uint8_t* destStart, unsigned srcLen, unsigned destLen)
{
    const uint8_t efficiency[4] = {src[4], src[5], src[6], src[7]};
    const uint8_t* in = src + srcLen - 4;
    uint32_t buf = 0;
    int32_t bitsLeft = 0;
    uint8_t* out = destStart + destLen;

    // The trailer's last byte: bits to skip at the end of the stream.
    readBits(in[3], &buf, &bitsLeft, &in);
    for (;;) {
        if (!readBits(1, &buf, &bitsLeft, &in)) {
            // Literal run: 2-bit counts added while they are 3, plus one.
            unsigned n = 0;
            unsigned x;
            do {
                x = readBits(2, &buf, &bitsLeft, &in);
                n += x;
            } while (x == 3);
            for (++n; n; --n)
                *--out = uint8_t(readBits(8, &buf, &bitsLeft, &in));
            if (out <= destStart)
                break;
        }
        // Back-reference.
        const unsigned x = readBits(2, &buf, &bitsLeft, &in);
        const int offBits = efficiency[x];
        unsigned len = x + 1;
        unsigned offset;
        if (x == 3) {
            if (readBits(1, &buf, &bitsLeft, &in))
                offset = readBits(offBits, &buf, &bitsLeft, &in);
            else
                offset = readBits(7, &buf, &bitsLeft, &in);
            unsigned y;
            do {
                y = readBits(3, &buf, &bitsLeft, &in);
                len += y;
            } while (y == 7);
        } else {
            offset = readBits(offBits, &buf, &bitsLeft, &in);
        }
        for (++len; len; --len) {
            out[-1] = out[offset];
            --out;
        }
        if (out <= destStart)
            break;
    }
}

} // namespace med
