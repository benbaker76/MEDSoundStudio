// A synth waveform: MED's 260-byte {int32 length; int16 data[128]} record,
// called Waveform in the player (std::vector<Waveform>::operator[] 0x4658D0)
// and SynthWave in the synth editor. It is one type: med::SynthWave
// (med/SynthSound.h, core.song); Waveform is its other name.
//
// Samples have 8-bit precision (low byte 0). Only `length` entries are
// meaningful; MED's copies (operator=, swap) move only those, leaving the
// rest of the destination as it was.
#pragma once

#include "med/SynthSound.h"

#include <cstddef>
#include <cstdint>

namespace med {

using Waveform = SynthWave;

// 0x4630C0 Waveform::operator=: dst.length = src.length, then memcpy of
// src.length samples (no clamp to 128; self-assignment does nothing).
Waveform& copyWaveform(Waveform& dst, const Waveform& src);

// 0x4630F0 Waveform::get: sample i, unchecked.
inline int16_t waveformSample(const Waveform& w, int i) { return w.data[size_t(i)]; }

// 0x4A3230 std::swap<SynthWave>: swap lengths and the first `length`
// samples of each (through a 256-byte temporary), not the whole arrays.
void swap(SynthWave& a, SynthWave& b);

// 0x4A3890 (SynthWave::stretchResample, used by SynthEdStretchDlg 0x4A6390):
// resample srcLen samples of src to dstLen samples of dst. A 24.8
// fixed-point step (srcLen << 8) / dstLen; within a source sample it
// interpolates linearly (int16 fraction accumulator), and when the step
// passes several source samples it averages them. The int16 arithmetic
// wraps as MED's did: port it 1:1. It may read src[srcLen] (one past the end), as MED did.
void synthWaveStretch(const int16_t* src, int16_t* dst, int srcLen, int dstLen);

} // namespace med
