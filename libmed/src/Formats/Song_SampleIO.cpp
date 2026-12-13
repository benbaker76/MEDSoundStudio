// Song's sample file methods (io.formats): WAV / AIFF / MAUD / 8SVX / RAW
// export, WAV / RAW / native-chunk / IFF (8SVX, AIFF, MAUD) import.
// MED's licensing gate (app_hasAltRegName 0x447630) at the top of every
// save is dropped: saving always runs.
#include "med/Song.h"

#include "Formats/FormatUtil.h"
#include "Formats/IffLoader.h"
#include "med/Errors.h"
#include "med/Host.h"
#include "med/MFile.h"

#include <memory>
#include <vector>

namespace med {

namespace {

constexpr uint32_t kIdRIFF = 0x52494646;  // 'RIFF'
constexpr uint32_t kIdWAVE = 0x57415645;  // 'WAVE'
constexpr uint32_t kIdFmt = 0x666D7420;   // 'fmt '
constexpr uint32_t kIdData = 0x64617461;  // 'data'
constexpr uint32_t kIdWavl = 0x7761766C;  // 'wavl'
constexpr uint32_t kIdFORM = 0x464F524D;  // 'FORM'
constexpr uint32_t kIdAIFF = 0x41494646;  // 'AIFF'
constexpr uint32_t kIdCOMM = 0x434F4D4D;  // 'COMM'
constexpr uint32_t kIdMARK = 0x4D41524B;  // 'MARK'
constexpr uint32_t kIdINST = 0x494E5354;  // 'INST'
constexpr uint32_t kIdSSND = 0x53534E44;  // 'SSND'
constexpr uint32_t kIdMAUD = 0x4D415544;  // 'MAUD'
constexpr uint32_t kIdMHDR = 0x4D484452;  // 'MHDR'
constexpr uint32_t kIdMDAT = 0x4D444154;  // 'MDAT'
constexpr uint32_t kId8SVX = 0x38535658;  // '8SVX'
constexpr uint32_t kIdVHDR = 0x56484452;  // 'VHDR'
constexpr uint32_t kIdCHAN = 0x4348414E;  // 'CHAN'
constexpr uint32_t kIdBODY = 0x424F4459;  // 'BODY'
constexpr uint32_t kIdRaw1 = 0x52617731;  // 'Raw1'
constexpr uint32_t kId6Bit = 0x36426974;  // '6Bit'

// The AIFF INST chunk's first 8 bytes as MED wrote them (0xB5E208): base
// note 60, detune 0, low note 0, high note 127, low velocity 0, high
// velocity 127, gain 0.
constexpr uint8_t kAiffInstHead[8] = {60, 0, 0, 127, 0, 127, 0, 0};

} // namespace

// 0x463480
bool Song::saveSampleWav(unsigned instr, MFile& f)
{
    const Sample& s = *samples[instr];
    const int32_t dataBytes = s.data->length * s.data->numChannels * (s.is16Bit + 1);
    f.writeBE32(kIdRIFF);
    f.writeLE32(uint32_t(dataBytes + 36));
    f.writeBE32(kIdWAVE);
    f.writeBE32(kIdFmt);
    f.writeLE32(16);
    f.writeLE16(1);
    f.writeLE16(uint16_t(s.data->numChannels));
    const int rate = instrument(instr)->playFreq();
    f.writeLE32(uint32_t(rate));
    f.writeLE32(uint32_t((s.is16Bit + 1) * s.data->numChannels * rate));
    f.writeLE16(uint16_t((s.is16Bit + 1) * ((s.data->numChannels == 2) + 1)));
    f.writeLE16(uint16_t(8 * s.is16Bit + 8));
    f.writeBE32(kIdData);
    f.writeLE32(uint32_t(dataBytes));
    s.writeData(f, 0);
    return true;
}

// 0x463610
bool Song::saveSampleAiff(unsigned instr, MFile& f)
{
    const Sample& s = *samples[instr];
    Instrument* ins = instrument(instr);
    const SampleData& d = *s.data;
    // A pad byte keeps SSND even for odd 8-bit mono lengths.
    const int pad = ((d.length & 1) == 0 || s.is16Bit || d.numChannels == 2) ? 0 : 1;
    const int32_t dataBytes = pad + d.length * d.numChannels * (s.is16Bit + 1);
    f.writeBE32(kIdFORM);
    f.writeBE32(uint32_t((d.loop ? 0x48 : 0) + dataBytes + 46));
    f.writeBE32(kIdAIFF);
    f.writeBE32(kIdCOMM);
    f.writeBE32(18);
    f.writeBE16(uint16_t(d.numChannels));
    f.writeBE32(uint32_t(d.length));
    f.writeBE16(uint16_t(8 * s.is16Bit + 8));
    // The rate as an 80-bit extended, computed in 16 bits (writeIeeeExtended
    // inlined): exponent, 16-bit mantissa, then zeros.
    int16_t mant = int16_t(ins->playFreq());
    int16_t exponent = 16398;
    for (; (mant & 0x8000) == 0; --exponent)
        mant = int16_t(mant * 2);
    f.writeBE16(uint16_t(exponent));
    f.writeBE16(uint16_t(mant));
    f.writeBE16(0);
    f.writeBE16(0);
    f.writeBE16(0);
    if (d.loop) {
        f.writeBE32(kIdMARK);
        f.writeBE32(36);
        f.writeBE16(2);
        f.writeBE16(1);
        f.writeBE32(uint32_t(d.loopStart));
        f.writeU8(10);
        f.write("Loop Start", 11);
        f.writeBE16(2);
        f.writeBE32(uint32_t(d.loopEnd));
        f.writeU8(8);
        f.write("Loop End", 9);
        f.writeBE32(kIdINST);
        f.writeBE32(20);
        f.write(kAiffInstHead, 8);
        f.writeBE16(uint16_t(d.pingPong + 1));
        f.writeBE16(1);
        f.writeBE16(2);
        f.writeBE16(uint16_t(d.pingPong + 1));
        f.writeBE16(1);
        f.writeBE16(2);
    }
    f.writeBE32(kIdSSND);
    f.writeBE32(uint32_t(dataBytes + 8));
    f.writeBE32(0);
    f.writeBE32(0);
    s.writeData(f, 6);
    if (pad)
        f.writeS8(0);
    return true;
}

// 0x4638C0
bool Song::saveSampleMaud(unsigned instr, MFile& f)
{
    const Sample& s = *samples[instr];
    const SampleData& d = *s.data;
    const int pad = ((d.length & 1) != 0 && !s.is16Bit && d.numChannels != 2) ? 1 : 0;
    const int32_t dataBytes = pad + d.length * d.numChannels * (s.is16Bit + 1);
    f.writeBE32(kIdFORM);
    f.writeBE32(uint32_t(dataBytes + 52));
    f.writeBE32(kIdMAUD);
    f.writeBE32(kIdMHDR);
    f.writeBE32(32);
    // MHDR "UWWUWWWWUUU": samples, sample size (container, used), rate,
    // clock divisor 1, channel info, channels, compression 0, 3 reserved.
    f.writeBE32(uint32_t(d.length * d.numChannels));
    f.writeBE16(uint16_t(8 * s.is16Bit + 8));
    f.writeBE16(uint16_t(8 * s.is16Bit + 8));
    f.writeBE32(uint32_t(instrument(instr)->playFreq()));
    f.writeBE16(1);
    f.writeBE16(d.numChannels == 2);
    f.writeBE16(uint16_t((d.numChannels == 2) + 1));
    f.writeBE16(0);
    f.writeBE32(0);
    f.writeBE32(0);
    f.writeBE32(0);
    f.writeBE32(kIdMDAT);
    f.writeBE32(uint32_t(dataBytes));
    s.writeData(f, 4);
    if (pad)
        f.writeS8(0);
    return true;
}

// 0x463A30. Only the high bytes are written (8SVX is 8-bit), an even
// number of frames, left then right channel.
bool Song::saveSample8svx(unsigned instr, MFile& f)
{
    const Sample& s = *samples[instr];
    const SampleData& d = *s.data;
    f.writeBE32(kIdFORM);
    const uint32_t frames = uint32_t(d.length) & 0xFFFFFFFE;
    const uint32_t chan = d.numChannels == 2 ? frames + 12 : 0;
    f.writeBE32(chan + frames + 40);
    f.writeBE32(kId8SVX);
    f.writeBE32(kIdVHDR);
    f.writeBE32(20);
    Instrument* ins = instrument(instr);
    // The loop points are written whether the loop is on or not.
    if (d.loopEnd - d.loopStart < 3) {
        f.writeBE32(uint32_t(d.length));
        f.writeBE32(0);
    } else {
        f.writeBE32(uint32_t(d.loopStart));
        f.writeBE32(uint32_t(d.loopEnd - d.loopStart));
    }
    f.writeBE32(0);
    f.writeBE16(uint16_t(ins->playFreq()));
    f.writeS8(0);
    f.writeS8(0);
    f.writeBE32(0x10000);
    if (d.numChannels == 2) {
        f.writeBE32(kIdCHAN);
        f.writeBE32(4);
        f.writeBE32(6);
    }
    f.writeBE32(kIdBODY);
    f.writeBE32(frames * uint32_t(d.numChannels));
    for (uint32_t i = 0; i < frames; ++i)
        f.writeS8(int8_t(uint16_t(d.left[i]) >> 8));
    if (d.numChannels == 2)
        for (uint32_t j = 0; j < frames; ++j)
            f.writeS8(int8_t(uint16_t(d.right[j]) >> 8));
    return true;
}

// 0x463BD0. Only the left channel is written.
bool Song::saveSampleRaw(int instr, MFile& f, bool unsignedFmt)
{
    const Sample& s = *samples[size_t(instr)];
    const SampleData& d = *s.data;
    const uint32_t frames = uint32_t(d.length);
    if (s.is16Bit) {
        f.writeBE32(kIdRaw1);
        f.writeBE32(kId6Bit);
        for (uint32_t i = 0; i < frames; ++i)
            f.writeBE16s(d.left[i]);
    } else {
        const uint8_t x = unsignedFmt ? 0x80 : 0;
        for (uint32_t j = 0; j < frames; ++j)
            f.writeU8(uint8_t(x ^ uint8_t(uint16_t(d.left[j]) >> 8)));
    }
    return true;
}

// 0x463C80
bool Song::saveSample(unsigned instr, const std::string& path, int format)
{
    MFile f(path, true, false, false);
    switch (format) {
    case 0: saveSampleWav(instr, f); break;
    case 1: saveSampleAiff(instr, f); break;
    case 2: saveSampleMaud(instr, f); break;
    case 3: saveSample8svx(instr, f); break;
    case 4: saveSampleRaw(int(instr), f, true); break;
    case 5: saveSampleRaw(int(instr), f, false); break;
    default: break;
    }
    return true;
}

// 0x464930. Called after the 'RIFF' id was read. Error strings: 252 not
// WAVE (with the file name), 253 'wavl' list, 254 not PCM, 255 more than
// 16 bits, 256 more than 2 channels, 257 no 'fmt ' before 'data'. Chunks
// are skipped by their length without the RIFF pad byte, as MED did.
void Song::loadSampleWav(const std::string& path, unsigned instr, MFile& f, bool keepRate)
{
    f.readLE32();
    if (f.readBE32() != kIdWAVE)
        throw OM_Error_File(loadStr(252), path);
    ScopedStatus status(loadStr(307));
    uint32_t id = f.readBE32();
    uint32_t len = f.readLE32();
    uint16_t channels = 0;
    uint16_t blockAlign = 0;
    uint16_t bits = 0;
    bool haveFmt = false;
    if (id == kIdData)
        throw OM_Error_File(loadStr(257), {});
    do {
        if (id == kIdFmt) {
            if (uint16_t(f.readLE16()) != 1)
                throw OM_Error_File(loadStr(254), {});
            channels = uint16_t(f.readLE16());
            if (channels > 2)
                throw OM_Error_File(loadStr(256), {});
            if (keepRate)
                f.readLE32();
            else
                instrument(instr)->setDefaultFreq(int(f.readLE32()));
            f.readLE32();
            blockAlign = uint16_t(f.readLE16());
            bits = uint16_t(f.readLE16());
            if (bits > 16)
                throw OM_Error_File(loadStr(255), {});
            if (len > 16)
                f.skip(int32_t(len - 16));
            haveFmt = true;
        } else {
            if (id == kIdWavl)
                throw OM_Error_File(loadStr(253), {});
            f.skip(int32_t(len));
        }
        id = f.readBE32();
        len = f.readLE32();
    } while (id != kIdData);
    if (!haveFmt)
        throw OM_Error_File(loadStr(257), {});
    // MED divided by a zero block align (crash); refused as "not PCM".
    if (!blockAlign)
        throw OM_Error_File(loadStr(254), {});

    setSampleLoopLength(instr, 0);
    const bool is16 = bits > 8;
    auto smp = std::make_unique<Sample>();
    smp->setChannels(channels);
    smp->resize(int(len / blockAlign), true);
    smp->is16Bit = is16;
    smp->readData(0, f, is16);
    setInstrumentSample(int(instr), std::move(smp));
}

// 0x464C70. "Raw16Bit" header: 16-bit big-endian, else the whole file as
// signed 8-bit. Always mono.
void Song::loadSampleRaw(unsigned instr, MFile& f)
{
    int32_t frames = f.getSize();
    bool is16 = false;
    f.seek(0);
    if (f.readBE32() == kIdRaw1 && f.readBE32() == kId6Bit) {
        is16 = true;
        frames = int32_t(uint32_t(frames - 8) >> 1);
    } else {
        f.seek(0);
    }
    ScopedStatus status(loadStr(308));
    setSampleLoopLength(instr, 0);
    auto smp = std::make_unique<Sample>();
    smp->detach().setNumChannels(1);
    smp->detach().resize(frames, true);
    smp->is16Bit = is16;
    smp->readData(6, f, is16);
    setInstrumentSample(int(instr), std::move(smp));
}

// 0x464DB0. MED's native sample chunk ('SAFF' files, the id already read):
// header "BBBBUUUUBBBBBBBB" = channels, size code (2 = 16-bit, else
// 8-bit), loop on, byte order (nonzero: 16-bit little-endian), frames,
// rate, loop start, loop end, 8 reserved bytes of which [2], [3] and [4]
// must be 0 (else string 241). Data planar, channel by channel.
void Song::loadSampleChunk(unsigned instr, MFile& f, bool noLoop)
{
#pragma pack(push, 1)
    struct Header {
        uint8_t channels;
        uint8_t sizeCode;
        uint8_t loop;
        uint8_t littleEndian;
        uint32_t frames;
        uint32_t rate;
        uint32_t loopStart;
        uint32_t loopEnd;
        uint8_t reserved[8];
    } h{};
#pragma pack(pop)
    static_assert(sizeof(Header) == 28);
    f.readStruct(&h, "BBBBUUUUBBBBBBBB");
    if (h.reserved[4] || h.sizeCode > 2 || h.reserved[2] || h.reserved[3])
        throw OM_Error_File(loadStr(241), {});
    ScopedStatus status(loadStr(308));
    const bool is16 = h.sizeCode == 2;
    auto smp = std::make_unique<Sample>();
    smp->detach().setNumChannels(h.channels);
    smp->detach().resize(int32_t(h.frames), true);
    smp->is16Bit = is16;
    for (int ch = 0; ch < h.channels; ++ch) {
        for (uint32_t i = 0; i < h.frames; ++i) {
            if (is16) {
                if (h.littleEndian)
                    smp->setSample(int(i), ch, f.readLE16());
                else
                    smp->setSample(int(i), ch, f.readBE16s());
            } else {
                const int8_t b = f.readS8();
                smp->detach().channel(ch)[i] = fmt::sampleValue(b << 8, smp->is16Bit);
            }
        }
    }
    setInstrumentSample(int(instr), std::move(smp));
    if (!noLoop) {
        if (h.loop)
            setSampleLoop(instr, int(h.loopStart), int(h.loopEnd - h.loopStart), true);
        else
            setSampleLoopLength(instr, 0);
        instrument(instr)->setDefaultFreq(int(h.rate));
    }
}

// 0x466730
void IffLoader::read8SVXBody(MFile& f, Sample& smp, int32_t length, bool fibDeltaCompressed)
{
    // g_fibDeltaTable 0xD53368
    static constexpr int8_t kFibDelta[16] = {-34, -21, -13, -8, -5, -3, -2, -1, 0, 1, 2, 3, 5, 8, 13, 21};
    if (fibDeltaCompressed) {
        // Byte 0 pad, byte 1 the start value, then two 4-bit codes per byte
        // (high nibble first), into the left channel only.
        std::vector<uint8_t> buf(size_t(length > 0 ? length : 0));
        if (!buf.empty())
            f.read(buf.data(), int32_t(buf.size()));
        int8_t value = buf.size() > 1 ? int8_t(buf[1]) : 0;
        const uint8_t* codes = buf.data() + 2;
        int32_t n = 2 * length - 4;
        if (n >= smp.data->length)
            n = smp.data->length;
        for (int32_t i = 0; i < n; ++i) {
            uint8_t c = codes[i >> 1];
            if ((i & 1) == 0)
                c >>= 4;
            value = int8_t(value + kFibDelta[c & 0xF]);
            SampleData& d = smp.detach();
            d.left[size_t(i)] = fmt::sampleValue(value << 8, smp.is16Bit);
        }
        return;
    }
    int32_t count = length;
    if (count >= smp.data->length)
        count = smp.data->length;
    int8_t buf[512];
    int32_t pos = 0;
    for (int32_t left = count; left;) {
        const int32_t n = left <= 512 ? left : 512;
        f.read(buf, n);
        left -= n;
        SampleData& d = smp.detach();
        for (int32_t i = 0; i < n; ++i)
            d.left[size_t(pos++)] = fmt::sampleValue(buf[i] << 8, smp.is16Bit);
    }
    if (smp.data->numChannels == 2) {
        pos = 0;
        for (int32_t left = count; left;) {
            const int32_t n = left <= 512 ? left : 512;
            f.read(buf, n);
            left -= n;
            SampleData& d = smp.detach();
            for (int32_t i = 0; i < n; ++i)
                d.right[size_t(pos++)] = fmt::sampleValue(buf[i] << 8, smp.is16Bit);
        }
    }
}

// 0x466A60. Called after the 'FORM' id was read: the FORM length and type
// follow. 8SVX (VHDR, CHAN, BODY), AIFF (COMM, SSND, MARK, INST: the
// sustain loop's markers become the loop; COMM's rate is not read) and
// MAUD (MHDR, MDAT). Other FORM types are ignored. Error strings 255-265.
// MED also took the parent HWND (unused); noLoop is not used either.
void Song::loadIffInstrument(unsigned instrIdx, MFile& f, bool keepParams, bool noLoop)
{
    (void)noLoop;
    f.readBE32();
    const uint32_t type = f.readBE32();
    Instrument* ins = instrument(instrIdx);

    if (type == kId8SVX) {
        ScopedStatus status(loadStr(309));
        bool stereo = false;
        bool haveVhdr = false;
#pragma pack(push, 1)
        struct Vhdr {
            uint32_t oneShotHiSamples;
            uint32_t repeatHiSamples;
            uint32_t samplesPerHiCycle;
            uint16_t samplesPerSec;
            uint8_t ctOctave;
            uint8_t sCompression;
            int32_t volume;
        } vh{};
#pragma pack(pop)
        uint32_t id = f.readBE32();
        uint32_t len = f.readBE32();
        if (id == kIdBODY)
            throw OM_Error_File(loadStr(259), {});
        do {
            if (id == kIdCHAN) {
                if (len >= 4) {
                    if (f.readBE32() == 6)
                        stereo = true;
                    len -= 4;
                }
                f.skip(int32_t(len));
            } else if (id == kIdVHDR) {
                if (len < 20)
                    throw OM_Error_File(loadStr(260), {});
                f.readStruct(&vh, "UUUWBBL");
                if (vh.sCompression > 1)
                    throw OM_Error_File(loadStr(258), {});
                haveVhdr = true;
                if (len > 20)
                    f.skip(int32_t(len - 20));
            } else {
                f.skip(int32_t(len));
            }
            id = f.readBE32();
            len = f.readBE32();
        } while (id != kIdBODY);
        if (!haveVhdr)
            throw OM_Error_File(loadStr(259), {});

        uint32_t frames;
        if (vh.sCompression || vh.ctOctave != 1)
            frames = vh.repeatHiSamples + vh.oneShotHiSamples;
        else
            frames = len / (uint32_t(stereo) + 1);
        if (!keepParams) {
            ins->setDefaultFreq(vh.samplesPerSec);
            int vol = vh.volume;
            if (vol >= 0x10000)
                vol = 0x10000;
            ins->setVolume(unsigned(127 * vol / 0x10000));
            if (vh.repeatHiSamples)
                setSampleLoop(instrIdx, int(vh.oneShotHiSamples), int(vh.repeatHiSamples), true);
            else
                setSampleLoopLength(instrIdx, 0);
        }
        // The Sample keeps its constructor's 16-bit flag.
        auto smp = std::make_unique<Sample>();
        smp->detach().setNumChannels(int(stereo) + 1);
        smp->detach().resize(int32_t(frames), true);
        if (!vh.sCompression)
            len = frames;
        IffLoader::read8SVXBody(f, *smp, int32_t(len), vh.sCompression == 1);
        setInstrumentSample(int(instrIdx), std::move(smp));
        return;
    }

    if (type == kIdAIFF) {
        ScopedStatus status(loadStr(310));
        uint32_t sustainBegin = 0xFFFFF;  // marker ids from INST
        uint32_t sustainEnd = 0xFFFFF;
        int32_t loopStart = -1;           // marker positions from MARK
        int32_t loopEnd = -1;
        int16_t playMode = 0;
        bool haveComm = false;
        bool commDone = false;
        bool ssndDone = false;
        bool haveInst = false;
        bool markBeforeInst = false;
        int32_t markOffset = 0;
        int16_t channels = 0;
        int32_t frames = 0;
        uint16_t bits = 0;
        const uint32_t size = uint32_t(f.getSize());
        if (uint32_t(f.tell()) >= size)
            return;
        for (;;) {
            uint32_t id = f.readBE32();
            uint32_t len = f.readBE32();
            if (id > kIdMARK) {
                if (id == kIdSSND && !ssndDone) {
                    if (!haveComm)
                        throw OM_Error_File(loadStr(261), {});
                    if (channels > 2)
                        throw OM_Error_File(loadStr(256), {});
                    if (bits > 16)
                        throw OM_Error_File(loadStr(255), {});
                    setSampleLoopLength(instrIdx, 0);
                    const bool is16 = bits > 8;
                    auto smp = std::make_unique<Sample>();
                    smp->detach().setNumChannels(channels);
                    smp->detach().resize(frames, true);
                    smp->is16Bit = is16;
                    f.skip(8);
                    smp->readData(6, f, is16);
                    ssndDone = true;
                    setInstrumentSample(int(instrIdx), std::move(smp));
                } else {
                    f.skip(int32_t(len));
                }
            } else if (id == kIdMARK) {
                if (haveInst) {
                    for (uint16_t n = f.readBE16(); n; --n) {
                        const uint16_t markId = f.readBE16();
                        const uint32_t pos = f.readBE32();
                        const uint8_t nameLen = f.readU8();
                        f.skip(nameLen + ((nameLen & 1) == 0));
                        if (markId == sustainBegin)
                            loopStart = int32_t(pos);
                        if (markId == sustainEnd)
                            loopEnd = int32_t(pos);
                    }
                } else {
                    // Markers before INST: come back once the loop ids are known.
                    markBeforeInst = true;
                    markOffset = f.tell() - 8;
                    f.skip(int32_t(len));
                }
            } else if (id == kIdCOMM) {
                if (commDone) {
                    f.skip(int32_t(len));
                } else {
                    if (len < 18)
                        throw OM_Error_File(loadStr(262), {});
                    channels = int16_t(f.readBE16());
                    frames = f.readBE32s();
                    bits = f.readBE16();
                    uint8_t rate[10];
                    f.read(rate, 10);
                    haveComm = true;
                    if (len > 18)
                        f.skip(int32_t(len - 18));
                    commDone = true;
                }
            } else if (id == kIdINST && !haveInst) {
                if (len >= 8) {
                    f.skip(8);
                    len -= 8;
                }
                if (len >= 6) {
                    playMode = int16_t(f.readBE16());
                    sustainBegin = f.readBE16();
                    sustainEnd = f.readBE16();
                    len -= 6;
                }
                if (len)
                    f.skip(int32_t(len));
                haveInst = true;
                if (markBeforeInst)
                    f.seek(markOffset);
            } else {
                f.skip(int32_t(len));
            }
            if (uint32_t(f.tell()) >= size) {
                if (loopStart >= 0 && loopEnd > 0 && loopStart < loopEnd) {
                    setSampleLoop(instrIdx, loopStart, loopEnd - loopStart, playMode > 0);
                    ins->sample()->setPingPong(playMode == 2);
                }
                return;
            }
        }
    }

    if (type != kIdMAUD)
        return;
    ScopedStatus status(loadStr(311));
    bool haveMhdr = false;
#pragma pack(push, 1)
    struct Mhdr {
        uint32_t samples;
        uint16_t sampleSizeC;
        uint16_t sampleSizeU;
        uint32_t rateSource;
        uint16_t rateDivide;
        uint16_t channelInfo;
        uint16_t channels;
        uint16_t compression;
        uint32_t reserved[3];
    } mh{};
#pragma pack(pop)
    uint32_t id = f.readBE32();
    uint32_t len = f.readBE32();
    if (id == kIdMDAT)
        throw OM_Error_File(loadStr(265), {});
    do {
        if (id == kIdMHDR) {
            if (len < 0x20)
                throw OM_Error_File(loadStr(264), {});
            f.readStruct(&mh, "UWWUWWWWUUU");
            if (mh.compression)
                throw OM_Error_File(loadStr(263), {});
            if (mh.channels > 2 || mh.channelInfo > 1)
                throw OM_Error_File(loadStr(256), {});
            if (mh.sampleSizeU != 16 && mh.sampleSizeU != 8)
                throw OM_Error_File(loadStr(255), {});
            haveMhdr = true;
            if (len > 0x20)
                f.skip(int32_t(len - 32));
            // MED divided by a zero divisor (crash); the rate is left then.
            if (!keepParams && mh.rateDivide)
                ins->setDefaultFreq(int(mh.rateSource / mh.rateDivide));
        } else {
            f.skip(int32_t(len));
        }
        id = f.readBE32();
        len = f.readBE32();
    } while (id != kIdMDAT);
    if (!haveMhdr)
        throw OM_Error_File(loadStr(265), {});
    setSampleLoopLength(instrIdx, 0);
    const bool is16 = mh.sampleSizeU > 8;
    auto smp = std::make_unique<Sample>();
    smp->setChannels(mh.channels);
    // MED divided by the channel count unchecked (0 crashed).
    smp->resize(mh.channels ? int(mh.samples / mh.channels) : 0, true);
    smp->is16Bit = is16;
    smp->readData(4, f, is16);
    setInstrumentSample(int(instrIdx), std::move(smp));
}

} // namespace med
