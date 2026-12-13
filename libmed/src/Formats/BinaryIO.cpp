#include "med/BinaryIO.h"

#include "med/MFile.h"

namespace med {

// 0x4666B0
std::vector<uint32_t> readU32Table(MFile& f, unsigned count)
{
    std::vector<uint32_t> out(count);
    for (unsigned i = 0; i < count; ++i)
        out[i] = f.readBE32();
    return out;
}

// 0x483E70
std::vector<uint32_t>& readUInt32Vector(std::vector<uint32_t>& v, MFile& r, unsigned count)
{
    v.assign(count, 0);
    for (unsigned i = 0; i < count; ++i)
        v[i] = r.readLE32();
    return v;
}

// 0x490C40. MED looped forever on 0 (the callers never pass it); the port
// writes exponent 0 then.
void writeIeeeExtended(int value, uint8_t* out)
{
    int16_t exponent = 16398;
    if (value == 0) {
        exponent = 0;
    } else {
        for (; (value & 0x8000) == 0; --exponent)
            value *= 2;
    }
    out[0] = uint8_t(uint16_t(exponent) >> 8);
    out[1] = uint8_t(exponent);
    out[2] = uint8_t(value >> 8);
    out[3] = uint8_t(value);
}

} // namespace med
