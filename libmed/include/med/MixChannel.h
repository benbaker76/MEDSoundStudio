// A mixer voice: Mixer::channels[64] (128 bytes each at Mixer+8 + 128 * i).
//
// MED had one 128-byte struct; the classification split its functions
// between SampleVoice (the voice state and the mono mix / skip loops,
// 0x47E7A0..0x47EAE0) and MixChannel (ctor/dtor/reset, the stereo mix loops
// and the interpolating fetch, 0x47EBB0..0x480430). Here SampleVoice is the
// base holding the voice state and MixChannel adds the Sample handle it
// keeps alive and the scratch words; offsets in the comments are of the
// whole 128-byte object.
//
// Positions and steps are 32.32 fixed point (uint64); MED reads the integer
// part as a signed int32 at +44 / +52 and compares it with the signed loop
// bounds: keep that (posInt()).
//
// mixFn / fetchFn are member-function pointers selected by
// Mixer::setChannelVolume (0x47EFB0) and MixChannel::reset:
//   mixFn   = SampleVoice::advance (silent), SampleVoice::mixMono,
//             MixChannel::mixMonoToStereo / mixStereoToMono / mixStereoToStereo
//   fetchFn = SampleVoice::currentSample, MixChannel::fetchInterpolated
// The MixChannel ones are stored with static_cast<...SampleVoice::*>; every
// voice is a MixChannel, so the calls are valid.
#pragma once

#include "med/Sample.h"

#include <cstdint>

namespace med {

class MixChannel;

// Voice flags (+56).
enum VoiceFlags : uint8_t {
    VoicePingPong = 0x01,   // ping-pong loop
    VoiceStereo = 0x04,     // stereo source (dataR valid)
    VoiceBackwards = 0x08,  // playing backwards (ping-pong return or reversed sample)
    VoiceStream = 0x20,     // streaming from a raw buffer (synth waveforms, Mixer::beginStream)
    VoiceLoop = 0x40,       // looping
    VoiceStopped = 0x80,    // stopped / finished (MED tests it as the sign bit)
};

class SampleVoice {
public:
    using MixFn = void (SampleVoice::*)(int frames);
    using FetchFn = int (SampleVoice::*)(int ch);

    // 0x47E7A0
    int32_t* outputBuffer() const { return outBuffer; }
    // 0x47E7B0: returns the dword at +24 + 4 * i (i = 0: the Sample's
    // SampleData*, i = 1: dataL). Unreferenced; meaning unknown (low conf).
    intptr_t field24(int i) const;
    // 0x47E7C0: integer part of the step (+52).
    int32_t stepInt() const { return int32_t(step >> 32); }
    // 0x47E800: channel data[ch][idx].
    int16_t sampleAt(int ch, int idx) const;
    // 0x47E850: data[ch][posInt()], sign-extended. A fetchFn (non-interpolating);
    // not const so it fits the FetchFn slot.
    int currentSample(int ch);
    // 0x47E8B0: maps pos into [loopStart, loopEnd): reflection for ping-pong
    // (flag 0x01), else modulo.
    int32_t wrapPosition(int32_t pos) const;
    // 0x47E910 (sampleAtLooped): data[ch][pos] with loop wrapping when looping
    // (flag 0x40, and inLoop or forward), else clamped to [loopStart, loopEnd - 1].
    int16_t sampleAtClamped(int ch, int32_t pos) const;
    // 0x47E990 (onReachEnd): at loopEnd going forward: enter the loop
    // (loopStart = loopStartFirst the first time), turn round (ping-pong,
    // pos = 2 * loopEnd - pos) or wrap; switch to the release data (+84/+88)
    // if any. Not looping: set VoiceStopped.
    void onForwardEnd();
    // 0x47EA00 (onReachStart): the same at loopStart going backwards.
    void onBackwardEnd();
    // 0x47EA70 (advance): moves the position frames steps without output
    // (the mixFn of a silent voice).
    void advance(int frames);
    // 0x47EAE0 (mixMono): mono source into a mono output:
    // out = _ftol(fetch(0) * volL + out) per frame (x87, truncating).
    void mixMono(int frames);

    int32_t posInt() const { return int32_t(position >> 32); }

    // +0..+27: see MixChannel.
    int16_t* data[2] = {nullptr, nullptr};  // +28 dataL, +32 dataR (= dataL when mono)
    //                                         +36 padding (uint64 alignment)
    uint64_t position = 0;                  // +40 32.32 (+44 integer part)
    uint64_t step = 0;                      // +48 32.32 (+52 integer part)
    uint8_t flags = VoiceStopped | VoiceStream;  // +56 VoiceFlags (reset: 0xA0)
    uint8_t unk57 = 0;                      // +57 cleared by reset / Mixer::init, never read here
    uint8_t unk58 = 0;                      // +58 cleared by reset / Mixer::init, never read here
    MixFn mixFn = &SampleVoice::advance;    // +60
    FetchFn fetchFn = nullptr;              // +64
    int32_t unk68 = 0;                      // +68 cleared by reset / Mixer::init
    int32_t loopStart = 0;                  // +72 (start of the playable range when not looping)
    int32_t loopEnd = 0;                    // +76 (end of the range: sample length when not looping)
    int32_t loopStartFirst = 0;             // +80 loop start taken on first reaching the end (repeat start)
    int16_t* releaseData = nullptr;         // +84 streamBuffer: data switched to at the loop end
    int32_t releaseLength = 0;              // +88 streamLength
    int32_t unk92 = 0;                      // +92 cleared by reset / Mixer::init
    int32_t unk96 = 0;                      // +96 cleared by reset / Mixer::init
    float volL = 0.0f;                      // +100 (the mono volume of a mono output)
    float volR = 0.0f;                      // +104
    float unk108 = 0.0f;                    // +108 cleared by reset
    int32_t* outBuffer = nullptr;           // +112 current write position in the mix group buffer
    bool inLoop = false;                    // +116 the loop has been entered
    float pan = 0.5f;                       // +120 0..1, (pan + 16) / 32
    //                                         +124 padding
};

class MixChannel : public SampleVoice {
public:
    // 0x480430: constructs the Sample (+16, Sample::Sample 0x463270), reset().
    MixChannel();
    // 0x47FB70: releases the Sample's data (shared_ptr does it).
    ~MixChannel() = default;

    // 0x47FB00: zeroes the state, pan 0.5, mixFn = advance, flags = 0xA0.
    void reset();

    // 0x47EBB0 (mixMonoToStereoReverseAware): mono source into interleaved
    // stereo: L += s * volL, R += s * volR (x87: s * vol + out, then _ftol).
    // Hex-Rays dropped the L multiply-add (shows L = s): the disassembly is
    // right, port from it.
    void mixMonoToStereo(int frames);
    // 0x47ECA0 (mixStereoSampleToMono): out = _ftol(volL * 0.5 * (s0 + s1) + out).
    void mixStereoToMono(int frames);
    // 0x47ED90: L = _ftol(s0 * volL + L), R = _ftol(s1 * volR + R).
    void mixStereoToStereo(int frames);
    // 0x47EEA0: the interpolating fetchFn. stepInt() / 2 >= 1: box average
    // of the 2 * (step / 2) + 1 samples around the position (zeroes
    // fetchScratch[ch] first); else linear interpolation with the 32-bit
    // fraction: s0 + ((s1 - s0) * frac) >> 32 (64-bit signed multiply).
    int fetchInterpolated(int ch);

    int32_t fetchScratch[2] = {0, 0};       // +0 / +4: fetchInterpolated sets [ch] = 0 (never read)
    int32_t unk8 = 0;                       // +8  cleared by reset / Mixer::init
    int32_t unk12 = 0;                      // +12 cleared by reset / Mixer::init
    Sample sample;                          // +16 (12 bytes; +24 its SampleData*)
};

} // namespace med
