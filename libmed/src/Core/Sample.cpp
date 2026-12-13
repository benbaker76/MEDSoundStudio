// Sample (the 12-byte copy-on-write handle) and SampleData (the 32-byte
// planar int16 data) methods classified core.song. The edit operations on
// SampleData (deleteRange, crop, ...) are core.sampleops' (src/SampleOps/).
#include "med/Sample.h"

#include <algorithm>
#include <cstring>

namespace med {

// 0x4BE960
void sample_copyFrames(int16_t* dst, const int16_t* src, int n)
{
    std::memcpy(dst, src, size_t(2) * size_t(n));
}

// 0x4BE970
void sample_moveFrames(int16_t* dst, const int16_t* src, int n)
{
    std::memmove(dst, src, size_t(2) * size_t(n));
}

// ---------------------------------------------------------------------------
// SampleData

// 0x4BE920: MED handed the old buffer back to the caller, who copied from it
// and freed it. The new buffer's content is undefined in MED (zero here).
std::vector<int16_t> SampleData::reallocChannel(int ch, uint32_t frames)
{
    std::vector<int16_t> old = std::move(channelVec(ch));
    channelVec(ch) = std::vector<int16_t>(frames);
    return old;
}

// 0x4BE9C0
void SampleData::setRange(int start, int end)
{
    if (start <= end && start >= 0 && end <= length) {
        loopStart = start;
        loopEnd = end;
    }
}

// 0x4BEA00: the loop points are not compared.
bool SampleData::operator==(const SampleData& o) const
{
    if (this == &o)
        return true;
    if (length != o.length)
        return false;
    if (numChannels != o.numChannels || pingPong != o.pingPong || loop != o.loop)
        return false;
    for (int ch = 0; ch < numChannels; ++ch) {
        if (length > 0 && std::memcmp(channel(ch), o.channel(ch), size_t(2) * size_t(length)) != 0)
            return false;
    }
    return true;
}

// 0x4BEAE0
void SampleData::setNumChannels(int ch)
{
    if (numChannels == ch)
        return;
    if (length) {
        if (ch == 2) {
            // Mono -> stereo: the right channel is a copy of the left.
            right.assign(left.begin(), left.begin() + length);
            numChannels = 2;
            return;
        }
        // Stereo -> mono: (L + R) / 2, truncating division.
        for (int i = 0; i < length; ++i)
            left[size_t(i)] = int16_t((int(left[size_t(i)]) + int(right[size_t(i)])) / 2);
        right.clear();
        right.shrink_to_fit();
    }
    numChannels = ch;
}

// 0x4BEB70: per channel, a new buffer of `frames` keeping the old frames;
// the new part zeroed when zeroFill (MED left it uninitialised otherwise,
// here it is zero either way). Then the loop is clamped to the new length.
void SampleData::resize(int frames, bool zeroFill)
{
    (void)zeroFill;
    if (frames == length)
        return;
    for (int ch = 0; ch < numChannels; ++ch) {
        std::vector<int16_t>& v = channelVec(ch);
        if (frames) {
            v.resize(size_t(frames), 0);
        } else {
            v.clear();
            v.shrink_to_fit();
        }
    }
    length = frames;
    if (frames < loopEnd)
        loopEnd = frames;
    if (loopStart > loopEnd)
        loopStart = loopEnd;
}

// 0x4BEC90: channels 0 and 1: `length` frames when the channel exists, else none.
void SampleData::allocChannels()
{
    for (int ch = 0; ch < 2; ++ch) {
        if (length && ch < numChannels)
            channelVec(ch).assign(size_t(length), 0);
        else
            channelVec(ch).clear();
    }
}

// ---------------------------------------------------------------------------
// Sample

// 0x463270
Sample::Sample()
    : uniqueId(nextUniqueId()), is16Bit(true), data(std::make_shared<SampleData>())
{
}

// 0x491B70: a new id, the data shared.
Sample::Sample(const Sample& o)
    : uniqueId(nextUniqueId()), is16Bit(o.is16Bit), data(o.data)
{
}

// 0x47FAB0: only the data is shared; uniqueId and is16Bit stay (MED does so).
Sample& Sample::operator=(const Sample& o)
{
    if (this != &o)
        data = o.data;
    return *this;
}

// 0x4302D0
void Sample::setSample(int pos, int ch, int value)
{
    detach();
    int v = value;
    if (v > 0x7FFF)
        v = 0x7FFF;
    else if (v < -32767)
        v = -32767;
    // An 8-bit sample keeps only the high byte.
    if (!is16Bit)
        v &= int(0xFFFFFF00);
    data->channel(ch)[pos] = int16_t(v);
}

// 0x421720 (symbols: detachAndSet)
void Sample::setPingPong(bool v)
{
    detach();
    data->setPingPong(v);
}

// 0x4555A0
void Sample::setChannels(int channels)
{
    detach();
    data->setNumChannels(channels);
}

// 0x464580
void Sample::resize(int frames, bool clear)
{
    detach();
    data->resize(frames, clear);
}

// 0x495E80 (symbols: setLoopParams)
void Sample::silence(int start, int end, int chFirst, int chLast)
{
    detach();
    data->silence(start, end, chFirst, chLast);
}

} // namespace med
