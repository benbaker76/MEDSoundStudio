// The sample editor's DSP, without the window.
//
// MED implemented these as SampleEdWin methods (0x497D60..0x49BC80) that
// read the selection (SampleEdWin+100..+112), the current sample (+116),
// the work sample (+120), the current instrument (+136), the sample
// clipboard (g_sampleClipboard 0xDC87B8), the player's period table and
// Config values, and wrote status-bar text around the work. Here each
// operation takes what it reads explicitly; the window (ui.sampleed) keeps
// the status text (strings 438..452), the redraw, the song side effects
// (loop changes, instrument volume / default frequency, Song::setSample)
// and the undo bracket (med/SampleEditHistory.h):
//
//     history.beginOperation(current);                       // 0x4970F0
//     if (SampleOps::reverseRange(history.work(), sel))
//         assignSample(history.work()) after history.endOperation(current);  // 0x497B30
//     else
//         history.abortOperation();
//
// Return values: an operation returning bool returns false where MED left
// before beginOperation (no undo step was recorded); the caller then aborts
// the operation it opened. An operation returning void always recorded an
// undo step in MED, even when it changed nothing.
//
// Writes go through the clamped store MED inlined everywhere (as
// Sample::setSampleClamped 0x4302D0): clamp to -32767..32767, then keep
// only the high byte (& 0xFF00) when the sample is 8-bit. "8-bit" is the
// work sample's own is16Bit, which Sample::operator= never copies: the
// history's work sample is 16-bit, so MED's editor never masked.
//
// Float results are truncated toward zero (_ftol2 / cvttsd2si), not rounded.
#pragma once

#include "med/Sample.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <span>

namespace med {

// The sample editor's selection (SampleEdWin+100..+112). Both ends are
// inclusive, as MED keeps them; start == end means "no range" for the
// operations that fall back to the whole sample (SampleWin::getRangeOrAll).
struct SampleSelection {
    int32_t start = 0;     // +100 (SampleWin+76)
    int32_t end = 0;       // +104 (SampleWin+80), inclusive
    int32_t chFirst = 0;   // +108 first selected channel
    int32_t chLast = 0;    // +112 last selected channel, inclusive

    bool empty() const { return start == end; }
};

// A loop as Song::setSampleLoop (0x4387A0) takes it.
struct SampleLoop {
    int32_t start = 0;
    int32_t length = 0;
};

// Called with 0..100 while a long operation runs (MED's ProgressDisplay::
// update 0x490700); returns true when the user cancelled.
using SampleProgress = std::function<bool(uint32_t percent)>;

// addNoise's entropy: MED reads QueryPerformanceCounter's LowPart, once for
// the seed and once per frame (always successfully).
using SampleNoiseCounter = std::function<uint32_t()>;

// SEDFilterDlg (130) filter types.
enum class SampleFilterType : int32_t {
    LowPass = 0,
    HighPass = 1,
    BandPass = 2,
    BandStop = 3,
};

// SampleEdWin::timeStretch's result (the SEDTimeStretchDlg shows an error
// for each non-zero value).
enum class TimeStretchResult : uint8_t {
    Ok = 0,
    BadPercent = 1,       // percent outside 0..100
    GrainTooLarge = 4,    // no grain size >= 1 divides the added length into grains
    NothingToAdd = 5,     // percent of the length rounds to 0 frames
};

// SampleEdWin::setLength's modes (SEDWorkspaceDlg / the length edit).
enum class SetLengthMode : uint32_t {
    ResetInstrument = 0,  // resize at the end; MED also set the instrument volume to 127 (the window's job)
    AtEnd = 1,            // grow / shrink at the end
    AtStart = 2,          // grow by inserting silence at the start (shrinking falls back to AtEnd)
    Ask = 3,              // MED asked (string 408, Yes = AtEnd, No = ResetInstrument w/o volume, Cancel): the window asks, then passes 0 or 1
};

class SampleOps {
public:
    SampleOps() = delete;

    // ---- range helpers ---------------------------------------------------

    // SampleWin::getRangeOrAll (0x4BF680, ui.sampleed): the selection, or
    // [0, length-1] when it is empty. Ends inclusive.
    static void rangeOrAll(const Sample& s, const SampleSelection& sel, int32_t& start, int32_t& end);

    // ---- edit (Edit / Range menus) ----------------------------------------

    // 0x497D60 SampleEdWin::silenceRange: zero frames sel.start..sel.end in
    // channels sel.chFirst..sel.chLast (the raw selection, not rangeOrAll).
    static void silenceRange(Sample& work, const SampleSelection& sel);

    // 0x497E50 SampleEdWin::cropTo: keep frames [start, end); nothing when
    // end <= start (MED still recorded an undo step). When end > start the
    // window also sets the loop length to 0 (Song::setSampleLoopLength
    // 0x438690) and clears the selection.
    static void cropTo(Sample& work, int32_t start, int32_t end);

    // 0x497F00 SampleEdWin::cutRange: delete frames [start, end) (clamped to
    // 0..length). When clipboardOut is set it first receives a copy of the
    // work sample cut down to channels sel.chFirst..sel.chLast and frames
    // [start, end). A stereo sample with one channel selected has that
    // channel's frames silenced instead of deleted (MED: 0x495E80 ->
    // SampleData::silence). False (no operation) when fewer than 2 frames
    // remain to cut. The window then sets the selection to (start, start,
    // 0, 0), validates it and updates the status bar.
    static bool cutRange(Sample& work, const SampleSelection& sel, int32_t start, int32_t end,
                         Sample* clipboardOut);

    // 0x498060 SampleEdWin::pasteInsert: insert the whole clipboard at
    // sel.start. False when the clipboard is empty.
    static bool pasteInsert(Sample& work, const SampleSelection& sel, const Sample& clipboard);

    // 0x4980F0 SampleEdWin::pasteReplace: overwrite from sel.start with the
    // clipboard, at most sel.end - sel.start + 1 frames when start <= end.
    // False when the clipboard is empty.
    static bool pasteReplace(Sample& work, const SampleSelection& sel, const Sample& clipboard);

    // 0x4981F0 SampleEdWin::reverseRange: reverse rangeOrAll in the
    // selected channels. Reads the frames from `current` (MED read
    // SampleEdWin+116 while writing +120; they are the same data at depth 1).
    static void reverseRange(Sample& work, const Sample& current, const SampleSelection& sel);

    // 0x498400 SampleEdWin::invertRange: x = ~x (one's complement, not -x)
    // over rangeOrAll in the selected channels.
    static void invertRange(Sample& work, const SampleSelection& sel);

    // 0x4985A0 SampleEdWin::trimSilence: the crop bounds of "trim silence"
    // (first frame with |x| > 1024 in any channel). True when MED then
    // called cropTo(start, end); MED's end scan tests the start frame, so
    // end stays length-1 (ported as is, see the notes).
    static bool trimSilenceBounds(const Sample& current, int32_t& start, int32_t& end);

    // 0x4986D0 SampleEdWin::swapWithClipboard: exchange the two samples'
    // data (ids stay). MED's temporary Sample took an id from
    // g_nextInstrumentId (0xDC09C0): the port keeps that increment.
    // False when the clipboard is empty.
    static bool swapWithClipboard(Sample& work, Sample& clipboard);

    // 0x498810 SampleEdWin::toggleSign: x ^= 0x8000 over rangeOrAll in the
    // selected channels (signed <-> unsigned).
    static void toggleSign(Sample& work, const SampleSelection& sel);

    // 0x498A00 SampleEdWin::replaceWithClipboard: share the clipboard's
    // data. False when the clipboard has fewer than 2 frames.
    static bool replaceWithClipboard(Sample& work, const Sample& clipboard);

    // 0x496650 SampleEdWin::copyRangeToClipboard (ui.sampleed): the
    // clipboard shares the current sample's data (operator=: its id and
    // is16Bit stay), then is cut down to channels chFirst..chLast and frames
    // start..end (inclusive).
    static void copyRange(const Sample& current, const SampleSelection& sel, Sample& clipboard);

    // ---- Process menu ---------------------------------------------------

    // 0x498AB0 SampleEdWin::adjustDC: add `offset` over rangeOrAll in the
    // selected channels. False when there is no sample (the window checks
    // SampleEdWin+116 before beginOperation).
    static bool adjustDC(Sample& work, const SampleSelection& sel, int32_t offset);

    // 0x4929E0 SampleEdWin::getRangeDcOffset (ui.sampleed): over rangeOrAll,
    // (sum / -256) / count in int64 (stereo frames averaged (L+R)/2 first).
    // The SEDAdjustDCDlg default; removeDC shifts it left by 8.
    static int32_t rangeDcOffset(const Sample& current, const SampleSelection& sel);

    // 0x49BC80 SampleEdWin::removeDC: adjustDC(work, sel, rangeDcOffset(current, sel) << 8).
    static bool removeDC(Sample& work, const Sample& current, const SampleSelection& sel);

    // 0x498C30 SampleEdWin::volumeRamp: linear gain startPct% -> endPct%
    // over rangeOrAll (double). With normalize, the ramped peak is scaled
    // to 32767 * clamp(100 + normalizeExtraPct, 10, 999) / 100 when it
    // exceeds 32767 (Config 1904 is normalizeExtraPct).
    static bool volumeRamp(Sample& work, const SampleSelection& sel, int32_t startPct, int32_t endPct,
                           bool normalize, int32_t normalizeExtraPct);

    // 0x498F00 SampleEdWin::changeRate: resample the whole sample to
    // length * newRate / oldRate (resampleSampleInto, interpolating unless
    // Config 1948). Returns false (no operation) when there is no sample or
    // a rate is 0. `newLoop` receives the loop scaled from `current`'s, which
    // the window passes to Song::setSampleLoop(instr, start, length, false).
    static bool changeRate(Sample& work, const Sample& current, int32_t newRate, int32_t oldRate,
                           bool interpolate, SampleLoop& newLoop);

    // 0x4990D0 SampleEdWin::mixClipboard: from sel.start to sel.end
    // (inclusive; to the sample's end when start == end),
    // x = (x * origVolPct + clip * clipVolPct) / 100, mono/stereo combined
    // as MED did: a stereo clip into one channel mixes (L+R)/2; a mono clip
    // into both channels feeds both; otherwise clip channel 0 feeds each
    // selected channel with the clip index carried on from the previous
    // channel (a MED bug; MED read past the clip, the port reads 0 there).
    // False when there is no sample or the clipboard is empty.
    static bool mixClipboard(Sample& work, const SampleSelection& sel, const Sample& clipboard,
                             int32_t clipVolPct, int32_t origVolPct);

    // 0x4994F0 SampleEdWin::firFilter: Hamming-windowed sinc FIR, kernel
    // length odd(3.3 / (bandwidth * 0.1 / sampleRate)), gain g = 10^(gainParam
    // * 0.05), over rangeOrAll in the selected channels. MED applied g inside
    // the window (0.54 + 0.46 * g * cos) of the side taps and to the centre
    // tap only; the delay line is not cleared between channels. Ported as is. sampleRate is the
    // instrument's (Instrument::defaultFreqOrDefault 0x4345B0). A cancel
    // from `progress` stops the filtering; what was done is kept and
    // committed. MED inlined endOperation here (SampleEditHistory notes).
    static void firFilter(Sample& work, const SampleSelection& sel, SampleFilterType type,
                          int32_t freq1, int32_t freq2, int32_t gainParam, uint32_t sampleRate,
                          const SampleProgress& progress);

    // 0x499BD0 SampleEdWin::timeStretch: lengthen by `percent` (0..100) of
    // the length by repeating grains of about `grainSize` frames (at most
    // 500 crossfade frames) with a linear crossfade. The crossfade reads and
    // writes channel 0 only, also for stereo samples (MED bug, ported).
    // MED's first argument (rate) was unused and is dropped. MED recorded an
    // undo step for every result.
    static TimeStretchResult timeStretch(Sample& work, const Sample& current, float percent,
                                         uint32_t grainSize);

    // 0x49A140 SampleEdWin::addNoise: x += (amount * (int16)r) / +-128 over
    // rangeOrAll (-128 when r is even), then r = ((r * pos + 56789) %
    // 763216) * counter(), int32 wrapping. The seed is counter() too.
    // `counter` stands for QueryPerformanceCounter; pass a fixed sequence
    // for reproducible output (none: seed 0, multiplier 0). False when there
    // is no sample.
    static bool addNoise(Sample& work, const SampleSelection& sel, int32_t amount,
                         const SampleNoiseCounter& counter);

    // 0x49A330 SampleEdWin::echo: x[i + delay] += x[i] * feedbackPct / 100
    // over rangeOrAll, delay = delayMs * sampleRate / 1000 (unsigned);
    // from the other channel when crossChannel (Config 1920) and stereo.
    static void echo(Sample& work, const SampleSelection& sel, int32_t delayMs, int32_t feedbackPct,
                     uint32_t sampleRate, bool crossChannel);

    // 0x49AF70 SampleEdWin::compressExpand: over rangeOrAll in the
    // selected channels, a = |amount|. amount > 0 compresses:
    // y = sign(x) * 32768 / ln(1 + a) * ln(1 + a * |x| / 32768);
    // amount < 0 expands: y = sign(x) * 32768 / a * (exp(ln(1 + a) * |x| /
    // 32768) - 1). Frames equal to 0 are not written. False when amount is 0.
    static bool compressExpand(Sample& work, const SampleSelection& sel, int32_t amount);

    // 0x49A630 SampleEdWin::setLength: resize to newLen, zero-filling.
    // False (no operation) when newLen < 2 (the window removes the sample:
    // Song::removeInstrumentSample) or when newLen is the current length and
    // mode is not ResetInstrument. AtStart when growing: the data moves
    // right by the added length *inside the old length* (MED's loop starts
    // at oldLen - 1, so the old tail is lost) and the start is silenced.
    // Ask is the window's message box; passed here it changes nothing but
    // still records an undo step, as MED's Cancel did.
    static bool setLength(Sample& work, int32_t newLen, SetLengthMode mode);

    // 0x49A860 SampleEdWin::createChord: mix `current` resampled at the
    // period ratios of baseNote to n1..n3 (0 = unused): the length is the
    // longest (or shortest) result, each voice divided by the voice count
    // unless normalize. notePeriods is the player's period table
    // (Player+9404, 72 entries; a note > 71 reads entry 71, as KeyMap::lookup
    // 0x433810 does). The base voice does not count towards the length.
    // False when baseNote is 0 or there is no sample (MED left before
    // beginOperation), and where MED crashed: `shortest` (its minimum starts
    // at -1, so the length is always -1), no extra voice without
    // `normalize` (divisor 0), a zero period.
    static bool createChord(Sample& work, const Sample& current, std::span<const uint16_t> notePeriods,
                            uint8_t baseNote, uint8_t n1, uint8_t n2, uint8_t n3, bool shortest,
                            bool normalize);

    // 0x492BC0 SampleEdWin::findBestPeriod (ui.sampleed): the lag in
    // 4..length/16 with the largest computeAutocorrelation; 0 when the
    // sample is shorter than 64 frames. Cancellable.
    static int32_t findBestPeriod(const Sample& current, const SampleProgress& progress);

    // 0x492560 / 0x492600 SampleEdWin::loopPointToPrevZero / ToNextZero
    // (ui.sampleed): the loop start (end == false) or loop length (end ==
    // true) moved to the previous / next zero frame of channel 0.
    static int32_t loopPointToPrevZero(const Sample& current, bool end);
    static int32_t loopPointToNextZero(const Sample& current, bool end);
};

// The device-independent half of SampleEdWin::recordSample (0x49AAF0): the
// waveIn callback sampleRecordWaveInProc (0x496C50, ui.sampleed) copied each
// filled buffer of interleaved 16-bit frames into the work sample. The
// app's audio-input code feeds it; recording stops when remaining() is 0.
// MED then set the instrument's default frequency to the recording rate.
class SampleRecordWriter {
public:
    // framesPerBuffer: Config 1944. The sample keeps its length and channels.
    SampleRecordWriter(Sample& target, int32_t framesPerBuffer);

    // One WIM_DATA: copies min(framesPerBuffer, length - writePos) frames,
    // then advances writePos by framesPerBuffer and remaining by as much
    // (not below 0), as MED did.
    void write(const int16_t* interleaved);

    int32_t writePos() const { return writePos_; }
    int32_t remaining() const { return remaining_; }
    int32_t framesPerBuffer() const { return framesPerBuffer_; }
    // MED's buffer size in bytes: 2 * channels * framesPerBuffer.
    int32_t bufferBytes() const { return bufferBytes_; }

private:
    Sample* target_;                 // instance+0  (SampleEdWin+120)
    int32_t bufferBytes_ = 0;        // instance+4
    int32_t writePos_ = 0;           // instance+8
    int32_t remaining_ = 0;          // instance+12 (starts at the sample's length)
    int32_t framesPerBuffer_ = 0;    // instance+16
    //                                  instance+20 HANDLE event set per buffer: the app's
};

// ---- free functions of core.sampleops ------------------------------------

// 0x492AC0: mean of x[i] * x[i + lag] (int products, double sums) over
// channel 0, i in [start, min(start + len - lag, length - lag)); two
// interleaved accumulators plus the odd tail, summed tail + even + odd as
// MED did. 0.0 when empty. (MED passed start in ecx; findBestPeriod uses 0.)
double computeAutocorrelation(const Sample& s, int32_t start, int32_t len, int32_t lag);

// 0x495F70: a new (new uniqueId) 8-frame 16-bit mono sample of one sine
// cycle, (int)(32767 * sin(i * 0.785398163375)) truncated.
std::unique_ptr<Sample> createSineWaveSample();

// 0x496740: resample src into dst (dst's length and channels decide how
// many frames; 2 channels only when both are stereo, else channel 0), step
// srcRate / dstRate in 16.16. Without `interpolate`: point sampling (and
// no mixAdd). With it: when the integer step is >= 1, the frames under each
// step are summed (weighted ends, * 256) and divided by
// `divisor` * ((step << 8) + (fracStep >> 8)); otherwise quadratic
// interpolation. mixAdd adds to dst's frames. Nothing when a rate is 0.
// MED returned eax garbage.
void resampleSampleInto(const Sample& src, Sample& dst, int32_t dstRate, int32_t srcRate, int32_t divisor,
                        bool mixAdd, bool interpolate);

} // namespace med
