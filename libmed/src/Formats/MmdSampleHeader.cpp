// MmdSampleHeader: the header of a plain sample in an MMD and its data
// (MED's MmdLoad.cpp, 0x46B820..0x46BCD0).
#include "med/MmdSampleHeader.h"

#include "Formats/MmdUtil.h"
#include "med/AdpcmCodec.h"
#include "med/Host.h"
#include "med/MFile.h"
#include "med/MmdFormat.h"

namespace med {

// 0x46B820 (symbols: MmdSampleHeader::read)
MmdSampleHeader::MmdSampleHeader(MFile& f, std::vector<std::string>& warnings)
{
    length = f.readBE32();
    type = f.readBE16s();
    if (type < 0) {
        // Synth, hybrid, HighLife, VSTi: the caller reads the rest. is16Bit
        // and stereo keep their defaults (true).
        if (type < kMmdTypeVsti)
            mmd::addUnique(warnings, loadStr(249));
        return;
    }

    // The low four bits are the Amiga octave types: 1..6 (multi-octave
    // samples) are only warned about, 7 passes silently.
    const int16_t octaves = int16_t(type & 0xF);
    if (octaves >= 1 && octaves <= 6)
        mmd::addUnique(warnings, loadStr(247));
    else if (octaves > 7)
        mmd::addUnique(warnings, loadStr(248));

    if (type & kMmdSample16Bit) {
        length >>= 1;   // byte length on disk
        is16Bit = true;
    } else {
        is16Bit = false;
    }
    stereo = (type & kMmdSampleStereo) != 0;
    if (!(type & kMmdSamplePacked)) {
        packType = 0;
        subType = 0;
        return;
    }

    packType = f.readBE16();
    subType = f.readBE16();
    f.readBE16();
    packedSize[0] = f.readBE32();
    if (stereo)
        packedSize[1] = f.readBE32();
    // Only ADPCM (pack type 1, sub-types 1..3) is understood.
    if (packType > 1 || (packType == 1 && (subType > 3 || subType == 0))) {
        mmd::addUnique(warnings, loadStr(250));
        skip = true;
    }
}

// 0x46B980
void MmdSampleHeader::dump() const
{
    debugTrace("Sample header: %d frames, %s, %s, type=%d, packtype=%d, subtype=%d, packsz = (%d, %d)%s\n",
               int(length), is16Bit ? "16bit" : "8bit", stereo ? "stereo" : "mono", int(type), int(packType),
               int(subType), int(packedSize[0]), int(packedSize[1]), skip ? ", Skip" : "");
}

// 0x46BCD0 (symbols: readSample). Every value goes through the same store
// as Sample::setSampleClamped (MED inlined it for all but the first frame of
// a delta-coded channel): -32768 becomes -32767, an 8-bit sample keeps only
// the high byte.
std::unique_ptr<Sample> MmdSampleHeader::readSampleData(MFile& f) const
{
    if (skip)
        return nullptr;

    auto s = std::make_unique<Sample>();
    s->is16Bit = is16Bit;
    const uint16_t channels = uint16_t((stereo ? 1 : 0) + 1);
    s->setChannels(channels);
    s->resize(int(length), true);

    if (packType) {
        if (packType == 1) {
            for (uint16_t ch = 0; ch < channels; ++ch)
                AdpcmCodec::decodeChannel(f, *s, ch, int(subType) - 1, int32_t(packedSize[ch]));
        }
        return s;
    }

    const bool delta = (type & kMmdSampleDelta) != 0;
    for (uint16_t ch = 0; ch < channels; ++ch) {
        if (is16Bit) {
            if (delta) {
                // The running sum wraps at 16 bits; only the stored value is clamped.
                int16_t acc = f.readBE16s();
                // MED stored frame 0 even for an empty sample (out of bounds).
                if (length > 0)
                    s->setSample(0, ch, acc);
                for (uint32_t i = 1; i < length; ++i) {
                    acc = int16_t(acc + f.readBE16s());
                    s->setSample(int(i), ch, acc);
                }
            } else {
                for (uint32_t i = 0; i < length; ++i)
                    s->setSample(int(i), ch, f.readBE16s());
            }
        } else if (delta) {
            debugTrace("Uses deltacode...\n");
            int8_t acc = f.readS8();
            if (length > 0)
                s->setSample(0, ch, acc << 8);
            for (uint32_t i = 1; i < length; ++i) {
                acc = int8_t(acc + f.readS8());
                s->setSample(int(i), ch, acc << 8);
            }
        } else {
            for (uint32_t i = 0; i < length; ++i)
                s->setSample(int(i), ch, f.readS8() << 8);
        }
    }
    return s;
}

} // namespace med
