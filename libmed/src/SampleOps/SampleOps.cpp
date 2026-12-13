// SampleOps: the sample editor's Edit / Range menu operations, the loop and
// period helpers, and the free functions of med/SampleOps.h
// (Process menu: SampleOps_Process.cpp).
#include "med/SampleOps.h"

#include "SampleOpsUtil.h"

#include <climits>
#include <cmath>
#include <utility>

namespace med {

using namespace sampleops_detail;

// 0x4BF680 SampleWin::getRangeOrAll
void SampleOps::rangeOrAll(const Sample& s, const SampleSelection& sel, int32_t& start, int32_t& end)
{
    if (sel.start == sel.end) {
        start = 0;
        end = s.length() - 1;
    } else {
        start = sel.start;
        end = sel.end;
    }
}

// 0x497D60 SampleEdWin::silenceRange
void SampleOps::silenceRange(Sample& work, const SampleSelection& sel)
{
    for (int ch = sel.chFirst; ch < sel.chLast + 1; ++ch) {
        for (int pos = sel.start; pos < sel.end + 1; ++pos)
            work.detach().channel(ch)[pos] = 0;
    }
}

// 0x497E50 SampleEdWin::cropTo
void SampleOps::cropTo(Sample& work, int32_t start, int32_t end)
{
    if (end > start)
        work.detach().crop(start, end);
}

// 0x497F00 SampleEdWin::cutRange
bool SampleOps::cutRange(Sample& work, const SampleSelection& sel, int32_t start, int32_t end,
                         Sample* clipboardOut)
{
    // MED clamped against the current sample (+116); work holds its data here.
    const int32_t s = start < 0 ? 0 : start;
    const int32_t e = end > work.length() ? work.length() : end;
    if (e - s < 2)
        return false;

    if (clipboardOut) {
        if (clipboardOut != &work)
            *clipboardOut = work;  // operator=: data only
        clipboardOut->detach().keepChannels(sel.chFirst, sel.chLast + 1);
        clipboardOut->detach().crop(s, e);
    }
    if (work.numChannels() == 2 && sel.chFirst == sel.chLast) {
        // 0x495E80: one channel of a stereo sample is silenced, not cut.
        work.detach().silence(s, e, sel.chFirst, sel.chLast + 1);
    } else {
        work.detach().deleteRange(s, e);
    }
    return true;
}

// 0x498060 SampleEdWin::pasteInsert
bool SampleOps::pasteInsert(Sample& work, const SampleSelection& sel, const Sample& clipboard)
{
    if (clipboard.length() <= 0)
        return false;
    work.detach().insertFrom(*clipboard.data, sel.start, INT_MAX);
    return true;
}

// 0x4980F0 SampleEdWin::pasteReplace
bool SampleOps::pasteReplace(Sample& work, const SampleSelection& sel, const Sample& clipboard)
{
    if (clipboard.length() <= 0)
        return false;
    if (sel.start >= sel.end + 1)
        work.detach().overwriteFrom(*clipboard.data, sel.start, INT_MAX);
    else
        work.detach().overwriteFrom(*clipboard.data, sel.start, sel.end - sel.start + 1);
    return true;
}

// 0x4981F0 SampleEdWin::reverseRange: frame i takes work[j] (not yet
// written), frame j takes current[i].
void SampleOps::reverseRange(Sample& work, const Sample& current, const SampleSelection& sel)
{
    int32_t start = 0;
    int32_t end = 0;
    rangeOrAll(current, sel, start, end);
    for (int ch = sel.chFirst; ch < sel.chLast + 1; ++ch) {
        int i = start;
        int j = end;
        if (i >= j)
            continue;
        do {
            const int16_t a = frameAt(work, ch, j);
            const int16_t b = frameAt(current, ch, i);
            work.setSample(i, ch, a);
            work.setSample(j, ch, b);
            ++i;
        } while (i < --j);
    }
}

// 0x498400 SampleEdWin::invertRange
void SampleOps::invertRange(Sample& work, const SampleSelection& sel)
{
    int32_t start = 0;
    int32_t end = 0;
    rangeOrAll(work, sel, start, end);
    for (int ch = sel.chFirst; ch < sel.chLast + 1; ++ch) {
        for (int pos = start; pos <= end; ++pos)
            work.setSample(pos, ch, ~int32_t(frameAt(work, ch, pos)));
    }
}

// 0x4985A0 SampleEdWin::trimSilence. A frame is loud when
// (uint16)(x + 1024) > 0x800. The end scan keeps testing frame `start`
// (MED bug): it stops at once, so end stays length - 1.
bool SampleOps::trimSilenceBounds(const Sample& current, int32_t& start, int32_t& end)
{
    const SampleData& d = *current.data;
    auto loud = [](int16_t x) { return uint16_t(x + 1024) > 0x800u; };
    const int16_t* l = d.channel(0);
    const int16_t* r = d.numChannels == 2 ? d.channel(1) : nullptr;

    int first = 0;
    int last = d.length - 1;
    const int limit = d.length - 1;
    if (limit > 0) {
        do {
            if (loud(l[first]))
                break;
            if (r && loud(r[first]))
                break;
            ++first;
        } while (first < limit);
    }
    if (first >= d.length - 3)
        return false;

    if (r) {
        for (; last > first; --last) {
            if (loud(l[first]) || loud(r[first]))
                break;
        }
    } else if (last > first) {
        const bool startLoud = loud(l[first]);
        do {
            if (startLoud)
                break;
            --last;
        } while (last > first);
    }
    if (last <= first + 2)
        return false;
    start = first;
    end = last;
    return true;
}

// 0x4986D0 SampleEdWin::swapWithClipboard
bool SampleOps::swapWithClipboard(Sample& work, Sample& clipboard)
{
    if (clipboard.length() == 0)
        return false;
    // The temporary SampleRef MED swapped through took a uniqueId.
    (void)nextUniqueId();
    if (&work != &clipboard)
        std::swap(work.data, clipboard.data);
    return true;
}

// 0x498810 SampleEdWin::toggleSign
void SampleOps::toggleSign(Sample& work, const SampleSelection& sel)
{
    int32_t start = 0;
    int32_t end = 0;
    rangeOrAll(work, sel, start, end);
    for (int ch = sel.chFirst; ch < sel.chLast + 1; ++ch) {
        for (int pos = start; pos <= end; ++pos)
            work.setSample(pos, ch, int32_t(frameAt(work, ch, pos)) ^ 0x8000);
    }
}

// 0x498A00 SampleEdWin::replaceWithClipboard
bool SampleOps::replaceWithClipboard(Sample& work, const Sample& clipboard)
{
    if (clipboard.length() <= 1)
        return false;
    if (&work != &clipboard)
        work.data = clipboard.data;
    return true;
}

// 0x496650 SampleEdWin::copyRangeToClipboard
void SampleOps::copyRange(const Sample& current, const SampleSelection& sel, Sample& clipboard)
{
    if (&clipboard != &current)
        clipboard = current;  // operator=: data only
    clipboard.detach().keepChannels(sel.chFirst, sel.chLast + 1);
    clipboard.detach().crop(sel.start, sel.end + 1);
}

// 0x492BC0 SampleEdWin::findBestPeriod. MED also showed string 453 with the
// best lag so far in the progress dialog (the window's).
int32_t SampleOps::findBestPeriod(const Sample& current, const SampleProgress& progress)
{
    if (!current.data)
        return 0;
    const int32_t len = current.length();
    const int32_t maxLag = len / 16;
    int32_t best = 0;
    double bestValue = 0.0;
    if (maxLag >= 4) {
        uint32_t pct = 400;
        for (int32_t lag = 4;; ) {
            const double c = computeAutocorrelation(current, 0, len, lag);
            if (c >= bestValue) {
                bestValue = c;
                best = lag;
            }
            if (progress && progress(pct / uint32_t(maxLag - 3)))
                break;
            pct += 100;
            if (++lag > maxLag)
                break;
        }
    }
    return best;
}

// 0x492560 SampleEdWin::loopPointToPrevZero: end -> the new loop length
// (searched down from the loop end, not below loopStart + 4); else the new
// loop start.
int32_t SampleOps::loopPointToPrevZero(const Sample& current, bool end)
{
    const SampleData& d = *current.data;
    const int16_t* l = d.channel(0);
    const int32_t loopStart = d.loopStart;
    if (end) {
        const int32_t floor = loopStart + 4;
        int32_t pos = d.loopEnd;
        if (pos >= d.length)
            pos = d.length - 1;
        while (pos > 1 && pos > floor) {
            --pos;
            if (l[pos] == 0)
                break;
        }
        return pos - loopStart;
    }
    int32_t pos = loopStart;
    if (loopStart > 1) {
        do {
            --pos;
        } while (l[pos] != 0 && pos > 1);
    }
    return pos;
}

// 0x492600 SampleEdWin::loopPointToNextZero
int32_t SampleOps::loopPointToNextZero(const Sample& current, bool end)
{
    const SampleData& d = *current.data;
    const int16_t* l = d.channel(0);
    const int32_t loopStart = d.loopStart;
    const int32_t len = d.length;
    if (end) {
        int32_t pos = d.loopEnd;
        if (pos >= len)
            pos = len - 1;
        do {
            ++pos;
        } while (pos < len && l[pos] != 0);
        if (pos >= len)
            pos = len - 1;
        return pos - loopStart;
    }
    int32_t pos = loopStart;
    while (++pos < len) {
        if (l[pos] == 0)
            return pos;
    }
    return len - 1;
}

// ---- free functions ---------------------------------------------------------

// 0x492AC0
double computeAutocorrelation(const Sample& s, int32_t start, int32_t len, int32_t lag)
{
    const SampleData& d = *s.data;
    const int16_t* x = d.channel(0);
    int32_t end = start - lag + len;
    if (end >= d.length - lag)
        end = d.length - lag;

    double even = 0.0;
    double odd = 0.0;
    double tail = 0.0;
    int32_t count = 0;
    int32_t i = start;
    if (i >= end)
        return 0.0;
    if (end - i >= 2) {
        uint32_t pairs = (uint32_t(end - i - 2) >> 1) + 1;
        count = int32_t(2 * pairs);
        do {
            even += double(int32_t(x[i]) * x[i + lag]);
            odd += double(int32_t(x[i + 1]) * x[i + 1 + lag]);
            i += 2;
        } while (--pairs);
    }
    if (i < end) {
        tail = double(int32_t(x[i]) * x[i + lag]);
        ++count;
    }
    const double sum = tail + even + odd;
    return count ? sum / double(count) : 0.0;
}

// 0x495F70
std::unique_ptr<Sample> createSineWaveSample()
{
    auto s = std::make_unique<Sample>();
    s->is16Bit = true;
    s->detach().setNumChannels(1);
    s->detach().resize(8, true);
    for (int i = 0; i < 8; ++i)
        s->setSample(i, 0, ftol(std::sin(double(i) * 0.785398163375) * 32767.0));
    return s;
}

// 0x496740
void resampleSampleInto(const Sample& src, Sample& dst, int32_t dstRate, int32_t srcRate, int32_t divisor,
                        bool mixAdd, bool interpolate)
{
    if (!srcRate || !dstRate)
        return;
    const int32_t intStep = srcRate / dstRate;
    const int32_t fracStep = int32_t(uint32_t(srcRate % dstRate) << 16) / dstRate;
    auto channels = [&] { return (dst.numChannels() == 2 && src.numChannels() == 2) ? 2 : 1; };

    if (!interpolate) {
        // Point sampling; mixAdd is not looked at.
        for (int ch = 0; ch < channels(); ++ch) {
            int32_t sp = 0;
            int32_t frac = 0;
            int32_t dp = 0;
            if (src.length() <= 0)
                continue;
            while (dp < dst.length()) {
                dst.setSample(dp, ch, frameAt(src, ch, sp));
                frac += fracStep;
                ++dp;
                sp += intStep;
                if (frac >= 0x10000) {
                    const int32_t whole = int32_t(uint32_t(frac) >> 16);
                    sp += whole;
                    frac -= whole << 16;
                }
                if (sp >= src.length())
                    break;
            }
        }
        return;
    }

    for (int ch = 0; ch < channels(); ++ch) {
        int32_t sp = 0;
        int32_t frac = 0;
        int32_t dp = 0;
        if (intStep > 0) {
            // Downsampling: weighted sum of the source frames under one step.
            const int32_t div = mul32((intStep << 8) + (fracStep >> 8), divisor);
            const int32_t srcLen = src.length();
            if (srcLen <= 0 || div == 0)  // div 0: MED's idiv faulted
                continue;
            const int16_t* x = src.data->channel(ch);
            while (dp < dst.length()) {
                int32_t acc = int32_t(x[sp]) * ((0x10000 - frac) >> 8);
                ++sp;
                int32_t n = intStep - 1;
                if (n != 0) {
                    do {
                        --n;
                        if (sp >= srcLen)
                            break;
                        acc += int32_t(x[sp]) << 8;
                        ++sp;
                    } while (n != 0);
                }
                frac += fracStep;
                if (sp < srcLen) {
                    if (frac >= 0x10000) {
                        acc += int32_t(x[sp]) << 8;
                        frac &= 0xFFFF;
                        ++sp;
                    }
                    if (sp < srcLen)
                        acc += int32_t(x[sp]) * (frac >> 8);
                }
                int32_t v = acc / div;
                if (mixAdd)
                    v += frameAt(dst, ch, dp);
                dst.setSample(dp, ch, v);
                ++dp;
                if (sp >= srcLen)
                    break;
            }
        } else {
            // Upsampling: quadratic through the previous, current and next frame.
            const SampleData& sd = *src.data;
            double prev = 0.0;
            double cur = double(sd.channel(ch)[0]);
            int32_t next = 1;
            if (sd.length <= 1)
                continue;
            while (dp < dst.length()) {
                const double nx = double(sd.channel(ch)[next]);
                const double t = double(frac) * 0.0000152587890625;
                const double a = ((nx - (cur + cur)) + prev) * t;
                double v = cur + ((nx - prev) + a) * t * 0.5;
                if (mixAdd)
                    v += double(frameAt(dst, ch, dp));
                dst.setSample(dp, ch, ftol(v));
                frac += fracStep;
                ++dp;
                if (frac >= 0x10000) {
                    ++next;
                    prev = cur;
                    frac &= 0xFFFF;
                    cur = nx;
                }
                if (next >= sd.length)
                    break;
            }
        }
    }
}

} // namespace med
