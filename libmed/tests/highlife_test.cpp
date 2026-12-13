// HighLife adapter tests (med/HighLife.h over third_party/highlife):
//  a) a zone loaded from an .mp3 (HighLife's own zone loader), a note
//     rendered through MED's mix-channel routing for a second: non-silent;
//     noteOff / allNotesOff silence it;
//  b) getChunk -> setChunk on a fresh instance -> getChunk is byte-identical
//     (bank and preset);
//  c) MED's chunk layout: 116-byte program records, 3008-byte zone records
//     with the samples after each zone, per channel, as float32; and a chunk
//     built byte for byte from the layout's offsets loads, plays and saves
//     back unchanged.
//
// Usage: highlife_test [HiLifeSounds directory]
#include "med/HighLife.h"
#include "med/Mp3Decoder.h"

#include "HighLife/HighLifeCompat.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

using med::HighLifeInstrument;

namespace {

int g_failures = 0;

#define CHECK(cond)                                                                    \
    do {                                                                               \
        if (!(cond)) {                                                                 \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
            ++g_failures;                                                              \
        }                                                                              \
    } while (0)

constexpr int Rate = 44100;
constexpr int Block = 1024;

// One mix channel (MED: a track's MixChannel output), stereo int32.
struct Track {
    std::vector<int32_t> buf;
    float pan = 0.5f;
};

struct Level {
    double rms = 0.0;
    int32_t peak = 0;
};

Level level(const int32_t* p, size_t n)
{
    Level l;
    double sum = 0.0;
    for (size_t i = 0; i < n; ++i) {
        sum += double(p[i]) * double(p[i]);
        l.peak = std::max(l.peak, p[i] < 0 ? -p[i] : p[i]);
    }
    l.rms = n ? std::sqrt(sum / double(n)) : 0.0;
    return l;
}

// Renders `frames` frames in Block slices into the track (as Mixer::
// mixChannels does: the context's output pointer at the slice). Checks the
// render's own outputs come back cleared and finite.
void renderInto(HighLifeInstrument& hl, Track& t, int frames, size_t frameOffset)
{
    std::vector<float> outL(Block, 1.0f), outR(Block, 1.0f);
    for (int done = 0; done < frames; done += Block) {
        const int n = std::min(Block, frames - done);
        int32_t* chOut[1] = {t.buf.data() + 2 * (frameOffset + size_t(done))};
        HighLifeInstrument::MixContext ctx;
        ctx.channelPan = &t.pan;
        ctx.numChannels = 1;
        ctx.channelOut = chOut;
        ctx.stereo = true;
        ctx.mixerUnk75620 = 120;
        hl.setMixContext(ctx);
        std::fill(outL.begin(), outL.end(), 1.0f);
        std::fill(outR.begin(), outR.end(), 1.0f);
        float* outs[4] = {outL.data(), outR.data(), outL.data(), outR.data()};
        hl.render(outs, n);
        for (int i = 0; i < n; ++i) {
            if (!(std::isfinite(outL[size_t(i)]) && outL[size_t(i)] == 0.0f && outR[size_t(i)] == 0.0f)) {
                std::printf("FAIL render outputs not cleared at %d\n", i);
                ++g_failures;
                return;
            }
        }
    }
}

uint32_t rd32(const std::vector<uint8_t>& v, size_t off)
{
    uint32_t x;
    std::memcpy(&x, v.data() + off, 4);
    return x;
}

float rdf(const std::vector<uint8_t>& v, size_t off)
{
    float x;
    std::memcpy(&x, v.data() + off, 4);
    return x;
}

void wr32(std::vector<uint8_t>& v, size_t off, uint32_t x) { std::memcpy(v.data() + off, &x, 4); }
void wrf(std::vector<uint8_t>& v, size_t off, float x) { std::memcpy(v.data() + off, &x, 4); }

// ---------------------------------------------------------------------------

void testMp3Zone(const std::string& soundsDir)
{
    std::printf("-- a) mp3 zone, note on / off\n");
    const std::string path = soundsDir + "/ebass_c2.mp3";
    if (!std::filesystem::exists(path)) {
        std::printf("SKIP: %s not found\n", path.c_str());
        return;
    }
    auto hl = HighLifeInstrument::create();
    hl->setSampleRate(float(Rate));
    hl->setBlockSize(Block);
    hl->resume();
    CHECK(hl->importSample(path));
    CHECK(hl->zoneCount() == 1);
    std::printf("program name '%s', zones %d\n", hl->getProgramName().c_str(), hl->zoneCount());
    CHECK(!hl->importSample(soundsDir + "/does_not_exist.mp3"));
    CHECK(hl->zoneCount() == 1);

    Track t;
    t.buf.assign(size_t(4 * Rate) * 2, 0);
    hl->noteOn(36, 100, 0);   // C2, the sample's root is C4 (60): plays slower
    CHECK(hl->activeVoiceCount() == 1);
    renderInto(*hl, t, Rate, 0);
    const Level on = level(t.buf.data(), size_t(Rate) * 2);
    std::printf("note on, 1 s: rms %.1f peak %d (int32 mix units, 32767 = full scale)\n", on.rms, on.peak);
    CHECK(on.rms > 100.0);
    CHECK(on.peak > 1000 && on.peak < 32767 * 4);

    // A tag that is no mix channel goes to HighLife's own (unused) mix.
    hl->noteOn(48, 100, 5);
    CHECK(hl->activeVoiceCount() == 2);

    hl->noteOff(0);
    renderInto(*hl, t, Rate, size_t(Rate));
    const Level rel = level(t.buf.data() + size_t(Rate) * 2, size_t(Rate) * 2);
    const Level tail = level(t.buf.data() + size_t(Rate) * 2 + size_t(Rate), size_t(Rate));
    std::printf("after noteOff: second rms %.1f, its last half rms %.1f peak %d, voices %d\n", rel.rms, tail.rms,
                tail.peak, hl->activeVoiceCount());
    CHECK(tail.peak == 0);
    CHECK(hl->activeVoiceCount() == 1);   // tag 5's voice still sounds (not on this track)

    hl->noteOn(60, 127, 0);
    hl->allNotesOff();
    CHECK(hl->activeVoiceCount() == 0);
    renderInto(*hl, t, Rate, size_t(2 * Rate));
    const Level off = level(t.buf.data() + size_t(Rate) * 4, size_t(Rate) * 2);
    std::printf("after allNotesOff: rms %.1f peak %d\n", off.rms, off.peak);
    CHECK(off.peak == 0);

    // Mono output, panned hard left: right gain = 2 * 0 -> only the left half of (L+R)/2 gain.
    {
        auto m = HighLifeInstrument::create();
        m->setSampleRate(float(Rate));
        CHECK(m->importSample(path));
        std::vector<int32_t> mono(size_t(Block) * 8, 0);
        float pan = 0.0f;
        m->noteOn(60, 100, 0);
        for (int b = 0; b < 8; ++b) {   // the MP3's first ~1100 samples are encoder delay
            int32_t* chOut[1] = {mono.data() + size_t(b) * Block};
            HighLifeInstrument::MixContext ctx;
            ctx.channelPan = &pan;
            ctx.numChannels = 1;
            ctx.channelOut = chOut;
            ctx.stereo = false;
            m->setMixContext(ctx);
            float* outs[4] = {nullptr, nullptr, nullptr, nullptr};
            m->render(outs, Block);
        }
        const Level ml = level(mono.data(), mono.size());
        std::printf("mono, pan 0: rms %.1f peak %d\n", ml.rms, ml.peak);
        CHECK(ml.peak > 0);
    }

    // (c) on the same instance: the chunk layout with one mp3 zone.
    std::printf("-- c) chunk layout of the bank with the mp3 zone\n");
    const std::vector<uint8_t> bank = hl->getChunk(false);
    const size_t zone0 = 116;   // program 0's record, then its zone
    const uint32_t numZones = rd32(bank, 40);
    const uint32_t channels = rd32(bank, zone0 + 520);
    const uint32_t samples = rd32(bank, zone0 + 524);
    std::printf("bank chunk %zu bytes: program 0 numZones %u, zone channels %u samples %u rate %u ticks %u\n",
                bank.size(), numZones, channels, samples, rd32(bank, zone0 + 528), rd32(bank, zone0 + 536));
    CHECK(numZones == 1);
    CHECK(channels == 2);
    CHECK(bank.size() == 128 * 116 + 3008 + size_t(channels) * samples * 4);
    CHECK(std::strncmp(reinterpret_cast<const char*>(bank.data() + zone0), "ebass_c2", 260) == 0);
    CHECK(std::string(reinterpret_cast<const char*>(bank.data() + zone0 + 260)) == path);
    CHECK(rd32(bank, zone0 + 1632) == 60);       // root key default
    CHECK(rdf(bank, zone0 + 2812) == 1.0f);      // amp_env_amt
    // Programs 1..127: MED's defaults (0x41B8B0), right after zone 0's data.
    const size_t prog1 = zone0 + 3008 + size_t(channels) * samples * 4;
    CHECK(std::strcmp(reinterpret_cast<const char*>(bank.data() + prog1 + 4), "---") == 0);
    CHECK(rd32(bank, prog1 + 40) == 0 && rd32(bank, prog1 + 44) == 2);
    CHECK(rdf(bank, prog1 + 52) == 0.40000001f && rdf(bank, prog1 + 100) == 0.75f);
    // The samples: channel 0 then channel 1, numSamples float32 each, = the
    // decoder's PCM / 32768 (interleaved L R in the MP3).
    med::Mp3Decoder::Pcm pcm;
    CHECK(med::Mp3Decoder::decodeFile(path, pcm));
    CHECK(pcm.frames() == samples);
    bool same = pcm.frames() == samples;
    for (uint32_t s = 0; same && s < samples; s += 97) {
        for (uint32_t c = 0; c < 2; ++c) {
            const float want = float(double(pcm.samples[size_t(s) * 2 + c]) * 0.000030517578);
            const float got = rdf(bank, zone0 + 3008 + (size_t(c) * samples + s) * 4);
            if (want != got) {
                std::printf("sample %u ch %u: chunk %g, decoder %g\n", s, c, double(got), double(want));
                same = false;
            }
        }
    }
    CHECK(same);

    // (b) round trip through a fresh instance.
    std::printf("-- b) getChunk -> setChunk -> getChunk\n");
    auto copy = HighLifeInstrument::create();
    copy->setChunk(bank.data(), bank.size(), false);
    const std::vector<uint8_t> bank2 = copy->getChunk(false);
    size_t diff = bank.size() == bank2.size() ? 0 : 1;
    for (size_t i = 0; i < std::min(bank.size(), bank2.size()); ++i)
        diff += bank[i] != bank2[i];
    std::printf("bank: %zu -> %zu bytes, %zu differ\n", bank.size(), bank2.size(), diff);
    CHECK(bank == bank2);
    const std::vector<uint8_t> preset = hl->getChunk(true);
    auto copy2 = HighLifeInstrument::create();
    copy2->setChunk(preset.data(), preset.size(), true);
    const std::vector<uint8_t> preset2 = copy2->getChunk(true);
    std::printf("preset: %zu -> %zu bytes, %s\n", preset.size(), preset2.size(), preset == preset2 ? "identical" : "DIFFER");
    CHECK(preset == preset2);
    CHECK(preset.size() == 116 + 3008 + size_t(channels) * samples * 4);
    // The copy plays the same.
    Track t1, t2;
    t1.buf.assign(size_t(Block) * 8 * 2, 0);
    t2.buf.assign(size_t(Block) * 8 * 2, 0);
    auto orig = HighLifeInstrument::create();
    orig->setChunk(bank.data(), bank.size(), false);
    orig->noteOn(40, 90, 0);
    copy->noteOn(40, 90, 0);
    renderInto(*orig, t1, Block * 8, 0);
    renderInto(*copy, t2, Block * 8, 0);
    CHECK(t1.buf == t2.buf);
    CHECK(level(t1.buf.data(), t1.buf.size()).peak > 0);
}

// A chunk built byte for byte from MED's layout (offsets, not the structs):
// one program, one mono zone of a 441 Hz sine, forward loop.
void testHandBuiltChunk()
{
    std::printf("-- c) hand-built MED chunk (preset)\n");
    const int n = 4410;
    std::vector<uint8_t> c(116 + 3008 + size_t(n) * 4, 0);
    // HLProgram
    wr32(c, 0, 0);                          // version
    std::memcpy(c.data() + 4, "Sine", 5);   // name[32]
    wr32(c, 36, 0xDEADBEEF);                // pZones: garbage pointer
    wr32(c, 40, 1);                         // numZones
    wr32(c, 44, 2);                         // ply_mode poly
    wrf(c, 52, 0.4f);
    wrf(c, 60, 0.3f);
    wrf(c, 68, 0.3f);
    wrf(c, 72, 0.5f);
    wrf(c, 80, 0.5f);
    wrf(c, 84, 0.5f);
    wrf(c, 100, 0.75f);
    wrf(c, 104, 0.75f);
    wrf(c, 108, 0.25f);
    // HLZone at 116
    const size_t z = 116;
    std::memcpy(c.data() + z, "sine441", 8);
    std::memcpy(c.data() + z + 260, "C:\\samples\\sine441.wav", 23);
    wr32(c, z + 520, 1);         // channels
    wr32(c, z + 524, uint32_t(n));
    wr32(c, z + 528, 44100);
    wr32(c, z + 536, 0);         // ticks
    wr32(c, z + 552, 0);         // loop start
    wr32(c, z + 556, uint32_t(n));  // loop end
    wr32(c, z + 560, 1);         // forward loop
    // input ranges: lo all 0, hi key/vel/cc 127, bend -8192..8192, aftertouch 0..127
    wr32(c, z + 568 + 520, uint32_t(-8192));
    wr32(c, z + 1100, 127);
    wr32(c, z + 1104, 127);
    for (int cc = 0; cc < 128; ++cc)
        wr32(c, z + 1108 + size_t(cc) * 4, 127);
    wr32(c, z + 1100 + 520, 8192);
    wr32(c, z + 1100 + 524, 127);
    wr32(c, z + 1100 + 528, 127);
    wr32(c, z + 1632, 60);       // root key
    wr32(c, z + 1648, 100);      // keycents
    wr32(c, z + 2696, 0x12345678);  // data: garbage pointer
    wrf(c, z + 2700, 1.0f / 12.0f);
    wrf(c, z + 2708, 1.0f);      // vel_amp
    // RTPARs {value, sense, ctrln = 1}
    auto par = [&](size_t off, float v) {
        wrf(c, z + off, v);
        wrf(c, z + off + 4, 0.0f);
        wr32(c, z + off + 8, 1);
    };
    par(2716, 0.0f);   // glide
    par(2740, 1.0f);   // cutoff
    par(2752, 0.0f);   // resonance
    par(2764, 0.0f);   // amp attack
    par(2776, 0.5f);
    par(2788, 1.0f);   // sustain
    par(2800, 0.2f);
    par(2812, 1.0f);   // amp amount
    par(2828, 1.0f);
    par(2840, 0.7f);
    par(2852, 0.0f);
    par(2864, 0.5f);
    par(2876, 0.5f);
    par(2888, 0.5f);
    par(2900, 0.0f);
    par(2912, 0.5f);
    par(2924, 0.5f);
    par(2936, 0.1f);
    par(2948, 0.5f);
    par(2960, 0.5f);
    par(2972, 0.0f);
    par(2984, 0.0f);
    par(2996, 0.0f);
    for (int s = 0; s < n; ++s)
        wrf(c, z + 3008 + size_t(s) * 4, float(0.5 * std::sin(2.0 * 3.14159265358979 * 441.0 * s / 44100.0)));

    auto hl = HighLifeInstrument::create();
    hl->setSampleRate(float(Rate));
    hl->setChunk(c.data(), c.size(), true);
    CHECK(hl->getProgramName() == "Sine");
    CHECK(hl->zoneCount() == 1);
    const std::vector<uint8_t> back = hl->getChunk(true);
    size_t diff = back.size() == c.size() ? 0 : 1;
    for (size_t i = 0; i < std::min(back.size(), c.size()); ++i)
        diff += back[i] != c[i];
    std::printf("hand-built preset %zu bytes -> saved %zu bytes, %zu differ\n", c.size(), back.size(), diff);
    CHECK(back == c);
    // The parameters reached the engine.
    std::printf("param 140 (cutoff) '%s' '%s', 154 (amp amount) %g\n", hl->getParameterName(140).c_str(),
                hl->getParameterDisplay(140).c_str(), double(hl->getParameter(154)));
    CHECK(hl->getParameter(154) == 1.0f);

    Track t;
    t.buf.assign(size_t(Rate) * 2, 0);
    hl->noteOn(72, 127, 0);   // an octave up: 882 Hz
    renderInto(*hl, t, Rate, 0);
    const Level l = level(t.buf.data(), t.buf.size());
    std::printf("sine zone, looped, 1 s: rms %.1f peak %d\n", l.rms, l.peak);
    CHECK(l.peak > 10000 && l.peak <= 16384 + 2);
    // Zero crossings on the left channel over the last half second: ~882 Hz.
    int crossings = 0;
    for (size_t i = size_t(Rate / 2); i + 1 < size_t(Rate); ++i)
        crossings += (t.buf[2 * i] < 0) != (t.buf[2 * i + 2] < 0);
    std::printf("zero crossings in 0.5 s: %d (882 Hz -> ~882)\n", crossings);
    CHECK(crossings > 860 && crossings < 905);
}

} // namespace

int main(int argc, char** argv)
{
    const std::string sounds = argc > 1 ? argv[1] : MED_HILIFE_SOUNDS;
    CHECK(HighLifeInstrument::isAvailable());
    testMp3Zone(sounds);
    testHandBuiltChunk();
    if (g_failures) {
        std::printf("%d check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("all HighLife checks passed\n");
    return 0;
}
