// The SampleData editing primitives classified in core.sampleops
// (declared in med/Sample.h). `this` is the 32-byte SampleData; MED's
// callers detach the Sample first.
//
// MED kept one malloc'd int16 buffer per channel of exactly `length`
// frames; here each channel < numChannels is a vector of `length` frames.
#include "med/Sample.h"

#include <algorithm>
#include <cstring>

namespace med {

namespace {

// MED's tail of deleteRange / crop: the loop end clamped to the length, the
// loop start to the loop end.
void clampLoop(SampleData& d)
{
    if (d.length < d.loopEnd)
        d.loopEnd = d.length;
    if (d.loopStart > d.loopEnd)
        d.loopStart = d.loopEnd;
}

// The channel a mono source feeds into channel `ch` (MED: ch >= src
// channels -> src channel 0).
const int16_t* sourceChannel(const SampleData& src, int ch)
{
    return ch >= src.numChannels ? src.channel(0) : src.channel(ch);
}

} // namespace

// 0x4BEE00
void SampleData::deleteRange(int start, int end)
{
    int s = start;
    if (s < 0)
        s = 0;
    else if (s > length)
        s = length;
    if (end < s)
        return;
    int e = end;
    if (e > length)
        e = length;
    if (s == e)
        return;

    if (s != 0 || e != length) {
        const int newLen = s + length - e;
        for (int ch = 0; ch < numChannels; ++ch) {
            std::vector<int16_t>& old = channelVec(ch);
            std::vector<int16_t> buf(static_cast<size_t>(newLen));
            if (s > 0)
                std::memcpy(buf.data(), old.data(), size_t(s) * 2);
            if (e < length)
                std::memcpy(buf.data() + s, old.data() + e, size_t(length - e) * 2);
            old = std::move(buf);
        }
        length = newLen;
    } else {
        resize(0, false);
    }
    clampLoop(*this);
}

// 0x4BEF10: channels [first, last) move down to 0.. ; the others are freed.
// The channel count changes even when there is no data.
void SampleData::keepChannels(int first, int last)
{
    const int n = last - first;
    if (n == numChannels)
        return;
    if (length != 0) {
        std::vector<int16_t> kept[2];
        for (int ch = 0; ch < numChannels; ++ch) {
            if (ch >= first && ch < last && ch - first < 2)
                kept[ch - first] = std::move(channelVec(ch));
        }
        left = std::move(kept[0]);
        right = std::move(kept[1]);
        // MED left a channel it never had (keepChannels(0, 2) on mono) as a
        // stale pointer; the port gives it silence of the right length.
        for (int ch = 0; ch < n && ch < 2; ++ch)
            channelVec(ch).resize(size_t(length), 0);
    }
    numChannels = n;
}

// 0x4BEF90
void SampleData::crop(int start, int end)
{
    if (start == end) {
        resize(0, false);
    } else if (start != 0 || end != length) {
        const uint32_t newLen = uint32_t(end - start);
        for (int ch = 0; ch < numChannels; ++ch) {
            std::vector<int16_t>& old = channelVec(ch);
            std::vector<int16_t> buf(newLen, 0);
            // MED copied newLen frames from start unchecked; the port copies
            // what exists.
            const int64_t avail = std::max<int64_t>(0, int64_t(old.size()) - start);
            const size_t n = size_t(std::min<int64_t>(avail, newLen));
            if (n > 0 && start >= 0)
                std::memcpy(buf.data(), old.data() + start, n * 2);
            old = std::move(buf);
        }
        length = int32_t(newLen);
    }
    clampLoop(*this);
}

// 0x4BF040: zero frames [start, end) of channels [chFirst, chLast).
void SampleData::silence(int start, int end, int chFirst, int chLast)
{
    if (length <= 0 || start >= end || chFirst >= chLast)
        return;
    for (int ch = chFirst; ch < chLast; ++ch) {
        std::vector<int16_t>& v = channelVec(ch);
        const int s = std::max(start, 0);
        const int e = std::min<int>(end, int(v.size()));
        if (s < e)
            std::fill(v.begin() + s, v.begin() + e, int16_t(0));
    }
}

// 0x4BF0A0: insert min(len, src.length) frames of src at pos. A pos past the
// end appends.
void SampleData::insertFrom(const SampleData& src, int pos, int len)
{
    if (pos < 0)
        pos = 0;
    int n = len;
    if (src.length < len)
        n = src.length;
    if (n <= 0)
        return;

    const int oldLen = length;
    resize(oldLen + n, false);
    if (pos <= oldLen) {
        for (int ch = 0; ch < numChannels; ++ch) {
            int16_t* d = channel(ch);
            std::memmove(d + pos + n, d + pos, size_t(oldLen - pos) * 2);
            std::memcpy(d + pos, sourceChannel(src, ch), size_t(n) * 2);
        }
    } else {
        for (int ch = 0; ch < numChannels; ++ch)
            std::memcpy(channel(ch) + oldLen, sourceChannel(src, ch), size_t(n) * 2);
    }
}

// 0x4BF1E0: min(len, src.length, length - pos) frames of src over this at pos.
void SampleData::overwriteFrom(const SampleData& src, int pos, int len)
{
    if (pos < 0)
        pos = 0;
    if (pos >= length)
        return;
    const int fromSrc = src.length >= len ? len : src.length;
    int n = length - pos;
    if (fromSrc < n)
        n = fromSrc;
    if (n <= 0)
        return;
    for (int ch = 0; ch < numChannels; ++ch)
        std::memcpy(channel(ch) + pos, sourceChannel(src, ch), size_t(n) * 2);
}

} // namespace med
