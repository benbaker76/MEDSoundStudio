// The render: Mixer::mixChannels / fillBuffer (MED's AudioBuffFiller
// callback, with the sequencer ticking inside it) and libmed's pull entry
// Mixer::render, which stands in for MED's DirectSound / ASIO device.
#include "med/Mixer.h"

#include "med/AppState.h"
#include "med/EventScheduler.h"
#include "med/FXPlugin.h"
#include "med/HighLife.h"
#include "med/MidiSync.h"
#include "med/Host.h"
#include "med/MixConvert.h"
#include "med/MixGroup.h"
#include "med/Song.h"

#include "MixMath.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <mutex>

namespace med {

uint32_t g_mixBlockFrames = 0;    // 0xDC8234
uint32_t g_mixFrameOffset = 0;    // 0xDC8238
int32_t g_audioPlaying = 0;       // 0xDC823C
std::map<int, std::vector<float>> g_mixerBufMapA;   // 0xDC8240
std::map<int, std::vector<float>> g_mixerBufMapB;   // 0xDC8260

namespace {

void growTo(std::vector<float>& v, size_t n)
{
    if (v.size() < n)
        v.resize(n, 0.0f);
}

} // namespace

// 0x481A90
void Mixer::mixChannels(int frames, bool stereo_)
{
    // The VST instruments' silent input buffers (function statics
    // s_mixerScratchA / B, 0xDC8298 / 0xDC8280, 4096 floats at first).
    static std::vector<float> s_scratchA(0x1000);
    static std::vector<float> s_scratchB(0x1000);

    // The channels' outBuffer words (MED: a 64-entry copy on the stack) and
    // their pans, for HighLife instruments (MED read the pans from the
    // channel table itself while rendering).
    int32_t* hlOut[MaxMixChannels];
    float hlPan[MaxMixChannels];
    const uint32_t hlChannels = std::min(numChannels, uint32_t(MaxMixChannels));
    for (uint32_t c = 0; c < hlChannels; ++c) {
        hlOut[c] = channels[c].outBuffer;
        hlPan[c] = channels[c].pan;
    }

    Song* song = app().curSong.get();
    if (song) {
        for (int i = 0; i < 63; ++i) {
            Instrument& ins = song->instruments[size_t(i)];

            if (ins.type == InstrumentType::HighLife && ins.highLife) {
                HighLifeInstrument* hl = ins.highLife.get();
                float rate = float(mixRate);
                if (std::fabs(double(rate) - double(hl->getSampleRate())) > 0.001)
                    hl->setSampleRate(float(mixRate));
                if (hl->getBlockSize() < 512)
                    hl->setBlockSize(512);
                if (uint32_t(hl->getBlockSize()) < uint32_t(frames))
                    hl->setBlockSize(frames);
                // MED wrote the channel table, count, the channels'
                // outBuffer words (copied at the top of mixChannels), the
                // stereo flag and +75620 into CHighLife+372..+392: HighLife
                // mixes its voices into the channels of their tracks.
                HighLifeInstrument::MixContext ctx;
                ctx.channelPan = hlPan;
                ctx.numChannels = hlChannels;
                ctx.channelOut = hlOut;
                ctx.stereo = stereo_;
                ctx.mixerUnk75620 = unk75620;
                hl->setMixContext(ctx);
                std::vector<float>& outL = hl->outputBuffer(0);
                std::vector<float>& outR = hl->outputBuffer(1);
                growTo(outL, g_mixBlockFrames);
                growTo(outR, g_mixBlockFrames);
                float* outs[4] = {outL.data() + g_mixFrameOffset, outR.data() + g_mixFrameOffset,
                                  outL.data() + g_mixFrameOffset, outR.data() + g_mixFrameOffset};
                hl->render(outs, frames);
            }

            if (ins.type == InstrumentType::Vst && ins.vstPlugin) {
                FXPlugin* p = ins.vstPlugin;
                if (uint32_t(ins.vstSampleRate) != mixRate || uint32_t(frames) > uint32_t(ins.vstBlockSize))
                    ins.vstRateBlockValid = false;
                if (!ins.vstRateBlockValid) {
                    if (ins.vstResumed)
                        p->suspend();
                    p->setSampleRate(float(mixRate));
                    ins.vstSampleRate = int32_t(mixRate);
                    int32_t bs = frames;
                    if (frames < 512)
                        bs = 512;
                    if (uint32_t(ins.vstBlockSize) > uint32_t(bs))
                        bs = ins.vstBlockSize;
                    p->setBlockSize(bs);
                    ins.vstBlockSize = bs;
                    if (ins.vstResumed)
                        p->resume();
                    ins.vstRateBlockValid = true;
                }
                if (!ins.vstResumed) {
                    p->resume();
                    ins.vstResumed = true;
                }

                std::vector<float>& a = g_mixerBufMapA[i];
                std::vector<float>& b = g_mixerBufMapB[i];
                uint32_t need = 4096;
                if (g_mixBlockFrames > 4096)
                    need = g_mixBlockFrames;
                if (uint32_t(frames) + g_mixFrameOffset > need)
                    need = uint32_t(frames) + g_mixFrameOffset;
                growTo(a, need);
                growTo(b, need);
                growTo(s_scratchA, need);
                growTo(s_scratchB, need);
                const uint32_t off = g_mixFrameOffset;
                const size_t bytes = 4 * size_t(uint32_t(frames));
                std::memset(a.data() + off, 0, bytes);
                std::memset(b.data() + off, 0, bytes);
                std::memset(s_scratchA.data() + off, 0, bytes);
                std::memset(s_scratchB.data() + off, 0, bytes);

                // 14 channel pointers each way: silent inputs; outputs 0 / 1
                // are the instrument's buffers, the rest scratch.
                float* in[14];
                float* out[14];
                for (int c = 0; c < 14; c += 2) {
                    in[c] = s_scratchA.data() + off;
                    in[c + 1] = s_scratchB.data() + off;
                    out[c] = s_scratchA.data() + off;
                    out[c + 1] = s_scratchB.data() + off;
                }
                out[0] = a.data() + off;
                out[1] = b.data() + off;
                // MED first called processReplacing with no buffers and 0
                // frames (letting the plugin take its queued MIDI), then
                // vtable +52, then the real call.
                p->process(g_audioPlaying, nullptr, nullptr, 0);
                p->unk52();
                p->process(g_audioPlaying, in, out, frames);
            }
        }
    }

    g_audioPlaying += frames;
    const int32_t advance = stereo_ ? 2 * frames : frames;
    for (uint32_t c = 0; c < numChannels && c < uint32_t(MaxMixChannels); ++c) {
        MixChannel& ch = channels[c];
        if (!(ch.flags & VoiceStopped)) {
            const int32_t p0 = ch.posInt();
            (ch.*(ch.mixFn))(frames);
            measurePeak(c, p0, frames);
        } else {
            scopeSilence(c, frames);
        }
        ch.outBuffer += advance;
    }
}

// Port addition: channelPeak[c] (the VU meters) and the oscilloscope ring
// scope[c] from the sample frames the channel played since p0, times its
// volume (scaled back from effChannels: full volume is 1).
void Mixer::measurePeak(uint32_t c, int32_t p0, int frames)
{
    MixChannel& ch = channels[c];
    if (!ch.data[0] || ch.loopEnd <= ch.loopStart || frames <= 0) {
        scopeSilence(c, frames);
        return;
    }
    const int32_t p1 = ch.posInt();
    const int32_t span = p1 - p0;
    const float vol = (stereo ? ch.volL + ch.volR : ch.volL) * float(std::max<uint32_t>(1, effChannels));
    // the peak: up to 32 of the frames played
    const int n = std::min<int32_t>(32, std::max<int32_t>(1, span < 0 ? -span : span));
    int peak = 0;
    for (int k = 0; k < n; ++k) {
        const int v = std::abs(int(ch.sampleAtClamped(0, p0 + int32_t(int64_t(span) * k / n))));
        if (v > peak)
            peak = v;
    }
    const float level = std::min(1.0f, float(peak) / 32768.0f * vol);
    float old = channelPeak[c].load(std::memory_order_relaxed);
    while (level > old && !channelPeak[c].compare_exchange_weak(old, level, std::memory_order_relaxed)) {
    }
    // the scope: one point per ScopeStep output frames, across what was played
    const int points = std::max(1, frames / ScopeStep);
    uint32_t w = scopeWrite[c].load(std::memory_order_relaxed);
    for (int k = 0; k < points; ++k) {
        const int32_t pos = p0 + int32_t(int64_t(span) * k / points);
        const float v = std::clamp(float(ch.sampleAtClamped(0, pos)) / 32768.0f * vol, -1.0f, 1.0f);
        scope[c][w++ % ScopePoints].store(v, std::memory_order_relaxed);
    }
    scopeWrite[c].store(w, std::memory_order_release);
}

void Mixer::scopeSilence(uint32_t c, int frames)
{
    const int points = std::max(1, frames / ScopeStep);
    uint32_t w = scopeWrite[c].load(std::memory_order_relaxed);
    for (int k = 0; k < points; ++k)
        scope[c][w++ % ScopePoints].store(0.0f, std::memory_order_relaxed);
    scopeWrite[c].store(w, std::memory_order_release);
}

// 0x4825B0
void Mixer::fillBuffer(uint32_t timeMs, int32_t* out, unsigned bytes)
{
    bufferTimeBaseMs = timeMs;
    if (!groups)
        return;
    if (!out) {
        // vtable +16 (Player::postSongEnd). Not under the song lock.
        postSongEnd();
        return;
    }

    // The sample editor's play marker: the watched channel's position, or
    // the stop marker once it has stopped (MED also stopped when the
    // editor window was gone: IsWindow).
    if (posNotify) {
        bool playing = posNotifyChannel >= 0 && posNotifyChannel < MaxMixChannels
                       && !(channels[size_t(posNotifyChannel)].flags & VoiceStopped);
        if (playing) {
            host().notifyInstrWindow(InstrWindow::SampleEditor, InstrMsg::PlayMarker,
                                     reinterpret_cast<uintptr_t>(posNotifyCookie),
                                     intptr_t(channels[size_t(posNotifyChannel)].posInt()));
        } else {
            clearPositionNotify();
        }
    }

    groups->beginMix(int(bytes));
    for (uint32_t c = 0; c < numChannels && c < uint32_t(MaxMixChannels); ++c)
        channels[c].outBuffer = groups->trackMixBuf[c];
    if (soloChannel >= 0) {
        droppedMix.assign(bytes / sizeof(int32_t), 0);
        for (uint32_t c = 0; c < numChannels && c < uint32_t(MaxMixChannels); ++c)
            if (isDropped(int(c)))
                channels[c].outBuffer = droppedMix.data();
    }

    uint32_t frames = bytes >> 2;
    if (stereo)
        frames >>= 1;
    const uint32_t blockFrames = frames;
    g_mixBlockFrames = frames;
    g_mixFrameOffset = 0;

    // The whole render runs under the song lock (g_app+1576): the
    // sequencer (doTick) edits song state between the slices.
    std::lock_guard<std::recursive_mutex> songLock(app().songLock);

    uint32_t left = frames;
    if (!stopRequested && left) {
        for (;;) {
            if (framesUntilNextTick) {
                // Mix up to the next tick (or the end of the block).
                uint32_t n = std::min(framesUntilNextTick, left);
                left -= n;
                mixChannels(int(n), stereo);
                g_mixFrameOffset += n;
                framesUntilNextTick -= n;
                groups->applyFilters(int(n));
            }
            if (!framesUntilNextTick) {
                // A tick: events it schedules are stamped at this offset.
                framesMixed = blockFrames - left;
                doTick();
                // framesPerTick is 16.16: the fraction carries out of the
                // low word of the accumulator.
                // The port's: following MIDI clock in, the clock times
                // the ticks (MidiSync).
                uint32_t syncFrames = 0;
                if (scheduler && midiSync().tickFrames(renderedFrames + (blockFrames - left), mixRate,
                                                       tempoLinesPerBeat, outputLatencyMs / 1000.0, syncFrames)) {
                    framesUntilNextTick += syncFrames;
                } else {
                    if (framesPerTickFrac + (tickFracAccum & 0xFFFF) > 0xFFFF)
                        ++framesUntilNextTick;
                    framesUntilNextTick += framesPerTick;
                    tickFracAccum += framesPerTickFrac;
                }
                if (stopRequested)
                    break;   // MED then set its device's flag +58 (AudioDevice::setFlag58)
            }
            if (!left)
                break;
        }
    }

    Song* song = app().curSong.get();
    if (stereo && song) {
        // VST instruments: their float output into their mix group's
        // buffer, scaled by volume^2 * 2.031558 (127 -> 32767). After the
        // group filters, before the group effects.
        for (int i = 0; i < 63; ++i) {
            Instrument& ins = song->instruments[size_t(i)];
            if (ins.type != InstrumentType::Vst || !ins.vstPlugin)
                continue;
            std::vector<float>& a = g_mixerBufMapA[i];
            std::vector<float>& b = g_mixerBufMapB[i];
            growTo(a, blockFrames);
            growTo(b, blockFrames);
            uint32_t g = uint32_t(ins.vstProgram);
            if (int32_t(g) < 0 || g >= uint32_t(groups->count())) {
                g = 0;
                ins.vstProgram = 0;
            }
            MixGroup* grp = groups->group(g);
            int32_t* dst = grp->mixBuf.data();
            double vol = double(uint32_t(ins.volume));
            double gain = vol * vol * double(2.031558f);
            const float* pa = a.data();
            const float* pb = b.data();
            for (uint32_t k = 0; k < blockFrames; ++k) {
                dst[0] = mixmath::wadd(dst[0], mixmath::ftol(double(pa[k]) * gain));
                dst[1] = mixmath::wadd(dst[1], mixmath::ftol(double(pb[k]) * gain));
                dst += 2;
            }
        }
    }

    groups->mixDown(out, blockFrames);

    if (stereo && song) {
        // HighLife instruments hosting a VSTi: its output straight into the
        // final mix (left * 32767, right - (right * -32767)).
        for (int i = 0; i < 63; ++i) {
            Instrument& ins = song->instruments[size_t(i)];
            if (ins.type != InstrumentType::HighLife || !ins.highLife)
                continue;
            HighLifeInstrument* hl = ins.highLife.get();
            if (!hl->hostedPluginActive())
                continue;
            std::vector<float>& l = hl->outputBuffer(0);
            std::vector<float>& r = hl->outputBuffer(1);
            if (l.size() < blockFrames)
                l.resize(blockFrames);
            if (r.size() < blockFrames)
                r.resize(blockFrames);
            int32_t* o = out;
            for (uint32_t k = 0; k < blockFrames; ++k) {
                o[0] = mixmath::wadd(o[0], mixmath::ftol(double(l[k]) * double(32767.0f)));
                o[1] = mixmath::wsub(o[1], mixmath::ftol(double(r[k]) * double(-32767.0f)));
                o += 2;
            }
        }
    }

    totalFramesMixed += blockFrames;
}

// ---------------------------------------------------------------------------
// libmed render entry

uint32_t Mixer::outputTimeMs() const
{
    if (!mixRate)
        return 0;
    return uint32_t(renderedFrames * 1000 / mixRate);
}

namespace {

// One render request split into pieces the mix groups' buffers can hold
// (MED's device filled its ring in frame-sized pieces, each stamped with
// its own output time). `convert(src, frames)` writes and advances the
// caller's output.
template <class Convert>
void renderPieces(Mixer& m, unsigned frames, Convert&& convert)
{
    const unsigned ch = m.stereo ? 2 : 1;
    const unsigned piece = m.bufFrames ? m.bufFrames : frames;
    if (m.getScheduler())
        midiSync().noteRender(m.renderedFrames, m.mixRate, MidiSync::nowSeconds());
    while (frames) {
        unsigned n = std::min(frames, piece);
        if (m.renderBuf.size() < size_t(n) * ch)
            m.renderBuf.resize(size_t(n) * ch);
        m.fillBuffer(m.outputTimeMs(), m.renderBuf.data(), n * 4 * ch);
        convert(m.renderBuf.data(), n);
        m.renderedFrames += n;
        frames -= n;
    }
    // Deliver what has become audible: the block end minus the latency
    // between rendering and hearing it.
    if (EventScheduler* s = m.getScheduler())
        s->process(uint32_t(int32_t(m.outputTimeMs()) - int32_t(m.outputLatencyMs)));
}

} // namespace

void Mixer::render(int16_t* out, unsigned frames)
{
    std::lock_guard<std::recursive_mutex> songLock(app().songLock);
    const unsigned ch = stereo ? 2 : 1;
    if (!running || !groups) {
        std::memset(out, 0, size_t(frames) * ch * sizeof(int16_t));
        return;
    }
    renderPieces(*this, frames, [&](const int32_t* src, unsigned n) {
        // MED's DirectSound path: clipping per AudioDevice+96 (config,
        // not yet decoded); on here.
        mix32ToInt16(src, out, int(n * ch), 1);
        out += size_t(n) * ch;
    });
}

void Mixer::render(float* out, unsigned frames)
{
    std::lock_guard<std::recursive_mutex> songLock(app().songLock);
    if (!running || !groups) {
        std::memset(out, 0, size_t(frames) * 2 * sizeof(float));
        return;
    }
    renderPieces(*this, frames, [&](const int32_t* src, unsigned n) {
        mix32ToFloat(src, out, int(n), stereo);
        out += size_t(n) * 2;
    });
}

} // namespace med
