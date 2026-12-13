// MED's ADPCM sample packing (MMD packed samples, MmdSampleHeader type
// 0x80): one sample channel coded with the Sun G.72x reference codecs
// (0x42F0E0..0x42FEF0, a clean port in src/Formats/G72x.h), the codes
// bit-packed LSB first into bytes.
//
//   mode 0: G.723 40 kbit/s, 5 bits per sample
//   mode 1: G.721 32 kbit/s, 4 bits
//   mode 2: G.723 24 kbit/s, 3 bits
//
// Input/output coding is always linear PCM (G.72x in_coding 3). Each channel
// starts from a freshly initialised g72x_state.
#pragma once

#include <cstdint>

namespace med {

class MFile;
class Sample;

class AdpcmCodec {
public:
    enum Mode : int { G723_40 = 0, G721 = 1, G723_24 = 2 };

    // 0x4300B0: encodes channel `ch` of `s` and writes the packed bytes
    // (MFile::writeU8 per byte); bytesOut = bytes written. A trailing
    // partial byte is flushed by padding with zero codes. MED quirk: a mode
    // other than 0..2 leaves the encoder pointer uninitialised (crash);
    // the port treats it as an error.
    static void encodeChannel(MFile& w, const Sample& s, uint16_t ch, int mode, int32_t& bytesOut);

    // 0x430320: reads byteCount bytes, decodes codes into channel `ch` of
    // `s` (already sized) until the input or the sample ends; values
    // clamped to -32767..32767, 8-bit samples keep only the high byte
    // (& 0xFF00). Returns 0.
    static int decodeChannel(MFile& r, Sample& s, uint16_t ch, int mode, int32_t byteCount);

private:
    // 0x430240: unpack_input: next `bits`-bit code from the input buffer
    // into *code; returns nonzero while codes remain (bytesLeft > 0 or bits
    // left in the accumulator); -1 (code 0) when out of input.
    static int unpackInput(uint8_t* code, unsigned bits, int32_t* bytesLeft);

    // MED's globals for the bit packers.
    static inline const uint8_t* inPtr = nullptr;  // g_adpcmInPtr     0xDBF70C
    static inline uint32_t outBuffer = 0;          // g_adpcmOutBuffer 0xDBF710
    static inline int32_t outBits = 0;             // g_adpcmOutBits   0xDBF714
    static inline uint32_t inBuffer = 0;           // g_adpcmInBuffer  0xDBF718
    static inline uint32_t inBits = 0;             // g_adpcmInBits    0xDBF71C
};

} // namespace med
