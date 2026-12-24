// The Mixer: voices, tables, tempo and lifetime (med/Mixer.h). The render
// (mixChannels / fillBuffer / render) is in Mixer_Render.cpp, the scheduled
// events in Mixer_Schedule.cpp.
#include "med/Mixer.h"

#include "med/Config.h"
#include "med/EventScheduler.h"
#include "med/Host.h"
#include "med/MidiSync.h"
#include "med/MixGroup.h"
#include "med/Sample.h"
#include "med/Song.h"

#include <algorithm>
#include <cstdlib>

namespace med {

// ---------------------------------------------------------------------------
// Construction

// The table loop of 0x4804B0: row f starts at (f - 8) * 7.778532836 +
// 1046.502261 Hz, each next note * 1.059463094; x87 doubles truncated to
// int, stored as words.
void Mixer::buildNoteFreqTable(NoteFreqTable& t)
{
    for (int f = 0; f < NoteFreqFinetunes; ++f) {
        double v = double(f - 8) * 7.778532836 + 1046.502261;
        for (int n = 0; n < NoteFreqNotes; ++n) {
            t[size_t(f)][size_t(n)] = uint16_t(int32_t(v));
            v = v * 1.059463094;
        }
    }
}

// 0x4804B0
Mixer::Mixer()
{
    tickFracInit = 0;
    unk75620 = 120;
    numChannels = 0;
    mixRate = 0;
    outputDeviceSel = 0;
    framesPerTickFrac = 0;
    framesPerTick = 0;
    tickFracAccum = 0;
    framesUntilNextTick = 0;
    masterVolCached = 0;
    volModeCached = false;
    numChannelsCached = 0;
    stereoCached = false;
    framesMixed = 0;
    posNotify = false;
    posNotifyChannel = -1;
    groups = nullptr;
    buildNoteFreqTable(noteFreq);
}

// 0x480600
Mixer::~Mixer()
{
    scheduler.reset();
    running = false;
}

// ---------------------------------------------------------------------------
// Channels

// 0x47EF40
MixChannel* Mixer::beginStream(unsigned ch)
{
    if (ch < numChannels) {
        channels[ch].flags |= VoiceStream;
        return &channels[ch];
    }
    return nullptr;
}

// 0x47EF60: the synth player streams waveforms through releaseData: a
// channel set up for streaming starts on the buffer at once; either way
// the flags become "looping" only (stream flag, direction, stop cleared).
MixChannel* Mixer::setStreamBuffer(unsigned ch, int16_t* buf, int len)
{
    if (ch >= numChannels)
        return nullptr;
    MixChannel& c = channels[ch];
    bool streaming = (c.flags & VoiceStream) != 0;
    c.releaseLength = len;
    c.releaseData = buf;
    if (streaming) {
        c.data[0] = len != 0 ? buf : nullptr;
        c.loopStart = 0;
        c.loopEnd = len;
        c.loopStartFirst = 0;
        c.position = 0;
    }
    c.flags = VoiceLoop;
    return &c;
}

// 0x47EFB0
void Mixer::setChannelVolume(unsigned ch, uint16_t vol, int16_t pan_)
{
    if (ch >= numChannels)
        return;
    MixChannel& c = channels[ch];
    c.fetchFn = interpolate ? static_cast<SampleVoice::FetchFn>(&MixChannel::fetchInterpolated)
                            : &SampleVoice::currentSample;
    c.pan = float(double(pan_ + 16) * 0.03125);
    if (vol && c.data[0]) {
        // Unsigned 32-bit products, as MED computed them.
        uint32_t master = uint32_t(masterVolCached);
        uint32_t v = vol;
        double vr;
        if (stereo) {
            double den = double(uint32_t(406400u * effChannels));
            c.volL = float(double(master * v * uint32_t(16 - pan_)) / den);
            vr = double(uint32_t(pan_ + 16) * v * master) / den;
        } else {
            c.volL = float(double(master * v) / double(uint32_t(12700u * effChannels)));
            vr = 0.0;
        }
        c.volR = float(vr);
        if (!(c.flags & VoiceStereo)) {
            c.mixFn = stereo ? static_cast<SampleVoice::MixFn>(&MixChannel::mixMonoToStereo)
                             : &SampleVoice::mixMono;
        } else if (stereo) {
            c.mixFn = static_cast<SampleVoice::MixFn>(&MixChannel::mixStereoToStereo);
        } else {
            c.mixFn = static_cast<SampleVoice::MixFn>(&MixChannel::mixStereoToMono);
        }
    } else {
        c.mixFn = &SampleVoice::advance;
    }
}

// 0x47F460 (MED did not range-check ch; out-of-range channels are ignored)
void Mixer::seekChannelRelative(int ch, int delta)
{
    if (ch < 0 || ch >= MaxMixChannels)
        return;
    MixChannel& c = channels[size_t(ch)];
    if (c.flags & VoiceStopped)
        return;
    int32_t pos = int32_t(uint32_t(c.posInt()) + uint32_t(delta));
    if (pos >= 0 && uint32_t(pos) < uint32_t(c.loopEnd))
        c.position = uint64_t(uint32_t(pos)) << 32;
}

// 0x47F490
void Mixer::setChannelPosition(int ch, int pos)
{
    if (ch < 0 || ch >= MaxMixChannels)
        return;
    MixChannel& c = channels[size_t(ch)];
    if (c.flags & VoiceStopped)
        return;
    if (pos >= 0 && uint32_t(pos) < uint32_t(c.loopEnd))
        c.position = uint64_t(uint32_t(pos)) << 32;
}

// 0x47F670
void Mixer::setPositionNotify(int ch, bool notify, const Sample* s)
{
    posNotifyChannel = ch;
    posNotifyCookie = s ? static_cast<const void*>(s->data.get()) : nullptr;
    posNotify = notify;
}

// 0x47F6B0
void Mixer::clearPositionNotify()
{
    if (posNotify) {
        host().notifyInstrWindow(InstrWindow::SampleEditor, InstrMsg::PlayMarker, 0, 0);
        posNotify = false;
    }
    posNotifyChannel = -1;
}

// 0x47FC30
void Mixer::stopChannel(unsigned ch)
{
    if (ch < numChannels)
        channels[ch].flags |= VoiceStopped;
    if (ch == uint32_t(posNotifyChannel)) {
        if (posNotify) {
            host().notifyInstrWindow(InstrWindow::SampleEditor, InstrMsg::PlayMarker, 0, 0);
            posNotify = false;
        }
        posNotifyChannel = -1;
    }
}

namespace {

// The data pointers and flags both play functions end with.
void attachSampleData(MixChannel& c, const SampleData* d)
{
    int32_t len = d ? d->length : 0;
    if (len > 0) {
        c.data[0] = const_cast<int16_t*>(d->channel(0));
        c.data[1] = c.data[0];
    } else {
        c.data[0] = nullptr;
        c.data[1] = nullptr;
    }
    if (d && d->numChannels == 2 && len >= 2) {
        c.flags |= VoiceStereo;
        c.data[1] = const_cast<int16_t*>(d->channel(1));
    } else {
        c.flags &= uint8_t(~VoiceStereo);
    }
    if (len > 0)
        c.flags &= uint8_t(~VoiceStopped);
    else
        c.flags |= VoiceStopped;
}

} // namespace

// 0x47FC90. Unsigned arithmetic throughout, as MED. Note a looping sample
// played backwards starts at position (length - startOffs), one past the
// last frame when startOffs is 0: MED reads that sample too.
void Mixer::playSample(unsigned ch, const Sample& s, int /*unused*/, unsigned startOffs,
                       unsigned loopStart_, unsigned loopLen, uint8_t fl)
{
    if (ch >= numChannels)
        return;
    MixChannel& c = channels[ch];
    c.sample = s;
    const SampleData* d = c.sample.data.get();
    uint32_t len = d ? uint32_t(d->length) : 0;
    c.inLoop = false;
    if ((fl & 2) && loopLen > 4) {
        uint32_t ll = loopLen;
        c.flags |= VoiceLoop;
        if (fl & 4)
            c.flags |= VoicePingPong;
        else
            c.flags &= uint8_t(~VoicePingPong);
        uint32_t ls = loopStart_;
        if (ls > len)
            ls = 0;
        if (ls + loopLen > len)
            ll = len - ls;
        if (fl & 1) {
            c.flags |= VoiceBackwards;
            uint32_t p = len - startOffs;
            if (len - startOffs < ls)
                p = len;
            c.loopStart = int32_t(ls);
            c.position = uint64_t(p) << 32;
            c.loopEnd = int32_t(p);
            c.loopStartFirst = int32_t(ll + ls);
        } else {
            c.flags &= uint8_t(~VoiceBackwards);
            c.loopEnd = int32_t(ls + ll);
            uint32_t p = startOffs;
            if (startOffs > ls + ll)
                p = 0;
            c.loopStartFirst = int32_t(ls);
            c.position = uint64_t(p) << 32;
            c.loopStart = int32_t(p);
        }
    } else {
        c.flags &= 0xBE;
        uint32_t p = startOffs;
        if (startOffs >= len)
            p = 0;
        c.loopStart = 0;
        c.loopEnd = int32_t(len);
        if (fl & 1) {
            c.flags |= VoiceBackwards;
            c.position = uint64_t(len - p - 1) << 32;
        } else {
            c.flags &= uint8_t(~VoiceBackwards);
            c.position = uint64_t(p) << 32;
        }
    }
    c.releaseData = nullptr;
    attachSampleData(c, d);
}

// 0x47FDD0: loopStartFirst is left as it was (MED's).
void Mixer::playSampleRange(unsigned ch, const Sample& s, int /*unused*/, unsigned start,
                            unsigned len_, bool loop)
{
    if (ch >= numChannels)
        return;
    MixChannel& c = channels[ch];
    c.sample = s;
    const SampleData* d = c.sample.data.get();
    uint32_t len = d ? uint32_t(d->length) : 0;
    c.flags &= 0xF6;
    c.inLoop = false;
    if (loop)
        c.flags |= VoiceLoop;
    else
        c.flags &= uint8_t(~VoiceLoop);
    uint32_t st = start;
    if (start >= len)
        st = 0;
    uint32_t n = len_;
    if (st + len_ >= len)
        n = len - st;
    c.loopStart = int32_t(st);
    c.position = uint64_t(st) << 32;
    c.releaseData = nullptr;
    c.loopEnd = int32_t(n + st);
    attachSampleData(c, d);
}

// 0x480450
void Mixer::setChannelFrequency(unsigned ch, int freqHz)
{
    if (ch >= numChannels)
        return;
    if (uint32_t(freqHz - 1) > 0xFFFE) {
        Mixer::stopChannel(ch);   // a direct call in MED, not through the vtable
        return;
    }
    MixChannel& c = channels[ch];
    // _alldiv of (freq << 32) by the (zero-extended) mix rate.
    c.step = mixRate ? uint64_t(int64_t(uint64_t(uint32_t(freqHz)) << 32) / int64_t(mixRate)) : 0;
    if (c.step == 0)
        c.flags |= VoiceStopped;
}

// ---------------------------------------------------------------------------
// Tables and conversions

// 0x47F2D0
void Mixer::buildVolumeTable(int masterVol, bool volMode)
{
    int32_t n = int32_t(numChannels);
    if (!running || (masterVol == masterVolCached && n == numChannelsCached && stereo == stereoCached
                     && volMode == volModeCached))
        return;
    masterVolCached = masterVol;
    numChannelsCached = n;
    stereoCached = stereo;
    volModeCached = volMode;
    if (stereo && !volMode && n > 1)
        n /= 2;
    effChannels = uint32_t(n);
    int32_t den = int32_t(12700u * uint32_t(n));
    if (den == 0)
        return;   // MED divided by zero here (no channels)
    // Running sums in wrapping 32-bit arithmetic, as the compiled loop.
    uint32_t stepRow = uint32_t(masterVol) << 8;
    uint32_t negBase = uint32_t(-32768) * uint32_t(masterVol);
    uint32_t stepV = stepRow;
    uint32_t negV = negBase;
    auto clamp16 = [](int32_t q) -> int16_t {
        if (q < -32768)
            return int16_t(-32768);
        if (q > 0x7FFF)
            return int16_t(0x7FFF);
        return int16_t(q);
    };
    for (int r = 0; r < 127; ++r) {
        auto& row = volumeTable[size_t(r)];
        uint32_t acc = 0;
        for (int i = 0; i < 128; ++i) {
            row[size_t(i)] = clamp16(int32_t(acc) / den);
            acc += stepV;
        }
        acc = negV;
        for (int i = 128; i < 256; ++i) {
            row[size_t(i)] = clamp16(int32_t(acc) / den);
            acc += stepV;
        }
        stepV += stepRow;
        negV += negBase;
    }
}

// 0x47F4C0. MED read this Mixer's table; every Mixer builds the same one.
uint8_t Mixer::freqToNote(unsigned freq, int* finetuneOut)
{
    static const NoteFreqTable table = [] {
        NoteFreqTable t{};
        buildNoteFreqTable(t);
        return t;
    }();
    if (!freq)
        return 0;
    const auto& row0 = table[8];   // finetune 0
    auto at = [](const std::array<uint16_t, NoteFreqNotes>& row, unsigned i) -> int32_t {
        return i <= 0x47 ? row[i] : row[0x47];
    };
    uint8_t n = 0;
    uint8_t next;
    do {
        next = uint8_t(n + 1);
        int32_t hi = at(row0, next);
        int32_t lo = at(row0, n);
        // The midpoint to the next note, in unsigned arithmetic.
        if (freq < uint32_t(lo) + (uint32_t(hi - lo) >> 1))
            break;
        ++n;
    } while (next < 0x47);
    if (finetuneOut) {
        int32_t best = 100000;
        int32_t bestFt = 0;
        for (int f = 0; f < NoteFreqFinetunes; ++f) {
            int32_t d = at(table[size_t(f)], n) - int32_t(freq);
            if (d < 0)
                d = -d;
            if (d < best) {
                best = d;
                bestFt = f - 8;
            }
        }
        *finetuneOut = bestFt;
    }
    return uint8_t(n + 1);
}

// 0x4800F0. MED indexed row fineTune + 8 unchecked; a fineTune outside
// -8..7 is clamped here.
int Mixer::getNoteFrequency(uint8_t note, const Instrument* ins) const
{
    switch (note) {
    case 0x81:
        return ins->playFreq();
    case 0x82:
        return 11025;
    case 0x83:
        return 22050;
    case 0x84:
        return 44100;
    default:
        break;
    }
    if (note > 0x7F)
        return 0;
    int row = std::clamp(int(ins->fineTune) + 8, 0, NoteFreqFinetunes - 1);
    uint8_t idx = uint8_t(note - 1);
    if (idx <= 0x47)
        return noteFreq[size_t(row)][idx];
    return noteFreq[size_t(row)][0x47];
}

// 0x47FBA0
void Mixer::setTempo(const TempoSettings& t)
{
    // A zero tempo (or lines per beat) divided by zero in MED; the sub-song
    // setters keep them >= 1.
    if (t.tempo == 0 || (t.bpmMode && t.linesPerBeat == 0))
        return;
    if (t.bpmMode) {
        // 16.16 frames per tick: 10 * rate * 65536 / (bpm * linesPerBeat);
        // unsigned 32-bit, so it wraps at high mix rates as MED.
        uint32_t v = 10u * ((uint32_t(tickFracInit) + (mixRate << 16))
                             / (uint32_t(t.tempo) * uint32_t(t.linesPerBeat)));
        framesPerTick = v >> 16;
        framesPerTickFrac = v & 0xFFFF;
        unk75620 = t.bpmMode;
        tempoLinesPerBeat = t.linesPerBeat;
    } else {
        // Amiga CIA timing: 474326 / tempo timer ticks of 716933 Hz.
        int32_t tempo = t.tempo;
        framesPerTickFrac = 0;
        framesPerTick = mixRate * uint32_t(474326 / tempo) / 0xAEC85u;
    }
}

// ---------------------------------------------------------------------------
// Lifetime

// 0x47FEA0
void Mixer::init(int rate, int nch, bool stereo_, int masterVol, bool volMode, unsigned bufFrames_,
                 const TempoSettings& tempo, bool useOwnDevice, MixGroupList* g)
{
    // MED created its output device (and with it the scheduler) for
    // realtime playback and kept an existing one; offline it dropped the
    // pointer (without deleting it).
    if (useOwnDevice) {
        if (!scheduler)
            scheduler = std::make_unique<EventScheduler>();
    } else {
        scheduler.reset();
    }
    stereo = stereo_;
    numChannels = uint32_t(nch);
    framesUntilNextTick = 0;
    tickFracAccum = 0;
    stopRequested = false;
    totalFramesMixed = 0;
    // MED took the device's rate when it had one (the rate it opened);
    // libmed's app resamples, so the requested rate is the device rate.
    mixRate = uint32_t(rate);
    tickFracInit = 0;
    for (uint32_t i = 0; i < numChannels && i < uint32_t(MaxMixChannels); ++i)
        channels[i].reset();
    cfg1510 = Config::getValue(1510) != 0;
    interpolate = Config::getValue(1500) != 0;
    running = true;
    buildVolumeTable(masterVol, volMode);
    setTempo(tempo);

    bufFrames = bufFrames_;
    renderedFrames = 0;
    if (g)
        g->prepare(stereo_, rate, int(bufFrames_));
    if (useOwnDevice) {
        // AudioDevice::startPlayback (0x432B10): the running sample position
        // restarts, the scheduler is (re)initialised on the new clock.
        g_audioPlaying = 0;
        scheduler->init(0);
        scheduler->resetClock(outputTimeMs());
        scheduler->start(outputTimeMs(), 0);
        midiSync().onPlaybackStart();
    }
}

// 0x4800B0
void Mixer::shutdown()
{
    if (scheduler) {
        // ~AudioDevice stopped playback: the scheduler flushes its MIDI.
        g_audioPlaying = 0;
        scheduler.reset();
    }
    running = false;
}

} // namespace med
