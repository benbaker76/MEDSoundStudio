// SampleOps: the sample editor's Process menu (SampleEdWin 0x498AB0..0x49BC80).
#include "med/SampleOps.h"

#include "SampleOpsUtil.h"

#include <cmath>
#include <cstring>
#include <vector>

namespace med {

using namespace sampleops_detail;

// 0x498AB0 SampleEdWin::adjustDC
bool SampleOps::adjustDC(Sample& work, const SampleSelection& sel, int32_t offset)
{
    if (!work.data)
        return false;
    int32_t start = 0;
    int32_t end = 0;
    rangeOrAll(work, sel, start, end);
    for (int ch = sel.chFirst; ch < sel.chLast + 1; ++ch) {
        for (int pos = start; pos <= end; ++pos)
            work.setSample(pos, ch, offset + frameAt(work, ch, pos));
    }
    return true;
}

// 0x4929E0 SampleEdWin::getRangeDcOffset
int32_t SampleOps::rangeDcOffset(const Sample& current, const SampleSelection& sel)
{
    if (!current.data)
        return 0;
    int32_t start = 0;
    int32_t end = 0;
    rangeOrAll(current, sel, start, end);
    const SampleData& d = *current.data;
    int64_t sum = 0;
    if (d.numChannels == 2) {
        for (int pos = start; pos <= end; ++pos)
            sum += (int32_t(d.channel(0)[pos]) + d.channel(1)[pos]) / 2;
    } else {
        for (int pos = start; pos <= end; ++pos)
            sum += d.channel(0)[pos];
    }
    const int64_t count = int64_t(end - start + 1);
    if (count == 0)
        return 0;  // empty sample: MED's __alldiv divided by zero
    return int32_t((sum / -256) / count);
}

// 0x49BC80 SampleEdWin::removeDC
bool SampleOps::removeDC(Sample& work, const Sample& current, const SampleSelection& sel)
{
    return adjustDC(work, sel, int32_t(uint32_t(rangeDcOffset(current, sel)) << 8));
}

// 0x498C30 SampleEdWin::volumeRamp
bool SampleOps::volumeRamp(Sample& work, const SampleSelection& sel, int32_t startPct, int32_t endPct,
                           bool normalize, int32_t normalizeExtraPct)
{
    if (!work.data)
        return false;
    double scale = 1.0;
    int32_t start = 0;
    int32_t end = 0;
    rangeOrAll(work, sel, start, end);
    const double gain0 = double(startPct) * 0.01;
    const double step = double(endPct - startPct) / (double(end - start + 1) * 100.0);

    if (normalize) {
        int32_t pct = normalizeExtraPct + 100;
        if (pct < 10)
            pct = 10;
        else if (pct > 999)
            pct = 999;
        double peak = 0.0;
        for (int ch = sel.chFirst; ch < sel.chLast + 1; ++ch) {
            double g = gain0;
            for (int pos = start; pos <= end; ++pos) {
                const double v = std::fabs(double(frameAt(work, ch, pos)) * g);
                if (v > peak)
                    peak = v;
                g = g + step;
            }
        }
        if (peak > 32767.0)
            scale = 32767.0 / peak * double(pct) * 0.01;
    }

    for (int ch = sel.chFirst; ch < sel.chLast + 1; ++ch) {
        double g = gain0;
        for (int pos = start; pos <= end; ++pos) {
            work.setSample(pos, ch, ftol(g * double(frameAt(work, ch, pos)) * scale));
            g = g + step;
        }
    }
    return true;
}

// 0x498F00 SampleEdWin::changeRate
bool SampleOps::changeRate(Sample& work, const Sample& current, int32_t newRate, int32_t oldRate,
                           bool interpolate, SampleLoop& newLoop)
{
    if (!current.data || !newRate || !oldRate)
        return false;
    Sample resampled;  // 0x463270: takes a uniqueId, as in MED
    resampled.is16Bit = work.is16Bit;
    resampled.detach().setNumChannels(work.numChannels());
    resampled.detach().resize(mul32(newRate, work.length()) / oldRate, true);
    resampleSampleInto(work, resampled, newRate, oldRate, 1, false, interpolate);
    work = resampled;  // operator=: data only

    const SampleData& c = *current.data;
    newLoop.start = mul32(newRate, c.loopStart) / oldRate;
    newLoop.length = mul32(newRate, c.loopEnd - c.loopStart) / oldRate;
    return true;
}

// 0x4990D0 SampleEdWin::mixClipboard
bool SampleOps::mixClipboard(Sample& work, const SampleSelection& sel, const Sample& clipboard,
                             int32_t clipVolPct, int32_t origVolPct)
{
    const int32_t clipLen = clipboard.length();
    if (!work.data || clipLen == 0)
        return false;
    const SampleData& clip = *clipboard.data;
    const int32_t first = sel.start;
    const int32_t stop = sel.end == first ? work.length() : sel.end + 1;

    if (clip.numChannels == 2 && sel.chFirst == sel.chLast) {
        // Stereo clip into one channel: the clip's channels averaged.
        const int ch = sel.chFirst;
        int32_t pos = first;
        int32_t i = 0;
        int32_t n = clipLen;
        do {
            const int32_t c = mul32(clipVolPct, int32_t(clip.channel(0)[i]) + clip.channel(1)[i]);
            work.setSample(pos, ch, (mul32(origVolPct, frameAt(work, ch, pos)) + c / 2) / 100);
            ++pos;
            ++i;
        } while (--n && pos < stop);
        return true;
    }
    if (clip.numChannels != 2 && sel.chFirst != sel.chLast) {
        // Mono clip into both channels.
        int32_t pos = first;
        int32_t i = 0;
        int32_t n = clipLen;
        do {
            const int32_t c = mul32(clipVolPct, clip.channel(0)[i]);
            work.setSample(pos, 0, (mul32(origVolPct, frameAt(work, 0, pos)) + c) / 100);
            work.setSample(pos, 1, (mul32(origVolPct, frameAt(work, 1, pos)) + c) / 100);
            ++pos;
            ++i;
        } while (--n && pos < stop);
        return true;
    }

    // Clip channel 0 into each selected channel; MED never reset the clip
    // index between channels.
    int32_t i = 0;
    for (int ch = sel.chFirst; ch < sel.chLast + 1; ++ch) {
        int32_t pos = first;
        int32_t n = clipLen;
        do {
            const int32_t clipFrame = i < clipLen ? clip.channel(0)[i] : 0;  // MED read past the clip
            ++i;
            const int32_t c = mul32(clipVolPct, clipFrame);
            work.setSample(pos, ch, (mul32(origVolPct, frameAt(work, ch, pos)) + c) / 100);
            ++pos;
        } while (--n && pos < stop);
    }
    return true;
}

// 0x4994F0 SampleEdWin::firFilter. MED computed on the x87 at 53-bit
// precision: double here; the taps are floats as in MED.
void SampleOps::firFilter(Sample& work, const SampleSelection& sel, SampleFilterType type,
                          int32_t freq1, int32_t freq2, int32_t gainParam, uint32_t sampleRate,
                          const SampleProgress& progress)
{
    const int t = int(type);
    const double rate = double(sampleRate);
    const int32_t bandwidth = (t == 2 || t == 3) ? freq2 - freq1 : freq1;
    int32_t taps = ftol(3.3 / (double(bandwidth) * 0.1 / rate));
    if ((taps & 1) == 0)
        ++taps;
    // A non-positive or absurd kernel made MED's mallocs fail; it then
    // filtered nothing.
    if (taps < 1 || taps > (1 << 26))
        return;
    const int32_t half = taps / 2;
    std::vector<float> kernel(size_t(half) + 1, 0.0f);
    std::vector<int32_t> line(size_t(taps), 0);

    const float rateF = float(sampleRate);
    const double inv = 1.0 / double(rateF);
    const double f1 = double(freq1) * inv;
    const double f2 = double(freq2) * inv;
    const float f1f = float(f1);
    const float f2f = float(f2);
    const double twoPi = double(6.283185f);
    const float w1 = float(f1 * twoPi);
    const float w2 = float(f2 * twoPi);
    // 0x4DAB80 _CIpow(10, gainParam * 0.05f)
    const double gain = std::pow(10.0, double(gainParam) * double(0.05f));
    const float gainF = float(gain);

    double centreGain = gain;
    int i = 0;
    if (-half < 0) {
        const float tapsF = float(taps);
        for (int32_t n = -half; n < 0; ++n, ++i) {
            const double dn = double(n);
            double v = 0.0;
            bool set = true;
            switch (t) {
            case 0: {
                const double x = dn * double(w1);
                v = std::sin(x) * double(f1f) * 2.0 / x;
                break;
            }
            case 1: {
                const double x = dn * double(w1);
                v = std::sin(x) * double(f1f) * -2.0 / x;
                break;
            }
            case 2: {
                const double x2 = dn * double(w2);
                const double x1 = dn * double(w1);
                v = std::sin(x2) * double(f2f) * 2.0 / x2 - std::sin(x1) * double(f1f) * 2.0 / x1;
                break;
            }
            case 3: {
                const double x1 = dn * double(w1);
                const double x2 = dn * double(w2);
                v = std::sin(x1) * double(f1f) * 2.0 / x1 - std::sin(x2) * double(f2f) * 2.0 / x2;
                break;
            }
            default:
                set = false;
                break;
            }
            if (set)
                kernel[size_t(i)] = float(v);
            // Hamming window with the gain inside the cosine term (MED).
            const double win = std::cos(dn * 6.2831852 / double(tapsF)) * double(gainF) * 0.46 + 0.54;
            kernel[size_t(i)] = float(win * double(kernel[size_t(i)]));
        }
        centreGain = double(gainF);
    }
    switch (t) {
    case 0: kernel[size_t(i)] = float(2.0 * double(f1f)); break;
    case 1: kernel[size_t(i)] = float(1.0 - 2.0 * double(f1f)); break;
    case 2: kernel[size_t(i)] = float(2.0 * (double(f2f) - double(f1f))); break;
    case 3: kernel[size_t(i)] = float(1.0 - 2.0 * (double(f2f) - double(f1f))); break;
    default: break;  // MED left the centre tap uninitialised
    }
    kernel[size_t(i)] = float(centreGain * double(kernel[size_t(i)]));

    int32_t start = 0;
    int32_t end = 0;
    rangeOrAll(work, sel, start, end);
    const uint32_t total = uint32_t((end - start + 1) * (sel.chLast - sel.chFirst + 1));
    uint32_t done = 0;
    int32_t countdown = 20;

    // The delay line holds the newest frame in [0] and frame `pos` in
    // [half]; it is not cleared between channels (MED).
    for (int ch = sel.chFirst; ch < sel.chLast + 1; ++ch) {
        int32_t readPos = start;
        for (int32_t k = half - 1; k >= 0; --k)
            line[size_t(k)] = readPos > end ? 0 : frameAt(work, ch, readPos++);
        if (start > end)
            continue;
        uint32_t pct = done * 100;
        for (int32_t pos = start; pos <= end; ++pos) {
            std::memmove(line.data() + 1, line.data(), size_t(taps - 1) * 4);
            line[0] = readPos > end ? 0 : frameAt(work, ch, readPos++);
            double sum = 0.0;
            for (int32_t k = 0; k < half; ++k)
                sum += double(line[size_t(k)] + line[size_t(taps - 1 - k)]) * double(kernel[size_t(k)]);
            sum += double(line[size_t(half)]) * double(kernel[size_t(half)]);
            work.setSample(pos, ch, ftol(sum));

            ++done;
            pct += 100;
            if (countdown-- == 0) {
                countdown = 20;
                if (progress && progress(pct / total))
                    return;
            }
        }
    }
}

// 0x499BD0 SampleEdWin::timeStretch. Lengths and positions are unsigned,
// as MED compared them.
TimeStretchResult SampleOps::timeStretch(Sample& work, const Sample& current, float percent,
                                         uint32_t grainSize)
{
    if (percent < 0.0f || double(percent) > 100.0)
        return TimeStretchResult::BadPercent;

    const int32_t len = work.length();
    const int64_t added64 = int64_t(double(percent) * double(0.01f) * double(len));
    const uint32_t added = uint32_t(added64);
    if (added == 0)
        return TimeStretchResult::NothingToAdd;

    uint32_t grain = grainSize;
    uint32_t grains = grain ? added / grain : 0;  // grain 0: MED's div faulted
    if (grains == 0) {
        while (grain > 1) {
            --grain;
            grains = added / grain;
            if (grains)
                break;
        }
        if (grains == 0)
            return TimeStretchResult::GrainTooLarge;
    }
    const uint32_t grainLen = (added - grain * grains) / grains + grain;
    const uint32_t span = uint32_t(len) / grains;
    const uint32_t fade = span >= 500 ? 500 : span;
    const unsigned fadeChannels = (work.numChannels() == 2) + 1u;

    work.detach().resize(int32_t(uint32_t(len) + added), false);
    const SampleData& cur = *current.data;
    const uint32_t curLen = uint32_t(cur.length);
    const uint32_t workLen = uint32_t(work.length());

    auto copyFrame = [&](uint32_t src, uint32_t dst) {
        if (src < curLen && dst < workLen)
            work.setSample(int(dst), 0, cur.channel(0)[src]);
        if (cur.numChannels == 2 && src < curLen && dst < workLen)
            work.setSample(int(dst), 1, cur.channel(1)[src]);
    };

    uint32_t src = 0;
    uint32_t dst = 0;
    for (uint32_t left = grains;;) {
        for (uint32_t k = span - fade; k; --k)
            copyFrame(src++, dst++);

        // Crossfade from the running position into the repeated grain.
        // Channel 0 only, once per channel (MED bug). The first pass weighs
        // with the unrounded ratio still on the x87 stack, later passes with
        // the ratio stored as float.
        uint32_t a = src;
        src -= grainLen;
        for (uint32_t i = 0; i < fade; ++i) {
            const double ratio = double(i) / double(fade);
            const float ratioF = float(ratio);
            const float w = float(1.0 - ratio);
            for (unsigned c = 0; c < fadeChannels; ++c) {
                const int32_t fa = a < curLen ? cur.channel(0)[a] : 0;
                const int32_t fb = src < curLen ? cur.channel(0)[src] : 0;
                const double r = c == 0 ? ratio : double(ratioF);
                const int16_t v = int16_t(uint16_t(ftol(double(fa) * double(w))) +
                                          uint16_t(ftol(r * double(fb))));
                if (dst < workLen)
                    work.setSample(int(dst), 0, v);
            }
            ++a;
            ++src;
            ++dst;
        }

        for (uint32_t k = grainLen; k; --k)
            copyFrame(src++, dst++);
        if (--left == 0)
            break;
    }

    for (uint32_t j = dst + curLen - workLen; j < curLen; ++j)
        copyFrame(j, dst++);
    return TimeStretchResult::Ok;
}

// 0x49A140 SampleEdWin::addNoise
bool SampleOps::addNoise(Sample& work, const SampleSelection& sel, int32_t amount,
                         const SampleNoiseCounter& counter)
{
    if (!work.data)
        return false;
    int32_t r = counter ? int32_t(counter()) : 0;
    int32_t start = 0;
    int32_t end = 0;
    rangeOrAll(work, sel, start, end);
    for (int ch = sel.chFirst; ch < sel.chLast + 1; ++ch) {
        for (int pos = start; pos <= end; ++pos) {
            int32_t noise = mul32(amount, int16_t(r)) / 128;
            if ((r & 1) == 0)
                noise = -noise;
            work.setSample(pos, ch, frameAt(work, ch, pos) + noise);
            r = int32_t(uint32_t(pos) * uint32_t(r) + 56789u) % 763216;
            r = mul32(r, counter ? int32_t(counter()) : 0);
        }
    }
    return true;
}

// 0x49A330 SampleEdWin::echo
void SampleOps::echo(Sample& work, const SampleSelection& sel, int32_t delayMs, int32_t feedbackPct,
                     uint32_t sampleRate, bool crossChannel)
{
    int32_t start = 0;
    int32_t end = 0;
    rangeOrAll(work, sel, start, end);
    if (end - start + 1 <= 1 || delayMs <= 0 || !work.data)
        return;
    const uint32_t delay = uint32_t(mul32(delayMs, int32_t(sampleRate))) / 1000u;

    for (int ch = sel.chFirst; ch < sel.chLast + 1; ++ch) {
        // MED tested the current sample's channels; work has the same.
        const int srcCh = (crossChannel && work.numChannels() == 2) ? uint16_t(1 - ch) : ch;
        int32_t to = int32_t(uint32_t(start) + delay);
        if (to > end)
            continue;
        int32_t from = start;
        for (;;) {
            const int32_t fb = mul32(feedbackPct, frameAt(work, srcCh, from)) / 100;
            work.setSample(to, ch, frameAt(work, ch, to) + fb);
            ++from;
            if (++to > end)
                break;
        }
    }
}

// 0x49AF70 SampleEdWin::compressExpand. MED's ln is FYL2X with ln 2, its
// exp F2XM1 / FSCALE on x * log2(e).
bool SampleOps::compressExpand(Sample& work, const SampleSelection& sel, int32_t amount)
{
    if (amount == 0)
        return false;
    const double a = double(amount < 0 ? int32_t(0u - uint32_t(amount)) : amount);
    int32_t start = 0;
    int32_t end = 0;
    rangeOrAll(work, sel, start, end);

    if (amount > 0) {
        const double k = 32768.0 / std::log(a + 1.0);
        for (int ch = sel.chFirst; ch < sel.chLast + 1; ++ch) {
            for (int pos = start; pos <= end; ++pos) {
                const double x = double(frameAt(work, ch, pos)) * 3.0517578125e-05;
                if (x > 0.0)
                    work.setSample(pos, ch, ftol(k * std::log(1.0 + a * x)));
                else if (x < 0.0)
                    work.setSample(pos, ch, ftol(-(k * std::log(1.0 - a * x))));
            }
        }
    } else {
        const double l = std::log(a + 1.0);
        const double m = 32768.0 / a;
        constexpr double log2e = 1.442695040888963407;
        for (int ch = sel.chFirst; ch < sel.chLast + 1; ++ch) {
            for (int pos = start; pos <= end; ++pos) {
                const double x = double(frameAt(work, ch, pos)) * 3.0517578125e-05;
                if (x > 0.0)
                    work.setSample(pos, ch, ftol(m * (std::exp2(l * x * log2e) - 1.0)));
                else if (x < 0.0)
                    work.setSample(pos, ch, ftol(-(m * (std::exp2(-(l * x) * log2e) - 1.0))));
            }
        }
    }
    return true;
}

// 0x49A630 SampleEdWin::setLength
bool SampleOps::setLength(Sample& work, int32_t newLen, SetLengthMode mode)
{
    uint32_t m = uint32_t(mode);
    if (work.data && newLen == work.length() && m != 0)
        return false;
    if (newLen < 2)
        return false;

    if (m == 2 && work.length() >= newLen)
        m = 1;
    if (m < 2) {
        work.detach().resize(newLen, true);
    } else if (m == 2) {
        const bool stereo = work.numChannels() == 2;
        const int32_t oldLen = work.length();
        const int32_t shift = newLen - oldLen;
        work.detach().resize(newLen, true);
        int32_t to = oldLen - 1;
        int32_t from = to - shift;
        if (from >= 0) {
            do {
                work.setSample(to, 0, frameAt(work, 0, from));
                if (stereo)
                    work.setSample(to, 1, frameAt(work, 1, from));
                --to;
            } while (--from >= 0);
        }
        for (; to >= 0; --to) {
            work.setSample(to, 0, 0);
            if (stereo)
                work.setSample(to, 1, 0);
        }
    }
    return true;
}

// 0x49A860 SampleEdWin::createChord
bool SampleOps::createChord(Sample& work, const Sample& current, std::span<const uint16_t> notePeriods,
                            uint8_t baseNote, uint8_t n1, uint8_t n2, uint8_t n3, bool shortest,
                            bool normalize)
{
    if (!baseNote || !current.data || notePeriods.size() < 72)
        return false;
    // Player+9404 / KeyMap::lookup(key, 0): keys above 71 read entry 71.
    auto period = [&](uint8_t key) -> int32_t { return notePeriods[key <= 71 ? key : 71]; };

    const int32_t base = period(baseNote);
    const int32_t curLen = current.length();
    const uint8_t notes[3] = {n1, n2, n3};
    int32_t periods[3] = {0, 0, 0};
    int32_t longest = 0;
    int32_t shortestLen = -1;  // MED's minimum starts at -1 (bug): never replaced
    int32_t voices = 0;
    for (int k = 0; k < 3; ++k) {
        if (!notes[k])
            continue;
        periods[k] = period(notes[k]);
        if (periods[k] == 0)
            return false;  // MED: idiv by zero
        const int32_t l = mul32(base, curLen) / periods[k];
        if (l > longest)
            longest = l;
        if (l < shortestLen)
            shortestLen = l;
        ++voices;
    }
    const int32_t len = shortest ? shortestLen : longest;
    const int32_t divisor = normalize ? 1 : voices;
    // MED crashed in both cases (malloc(-2) then memcpy; idiv by 0).
    if (len < 0 || divisor == 0)
        return false;

    work.detach().resize(len, true);
    resampleSampleInto(current, work, 1000, 1000, divisor, false, true);
    for (int k = 0; k < 3; ++k) {
        if (notes[k])
            resampleSampleInto(current, work, base, periods[k], divisor, true, true);
    }
    return true;
}

} // namespace med
