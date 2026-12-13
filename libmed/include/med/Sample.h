// A sample: MED's 12-byte copy-on-write handle {uniqueId, is16Bit,
// SampleData*} over refcounted sample data (InterlockedIncrement/Decrement
// on SampleData+0; Sample::detach 0x420810 before every write).
//
// Samples are always held as int16 internally; an 8-bit sample keeps only
// the high byte (value & 0xFF00) and has is16Bit false. Stereo samples are
// planar (left, right).
//
// symbols.json files the SampleData methods (0x4BE920..0x4BF280, `this` =
// the 32-byte data) under "Sample"; they are SampleData's here. Methods
// marked core.sampleops / io.formats are implemented by those modules.
#pragma once

#include <cstdint>
#include <memory>
#include <vector>

namespace med {

class MFile;   // io.formats (med/MFile.h)

// The id counter Instrument and Sample share (g_nextInstrumentId, DC09C0):
// returns the counter, then increments it.
int32_t nextUniqueId();

// 0x4BE960 (symbols: sample_copyFrames): memcpy of n frames.
void sample_copyFrames(int16_t* dst, const int16_t* src, int n);
// 0x4BE970 (symbols: sample_moveFrames): memmove of n frames.
void sample_moveFrames(int16_t* dst, const int16_t* src, int n);

// SampleData, 32 bytes in MED.exe.
struct SampleData {
    //                                        +0  refCount (shared_ptr's count here)
    std::vector<int16_t> left;             // +4  channel 0
    std::vector<int16_t> right;            // +8  channel 1 (empty when mono)
    int32_t length = 0;                    // +12 frames
    int32_t numChannels = 1;               // +16 1 or 2
    bool loop = false;                     // +20 (InstrExt flag 1)
    bool pingPong = false;                 // +21 (InstrExt flag 8)
    int32_t loopStart = 0;                 // +24 frames
    int32_t loopEnd = 0;                   // +28 frames

    // 0x42F060 (symbols: channelData) / 0x47E7E0 through Sample.
    int16_t* channel(int ch) { return ch == 0 ? left.data() : right.data(); }
    const int16_t* channel(int ch) const { return ch == 0 ? left.data() : right.data(); }
    // 0x42F050 (symbols: SampleData::length) is the member `length`.
    // 0x42F070
    void setSample(int pos, int ch, int16_t v) { (ch == 0 ? left : right)[size_t(pos)] = v; }

    // 0x4BECE0: length 0, one channel, flags 0, loop 0..0.
    SampleData() = default;
    // 0x4BF280: dimensions, flags, loop, data copied.
    SampleData(const SampleData&) = default;
    // 0x4BED10
    SampleData& operator=(const SampleData&) = default;
    // 0x4BED90 (symbols: Sample::freeData): the vectors' destructors.
    ~SampleData() = default;

    std::vector<int16_t>& channelVec(int ch) { return ch == 0 ? left : right; }

    // 0x4BE920 (symbols: Sample::reallocChannel): new uninitialised buffer of
    // `frames` for channel ch; the old one is handed back.
    std::vector<int16_t> reallocChannel(int ch, uint32_t frames);
    // 0x4BE9A0 (symbols: Sample::setFlag20)
    void setLoopOn(bool v) { loop = v; }
    // 0x4BE9B0 (symbols: Sample::setFlag21)
    void setPingPong(bool v) { pingPong = v; }
    // 0x4BE9C0 (symbols: Sample::setRange): only if 0 <= start <= end <= length.
    void setRange(int start, int end);
    // 0x4BEA00: length, channels, pingPong, loop and the frames (not the loop points).
    bool operator==(const SampleData& o) const;
    // 0x4BEAE0: mono -> stereo duplicates channel 0; stereo -> mono averages and frees the right.
    void setNumChannels(int ch);
    // 0x4BEB70: keeps the data, optional zero fill of the new part, clamps the loop.
    void resize(int frames, bool zeroFill);
    // 0x4BEC90: a buffer of `length` frames per channel.
    void allocChannels();

    // core.sampleops (libmed/src/SampleOps/):
    // 0x4BEE00: removes [start, end) from every channel (clamped).
    void deleteRange(int start, int end);
    // 0x4BEF10: keeps channels [first, last).
    void keepChannels(int first, int last);
    // 0x4BEF90: keeps [start, end).
    void crop(int start, int end);
    // 0x4BF040: zeroes [start, end) of channels [chFirst, chLast).
    void silence(int start, int end, int chFirst, int chLast);
    // 0x4BF0A0: grows by len at pos, src's frames into each channel (mono src feeds all).
    void insertFrom(const SampleData& src, int pos, int len);
    // 0x4BF1E0: min(len, src.length, len - pos) frames of src at pos (mono src feeds all).
    void overwriteFrom(const SampleData& src, int pos, int len);
};

// Sample, 12 bytes in MED.exe. A value type: copies share the data until
// one of them is written (detach()).
class Sample {
public:
    int32_t uniqueId = 0;                  // +0 (g_nextInstrumentId)
    bool is16Bit = true;                   // +4
    std::shared_ptr<SampleData> data;      // +8 (symbols: Sample::data() 0x47E7F0 reads it)

    // 0x463270: new uniqueId, is16Bit, an empty SampleData.
    Sample();
    // 0x491B70: new uniqueId, is16Bit copied, data shared.
    Sample(const Sample& o);
    // 0x47FAB0: shares o's data; uniqueId and is16Bit are NOT copied (as MED).
    Sample& operator=(const Sample& o);
    ~Sample() = default;

    bool empty() const { return !data || data->length == 0; }
    int32_t length() const { return data ? data->length : 0; }            // 0x42F090
    int32_t numChannels() const { return data ? data->numChannels : 0; }
    // 0x42F0A0
    int16_t getSample(int pos, int ch) const { return data->channel(ch)[pos]; }
    // 0x47E7E0
    int16_t* channelData(int ch) const { return data->channel(ch); }

    // 0x420810: make the data unique before writing to it.
    SampleData& detach() {
        if (!data)
            data = std::make_shared<SampleData>();
        else if (data.use_count() > 1)
            data = std::make_shared<SampleData>(*data);
        return *data;
    }

    // 0x4302D0 (symbols: setSampleClamped): detach, clamp to -32767..32767,
    // & 0xFFFFFF00 when 8-bit, store.
    void setSample(int pos, int ch, int value);
    // 0x421720 (symbols: detachAndSet): detach, SampleData::setPingPong.
    void setPingPong(bool v);
    // 0x4555A0 (symbols: setChannels): detach, SampleData::setNumChannels.
    void setChannels(int channels);
    // 0x464580: detach, SampleData::resize.
    void resize(int frames, bool clear);
    // 0x495E80 (symbols: fn_495E80 / setLoopParams): detach, SampleData::silence.
    void silence(int start, int end, int chFirst, int chLast);

    // io.formats: flags 2 = 8-bit signed (else XOR 0x80), 4 = 16-bit big-endian;
    // stereo interleaved in the file.
    // 0x463310
    void writeData(MFile& f, unsigned flags) const;
    // 0x4645A0: in 512-sample chunks; 8-bit scaled << 8.
    void readData(unsigned flags, MFile& f, bool is16bit);
};

} // namespace med
