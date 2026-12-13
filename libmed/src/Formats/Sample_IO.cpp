// Sample::writeData / readData (io.formats): raw sample frames to and from
// the sample file formats.
#include "med/Sample.h"

#include "Formats/FormatUtil.h"
#include "med/MFile.h"

namespace med {

// 0x463310. flags 4: 16-bit big-endian (else little-endian); flags 2:
// 8-bit signed (else unsigned, high byte ^ 0x80). Stereo is interleaved.
void Sample::writeData(MFile& f, unsigned flags) const
{
    const SampleData& d = *data;
    const uint32_t frames = uint32_t(d.length);
    const bool stereo = d.numChannels == 2;
    if (is16Bit) {
        for (uint32_t i = 0; i < frames; ++i) {
            if (flags & 4) {
                f.writeBE16s(d.left[i]);
                if (stereo)
                    f.writeBE16s(d.right[i]);
            } else {
                f.writeLE16s(d.left[i]);
                if (stereo)
                    f.writeLE16s(d.right[i]);
            }
        }
    } else {
        const uint8_t x = (flags & 2) ? 0 : 0x80;
        for (uint32_t i = 0; i < frames; ++i) {
            f.writeU8(uint8_t(x ^ uint8_t(uint16_t(d.left[i]) >> 8)));
            if (stereo)
                f.writeU8(uint8_t(x ^ uint8_t(uint16_t(d.right[i]) >> 8)));
        }
    }
}

// 0x4645A0. Reads frames * channels values in chunks of 512 (bytes for
// 8-bit, words for 16-bit) and deinterleaves them. 8-bit: flags 2 signed,
// else every byte of the chunk is XORed with 0x80 (unsigned); value << 8.
// 16-bit: flags 4 big-endian. Stores clamp to -32767 and keep only the
// high byte when the Sample itself is 8-bit.
void Sample::readData(unsigned flags, MFile& f, bool is16bit)
{
    int32_t left = data->length * data->numChannels;
    int32_t pos = 0;
    if (!is16bit) {
        if (!left)
            return;
        const bool isSigned = (flags & 2) != 0;
        int8_t buf[512];
        for (;;) {
            const int32_t n = left <= 512 ? left : 512;
            f.read(buf, n);
            left -= n;
            if (!isSigned)
                for (int j = 0; j < 512; ++j)
                    buf[j] = int8_t(uint8_t(buf[j]) ^ 0x80);
            SampleData& d = detach();
            if (d.numChannels == 2) {
                for (int j = 0; j < n; j += 2) {
                    d.left[size_t(pos)] = fmt::sampleValue(buf[j] << 8, is16Bit);
                    d.right[size_t(pos)] = fmt::sampleValue(buf[j + 1] << 8, is16Bit);
                    ++pos;
                }
            } else {
                for (int j = 0; j < n; ++j)
                    d.left[size_t(pos++)] = fmt::sampleValue(buf[j] << 8, is16Bit);
            }
            if (!left)
                return;
        }
    }
    if (!left)
        return;
    const bool bigEndian = (flags & 4) != 0;
    uint8_t raw[1024];
    for (;;) {
        const int32_t n = left <= 512 ? left : 512;
        f.read(raw, 2 * n);
        left -= n;
        int16_t buf[512];
        for (int j = 0; j < n; ++j)
            buf[j] = bigEndian ? int16_t((raw[2 * j] << 8) | raw[2 * j + 1])
                               : int16_t(raw[2 * j] | (raw[2 * j + 1] << 8));
        SampleData& d = detach();
        if (d.numChannels == 2) {
            for (int j = 0; j < n; j += 2) {
                d.left[size_t(pos)] = fmt::sampleValue(buf[j], is16Bit);
                d.right[size_t(pos)] = fmt::sampleValue(buf[j + 1], is16Bit);
                ++pos;
            }
        } else {
            for (int j = 0; j < n; ++j)
                d.left[size_t(pos++)] = fmt::sampleValue(buf[j], is16Bit);
        }
        if (!left)
            return;
    }
}

} // namespace med
