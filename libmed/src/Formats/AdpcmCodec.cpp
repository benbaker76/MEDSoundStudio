#include "med/AdpcmCodec.h"

#include "Formats/FormatUtil.h"
#include "Formats/G72x.h"
#include "med/Errors.h"
#include "med/MFile.h"
#include "med/Sample.h"

#include <vector>

namespace med {

// 0x4300B0
void AdpcmCodec::encodeChannel(MFile& w, const Sample& s, uint16_t ch, int mode, int32_t& bytesOut)
{
    int (*encoder)(int, int, G72xState*) = nullptr;
    unsigned bits = 0;

    bytesOut = 0;
    G72xState state;
    g72x_init_state(&state);
    outBuffer = 0;
    outBits = 0;
    if (mode == G723_40) {
        encoder = g723_40_encoder;
        bits = 5;
    } else if (mode == G721) {
        encoder = g721_encoder;
        bits = 4;
    } else if (mode == G723_24) {
        encoder = g723_24_encoder;
        bits = 3;
    } else {
        // MED called through an uninitialised pointer here.
        throw OM_Error_Misc("AdpcmCodec: unknown pack mode " + std::to_string(mode));
    }

    const int16_t* src = s.channelData(ch);
    const int32_t length = s.length();
    // MED's flush test: with an empty sample it was the (non-null) sample
    // pointer, so an empty channel still writes the zero padding bytes.
    bool flush = true;
    for (int32_t i = 0; i < length; ++i) {
        const uint32_t code = uint8_t(encoder(src[i], AUDIO_ENCODING_LINEAR, &state));
        outBuffer |= code << outBits;
        outBits += int32_t(bits);
        if (outBits >= 8) {
            const uint8_t out = uint8_t(outBuffer);
            outBuffer >>= 8;
            outBits -= 8;
            w.writeU8(out);
            ++bytesOut;
        }
        flush = outBits != 0;
    }
    if (flush) {
        // Pad with zero codes until the accumulator ends on a byte boundary.
        do {
            outBits += int32_t(bits);
            if (outBits >= 8) {
                const uint8_t out = uint8_t(outBuffer);
                outBuffer >>= 8;
                outBits -= 8;
                w.writeU8(out);
                ++bytesOut;
            }
        } while (outBits);
    }
}

// 0x430240
int AdpcmCodec::unpackInput(uint8_t* code, unsigned bits, int32_t* bytesLeft)
{
    uint32_t inBitsNow = inBits;
    if (inBits < bits) {
        if (*bytesLeft <= 0) {
            *code = 0;
            return -1;
        }
        inBuffer |= uint32_t(*inPtr++) << inBits;
        --*bytesLeft;
        inBitsNow += 8;
    }
    inBits = inBitsNow - bits;
    *code = uint8_t(inBuffer & ((1u << bits) - 1));
    inBuffer >>= bits;
    return (*bytesLeft != 0 || inBits != 0) ? 1 : 0;
}

// 0x430320
int AdpcmCodec::decodeChannel(MFile& r, Sample& s, uint16_t ch, int mode, int32_t byteCount)
{
    std::vector<uint8_t> buf(size_t(byteCount > 0 ? byteCount : 0));
    inPtr = buf.data();
    r.read(buf.data(), byteCount);
    G72xState state;
    g72x_init_state(&state);
    inBuffer = 0;
    inBits = 0;

    int (*decoder)(int, int, G72xState*) = nullptr;
    unsigned bits = 0;
    if (mode == G723_40) {
        decoder = g723_40_decoder;
        bits = 5;
    } else if (mode == G721) {
        decoder = g721_decoder;
        bits = 4;
    } else if (mode == G723_24) {
        decoder = g723_24_decoder;
        bits = 3;
    } else {
        inPtr = nullptr;
        throw OM_Error_Misc("AdpcmCodec: unknown pack mode " + std::to_string(mode));
    }

    int32_t left = byteCount;
    uint8_t code = 0;
    for (int pos = 0; unpackInput(&code, bits, &left); ++pos) {
        const int v = decoder(code, AUDIO_ENCODING_LINEAR, &state);
        if (pos >= s.length())
            break;
        SampleData& d = s.detach();
        d.channel(ch)[pos] = fmt::sampleValue(v, s.is16Bit);
    }
    inPtr = nullptr;
    return 0;
}

} // namespace med
