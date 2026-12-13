// The mixer voices: SampleVoice state / mono loops and MixChannel's stereo
// loops and interpolating fetch (med/MixChannel.h).
#include "med/MixChannel.h"

#include "MixMath.h"

namespace med {

using mixmath::ftol;

namespace {

// The loop shape every mix function of MED shares: per frame `body`, then
// the 32.32 position moves one step; crossing the range end (forward) or
// start (backwards) calls onForwardEnd / onBackwardEnd and the outer loop
// re-reads the flags (direction, stopped). The bounds are signed.
template <class Body>
void runVoice(SampleVoice& v, int frames, Body&& body)
{
    while (frames) {
        if (v.flags & VoiceStopped)
            break;
        if (v.flags & VoiceBackwards) {
            for (;;) {
                --frames;
                body();
                v.position -= v.step;
                if (v.posInt() < v.loopStart)
                    break;
                if (!frames)
                    return;
            }
            v.onBackwardEnd();
        } else {
            for (;;) {
                --frames;
                body();
                v.position += v.step;
                if (v.posInt() >= v.loopEnd)
                    break;
                if (!frames)
                    return;
            }
            v.onForwardEnd();
        }
    }
}

// 32.32 position of integer part n (MED: _allmul(n, 2^32) on a sign-
// extended int).
inline uint64_t fixed(int32_t n)
{
    return uint64_t(int64_t(n)) << 32;
}

} // namespace

// ---------------------------------------------------------------------------
// SampleVoice

// 0x47E7B0: the dword at +24 + 4 * i of the 128-byte voice.
intptr_t SampleVoice::field24(int i) const
{
    switch (i) {
    case 0:
        return reinterpret_cast<intptr_t>(static_cast<const MixChannel*>(this)->sample.data.get());
    case 1:
        return reinterpret_cast<intptr_t>(data[0]);
    case 2:
        return reinterpret_cast<intptr_t>(data[1]);
    default:
        return 0;
    }
}

// 0x47E800
int16_t SampleVoice::sampleAt(int ch, int idx) const
{
    return data[ch][idx];
}

// 0x47E850
int SampleVoice::currentSample(int ch)
{
    return data[ch][posInt()];
}

// 0x47E8B0
int32_t SampleVoice::wrapPosition(int32_t pos) const
{
    int32_t r = pos;
    if (flags & VoicePingPong) {
        for (;;) {
            while (r < loopStart)
                r = 2 * loopStart - r;
            if (r < loopEnd)
                break;
            r = 2 * loopEnd - r - 1;
        }
    } else {
        int32_t len = loopEnd - loopStart;
        if (pos < loopStart) {
            do
                r += len;
            while (r < loopStart);
        }
        for (; r >= loopEnd; r -= len) {
        }
    }
    return r;
}

// 0x47E910: the neighbour samples of the interpolating fetch. Outside the
// range it wraps when the loop applies (looping and, before the start,
// already in the loop or playing backwards; after the end, in the loop or
// playing forwards), else it clamps to the first / last sample.
int16_t SampleVoice::sampleAtClamped(int ch, int32_t pos) const
{
    if (pos < loopStart) {
        if (!(flags & VoiceLoop) || (!inLoop && !(flags & VoiceBackwards)))
            return data[ch][loopStart];
        return data[ch][wrapPosition(pos)];
    }
    if (pos >= loopEnd) {
        if ((flags & VoiceLoop) && (inLoop || !(flags & VoiceBackwards)))
            return data[ch][wrapPosition(pos)];
        pos = loopEnd - 1;
    }
    return data[ch][pos];
}

// 0x47E990: at the end of the range going forward. The first time the loop
// is entered its start becomes loopStartFirst (the range began at the
// sample start). Synth waveforms switch to the next buffer (releaseData)
// for the left channel only, as MED.
void SampleVoice::onForwardEnd()
{
    uint8_t f = flags;
    if (f & VoiceLoop) {
        if (!inLoop) {
            loopStart = loopStartFirst;
            inLoop = true;
        }
        if (f & VoicePingPong) {
            flags = uint8_t(f | VoiceBackwards);
            position = fixed(int32_t(uint32_t(loopEnd) * 2)) - position;
        } else {
            // Only the integer part moves (MED subtracted from the high dword).
            int32_t len = loopEnd - loopStart;
            position = (uint64_t(uint32_t(posInt()) - uint32_t(len)) << 32) | (position & 0xFFFFFFFFu);
        }
        if (releaseData) {
            data[0] = releaseData;
            loopEnd = releaseLength;
        }
    } else {
        flags = uint8_t(f | VoiceStopped);
    }
}

// 0x47EA00: the same at the start going backwards; the loop end becomes
// loopStartFirst on entering the loop.
void SampleVoice::onBackwardEnd()
{
    uint8_t f = flags;
    if (f & VoiceLoop) {
        if (!inLoop) {
            loopEnd = loopStartFirst;
            inLoop = true;
        }
        if (f & VoicePingPong) {
            flags = uint8_t(f & ~VoiceBackwards);
            position = fixed(int32_t(uint32_t(loopStart) * 2)) - position;
        } else {
            position += fixed(loopEnd - loopStart);
        }
        if (releaseData) {
            data[0] = releaseData;
            loopEnd = releaseLength;
        }
    } else {
        flags = uint8_t(f | VoiceStopped);
    }
}

// 0x47EA70 (skip)
void SampleVoice::advance(int frames)
{
    runVoice(*this, frames, [] {});
}

// 0x47EAE0
void SampleVoice::mixMono(int frames)
{
    int32_t* out = outBuffer;
    runVoice(*this, frames, [&] {
        int s = (this->*fetchFn)(0);
        *out = ftol(double(s) * double(volL) + double(*out));
        ++out;
    });
}

// ---------------------------------------------------------------------------
// MixChannel

// 0x480430
MixChannel::MixChannel()
{
    reset();
}

// 0x47FB00: everything but the Sample (+16..+27).
void MixChannel::reset()
{
    volL = 0.0f;
    unk12 = 0;
    volR = 0.0f;
    unk8 = 0;
    fetchScratch[1] = 0;
    pan = 0.5f;
    fetchScratch[0] = 0;
    data[0] = nullptr;
    data[1] = nullptr;
    position = 0;
    step = 0;
    unk57 = 0;
    unk58 = 0;
    fetchFn = nullptr;
    unk68 = 0;
    loopStart = 0;
    loopEnd = 0;
    loopStartFirst = 0;
    releaseData = nullptr;
    releaseLength = 0;
    unk92 = 0;
    unk96 = 0;
    unk108 = 0.0f;
    outBuffer = nullptr;
    inLoop = false;
    mixFn = &SampleVoice::advance;
    flags = 0xA0;
}

// 0x47EBB0 (Hex-Rays dropped the left multiply-add; from the disassembly:
// fild s; fld volL; fmul st(1); fiadd [L]; _ftol; fmul volR; fiadd [R]; _ftol)
void MixChannel::mixMonoToStereo(int frames)
{
    int32_t* out = outBuffer;
    runVoice(*this, frames, [&] {
        double s = double((this->*fetchFn)(0));
        out[0] = ftol(s * double(volL) + double(out[0]));
        out[1] = ftol(s * double(volR) + double(out[1]));
        out += 2;
    });
}

// 0x47ECA0
void MixChannel::mixStereoToMono(int frames)
{
    int32_t* out = outBuffer;
    runVoice(*this, frames, [&] {
        int s0 = (this->*fetchFn)(0);
        int sum = s0 + (this->*fetchFn)(1);
        *out = ftol(double(volL) * 0.5 * double(sum) + double(*out));
        ++out;
    });
}

// 0x47ED90
void MixChannel::mixStereoToStereo(int frames)
{
    int32_t* out = outBuffer;
    runVoice(*this, frames, [&] {
        int s0 = (this->*fetchFn)(0);
        out[0] = ftol(double(s0) * double(volL) + double(out[0]));
        int s1 = (this->*fetchFn)(1);
        out[1] = ftol(double(s1) * double(volR) + double(out[1]));
        out += 2;
    });
}

// 0x47EEA0
int MixChannel::fetchInterpolated(int ch)
{
    int32_t half = stepInt() / 2;
    int32_t pos = posInt();
    if (half >= 1) {
        // Playing faster than 2x: box average over the step, as an
        // anti-aliasing filter. The result is cut to 16 bits (cwde).
        int32_t lo = pos - half;
        int32_t hi = half + pos;
        fetchScratch[ch] = 0;
        int32_t sum = 0;
        for (; lo <= hi; ++lo)
            sum += sampleAtClamped(ch, lo);
        return int16_t(sum / (2 * half + 1));
    }
    // Linear: s0 + (s1 - s0) * frac / 2^32, a signed 64-bit division
    // (_alldiv: rounds toward zero, not an arithmetic shift).
    int32_t s0 = data[ch][pos];
    int32_t s1 = sampleAtClamped(ch, pos + 1);
    int64_t prod = int64_t(s1 - s0) * int64_t(uint32_t(position));
    return int32_t(uint32_t(s0) + uint32_t(int32_t(prod / 0x100000000LL)));
}

} // namespace med
